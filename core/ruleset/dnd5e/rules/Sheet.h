#pragma once

#include "core/state/IdSource.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/mechanics/Overrule.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace grimoire {

// The character sheet's own changes, as the phone app's sheet makes them (src/engine/inventory.ts, conditions.ts, combat.ts
// recordDeathSave and the handlers in app/sheet/[id].tsx): equipping and attuning, the bag, coin, conditions and death saves. Every one
// ends with the recompute the sheet runs after any change, so the character is always left consistent.
//
// `changed` is false when the request did nothing (an item that is not there, an attunement cap that is reached, a condition already on,
// a death save when the character is not at 0 HP); `note` then says why, in words the sheet can show. The character is still recomputed.

struct SheetResult {
    bool changed = false;
    std::string note;
    std::vector<mechanics::Restriction> blockedBy;   // when nothing was changed: what stood in the way that a person may overrule
    std::vector<mechanics::Restriction> overruled;   // when it was changed: what was in the way and was overruled
};

// ── the bag ──────────────────────────────────────────────────────────────────────────────────────────────────────────────────
// `instanceId` names one exact owned copy; empty falls back to the first copy of `itemId` (what older callers did).

SheetResult equipItem(CharacterDocument& character, IdSource& ids, const std::string& itemId, const std::string& instanceId, const ItemCatalog* catalog);
SheetResult unequipItem(CharacterDocument& character, const std::string& itemId, const std::string& instanceId, const ItemCatalog* catalog);
// What the owner picks on one copy of an item whose rules leave it open (itemMechanics.ts ItemChoices): its base armor ("plate", one of
// baseArmorChoices), its base weapon (an item id, one of baseWeaponChoices), the kind of a magic ammunition (one of ammunitionKindChoices), its magic
// bonus (one of bonusChoices). Empty or none clears one. Kept on the copy under these names, the phone app's.
struct ItemChoices {
    std::string baseArmor;
    std::string baseWeapon;
    std::string ammoKind;
    std::optional<int> magicBonus;
};
// Sets them on the copy (setItemChoices); a worn copy is put on again. Refused for a pick the item cannot have.
SheetResult setItemChoices(CharacterDocument& character, IdSource& ids, const std::string& instanceId, const ItemChoices& choices, const ItemCatalog* catalog);
// Attunes or un-attunes a copy, worn or carried. Attuning is refused once the character is at their limit (dnd5e.attunement_full), unless the person overrules it.
SheetResult toggleAttunement(CharacterDocument& character, const std::string& itemId, const std::string& instanceId, const ItemCatalog* catalog,
                             const mechanics::OverruleSet& overrule = {});
// How many items the character can be attuned to: 3, or the number a class's own table gives at its level (`attunedItemsByLevel` in its record),
// plus what its active features add to `attunement_slots`.
int attunementCap(const OrderedJson& entity, const ItemCatalog* catalog = nullptr);
int countAttuned(const OrderedJson& entity);

// "Add item": one more of a plain item stacks onto the row already carried; a weapon, armor, shield, attunable or feature-granting item
// always gets its own copy, so two of them keep their own equipped/attuned state.
SheetResult addItem(CharacterDocument& character, IdSource& ids, const std::string& itemId, const ItemCatalog* catalog);
SheetResult removeItem(CharacterDocument& character, const std::string& itemId, const std::string& instanceId, const ItemCatalog* catalog);

// Extra gear taken while the character is made, on top of what the class gives (CRE-10; the phone's "Additional Equipment"). Each is a copy of its own, marked as
// extra, never stacked into a row the class gave, so it can be listed and taken back by itself. The same item is not taken as extra twice; an item the catalog
// does not know is refused.
struct AdditionalItem {
    std::string instanceId;
    std::string itemId;
};
SheetResult addAdditionalItem(CharacterDocument& character, IdSource& ids, const std::string& itemId, const ItemCatalog* catalog);
std::vector<AdditionalItem> additionalItems(const OrderedJson& entity);
// Takes one back by its copy; only a copy that was taken as extra gear.
SheetResult removeAdditionalItem(CharacterDocument& character, const std::string& instanceId, const ItemCatalog* catalog);
// An owned copy becomes `newDef`, the item's copy made by customizedCopy (core/ruleset/dnd5e/rules/ItemCustomize.h): the same owned copy (id, worn or carried, attuned), now
// the new item. `oldDef` is the item it was; the pools of uses it gave carry over with what was spent, are dropped when the new item has none, and a pool the new
// item gains is made once the copy is worn. The catalog must already hold `newDef` (the caller saved it). `instanceId` is required: a copy is named exactly.
SheetResult swapItem(CharacterDocument& character, const std::string& instanceId, const OrderedJson& newDef, const OrderedJson* oldDef,
                     const ItemCatalog* catalog);
