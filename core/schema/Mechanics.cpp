#include "core/schema/Mechanics.h"

namespace grimoire {

Result<void> MechanicRegistry::add(MechanicDescriptor descriptor, std::unique_ptr<IMechanicExecutor> executor) {
    if (frozen_) return fail(ErrorCode::InvalidOperation, "the mechanics are frozen; '" + descriptor.operatorId + "' cannot be added");
    if (descriptor.operatorId.empty() || descriptor.appliesToKind.empty()) {
        return fail(ErrorCode::InvalidSchema, "a mechanic needs an operator id and the kind of place it applies to");
    }
    if (descriptor.support == MechanicSupport::Automatic && !executor) {
        return fail(ErrorCode::UnsupportedCapability, "'" + descriptor.operatorId + "' is marked automatic but has no executor", descriptor.operatorId);
    }
    if (descriptor.support == MechanicSupport::ManualOnly && executor) {
        return fail(ErrorCode::InvalidSchema, "'" + descriptor.operatorId + "' is manual-only; a manual rule has nothing to execute", descriptor.operatorId);
    }
    const auto key = std::make_pair(descriptor.appliesToKind, descriptor.operatorId);
    if (entries_.count(key))
        return fail(ErrorCode::InvalidSchema, "'" + descriptor.operatorId + "' is already registered for " + descriptor.appliesToKind, descriptor.operatorId);
    Entry entry;
    entry.descriptor = std::move(descriptor);
    entry.executor = std::move(executor);
    entries_.emplace(key, std::move(entry));
    return {};
}

Result<void> MechanicRegistry::freeze() {
    if (!schemas_.frozen()) return fail(ErrorCode::InvalidOperation, "freeze the schemas before the mechanics");
    for (const auto& [key, entry] : entries_) {
        const std::string& schemaId = entry.descriptor.parameterSchemaId;
        if (!schemaId.empty() && !schemas_.find(schemaId)) {
            return fail(ErrorCode::MissingReference, "'" + entry.descriptor.operatorId + "' needs parameter schema '" + schemaId + "', which is not registered",
                        entry.descriptor.operatorId);
        }
    }
    frozen_ = true;
    return {};
}

const MechanicRegistry::Entry* MechanicRegistry::lookup(const std::string& kind, const std::string& op) const {
    auto it = entries_.find(std::make_pair(kind, op));
    if (it == entries_.end()) it = entries_.find(std::make_pair(std::string("*"), op));
    return it == entries_.end() ? nullptr : &it->second;
}

const MechanicDescriptor* MechanicRegistry::find(const std::string& appliesToKind, const std::string& operatorId) const {
    const Entry* e = lookup(appliesToKind, operatorId);
    return e ? &e->descriptor : nullptr;
}

const IMechanicExecutor* MechanicRegistry::executor(const std::string& appliesToKind, const std::string& operatorId) const {
    const Entry* e = lookup(appliesToKind, operatorId);
    return e ? e->executor.get() : nullptr;
}

Result<MechanicOutcome> MechanicRegistry::evaluate(const std::string& appliesToKind, const OrderedJson& payload, const MechanicContext& context,
                                                   const std::string& operatorKey) const {
    const std::string op =
        payload.is_object() && payload.contains(operatorKey) && payload[operatorKey].is_string() ? payload[operatorKey].get<std::string>() : std::string();
    const Entry* e = lookup(appliesToKind, op);
    if (!e) return fail(ErrorCode::UnsupportedCapability, "unrecognized " + appliesToKind + " operator '" + op + "'");
    if (e->descriptor.support == MechanicSupport::ManualOnly) {
        MechanicOutcome out;
        out.status = ExecutionStatus::AwaitingInput;
        std::string text = e->descriptor.label.empty() ? std::string("resolved at the table") : e->descriptor.label;
        if (payload.contains("description") && payload["description"].is_string()) text += ": " + payload["description"].get<std::string>();
        out.diagnostics.push_back(makeIssue(Severity::Info, ValidationCategory::Mechanic, ErrorCode::UnsupportedCapability, text));
        out.trace["operator"] = op;
        out.trace["support"] = "manual";
        return out;
    }
    return e->executor->evaluate(payload, context);
}

namespace {

struct Walker {
    const SchemaRegistry& schemas;
    const MechanicRegistry& mechanics;
    ValidationContext ctx;
    MechanicReport report;

