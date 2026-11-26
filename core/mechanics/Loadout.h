#pragma once

#include "core/io/CharacterDocument.h"

#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace grimoire::mechanics {

// Loadouts, a reusable mechanic (layer 2): a named snapshot of what is switched on in each of several groups (what is worn, what is prepared), kept as a
// list of records on the entity and switched back to later. A record holds, for each group, the ids that were on, under a key of its own. The mechanic keeps
// the records and says what has to change to get from now to a snapshot; making each change (what it takes to wear an item, what may be prepared) is the
// ruleset's, and so is which groups there are.
struct Group {
    std::string key;                    // the key of the record that holds this group's ids
    std::vector<std::string> members;   // the ids that are on
};

// Adds a record to the list `listKey` of the entity: {id, name, <each group's key>: members, createdAt}.
void captureLoadout(OrderedJson& entity, const char* listKey, const std::string& id, const std::string& name, int64_t createdAt,
                    const std::vector<Group>& groups);

// The record with this id, or null.
const OrderedJson* findLoadout(const OrderedJson& entity, const char* listKey, const std::string& id);

// The ids a record holds for a group, in the order it holds them (strings only; a record that does not have the group holds none).
std::vector<std::string> membersOf(const OrderedJson& loadout, const char* groupKey);

// Removes the record with this id; false when there is none.
bool deleteLoadout(OrderedJson& entity, const char* listKey, const std::string& id);

// What to switch to get from what is on now to what a snapshot wants: `off` is what is on and is not wanted (in the order it is on), `on` what is wanted and
// is not on (in the order of the ids, sorted).
struct Switches {
    std::vector<std::string> off;
    std::vector<std::string> on;
};
Switches switchesFor(const std::vector<std::string>& on, const std::set<std::string>& wanted);

} // namespace grimoire::mechanics
