#include "core/schema/FieldKinds.h"

#include "core/schema/Expression.h"
#include "core/schema/SchemaRegistry.h"

#include <set>

namespace grimoire {

namespace {

ValidationIssue declarationProblem(const SchemaField& field, const std::string& message) {
    return makeIssue(Severity::Error, ValidationCategory::Schema, ErrorCode::InvalidSchema, message, field.id);
}

ValidationIssue structureProblem(const std::string& message, const std::string& path = std::string()) {
    return makeIssue(Severity::Error, ValidationCategory::Structure, ErrorCode::InvalidSchema, message, path);
}

std::string describe(const OrderedJson& v) {
    if (v.is_string()) return "text";
    if (v.is_number()) return "a number";
    if (v.is_boolean()) return "true/false";
    if (v.is_array()) return "a list";
    if (v.is_object()) return "an object";
    return "null";
}

bool constraintIsString(const SchemaField& f, const char* key) { return !f.constraints.contains(key) || f.constraints[key].is_string(); }

bool constraintIsNumber(const SchemaField& f, const char* key) { return !f.constraints.contains(key) || f.constraints[key].is_number(); }

class TextKind : public IFieldKindValidator {
public:
    ValidationReport checkDeclaration(const SchemaField& f, const FieldKindRegistry&) const override {
        ValidationReport r;
        if (!constraintIsNumber(f, "maxLength")) r.push_back(declarationProblem(f, "maxLength must be a number"));
        return r;
    }
    ValidationReport validate(const SchemaField& f, const OrderedJson& v, const ValidationContext&, int) const override {
        if (!v.is_string()) return {structureProblem("expected text, found " + describe(v))};
        if (f.constraints.contains("maxLength") && f.constraints["maxLength"].is_number() &&
            v.get<std::string>().size() > f.constraints["maxLength"].get<size_t>()) {
            return {structureProblem("text is longer than " + std::to_string(f.constraints["maxLength"].get<size_t>()))};
        }
        return {};
    }
};

class NumberKind : public IFieldKindValidator {
public:
    ValidationReport checkDeclaration(const SchemaField& f, const FieldKindRegistry&) const override {
        ValidationReport r;
        for (const char* key : {"min", "max"}) {
            if (!constraintIsNumber(f, key)) r.push_back(declarationProblem(f, std::string(key) + " must be a number"));
        }
        return r;
    }
    ValidationReport validate(const SchemaField& f, const OrderedJson& v, const ValidationContext&, int) const override {
        if (!v.is_number()) return {structureProblem("expected a number, found " + describe(v))};
        if (flagMember(f.constraints, "integer", false) && !v.is_number_integer()) return {structureProblem("expected a whole number")};
        const double n = v.get<double>();
        if (f.constraints.contains("min") && f.constraints["min"].is_number() && n < f.constraints["min"].get<double>()) {
            return {structureProblem("must be at least " + f.constraints["min"].dump())};
        }
        if (f.constraints.contains("max") && f.constraints["max"].is_number() && n > f.constraints["max"].get<double>()) {
            return {structureProblem("must be at most " + f.constraints["max"].dump())};
        }
        return {};
    }
};

class BooleanKind : public IFieldKindValidator {
public:
    ValidationReport checkDeclaration(const SchemaField&, const FieldKindRegistry&) const override { return {}; }
    ValidationReport validate(const SchemaField&, const OrderedJson& v, const ValidationContext&, int) const override {
        if (!v.is_boolean()) return {structureProblem("expected true or false, found " + describe(v))};
        return {};
    }
};

class EnumKind : public IFieldKindValidator {
public:
    ValidationReport checkDeclaration(const SchemaField& f, const FieldKindRegistry&) const override {
        ValidationReport r;
        if (!f.constraints.contains("options") || !f.constraints["options"].is_array() || f.constraints["options"].empty()) {
            r.push_back(declarationProblem(f, "an enum needs a non-empty options list"));
            return r;
        }
        for (const auto& o : f.constraints["options"]) {
            if (!o.is_string()) {
                r.push_back(declarationProblem(f, "enum options must be text"));
                break;
            }
        }
        return r;
    }
    ValidationReport validate(const SchemaField& f, const OrderedJson& v, const ValidationContext&, int) const override {
        if (!v.is_string()) return {structureProblem("expected one of the options, found " + describe(v))};
        const auto options = f.constraints.find("options");   // a declaration that got here without its options offers nothing
        if (options == f.constraints.end() || !options->is_array()) return {structureProblem("this field has no options to choose from")};
        for (const auto& o : *options)
            if (o == v) return {};
        return {structureProblem("'" + v.get<std::string>() + "' is not one of the options")};
    }
};

class ReferenceKind : public IFieldKindValidator {
public:
    ValidationReport checkDeclaration(const SchemaField& f, const FieldKindRegistry&) const override {
        ValidationReport r;
        if (!constraintIsString(f, "schema")) r.push_back(declarationProblem(f, "schema must be a schema id"));
        return r;
    }
    ValidationReport validate(const SchemaField& f, const OrderedJson& v, const ValidationContext& ctx, int) const override {
        if (!v.is_string()) return {structureProblem("expected an id, found " + describe(v))};
        return check(f, v.get<std::string>(), ctx);
    }
    std::vector<std::string> referencedSchemas(const SchemaField& f) const override {
        if (f.constraints.contains("schema") && f.constraints["schema"].is_string()) return {f.constraints["schema"].get<std::string>()};
        return {};
    }
    static ValidationReport check(const SchemaField& f, const std::string& id, const ValidationContext& ctx) {
        if (!ctx.definitionExists || !f.constraints.contains("schema") || !f.constraints["schema"].is_string()) return {};
        const std::string schemaId = f.constraints["schema"].get<std::string>();
        if (ctx.definitionExists(schemaId, id)) return {};
        return {makeIssue(Severity::Error, ValidationCategory::Reference, ErrorCode::MissingReference, "no " + schemaId + " with id '" + id + "'")};
    }
};

class ReferenceListKind : public ReferenceKind {
public:
    ValidationReport validate(const SchemaField& f, const OrderedJson& v, const ValidationContext& ctx, int) const override {
        if (!v.is_array()) return {structureProblem("expected a list of ids, found " + describe(v))};
        ValidationReport r;
        size_t i = 0;
        for (const auto& e : v) {
            const std::string at = "[" + std::to_string(i++) + "]";
            if (!e.is_string()) {
                r.push_back(structureProblem("expected an id, found " + describe(e), at));
                continue;
            }
            appendUnder(r, check(f, e.get<std::string>(), ctx), at);
        }
        return r;
    }
};

class ListKind : public IFieldKindValidator {
public:
    ValidationReport checkDeclaration(const SchemaField& f, const FieldKindRegistry& kinds) const override {
        ValidationReport r;
        const bool hasKind = f.constraints.contains("itemKind"), hasSchema = f.constraints.contains("itemSchema");
        if (hasKind == hasSchema) {
            r.push_back(declarationProblem(f, "a list needs exactly one of itemKind and itemSchema"));
            return r;
        }
        if (hasSchema && !f.constraints["itemSchema"].is_string()) r.push_back(declarationProblem(f, "itemSchema must be a schema id"));
        if (hasKind) {
            const IFieldKindValidator* itemKind = f.constraints["itemKind"].is_string() ? kinds.find(f.constraints["itemKind"].get<std::string>()) : nullptr;
            if (!itemKind) {
                r.push_back(declarationProblem(f, "itemKind is not a registered field kind"));
            } else {
                // the items are fields of that kind, declared by itemConstraints: an enum without options or a list without an item kind is refused here,
                // not met when a record is checked
                SchemaField item;
                item.id = f.id;
                item.kind = f.constraints["itemKind"].get<std::string>();
                if (f.constraints.contains("itemConstraints")) {
                    if (!f.constraints["itemConstraints"].is_object()) r.push_back(declarationProblem(f, "itemConstraints must be an object"));
                    else item.constraints = f.constraints["itemConstraints"];
                }
                for (auto issue : itemKind->checkDeclaration(item, kinds)) {
                    issue.path = joinPath(f.id, "itemConstraints");
                    r.push_back(std::move(issue));
                }
            }
        }
        for (const char* key : {"minItems", "maxItems"}) {
            if (!constraintIsNumber(f, key)) r.push_back(declarationProblem(f, std::string(key) + " must be a number"));
        }
        if (!constraintIsString(f, "uniqueBy")) r.push_back(declarationProblem(f, "uniqueBy must be the name of a member"));
        return r;
    }
    ValidationReport validate(const SchemaField& f, const OrderedJson& v, const ValidationContext& ctx, int depth) const override {
        if (!v.is_array()) return {structureProblem("expected a list, found " + describe(v))};
        ValidationReport r;
        // `uniqueBy`: no two entries may share the same value of this member (ids that must be stable and unambiguous)
        if (f.constraints.contains("uniqueBy") && f.constraints["uniqueBy"].is_string()) {
            const std::string member = f.constraints["uniqueBy"].get<std::string>();
            std::set<std::string> seen;
            for (size_t i = 0; i < v.size(); ++i) {
                if (!v[i].is_object() || !v[i].contains(member)) continue;
                if (!seen.insert(v[i][member].dump()).second) {
                    r.push_back(makeIssue(Severity::Error, ValidationCategory::Semantic, ErrorCode::InvalidSchema,
                                          "'" + member + "' " + v[i][member].dump() + " is used by more than one entry",
                                          "[" + std::to_string(i) + "]." + member));
                }
            }
        }
        if (f.constraints.contains("minItems") && f.constraints["minItems"].is_number() && v.size() < f.constraints["minItems"].get<size_t>()) {
            r.push_back(structureProblem("needs at least " + f.constraints["minItems"].dump() + " entries"));
        }
        if (f.constraints.contains("maxItems") && f.constraints["maxItems"].is_number() && v.size() > f.constraints["maxItems"].get<size_t>()) {
            r.push_back(structureProblem("allows at most " + f.constraints["maxItems"].dump() + " entries"));
        }
        size_t i = 0;
        for (const auto& element : v) {
            const std::string at = "[" + std::to_string(i++) + "]";
            if (f.constraints.contains("itemSchema")) {
                const SchemaDefinition* sub = ctx.schemas ? ctx.schemas->find(f.constraints["itemSchema"].get<std::string>()) : nullptr;
                if (!sub) {
                    r.push_back(makeIssue(Severity::Error, ValidationCategory::Reference, ErrorCode::MissingReference,
                                          "unknown schema '" + f.constraints["itemSchema"].get<std::string>() + "'", at));
                    continue;
                }
                appendUnder(r, ctx.schemas->validateBody(*sub, element, ctx, depth + 1), at);
            } else {
                SchemaField item;
                item.kind = f.constraints["itemKind"].get<std::string>();
                if (f.constraints.contains("itemConstraints") && f.constraints["itemConstraints"].is_object())
                    item.constraints = f.constraints["itemConstraints"];
                appendUnder(r, validateValue(item, element, ctx, depth + 1), at);
            }
        }
        return r;
    }
    std::vector<std::string> referencedSchemas(const SchemaField& f) const override {
        if (f.constraints.contains("itemSchema") && f.constraints["itemSchema"].is_string()) return {f.constraints["itemSchema"].get<std::string>()};
        return {};
    }
};

class ObjectKind : public IFieldKindValidator {
public:
    ValidationReport checkDeclaration(const SchemaField& f, const FieldKindRegistry&) const override {
        ValidationReport r;
        if (!constraintIsString(f, "schema")) r.push_back(declarationProblem(f, "schema must be a schema id"));
        return r;
    }
    ValidationReport validate(const SchemaField& f, const OrderedJson& v, const ValidationContext& ctx, int depth) const override {
        if (!v.is_object()) return {structureProblem("expected an object, found " + describe(v))};
        if (!f.constraints.contains("schema")) return {};
        const SchemaDefinition* sub = ctx.schemas ? ctx.schemas->find(f.constraints["schema"].get<std::string>()) : nullptr;
        if (!sub) {
            return {makeIssue(Severity::Error, ValidationCategory::Reference, ErrorCode::MissingReference,
                              "unknown schema '" + f.constraints["schema"].get<std::string>() + "'")};
        }
        return ctx.schemas->validateBody(*sub, v, ctx, depth + 1);
    }
    std::vector<std::string> referencedSchemas(const SchemaField& f) const override {
        if (f.constraints.contains("schema") && f.constraints["schema"].is_string()) return {f.constraints["schema"].get<std::string>()};
        return {};
    }
};

// Stored and carried exactly as given, never looked into. Lets a schema describe the parts of a record it does not (yet)
// model without losing them, and without ever treating them as something the engine may act on.
class OpaqueKind : public IFieldKindValidator {
public:
    ValidationReport checkDeclaration(const SchemaField&, const FieldKindRegistry&) const override { return {}; }
    ValidationReport validate(const SchemaField&, const OrderedJson&, const ValidationContext&, int) const override { return {}; }
};

// ── formulas and "fixed or chosen" ─────────────────────────────────────────────────────────────────────────────────────────────

ValidationReport checkFormulaDeclaration(const SchemaField& f) {
    ValidationReport r;
    if (f.constraints.contains("variables")) {
        bool ok = f.constraints["variables"].is_array();
        if (ok)
            for (const auto& v : f.constraints["variables"]) ok = ok && v.is_string();
        if (!ok) r.push_back(declarationProblem(f, "variables must be a list of names"));
    }
    if (f.constraints.contains("allowDice") && !f.constraints["allowDice"].is_boolean()) r.push_back(declarationProblem(f, "allowDice must be true or false"));
    for (const char* key : {"min", "max"}) {
        if (!constraintIsNumber(f, key)) r.push_back(declarationProblem(f, std::string(key) + " must be a number"));
    }
    return r;
}

ValidationReport checkExpressionText(const SchemaField& f, const std::string& text) {
    auto parsed = Expression::parse(text);
    if (!parsed) return {structureProblem(parsed.error().message)};
    std::set<std::string> known;
    const bool restrict = f.constraints.contains("variables") && f.constraints["variables"].is_array();
    if (restrict)
        for (const auto& v : f.constraints["variables"])
            if (v.is_string()) known.insert(v.get<std::string>());
    return parsed->check(restrict ? &known : nullptr, flagMember(f.constraints, "allowDice", true));
}

class ExpressionKind : public IFieldKindValidator {
public:
    ValidationReport checkDeclaration(const SchemaField& f, const FieldKindRegistry&) const override { return checkFormulaDeclaration(f); }
    ValidationReport validate(const SchemaField& f, const OrderedJson& v, const ValidationContext&, int) const override {
        if (!v.is_string()) return {structureProblem("expected a formula written as text, found " + describe(v))};
        return checkExpressionText(f, v.get<std::string>());
    }
};

// A literal number or a formula, kept apart: 10 stays a number and "8 + con_modifier" stays text, so which one the author
// wrote survives a round trip.
class FormulaKind : public IFieldKindValidator {
public:
    ValidationReport checkDeclaration(const SchemaField& f, const FieldKindRegistry&) const override { return checkFormulaDeclaration(f); }
    ValidationReport validate(const SchemaField& f, const OrderedJson& v, const ValidationContext& ctx, int depth) const override {
        if (v.is_string()) return checkExpressionText(f, v.get<std::string>());
        if (v.is_number()) return NumberKind().validate(f, v, ctx, depth);
        return {structureProblem("expected a number or a formula, found " + describe(v))};
    }
};

SchemaField innerField(const SchemaField& f) {
    SchemaField inner;
    inner.id = f.id;
    inner.kind = f.constraints.contains("valueKind") && f.constraints["valueKind"].is_string() ? f.constraints["valueKind"].get<std::string>() : std::string();
    inner.constraints =
        f.constraints.contains("valueConstraints") && f.constraints["valueConstraints"].is_object() ? f.constraints["valueConstraints"] : OrderedJson::object();
    return inner;
}

// Does what a choice produces fit what the field accepts? Reasons it does not, one per line.
std::vector<std::string> contractMisfit(const SchemaField& field, const ValueContract& offered) {
    std::vector<std::string> why;
    const bool formulaFromNumber = (field.kind == "formula" || field.kind == "expression") && offered.kind == "number";
    const bool formulaFromFormula = field.kind == "formula" && (offered.kind == "expression" || offered.kind == "formula");
    if (offered.kind != field.kind && !formulaFromNumber && !formulaFromFormula) {
        why.push_back("the choice produces " + offered.kind + " but this field takes " + field.kind);
        return why;
    }
    const OrderedJson& want = field.constraints;
    const OrderedJson& have = offered.constraints;
    if (field.kind == "enum") {
        if (!have.contains("options") || !have["options"].is_array() || have["options"].empty()) {
            why.push_back("the choice does not say which options it can produce");
        } else {
            for (const auto& o : have["options"]) {
                bool allowed = false;
                for (const auto& w : want["options"]) allowed = allowed || w == o;
                if (!allowed)
                    why.push_back("the choice can produce '" + (o.is_string() ? o.get<std::string>() : o.dump()) + "', which this field does not accept");
            }
        }
    } else if (field.kind == "number") {
        for (const char* bound : {"min", "max"}) {
            if (!want.contains(bound) || !want[bound].is_number()) continue;
            if (!have.contains(bound) || !have[bound].is_number()) {
                why.push_back(std::string("the choice has no ") + bound + ", but this field requires one");
                continue;
            }
            const bool low = std::string(bound) == "min";
            if (low ? have[bound].get<double>() < want[bound].get<double>() : have[bound].get<double>() > want[bound].get<double>()) {
                why.push_back(std::string("the choice's ") + bound + " " + have[bound].dump() + " is outside this field's " + bound + " " + want[bound].dump());
            }
        }
        if (flagMember(want, "integer", false) && !flagMember(have, "integer", false))
            why.push_back("the choice may produce a fraction, but this field needs a whole number");
    } else if (field.kind == "text") {
        if (want.contains("maxLength") && want["maxLength"].is_number() &&
            (!have.contains("maxLength") || !have["maxLength"].is_number() || have["maxLength"].get<double>() > want["maxLength"].get<double>())) {
            why.push_back("the choice's text may be longer than this field allows");
        }
    } else if (field.kind == "reference" || field.kind == "reference_list") {
        if (textMember(want, "schema") != textMember(have, "schema")) why.push_back("the choice refers to a different kind of content");
    } else if (field.kind == "list") {
        if (textMember(want, "itemKind") != textMember(have, "itemKind")) why.push_back("the choice produces a different kind of list");
    }
    return why;
}

class FixedOrChoiceKind : public IFieldKindValidator {
public:
    ValidationReport checkDeclaration(const SchemaField& f, const FieldKindRegistry& kinds) const override {
        ValidationReport r;
        const SchemaField inner = innerField(f);
        if (inner.kind.empty()) {
            r.push_back(declarationProblem(f, "fixed_or_choice needs a valueKind"));
            return r;
        }
        if (inner.kind == "fixed_or_choice") {
            r.push_back(declarationProblem(f, "valueKind cannot be fixed_or_choice itself"));
            return r;
        }
        const IFieldKindValidator* kind = kinds.find(inner.kind);
        if (!kind) {
            r.push_back(declarationProblem(f, "valueKind '" + inner.kind + "' is not a registered field kind"));
            return r;
        }
        for (auto issue : kind->checkDeclaration(inner, kinds)) {
            issue.path = joinPath(f.id, "valueConstraints");
            r.push_back(std::move(issue));
        }
        return r;
    }
    ValidationReport validate(const SchemaField& f, const OrderedJson& v, const ValidationContext& ctx, int depth) const override {
        if (!v.is_object()) return {structureProblem("expected {\"fixed\": ...} or {\"choiceId\": ...}, found " + describe(v))};
        const bool hasFixed = v.contains("fixed"), hasChoice = v.contains("choiceId");
        if (hasFixed == hasChoice) {
            return {structureProblem(hasFixed ? "give either a fixed value or a choice, not both" : "give a fixed value or a choice; neither is here")};
        }
        for (const auto& [key, member] : v.items()) {
            (void)member;
            if (key != "fixed" && key != "choiceId") return {structureProblem("unexpected member '" + key + "'", key)};
        }
        const SchemaField inner = innerField(f);
        if (hasFixed) {
            ValidationReport r;
            appendUnder(r, validateValue(inner, v["fixed"], ctx, depth + 1), "fixed");
            return r;
        }
        if (!v["choiceId"].is_string() || v["choiceId"].get<std::string>().empty())
            return {structureProblem("choiceId must be the id of a choice", "choiceId")};
        if (!ctx.choiceOutput) return {};
        const std::string id = v["choiceId"].get<std::string>();
        const auto offered = ctx.choiceOutput(id);
        if (!offered) {
            return {makeIssue(Severity::Error, ValidationCategory::Reference, ErrorCode::MissingReference, "no choice with id '" + id + "'", "choiceId")};
        }
        ValidationReport r;
        for (const auto& reason : contractMisfit(inner, *offered)) {
            r.push_back(makeIssue(Severity::Error, ValidationCategory::Semantic, ErrorCode::InvalidSchema, reason, "choiceId"));
        }
        return r;
    }
    std::vector<std::string> referencedSchemas(const SchemaField& f) const override {
        const SchemaField inner = innerField(f);
        if (inner.constraints.contains("schema") && inner.constraints["schema"].is_string()) return {inner.constraints["schema"].get<std::string>()};
        return {};
    }
};

}   // namespace

Result<void> FieldKindRegistry::add(std::string kind, std::unique_ptr<IFieldKindValidator> validator) {
    if (frozen_) return fail(ErrorCode::InvalidOperation, "the field kinds are frozen; '" + kind + "' cannot be added");
    if (kind.empty() || !validator) return fail(ErrorCode::InvalidSchema, "a field kind needs a name and a validator");
    if (kinds_.count(kind)) return fail(ErrorCode::InvalidSchema, "field kind '" + kind + "' is already registered");
    kinds_.emplace(std::move(kind), std::move(validator));
    return {};
}

const IFieldKindValidator* FieldKindRegistry::find(std::string_view kind) const {
    const auto it = kinds_.find(kind);
    return it == kinds_.end() ? nullptr : it->second.get();
}

void addBuiltinFieldKinds(FieldKindRegistry& registry) {
    registry.add("text", std::make_unique<TextKind>());
    registry.add("number", std::make_unique<NumberKind>());
    registry.add("boolean", std::make_unique<BooleanKind>());
    registry.add("enum", std::make_unique<EnumKind>());
    registry.add("reference", std::make_unique<ReferenceKind>());
    registry.add("reference_list", std::make_unique<ReferenceListKind>());
    registry.add("list", std::make_unique<ListKind>());
    registry.add("object", std::make_unique<ObjectKind>());
    registry.add("opaque", std::make_unique<OpaqueKind>());
    registry.add("expression", std::make_unique<ExpressionKind>());
    registry.add("formula", std::make_unique<FormulaKind>());
    registry.add("fixed_or_choice", std::make_unique<FixedOrChoiceKind>());
}

ValidationReport validateValue(const SchemaField& field, const OrderedJson& value, const ValidationContext& ctx, int depth) {
    if (depth > ctx.maxDepth) {
        return {structureProblem("nesting is deeper than " + std::to_string(ctx.maxDepth) + " levels")};
    }
    const IFieldKindValidator* validator = ctx.kinds ? ctx.kinds->find(field.kind) : nullptr;
    if (!validator) {
        return {makeIssue(Severity::Error, ValidationCategory::Schema, ErrorCode::UnsupportedCapability, "no validator for field kind '" + field.kind + "'")};
    }
    if (value.is_null()) {
        if (flagMember(field.constraints, "nullable", field.kind == "opaque")) return {};
        return {structureProblem("a value is required here, not null")};
    }
    return validator->validate(field, value, ctx, depth);
}

}   // namespace grimoire
