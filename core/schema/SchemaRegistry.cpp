#include "core/schema/SchemaRegistry.h"

#include <set>

namespace grimoire {

Result<void> SchemaRegistry::add(SchemaDefinition schema) {
    if (frozen_) return fail(ErrorCode::InvalidOperation, "the schemas are frozen; '" + schema.id + "' cannot be added");
    if (schema.id.empty()) return fail(ErrorCode::InvalidSchema, "a schema needs an id", "id");
    if (schemas_.count(schema.id)) return fail(ErrorCode::InvalidSchema, "schema '" + schema.id + "' is already registered", schema.id);

    std::set<std::string> seen;
    for (const auto& field : schema.fields) {
        const std::string where = schema.id + "." + field.id;
        if (field.id.empty()) return fail(ErrorCode::InvalidSchema, "a field needs an id", schema.id);
        if (!seen.insert(field.id).second) return fail(ErrorCode::InvalidSchema, "field '" + field.id + "' is declared twice", where);
        const IFieldKindValidator* kind = kinds_.find(field.kind);
        if (!kind) return fail(ErrorCode::UnsupportedCapability, "field kind '" + field.kind + "' is not registered", where);
        // the view a field first appears in (ADR-008): a presentation hint only, never part of what is valid
        if (field.constraints.contains("level")) {
            const OrderedJson& level = field.constraints["level"];
            if (!level.is_string() || (level != "basic" && level != "advanced" && level != "expert")) {
                return fail(ErrorCode::InvalidSchema, "level must be \"basic\", \"advanced\" or \"expert\"", where);
            }
        }
        // the switches every kind of field may carry: one that is not true or false would otherwise be read as its default without a word
        for (const char* flag : {"optional", "nullable", "integer", "allowDice"}) {
            if (field.constraints.contains(flag) && !field.constraints[flag].is_boolean()) {
                return fail(ErrorCode::InvalidSchema, std::string(flag) + " must be true or false", where);
            }
        }
        for (const auto& issue : kind->checkDeclaration(field, kinds_)) {
            if (issue.severity == Severity::Error) return fail(issue.code, issue.message, where);
        }
    }
    for (const auto& group : schema.requireAnyOf) {
        for (const auto& name : group) {
            if (!seen.count(name)) return fail(ErrorCode::InvalidSchema, "requireAnyOf names '" + name + "', which is not a field of this schema", schema.id);
        }
    }
    schemas_.emplace(schema.id, std::move(schema));
    return {};
}

std::vector<std::string> SchemaRegistry::schemasWithUnresolvedReferences() const {
    std::vector<std::string> out;
    for (const auto& [schemaId, schema] : schemas_) {
        bool broken = false;
        for (const auto& field : schema.fields) {
            const IFieldKindValidator* kind = kinds_.find(field.kind);
            if (!kind) continue;
            for (const auto& target : kind->referencedSchemas(field)) broken = broken || !schemas_.count(target);
        }
        if (broken) out.push_back(schemaId);
    }
    return out;
}

ValidationReport SchemaRegistry::unresolvedReferences() const {
    ValidationReport report;
    for (const auto& [schemaId, schema] : schemas_) {
        for (const auto& field : schema.fields) {
            const IFieldKindValidator* kind = kinds_.find(field.kind);
            if (!kind) continue;
            for (const auto& target : kind->referencedSchemas(field)) {
                if (schemas_.count(target)) continue;
                report.push_back(makeIssue(Severity::Error, ValidationCategory::Reference, ErrorCode::MissingReference,
                                           "points at unknown schema '" + target + "'", schemaId + "." + field.id));
            }
        }
    }
    return report;
}

Result<void> SchemaRegistry::freeze() {
    if (!kinds_.frozen()) return fail(ErrorCode::InvalidOperation, "freeze the field kinds before the schemas");
    const ValidationReport problems = unresolvedReferences();
    if (!problems.empty()) {
        std::string message = problems.front().message;
        if (problems.size() > 1) message += " (and " + std::to_string(problems.size() - 1) + " more)";
        return fail(ErrorCode::MissingReference, message, problems.front().path);
    }
    frozen_ = true;
    return {};
}

const SchemaDefinition* SchemaRegistry::find(const std::string& id) const {
    const auto it = schemas_.find(id);
    return it == schemas_.end() ? nullptr : &it->second;
}

std::vector<std::string> SchemaRegistry::ids() const {
    std::vector<std::string> out;
    for (const auto& entry : schemas_) out.push_back(entry.first);
    return out;
}

ValidationReport SchemaRegistry::validateBody(const SchemaDefinition& schema, const OrderedJson& value, const ValidationContext& ctx, int depth) const {
    if (depth > ctx.maxDepth) {
        return {makeIssue(Severity::Error, ValidationCategory::Structure, ErrorCode::InvalidSchema,
                          "nesting is deeper than " + std::to_string(ctx.maxDepth) + " levels")};
    }
    if (!value.is_object()) {
        return {makeIssue(Severity::Error, ValidationCategory::Structure, ErrorCode::InvalidSchema, "expected an object for " + schema.id)};
    }
    ValidationReport report;
    for (const auto& field : schema.fields) {
        const auto it = value.find(field.id);
        if (it == value.end()) {
            if (!flagMember(field.constraints, "optional", false)) {
                report.push_back(
                    makeIssue(Severity::Error, ValidationCategory::Structure, ErrorCode::InvalidSchema, "required field missing: " + field.id, field.id));
            }
            continue;
        }
        appendUnder(report, validateValue(field, *it, ctx, depth + 1), field.id);
    }
    for (const auto& group : schema.requireAnyOf) {
        bool any = false;
        for (const auto& name : group) any = any || value.contains(name);
        if (any) continue;
        std::string names;
        for (size_t i = 0; i < group.size(); ++i) names += (i ? ", " : "") + group[i];
        report.push_back(makeIssue(Severity::Error, ValidationCategory::Semantic, ErrorCode::InvalidSchema, "needs at least one of: " + names));
    }
    // Members the schema does not list are never touched here (the caller's data stays exactly as it was). A schema may ask
    // to hear about them; either way they carry no meaning to the engine.
    if (!schema.preserveUnknown) {
        for (const auto& [key, member] : value.items()) {
            (void)member;
            if (!schema.field(key)) {
                report.push_back(makeIssue(Severity::Warning, ValidationCategory::Structure, ErrorCode::InvalidSchema,
                                           "unknown member '" + key + "' (not in the schema)", key));
            }
        }
    }
    return report;
}

ValidationReport SchemaRegistry::validateDefinition(const Definition& definition, std::function<bool(const std::string&, const std::string&)> definitionExists,
                                                    ChoiceLookup choiceOutput) const {
    const SchemaDefinition* schema = find(definition.schemaId);
    if (!schema) {
        return {
            makeIssue(Severity::Error, ValidationCategory::Reference, ErrorCode::MissingReference, "schema '" + definition.schemaId + "' is not registered")};
    }
    return validateBody(*schema, definition.properties, makeContext(std::move(definitionExists), std::move(choiceOutput)), 0);
}

ValidationContext SchemaRegistry::makeContext(std::function<bool(const std::string&, const std::string&)> definitionExists, ChoiceLookup choiceOutput) const {
    ValidationContext ctx;
    ctx.kinds = &kinds_;
    ctx.schemas = this;
    ctx.definitionExists = std::move(definitionExists);
    ctx.choiceOutput = std::move(choiceOutput);
    return ctx;
}

} // namespace grimoire
