#pragma once

#include "core/io/CharacterDocument.h"

#include <string>

namespace grimoire::mechanics {

// The ledger of choices, a reusable mechanic (layer 2): the choices a character has been given to make, kept as records in a list of the entity. A record holds
// the choice as it was given (its `definition`, which only the ruleset reads), when it was given (`grantedAt`, a level or a stage), whether it has been made
// (`resolved`) and what was picked (`selections`), and where it came from (`sourceKind`, `sourceId`). The mechanic keeps the records; what a choice offers, what
// picking one does and whether a pick is allowed is the ruleset's, and so is what a stage is.
struct Origin {
    std::string kind;
    std::string id;
};

// Adds a waiting choice to the list `listKey`. Its record id is "<definition id>_<stage>", behind "<originId>:" when it came from something (a feature, a class).
// `source` may be null; each of its parts is kept only when it says something.
void queueChoice(OrderedJson& entity, const char* listKey, const OrderedJson& definition, int stage, const std::string& originId, const Origin* source);

// The record with this id, or null.
OrderedJson* findChoice(OrderedJson& entity, const char* listKey, const std::string& id);
const OrderedJson* findChoice(const OrderedJson& entity, const char* listKey, const std::string& id);

// Marks a record made, with what was picked. False when there is no such record.
bool markChoiceMade(OrderedJson& entity, const char* listKey, const std::string& id, const OrderedJson& selections);

}   // namespace grimoire::mechanics
