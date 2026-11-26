#pragma once

#include "core/schema/Result.h"
#include "core/io/CharacterDocument.h"   // OrderedJson

#include <string>
#include <vector>

namespace grimoire {

// A ruleset's description of what one kind of content looks like. Data, not code: a new schema needs no recompile.
// `kind` names a registered field kind (FieldKinds.h); `constraints` is that kind's own settings (optional, nullable,
// options, min/max, itemSchema, ...).
struct SchemaField {
    std::string id;
    std::string label;
    std::string kind;
    OrderedJson constraints = OrderedJson::object();
};

struct SchemaDefinition {
    std::string id;           // "dnd5e.race.v1"
    std::string rulesetId;    // "dnd5e"
    std::string label;        // what a person calls this kind of content ("Occupation"); empty = use the id
    // true = only ever used inside other schemas (a shape, not a kind of content), so an editor does not offer it as a category
    bool part = false;
    int version = 1;
    // Groups of members of which at least one must be present: [["predicate","children"]]. For the case where each member
    // is optional on its own but a value with none of them says nothing (and must not be read as "no restriction").
    std::vector<std::vector<std::string>> requireAnyOf;
    // Members the schema does not list: kept untouched and never interpreted (true), or reported as a warning (false).
    bool preserveUnknown = true;
    std::vector<SchemaField> fields;

    static Result<SchemaDefinition> fromJson(const OrderedJson& json);
    OrderedJson toJson() const;
    const SchemaField* field(const std::string& id) const;
};

// Content of any category: which schema it follows, and its data.
struct Definition {
    std::string id;
    std::string schemaId;
    std::string name;
    OrderedJson properties = OrderedJson::object();
};

} // namespace grimoire