    // `operatorKey` is the member that names the operator ("type" unless the field says otherwise); `childrenKey`, if the
    // field names one, holds nested payloads of the same kind (a requirement tree) that are checked the same way.
    void checkOne(const std::string& kind, const OrderedJson& payload, const std::string& path, const std::string& operatorKey, const std::string& childrenKey,
                  int depth) {
        if (!payload.is_object()) {
            report.issues.push_back(
                makeIssue(Severity::Error, ValidationCategory::Mechanic, ErrorCode::InvalidSchema, "a mechanic must be an object with a " + operatorKey, path));
            return;
        }
        if (depth > ctx.maxDepth) {
            report.issues.push_back(makeIssue(Severity::Error, ValidationCategory::Structure, ErrorCode::InvalidSchema,
                                              "nesting is deeper than " + std::to_string(ctx.maxDepth) + " levels", path));
            return;
        }
        if (!childrenKey.empty() && payload.contains(childrenKey) && payload[childrenKey].is_array()) {
            size_t i = 0;
            for (const auto& child : payload[childrenKey]) {
                checkOne(kind, child, joinPath(path, childrenKey) + "[" + std::to_string(i++) + "]", operatorKey, childrenKey, depth + 1);
            }
        }
        // a node that only combines its children names no operator of its own
        if (!childrenKey.empty() && !payload.contains(operatorKey) && payload.contains(childrenKey)) return;
        if (!payload.contains(operatorKey) || !payload[operatorKey].is_string() || payload[operatorKey].get<std::string>().empty()) {
            report.issues.push_back(makeIssue(Severity::Error, ValidationCategory::Mechanic, ErrorCode::InvalidSchema, "a mechanic needs a text " + operatorKey,
                                              joinPath(path, operatorKey)));
            return;
        }
        const std::string op = payload[operatorKey].get<std::string>();
        const MechanicDescriptor* d = mechanics.find(kind, op);
        if (!d) {
            report.issues.push_back(makeIssue(Severity::Error, ValidationCategory::Mechanic, ErrorCode::UnsupportedCapability,
                                              "unrecognized " + kind + " operator '" + op + "'", path));
            return;
        }
        if (!d->parameterSchemaId.empty()) {
            if (const SchemaDefinition* sub = schemas.find(d->parameterSchemaId)) {
                OrderedJson params = payload;
                params["type"] = op;   // parameter schemas speak of "type", whichever member names the operator here
                ValidationReport problems = schemas.validateBody(*sub, params, ctx, 0);
                for (auto& issue : problems) issue.category = ValidationCategory::Mechanic;
                const bool bad = hasErrors(problems);
                appendUnder(report.issues, std::move(problems), path);
                if (bad) return;
            }
        }
        report.uses.push_back(MechanicUse{path, op, kind, d->support, d->label});
    }

    void walk(const SchemaDefinition& schema, const OrderedJson& value, const std::string& path, int depth) {
        if (!value.is_object() || depth > ctx.maxDepth) return;
        for (const auto& field : schema.fields) {   // only declared fields: an unlisted member is never visited
            const auto it = value.find(field.id);
            if (it == value.end()) continue;
            const std::string here = joinPath(path, field.id);
            if (field.constraints.contains("mechanicKind") && field.constraints["mechanicKind"].is_string()) {
                const std::string kind = field.constraints["mechanicKind"].get<std::string>();
                const std::string operatorKey = textMember(field.constraints, "mechanicOperatorKey", "type");
                const std::string childrenKey = textMember(field.constraints, "mechanicChildrenKey");
                if (it->is_array()) {
                    size_t i = 0;
                    for (const auto& element : *it) checkOne(kind, element, here + "[" + std::to_string(i++) + "]", operatorKey, childrenKey, 0);
                } else if (!it->is_null()) {
                    checkOne(kind, *it, here, operatorKey, childrenKey, 0);
                }
                continue;
            }
            if (field.kind == "object" && field.constraints.contains("schema") && field.constraints["schema"].is_string()) {
                if (const SchemaDefinition* sub = schemas.find(field.constraints["schema"].get<std::string>())) walk(*sub, *it, here, depth + 1);
            } else if (field.kind == "list" && field.constraints.contains("itemSchema") && field.constraints["itemSchema"].is_string() && it->is_array()) {
                if (const SchemaDefinition* sub = schemas.find(field.constraints["itemSchema"].get<std::string>())) {
                    size_t i = 0;
                    for (const auto& element : *it) walk(*sub, element, here + "[" + std::to_string(i++) + "]", depth + 1);
                }
            }
        }
    }
};

} // namespace

MechanicReport checkMechanics(const Definition& definition, const SchemaRegistry& schemas, const MechanicRegistry& mechanics) {
    const SchemaDefinition* schema = schemas.find(definition.schemaId);
    if (!schema) {
        MechanicReport r;
        r.issues.push_back(
            makeIssue(Severity::Error, ValidationCategory::Reference, ErrorCode::MissingReference, "schema '" + definition.schemaId + "' is not registered"));
        return r;
    }
    Walker w{schemas, mechanics, schemas.makeContext(), {}};
    w.walk(*schema, definition.properties, std::string(), 0);
    return std::move(w.report);
}

Result<void> addBuiltinMechanicSchemas(SchemaRegistry& unfrozenSchemas) {
    auto parsed = SchemaDefinition::fromJson(OrderedJson::parse(R"({"id":"grimoire.manual_instruction.params","version":1,"fields":[
        {"id":"type","kind":"text"},
        {"id":"description","kind":"text","constraints":{"maxLength":2000}},
        {"id":"resolutionAuthority","kind":"enum","constraints":{"options":["gm","player","table"]}}]})"));
    if (!parsed) return tl::unexpected<Error>(parsed.error());
    return unfrozenSchemas.add(std::move(*parsed));
}

Result<void> addBuiltinMechanics(MechanicRegistry& registry) {
    MechanicDescriptor manual;
    manual.operatorId = "grimoire.manual_instruction";
    manual.appliesToKind = "*";
    manual.support = MechanicSupport::ManualOnly;
    manual.label = "table rule";
    manual.parameterSchemaId = "grimoire.manual_instruction.params";
    return registry.add(std::move(manual));
}

} // namespace grimoire
