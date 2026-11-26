#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/FormulaScope.h"

#include <string>
#include <vector>

namespace grimoire {

// Homebrew transformations (engine gaps, Task 8). A feature can carry
//   transformation: {name, forms: {ids: [ids or names]} | {filter: {creatureType, maxCr: a number | a formula}},
//                    cost: {resourceId, amount}, durationHours: a number | a formula, bonusAction}
// and the character can take any monster record those forms name, official or homebrew (so the Monster builder is the form editor). While
// transformed, the form is the Wild Shape overlay: its armor class, speeds, physical scores and hit points replace the character's, whose own hit
// points wait underneath. The state is `wildShapeState` with `source: {featureId}` and the form itself under `form`, so every reader of a Wild Shape
// form reads it the same way (activeFormOf). The 2014 Druid's own Wild Shape is unchanged.

// A monster record in the shape a Wild Shape form has ({id, name, challengeRating, size, creatureType, stats, ac, hp, speed, climbSpeed, swimSpeed,
// flySpeed, attacks [{name, effect: {type: "damage", dice, damageType}}], traits}).
OrderedJson beastFormFromMonster(const OrderedJson& monster);

// The features that let the character change shape: [{featureId, name, bonusAction}].
OrderedJson transformationsOf(const OrderedJson& entity);

// The forms a feature allows now, each already in the form shape.
std::vector<OrderedJson> eligibleForms(const OrderedJson& entity, const std::string& featureId, const ItemCatalog* catalog, const FormulaInputs& inputs);

struct [[nodiscard]] TransformResult {
    bool ok = false;
    std::string reason;
};

// Takes the form, paying the feature's cost once. Refused (nothing changes) when the character is already in a form, the form is not one the
// feature allows, or the pool cannot pay.
TransformResult startTransformation(CharacterDocument& character, const std::string& featureId, const std::string& formId, const ItemCatalog* catalog);

// The form the character is in now: the one kept in the state (a homebrew transformation), else the catalog's beast form (Wild Shape); null when none.
const OrderedJson* activeFormOf(const OrderedJson& entity, const ItemCatalog* catalog);

// From the recompute: a form whose feature is gone ends.
void syncTransformation(OrderedJson& entity);

} // namespace grimoire
