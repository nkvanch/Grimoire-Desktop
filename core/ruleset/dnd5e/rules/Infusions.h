#pragma once

#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

#include <string>
#include <vector>

namespace grimoire {

// The infusions of a class that infuses items (the phone app's knownInfusions.ts, infusionLevel.ts and infusionCapacity.ts). The character keeps the ids it
// knows in `knownInfusionIds`; an owned copy keeps the one it carries in `infusedWith`, with a copy of its feature ("infusion_<id>") among the copy's own.
// The records come from the packs (rules.infusions.records) and from what people make (kInfusionRecord): {id, name, description, minLevel, itemType, feature or null}.

struct KnownInfusion {
    std::string id, name, description, itemType;
    int minLevel = 0;
    bool applied = false;   // the app counts what it does; false: the table plays it from its text
    bool asksDamageType = false;   // putting it on needs a damage type
    bool homebrew = false;   // a person made it, no pack's rules brought it
    std::string instanceId, itemId;   // the owned copy it is on, empty when it is on none
};
// In the order learned; the one list every page and printed copy reads. A record whose pack is not installed is there by its id alone.
std::vector<KnownInfusion> knownInfusions(const OrderedJson& entity, const ItemCatalog* catalog);
// The records the character could learn now: of its level, and not known yet.
std::vector<KnownInfusion> learnableInfusions(const OrderedJson& entity, const ItemCatalog& catalog);

// The level an infusion's own is compared with: that of the class that infuses, or the character's when something else taught it.
int infusionLevel(const OrderedJson& entity, const ItemCatalog* catalog);
// How many items can carry one at once (the class's `infusedItemsByLevel`, and what features add to `infusion_capacity`), and how many do.
int infusionCapacity(const OrderedJson& entity, const ItemCatalog* catalog);
int infusedItemCount(const OrderedJson& entity);
// How many infusions the choices made so far have taught.
int infusionLimit(const OrderedJson& entity);

// An item effect that starts at a level (`minLevel`): an infusion's by the class that infuses, any other by the character's.
bool itemEffectReached(const OrderedJson& effect, const OrderedJson& feature, const OrderedJson& entity, const ItemCatalog* catalog);

// Whether an item is of the kind an infusion says it goes on. That is free text ("wondrous item (boots)", "a suit of armor"), so this only sorts a list.
bool infusionFits(const std::string& itemType, const OrderedJson* item, const dnd5e::Vocabulary* vocabulary = nullptr);

// The pending choice of kind "infusion", taken.
ChoiceResult applyInfusionChoice(CharacterDocument& character, const std::string& choiceId, const std::vector<std::string>& infusionIds,
                                 const ItemCatalog& catalog);

// Learns one more. It fills the place a forgotten one left in the choice that taught it; past the limit it is known without one (the page asks first).
SheetResult learnInfusion(CharacterDocument& character, const std::string& infusionId, const ItemCatalog* catalog);
// Gives one up, or takes another in its place; it comes off the item that carries it.
SheetResult forgetInfusion(CharacterDocument& character, const std::string& infusionId, const ItemCatalog* catalog);
SheetResult swapInfusion(CharacterDocument& character, const std::string& infusionId, const std::string& otherId, const ItemCatalog* catalog);
// Puts a known one on an owned copy, and takes it off again. One infusion goes on one item, and one item carries one infusion.
SheetResult infuseItem(CharacterDocument& character, const std::string& instanceId, const std::string& infusionId, const std::string& damageType,
                       const ItemCatalog* catalog);
SheetResult takeInfusionOff(CharacterDocument& character, const std::string& instanceId, const ItemCatalog* catalog);

}   // namespace grimoire
