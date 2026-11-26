#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"

#include <map>
#include <string>
#include <vector>

namespace grimoire {

// 2024 Weapon Mastery (5.5e) -- src/content/weaponMastery.ts, src/engine/weaponMastery.ts. Capacity and eligibility come
// from class features as ordinary stat_modifier effects already present in the bundled 2024 class content (confirmed by
// grepping it directly): weapon_mastery_slots add N (how many weapon kinds a feature lets the character master) and
// weapon_mastery_rule:<rule> set 1 (which weapons: "melee" | "any" | "finesse_or_light"). What the player chose is the only
// tracked state, entity["weaponMastery"]["picks"] -- a plain array of weapon ids, the same "plain JSON on the entity"
// convention loadouts/custom resources already use. A pick that no longer fits (capacity shrank, the feature was lost) is
// read around, never deleted, so regaining the feature restores it -- mirrors setWeaponMasteryPicks's own documented
// behavior exactly. No mechanical effect is computed from a mastery property itself (every one is a conditional/manual
// rider, same as every other rider this app shows as text rather than auto-applies); masteryPropertyFor exists purely so
// a weapon attack card can note "Mastery: Topple", matching actionCards.ts's own masteryNote.
enum class WeaponCategory {
    Simple,
    Martial,
};
enum class WeaponKind {
    Melee,
    Ranged,
};

struct WeaponMasteryEntry {
    std::string id, name;
    WeaponCategory category = WeaponCategory::Simple;
    WeaponKind kind = WeaponKind::Melee;
    std::string mastery;                  // "cleave" | "graze" | "nick" | "push" | "sap" | "slow" | "topple" | "vex"
    std::vector<std::string> properties;  // "finesse" | "light" | "heavy" | "reach" | "thrown" | "two-handed" | "versatile" | "ammunition" | "loading"
    std::string itemId;                   // a pack weapon type's paired item (its mastery and properties come from it); empty for the books'
};

const std::vector<WeaponMasteryEntry>& weaponMasteryTable();
// an item id or a display name ("Greataxe", "greataxe", "war_pick"), normalised the same way masteryEntryFor does; nullptr
// for a non-weapon or a weapon with no mastery property
const WeaponMasteryEntry* weaponMasteryEntryFor(const std::string& idOrName);
// the 8 mastery properties' rules text, by property name
const std::map<std::string, std::string>& masteryRuleText();

// how many weapon kinds the character can master right now (0 for one with no Weapon Mastery feature)
int weaponMasteryCapacity(const CharacterDocument& character, const ItemCatalog* items);
// eligibility rule keys ("melee" | "any" | "finesse_or_light") the character's own active features grant
std::vector<std::string> weaponMasteryRules(const CharacterDocument& character, const ItemCatalog* items);
// every weapon kind eligible under at least one of those rules: the books' table, then the catalog's pack weapon types whose paired
// item carries a mastery (see masteryEntries in the .cpp)
std::vector<WeaponMasteryEntry> eligibleMasteryWeapons(const CharacterDocument& character, const ItemCatalog* items);
// the character's current picks, filtered to still-eligible ids within capacity (never mutates/deletes a stale pick)
std::vector<std::string> masteredWeaponIds(const CharacterDocument& character, const ItemCatalog* items);
// the mastery property usable with this item (a weapon kind's id or name, or a pack type's paired item id), or "" if the weapon isn't mastered
std::string masteryPropertyFor(const CharacterDocument& character, const std::string& itemIdOrName, const ItemCatalog* items);

// stores the player's picks: unknown/ineligible/duplicate ids dropped, cut to current capacity -- matches
// setWeaponMasteryPicks's own documented cleanup exactly. Always succeeds (there is nothing to refuse).
void setWeaponMasteryPicks(CharacterDocument& character, const std::vector<std::string>& picks, const ItemCatalog* items);

} // namespace grimoire
