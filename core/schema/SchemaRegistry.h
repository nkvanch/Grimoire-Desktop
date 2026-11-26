#pragma once

#include "core/schema/FieldKinds.h"

#include <map>
#include <string>
#include <vector>

namespace grimoire {

// The schemas a game knows. Instance-based: built, filled, frozen. Checking a definition only ever uses a frozen registry.
//
// Validation runs in stages, each reported under its own ValidationCategory:
//   Schema     add() / freeze()   is the schema itself well formed, do its field kinds exist, do its sub-schemas exist
//   Structure  validateDefinition does the data have the shape the schema declares
//   Reference  validateDefinition do the ids it points at exist (when a lookup is supplied)
// Mechanic and Application checks come from the mechanic registry and the apply step (later).
class SchemaRegistry {
public:
    explicit SchemaRegistry(const FieldKindRegistry& kinds) : kinds_(kinds) {}

    // Stage 1 on one schema: id, field ids, field kinds, each kind's own constraint checks. Sub-schemas may be added later.
    Result<void> add(SchemaDefinition schema);
    // Cross-schema check (every itemSchema / schema / reference target exists), then no more schemas can be added.
    Result<void> freeze();
    bool frozen() const { return frozen_; }

    const SchemaDefinition* find(const std::string& id) const;
    std::vector<std::string> ids() const;

    // A context that checks against this registry's kinds and schemas.
    ValidationContext makeContext(std::function<bool(const std::string&, const std::string&)> definitionExists = nullptr,
                                  ChoiceLookup choiceOutput = nullptr) const;

    ValidationReport validateBody(const SchemaDefinition& schema, const OrderedJson& value, const ValidationContext& ctx, int depth) const;
    ValidationReport validateDefinition(const Definition& definition, std::function<bool(const std::string&, const std::string&)> definitionExists = nullptr,
                                        ChoiceLookup choiceOutput = nullptr) const;

    // Ids of the schemas that point at a schema which is not registered (what freeze() would refuse), so a caller can set
    // those aside instead of losing the whole set.
    std::vector<std::string> schemasWithUnresolvedReferences() const;

private:
    ValidationReport unresolvedReferences() const;

    const FieldKindRegistry& kinds_;
    std::map<std::string, SchemaDefinition> schemas_;
    bool frozen_ = false;
};

} // namespace grimoire
