#pragma once

#include "core/io/CharacterDocument.h"

#include <string>
#include <vector>

namespace grimoire {

// Changing an existing spell or weapon (engine gaps, Task 6). A feature can carry
//   recordChanges: [{recordType: "spell" | "weapon", match: {id} | {school} | {property} | {all: true}, changes: [{property, op, value}]}]
// and while the character has that feature, the matching spells and weapons read as changed: on their cards, in the spell detail, in the attack
// list. Nothing is ever written to the catalog or to the character; the change is laid over the record each time it is read, so taking the
// feature away puts the original back.
//
// The properties that can change are a closed list, checked when the change is authored:
//   spell:  range, duration, castingTime (set, to text); components (add or remove V, S or M); concentration (set, true or false)
//   weapon: damageDice (set, to dice such as 1d10); damageType (set); properties (add or remove a property word); attackBonus (add a whole number)
// Two changes to one property apply in the order of the character's features: the later wins (or adds up, for attackBonus).

// What is wrong with one change as written, or nothing.
std::vector<std::string> recordChangeProblems(const OrderedJson& change, const std::string& recordType);

// The properties a type can have changed, for an editor: [{property, ops: [...]}].
OrderedJson recordChangeVocabulary(const std::string& recordType);

bool recordMatches(const OrderedJson& match, const OrderedJson& record, const std::string& recordType);

// The record with every matching change of the character's active features laid over it, as a copy. When anything changed, `changedBy` lists
// the features that changed it. A weapon's damage dice, damage type and attack bonus live in its features, so for a weapon the changes are
// given as `overlayDamageDice`, `overlayDamageType` and `overlayAttackBonus` for the attack to read; its `properties` are changed in place.
OrderedJson applyOverlays(const OrderedJson& record, const std::string& recordType, const OrderedJson& entity);

} // namespace grimoire
