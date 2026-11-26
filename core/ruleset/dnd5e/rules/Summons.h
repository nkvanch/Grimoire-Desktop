#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/FormulaScope.h"
#include "core/ruleset/dnd5e/rules/Hitpoints.h"

#include <string>

namespace grimoire {

// Homebrew summons and companions (engine gaps, Task 7). A feature can carry
//   companionTemplate: {name, ac, hp (a number) | hpFormula (text), speed, immunities [damage types], attacks [{name, damageDice, damageType}],
//                       capacity: {name, max: a number | a formula | "unlimited"}, weight (a number, 1 when not given)}
// and the character can summon it, as many at once as its capacity holds: the summons sharing a capacity name add up their weights against its
// maximum. With no capacity the feature allows one at a time. The active summons are `summons` [{id, featureId, name, hp, hpMax, capacity, weight}].
// The three official companions keep their own `companionState` (core/ruleset/dnd5e/rules/Companion) and are not counted here.
// A summon falls at 0 hit points (no death saves, no overflow onto the owner) and goes when its feature goes.

// What can be summoned now, for the sheet: [{featureId, name, ac, hpMax, speed, attacks, capacity: {name, used, max (null: unlimited)}, weight, canSummon,
// reason (when not)}].
OrderedJson summonablesOf(const OrderedJson& entity, const FormulaInputs& inputs);

// The active summons with what the sheet shows: [{id, featureId, name, ac, hp, hpMax, speed, attacks, immunities}].
OrderedJson summonsOf(const OrderedJson& entity);

struct [[nodiscard]] SummonResult {
    bool ok = false;
    std::string reason;
    std::string id;   // the new summon's, when it was made
};

SummonResult summonCreature(CharacterDocument& character, const std::string& featureId, const ItemCatalog* items);
bool dismissSummon(CharacterDocument& character, const std::string& summonId, const ItemCatalog* items);
HpChange damageSummon(CharacterDocument& character, const std::string& summonId, int amount, const std::string& damageType, const ItemCatalog* items);
HpChange healSummon(CharacterDocument& character, const std::string& summonId, int amount);

// From the recompute: a summon whose feature is gone goes; each one's maximum follows its formula now, its hit points never healed for free.
void syncSummons(OrderedJson& entity, const FormulaInputs& inputs);

} // namespace grimoire
