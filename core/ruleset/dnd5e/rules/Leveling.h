#pragma once

#include "core/state/IdSource.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/dice/Dice.h"
#include "core/io/CharacterDocument.h"
#include "core/mechanics/Overrule.h"

#include <optional>
#include <string>
#include <vector>

namespace grimoire {

// Leveling, a port of src/engine/leveling.ts for the content the packs carry. A class level is applied the way the phone app applies
// it: the hit points, the proficiencies of a first or reduced multiclass entry, every grant of the level's progression entry, the
// choices it opens, spell slots for the new class mix, then the end-of-change recompute.

struct LevelRules {
    std::string hpMode = "fixed";        // "fixed" | "rolled" | "max"
    bool hpMinHalfDie = false;           // house rule: a rolled die below half the die counts as half
    bool bonusFeatEveryLevel = false;    // house rule: an extra feat choice at every level
    std::string asiMode = "asi_or_feat"; // house rule: what an ability score improvement level offers (see allowFor in Leveling.cpp)
    bool featsEnabled = true;            // house rule: false is a table without feats, so no level opens a feat
    std::optional<int> maxAbilityScore = 20;
    // the spell choices the 2014 SRD class table gives and the shipped SRD 5.1 pack leaves out (cleric and druid cantrips, wizard cantrips at the
    // fourth and tenth level, warlock spells from the eleventh); see dnd5eMissingSpellChoices. Off only to compare with the phone app, which has the gap.
    bool fillSrdSpellGaps = true;
    // the hit points a new character has before its first level. 0 is right: the first level gives the whole die and the Constitution modifier, and that is all
    // the character has. 10 is what the phone app's createCharacter starts from (a placeholder it then adds the levels to, so every character it makes has ten
    // too many); it is kept only to compare with that app's own output.
    int startingHitPoints = 0;
    // false: a character has one class, and a level in a class it does not have is refused (the profile's `allowMulticlass`; the book allows it)
    bool allowMulticlass = true;
    // true: a new class is begun only by a character whose abilities meet the requirement of every class it would then hold (MulticlassRules; the profile's
    // `multiclassPrerequisites`; the book asks for it). Creation does not hold a character to it: it tells (multiclassLacks) and the character is made.
    bool multiclassPrerequisites = true;
    // true: a half caster from the 2024 rules (its class record's ruleset is dnd5e-2024) counts half its levels rounded up toward a multiclass
    // character's spell slots (SRD 5.2.1); a 2014 one rounds down either way. false is the rule before level_up revision 4.
    bool halfCastersRoundUp = true;
    // true: a character of several classes of which only one casts (Pact Magic aside) has that class's own slots at its own level (SRD 5.1 and 5.2.1);
    // false is the rule before level_up revision 5: the combined table for any two classes.
    bool soleCasterOwnTable = true;
};

// One roll of a hit die (1 to `die`), on the caller's generator; 0 for no such die. A table that rolls its hit points rolls this for each level after the first.
int rollHitDie(int die, Rng& rng);

// Whether a class (and its subclass) casts with pact magic: its record says so (`spellcastingStyle: "pact"`, read from `catalog` when one is
// given), or one of the pact slot tables of the books' classes is its own (the phone app's pactSlotTableFor, the list for a record that does
// not say). A class that exists only in a pack casts by pact with no change here (contract HB-001).
bool isPactClass(const std::string& classId, const std::string& subclassId, const ItemCatalog* catalog);

// The hit points one level gives (applyHP / calculateLevelUpHpGain), the single rule that level-up and every preview use. The first level
// takes the whole die; a later one takes, by the table's hpMode, the whole die ("max"), the average (die / 2 + 1, "fixed") or `rolled` (raised
// to half the die when hpMinHalfDie is on); the ability modifier is added, and a level never gives less than 1.
int hitPointGain(int die, int abilityModifier, bool veryFirstLevel, const LevelRules& rules, int rolled = 0);

// The hit points of a new character of `level` with a hit die of `die`, every level taken by hpMode ("rolled" is estimated as the average,
// since an estimate cannot roll). Zero for no level.
int estimateHitPoints(int die, int level, int abilityModifier, const std::string& hpMode);

// How many ability score improvement or feat decisions a character made at `level` in `classId` (taken a level at a time from the first,
// as creation does) will have waiting: the class's own improvement levels, the second decision each of them opens under asiMode "both",
// and the bonus feat of a table that gives one every level. The same number creating that character queues, which the Builder asks
// before the character exists. Zero for a class that is not installed. A subclass's own choices are not counted: none opens an improvement.
int improvementChoicesAhead(const std::string& classId, int level, const ItemCatalog& catalog, const LevelRules& rules);

// What a count follows when the rules say "equal to your ...": the proficiency bonus (or that many times it), an ability's modifier (at least 1),
// that much for every level (in the class that gives it), and a number added to it ("1 + your Charisma modifier"). Its `maximum` is then only
// the value it starts from; without one of these the count stays that number for ever.
inline constexpr const char* kCountFormula[] = {"perProficiencyBonus", "perAbilityModifier", "perLevel", "maximumPlus"};

// Where a grant comes from, for the ownership records that let a source be removed later.
struct GrantSource {
    std::string kind;   // "class" | "subclass" | "race" | "feature" | "manual" | ...
    std::string id;   // empty when the source has none
    std::string choiceId;   // empty when the grant is not the result of a choice
};

struct [[nodiscard]] LevelUpResult {
    bool done = false;   // false: nothing was changed (see `note`)
    std::string note;
    std::vector<mechanics::Restriction> blockedBy;   // when it was refused: what stood in the way that a person may overrule
    std::vector<mechanics::Restriction> overruled;   // when it was done: what was in the way and was overruled
    int classLevel = 0;   // the class's level after
    int characterLevel = 0;
};

// The spell slot table a homebrew class's casting style uses ("full", "half", "pact"), as the rows [{level, slots:[9]}] that a
// spell_slots grant carries.
OrderedJson slotsTableForStyle(const std::string& style);

// The spell slots a class has at a level, for tiers 1 to 9; empty for a class that has none. The table its record's casting style names
// (full, half, pact; read from `catalog` when one is given), else the books' table of its id, where a ruleset suffix ("wizard_2024") is the
// same class.
std::vector<int> classSpellSlotsAtLevel(const std::string& classId, int level, const ItemCatalog* catalog);

// Gives the character the spell slots all its classes give together now, by what each class's record (or its subclass's) says of its casting, keeping
// what `before` had used. A refusal, with nothing changed, when one of several classes is not installed.
std::optional<std::string> settleSpellSlots(OrderedJson& entity, const OrderedJson& before, const ItemCatalog& catalog, const LevelRules& rules);

// A character kept without a single slot, by an app that had no table for its class, gets them back; true when it did. Every other is left alone.
bool repairSpellSlots(OrderedJson& entity, const ItemCatalog& catalog);

// The number a by-level table in a class's own record (`field`, one number for each of the twenty levels) gives at the character's level in that
// class, the highest of its classes; none when no class it has carries such a table. classTableEntry says which level that was.
struct ClassTableEntry {
    int level = 0, value = 0;
};
std::optional<ClassTableEntry> classTableEntry(const OrderedJson& entity, const char* field, const ItemCatalog& catalog);
std::optional<int> classTableNumber(const OrderedJson& entity, const char* field, const ItemCatalog& catalog);

// Raises `classId` by one level (taking it as a new class when the character does not have it yet). The class, and the subclass the
// character already holds in it, must be in `catalog`; a rolled-HP campaign needs `manualHpRoll` past the character's first level
// (a roll the die cannot give is refused), and a character of twenty levels cannot take another. The character is changed only when
// this succeeds.
LevelUpResult levelUpClass(CharacterDocument& character, IdSource& ids, const std::string& classId, const ItemCatalog& catalog, const LevelRules& rules,
                           std::optional<int> manualHpRoll = std::nullopt, const mechanics::OverruleSet& overrule = {});

// applyGrant: one progression grant (feature, resource, resource_upgrade, proficiency, subclass_unlock, speed, init_spellcasting,
// spell_slots, known_spells) applied to the entity. `classId` empty means "none given". A starting item is not one of them: it makes an item,
// so it goes to applyStartingItem with the id source (only a class's levels carry starting items, in every pack and in what the homebrew
// compiler writes).
void applyGrant(OrderedJson& entity, const OrderedJson& grant, int atLevel, const std::string& classId, const GrantSource* source, const ItemCatalog* items);

// The spells a feature teaches (its grant_spell effects), owned by the feature's own source, so they go when it goes. A character that casts nothing yet
// gets a spellcasting block without slots.
void grantFeatureSpells(OrderedJson& entity, const OrderedJson& feature, const ItemCatalog* items);

// What a class gives when it is not the character's first (its record's `multiclassProficiencies`): fixed proficiencies, and the `choices` the
// player makes ("one skill of your choice"). Safe to repeat: a proficiency is held once, a choice is asked once.
void grantSecondClass(OrderedJson& entity, const OrderedJson& classRecord, const ItemCatalog& catalog);

// A class level's starting item ({"kind": "starting_item", "value": itemId}): one carried copy, its instance id from `ids`.
void applyStartingItem(OrderedJson& entity, const OrderedJson& grant, IdSource& ids);

// A grant from a class's or subclass's level, or from the options of a choice: a starting item goes to applyStartingItem with `ids`, every
// other kind to applyGrant. Wherever such grants are applied this is the call, so a starting item in a subclass or a choice is given too.
void applyLevelGrant(OrderedJson& entity, const OrderedJson& grant, int atLevel, const std::string& classId, const GrantSource* source,
                     const ItemCatalog* items, IdSource& ids);

// Undoes exactly what applyGrant's "feature" branch did for one feature id (G06 pool-option replacement, and later
// background swap): drops the feature itself from entity.features, any entitlement or resource pool it granted
// (sourceKind=="feature" && sourceId==featureId), and any UNRESOLVED choice it opened (id prefix "<featureId>:") --
// a RESOLVED one is left as history, the player's own record of what they already did, matching leveling.ts's own
// documented choice. A no-op, not a refusal, when the id names no feature.
void removeFeature(OrderedJson& entity, const std::string& featureId);

// Every currently active feature tagged source.kind==sourceKind && source.refId==sourceId, removed via
// removeFeature (so each one's own entitlements/resources/unresolved choices go with it), PLUS any entitlement or
// resource tagged that exact source directly, not through a feature (mobile's revokeResourceSource/
// revokeEntitlementsFromSource) -- used by background swap (G06) to sweep an old background, Origin feat included.
void removeFeaturesFromSource(OrderedJson& entity, const std::string& sourceKind, const std::string& sourceId);

// Adds a pending choice. `originId` namespaces the stored id so two sources that author the same choice id never collide.
void queueChoice(OrderedJson& entity, const OrderedJson& choice, int atLevel, const std::string& originId, const GrantSource* source);

// A new, unused id for an owned item copy: "item:" and the next unique part from `ids` (the app's RandomIds gives "item:<time>:<random>",
// a test's CountingIds "item:1", "item:2", ...).
std::string itemInstanceId(IdSource& ids);

// Appends one ownership record, unless an identical one (same kind, key, source and choice) is already there.
void grantEntitlement(OrderedJson& entity, const OrderedJson& record, const ItemCatalog* items);

// The character stops knowing a spell it holds in its own lists (cantrips, known, prepared), after creation: every grant of it is taken back and a spell
// choice that picked it no longer records it, so a later reconcile or grant never brings it back (the phone app's forgetSpell). A spell a feature grants by
// itself is not in those lists and is untouched; ending concentration on it is left to its own flow. False, and nothing changed, when it is not held.
// The caller reconciles.
bool forgetSpell(OrderedJson& entity, const std::string& spellId, const ItemCatalog* items);

}   // namespace grimoire
