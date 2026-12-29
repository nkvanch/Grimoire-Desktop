#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"

#include <optional>
#include <string>
#include <vector>

namespace grimoire {

// Wild Shape, as the phone app has it (src/engine/wildShapeForms.ts, and startWildShape / endWildShape in combat.ts). The 2014 Druid has
// no list of known forms: any beast up to the limit their level sets. While transformed the beast's physical scores, armor class, speeds
// and senses replace the character's, and the form has its own hit point pool; the character's own hit points wait underneath.

struct WildShapeLimits {
    int druidLevel = 0;
    double maxCr = 0;      // the highest Challenge Rating of a form
    bool swim = false;
    bool fly = false;
    bool bonusAction = false;
};

// The limits for a 2014 Druid of 2nd level or higher; empty for anyone else.
std::optional<WildShapeLimits> wildShapeLimits(const OrderedJson& entity, const ItemCatalog* catalog);

// The forms the character may take now, by Challenge Rating then name.
std::vector<const OrderedJson*> eligibleWildShapeForms(const OrderedJson& entity, const ItemCatalog* catalog);

// The 2014 beast forms past the character's limits, each with why, in the order eligibleWildShapeForms uses ("CR 1 is over your limit of CR 1/2.
// A flying speed needs Druid level 8."; the phone's words). Taken only when the person overrules kBeastFormLimit (decision 10).
std::vector<std::pair<const OrderedJson*, std::string>> wildShapeFormsPastLimits(const OrderedJson& entity, const ItemCatalog* catalog);

// One picker row per form: [{id: "form:<id>", label, description, transformFormId}]; a form past the limits also has overruleReason.
OrderedJson wildShapeOptions(const std::vector<const OrderedJson*>& forms);
OrderedJson wildShapeOptions(const std::vector<std::pair<const OrderedJson*, std::string>>& pastLimits);

// Transforms into the form. Nothing happens when the character is already transformed or the form is not in the catalog.
bool startWildShape(CharacterDocument& character, const std::string& formId, const ItemCatalog* catalog);
// A 2014 form has hit points of its own, and damage and healing go to them. A 2024 druid keeps its own; the state then has beastHpMax 0.
bool formHasHitPoints(const OrderedJson& entity);
// Back to the character's own form (their own hit points are exactly where they were).
bool endWildShape(CharacterDocument& character, const ItemCatalog* catalog);

} // namespace grimoire