// A new name for the character: trimmed, cut at 80 characters. A blank name, or the name it already has, changes nothing.
SheetResult renameCharacter(CharacterDocument& character, const std::string& name, const ItemCatalog* catalog);
// Carried rows only; reaching 0 removes the row.
SheetResult adjustQuantity(CharacterDocument& character, const std::string& itemId, int delta, const std::string& instanceId, const ItemCatalog* catalog);
SheetResult setQuantity(CharacterDocument& character, const std::string& itemId, int quantity, const std::string& instanceId, const ItemCatalog* catalog);

struct Coins {
    int pp = 0, gp = 0, ep = 0, sp = 0, cp = 0;
};
SheetResult setCurrency(CharacterDocument& character, const Coins& coins, const ItemCatalog* catalog);

// ── conditions ───────────────────────────────────────────────────────────────────────────────────────────────────────────────

struct ConditionDuration {
    std::string unit;   // "rounds" | "minutes" | "hours" | "until_rest" | "permanent"
    int remaining = 0;
};

// Puts a condition on the character with its mechanical features (looked up in the catalog for the character's ruleset). Immunity stops
// it; one already on stays as it is; exhaustion goes up a level (to 6). Only "rounds" and "until_rest" durations are ever acted on.
SheetResult applyCondition(CharacterDocument& character, const std::string& conditionId, const std::optional<ConditionDuration>& duration,
                           const ItemCatalog* catalog, const std::string& sourceId = "manual");
SheetResult removeCondition(CharacterDocument& character, const std::string& conditionId, const ItemCatalog* catalog);
SheetResult reduceExhaustion(CharacterDocument& character, const ItemCatalog* catalog);
// One round passes for every timed condition; a condition at 0 is removed with its features.
SheetResult tickDurations(CharacterDocument& character, const ItemCatalog* catalog);
SheetResult setFlag(CharacterDocument& character, const std::string& flag, bool value, const ItemCatalog* catalog);

// ── death saves ──────────────────────────────────────────────────────────────────────────────────────────────────────────────

// One death saving throw's outcome. Only at 0 HP, and not once stable or dead; three successes make the character stable.
SheetResult recordDeathSave(CharacterDocument& character, bool success, const ItemCatalog* catalog);
// The counters set by hand (the sheet's tap targets). Three successes read as stable.
SheetResult setDeathSaves(CharacterDocument& character, int successes, int failures, const ItemCatalog* catalog);

// ── notes ────────────────────────────────────────────────────────────────────────────────────────────────────────────────────

// The Notes tab keeps its three notes as one JSON text in `notes` ({backstory, sessionNotes, personalNotes, <note>UpdatedAt}); a text that
// is not JSON reads as the backstory.
struct Notes {
    std::string backstory, sessionNotes, personalNotes;
    std::optional<int64_t> backstoryUpdatedAt, sessionNotesUpdatedAt, personalNotesUpdatedAt;
};
Notes readNotes(const OrderedJson& entity);
// Saves one note ("backstory", "sessionNotes" or "personalNotes") onto what is kept now, stamping when it was edited (milliseconds).
SheetResult setNote(CharacterDocument& character, const std::string& field, const std::string& text, int64_t nowMs, const ItemCatalog* catalog);

// ── prepared spells ──────────────────────────────────────────────────────────────────────────────────────────────────────────

// True when the character prepares spells from a list (a class whose spells are prepared, not known): a wizard, cleric, druid, paladin...
bool isPreparedCaster(const OrderedJson& entity, const ItemCatalog* catalog);
// Prepares the spell, or stops preparing it. Only a leveled spell, and only for a character who prepares spells.
SheetResult togglePrepared(CharacterDocument& character, const std::string& spellId, const ItemCatalog* catalog);

// ── loadouts (src/engine/loadout.ts) ────────────────────────────────────────────────────────────────────────────────────────
// A named snapshot of what's worn and prepared, kept on the entity itself (`entity.loadouts`, a plain array of records, the
// same convention as `entity.resources.custom` — no dedicated storage or schema change).

// Snapshots the currently-equipped item instances and (for a prepared caster) the currently-prepared spells as a new named
// loadout, appended to `entity["loadouts"]`.
void captureLoadout(CharacterDocument& character, IdSource& ids, const std::string& name);
// Equips/unequips the minimum set of items to match the loadout exactly, then sets prepared spells to the loadout's list
// intersected with what's still known (a spell forgotten since the loadout was saved is silently dropped, matching mobile).
SheetResult applyLoadout(CharacterDocument& character, IdSource& ids, const std::string& loadoutId, const ItemCatalog* catalog);
bool deleteLoadout(CharacterDocument& character, const std::string& loadoutId);

}   // namespace grimoire
