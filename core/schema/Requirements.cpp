#include "core/schema/Requirements.h"

namespace grimoire {

namespace {

constexpr int kMaxDepth = 16;

// Step one: every node of the tree is checked, and nothing is run. The first problem refuses the whole tree.
Result<void> vet(const OrderedJson& node, const MechanicRegistry& mechanics, const std::string& path, int depth) {
    if (depth > kMaxDepth) return fail(ErrorCode::InvalidSchema, "the requirement is nested deeper than " + std::to_string(kMaxDepth) + " levels", path);
    if (!node.is_object()) return fail(ErrorCode::InvalidSchema, "a requirement must be an object", path);
    const bool hasPredicate = node.contains("predicate"), hasChildren = node.contains("children");
    if (!hasPredicate && !hasChildren) {
        return fail(ErrorCode::InvalidSchema, "a requirement with neither a predicate nor children says nothing, and is not read as met", path);
    }
    if (node.contains("combine") && !node["combine"].is_string())
        return fail(ErrorCode::InvalidSchema, "combine must be all, any or not", joinPath(path, "combine"));
    const std::string combine = textMember(node, "combine", "all");
    if (combine != "all" && combine != "any" && combine != "not")
        return fail(ErrorCode::InvalidSchema, "combine must be all, any or not", joinPath(path, "combine"));
    if (hasChildren && !node["children"].is_array()) return fail(ErrorCode::InvalidSchema, "children must be a list", joinPath(path, "children"));

    if (hasPredicate) {
        if (!node["predicate"].is_string() || node["predicate"].get<std::string>().empty()) {
            return fail(ErrorCode::InvalidSchema, "a predicate must be text", joinPath(path, "predicate"));
        }
        const std::string op = node["predicate"].get<std::string>();
        const MechanicDescriptor* descriptor = mechanics.find(kRequirementPredicateKind, op);
        if (!descriptor) {
            return fail(ErrorCode::UnsupportedCapability, "predicate '" + op + "' is not registered, so it will not be evaluated", joinPath(path, "predicate"));
        }
        if (!descriptor->parameterSchemaId.empty()) {
            if (const SchemaDefinition* schema = mechanics.schemas().find(descriptor->parameterSchemaId)) {
                OrderedJson params = node;
                params["type"] = op;
                const ValidationReport problems = mechanics.schemas().validateBody(*schema, params, mechanics.schemas().makeContext(), 0);
                if (hasErrors(problems)) {
                    for (const auto& issue : problems) {
                        if (issue.severity == Severity::Error)
                            return fail(ErrorCode::InvalidSchema, "predicate '" + op + "': " + issue.message, joinPath(path, issue.path));
                    }
                }
            }
        }
    }
    if (hasChildren) {
        if (combine == "not" && node["children"].size() + (hasPredicate ? 1 : 0) != 1) {
            return fail(ErrorCode::InvalidSchema, "'not' negates exactly one thing", path);
        }
        size_t i = 0;
        for (const auto& child : node["children"]) {
            auto ok = vet(child, mechanics, joinPath(path, "children") + "[" + std::to_string(i++) + "]", depth + 1);
            if (!ok) return ok;
        }
    }
    return {};
}

RequirementStatus negate(RequirementStatus s) {
    if (s == RequirementStatus::Met) return RequirementStatus::NotMet;
    if (s == RequirementStatus::NotMet) return RequirementStatus::Met;
    return s;
}

// Step two: only reached for a tree that vetted clean.
Result<RequirementStatus> run(const OrderedJson& node, const MechanicRegistry& mechanics, const MechanicContext& context, const std::string& path,
                              std::vector<std::string>& pending) {
    std::vector<RequirementStatus> parts;
    if (node.contains("predicate")) {
        auto outcome = mechanics.evaluate(kRequirementPredicateKind, node, context, "predicate");
        if (!outcome) return tl::unexpected<Error>(outcome.error());
        switch (outcome->status) {
        case ExecutionStatus::Completed:
            if (!outcome->trace.contains("met") || !outcome->trace["met"].is_boolean()) {
                return fail(ErrorCode::InvalidOperation, "predicate '" + node["predicate"].get<std::string>() + "' did not say whether it was met", path);
            }
            parts.push_back(outcome->trace["met"].get<bool>() ? RequirementStatus::Met : RequirementStatus::NotMet);
            break;
        case ExecutionStatus::Rejected: parts.push_back(RequirementStatus::NotMet); break;
        default: {
            std::string text = node["predicate"].get<std::string>();
            if (!outcome->diagnostics.empty()) text = outcome->diagnostics.front().message;
            pending.push_back(path.empty() ? text : path + ": " + text);
            parts.push_back(RequirementStatus::NeedsConfirmation);
        }
        }
    }
    if (node.contains("children")) {
        size_t i = 0;
        for (const auto& child : node["children"]) {
            auto r = run(child, mechanics, context, joinPath(path, "children") + "[" + std::to_string(i++) + "]", pending);
            if (!r) return r;
            parts.push_back(*r);
        }
    }
    const std::string combine = textMember(node, "combine", "all");
    auto has = [&](RequirementStatus s) {
        for (auto p : parts)
            if (p == s) return true;
        return false;
    };
    RequirementStatus all = has(RequirementStatus::NotMet)              ? RequirementStatus::NotMet
                            : has(RequirementStatus::NeedsConfirmation) ? RequirementStatus::NeedsConfirmation
                                                                        : RequirementStatus::Met;
    if (combine == "any") {
        return has(RequirementStatus::Met)                 ? RequirementStatus::Met
               : has(RequirementStatus::NeedsConfirmation) ? RequirementStatus::NeedsConfirmation
                                                           : RequirementStatus::NotMet;
    }
    return combine == "not" ? negate(all) : all;
}

} // namespace

Result<RequirementResult> evaluateRequirement(const OrderedJson& tree, const MechanicRegistry& mechanics, const MechanicContext& context) {
    if (auto ok = vet(tree, mechanics, std::string(), 0); !ok) return tl::unexpected<Error>(ok.error());
    RequirementResult result;
    auto status = run(tree, mechanics, context, std::string(), result.pending);
    if (!status) return tl::unexpected<Error>(status.error());
    result.status = *status;
    return result;
}

} // namespace grimoire
