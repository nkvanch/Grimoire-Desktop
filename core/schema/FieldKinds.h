#pragma once

#include "core/schema/Schema.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace grimoire {

class FieldKindRegistry;
class SchemaRegistry;

// What a player choice hands back: a value of this field kind, within these constraints. A field that takes "a fixed value
// or whatever the player picks" accepts a choice only if what it produces fits what the field accepts.
struct ValueContract {
    std::string kind;
    OrderedJson constraints = OrderedJson::object();
};
using ChoiceLookup = std::function<std::optional<ValueContract>(const std::string& choiceId)>;

// What a validator may look at while checking one value.
struct ValidationContext {
    const FieldKindRegistry* kinds = nullptr;
    const SchemaRegistry* schemas = nullptr;
    // Whether a definition following this schema, with this id, exists. Empty = references are checked for shape only.
    std::function<bool(const std::string& schemaId, const std::string& id)> definitionExists;
    // What the choice with this id produces, or nothing if there is no such choice. Empty = choice references are not resolved.
    ChoiceLookup choiceOutput;
    int maxDepth = 16;   // nesting limit, so a recursive schema cannot run away on hostile data
};

// One field kind ("text", "number", "list", ...). Registered with trusted application code, never by a content package:
// a package can only use kinds that already exist, which is what keeps a data-only schema from claiming new behavior.
class IFieldKindValidator {
public:
    virtual ~IFieldKindValidator() = default;
    // Is the field's own declaration well formed? Looks at the constraints only, not at data or at other schemas.
    virtual ValidationReport checkDeclaration(const SchemaField& field, const FieldKindRegistry& kinds) const = 0;
    // Does this value satisfy the field? Issue paths are relative to the value.
    virtual ValidationReport validate(const SchemaField& field, const OrderedJson& value, const ValidationContext& ctx, int depth) const = 0;
    // Schema ids the declaration points at; checked once every schema is registered.
    virtual std::vector<std::string> referencedSchemas(const SchemaField&) const { return {}; }
};

// Instance-based, not global: a registry is built, filled by trusted code, validated, then frozen. Evaluation only ever
// sees a frozen registry, so a kind cannot change meaning halfway through a check.
class FieldKindRegistry {
public:
    Result<void> add(std::string kind, std::unique_ptr<IFieldKindValidator> validator);
    void freeze() { frozen_ = true; }
    bool frozen() const { return frozen_; }
    const IFieldKindValidator* find(std::string_view kind) const;

private:
    std::map<std::string, std::unique_ptr<IFieldKindValidator>, std::less<>> kinds_;
    bool frozen_ = false;
};

// text, number, boolean, enum, reference, reference_list, list, object, opaque,
// expression (a formula as text), formula (a number or an expression), fixed_or_choice (the author fixes the value, or a
// player choice supplies it)
void addBuiltinFieldKinds(FieldKindRegistry& registry);

// Checks one value against a field: null handling, the nesting limit, then the kind's own validator.
ValidationReport validateValue(const SchemaField& field, const OrderedJson& value, const ValidationContext& ctx, int depth);

} // namespace grimoire
