#pragma once

#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

#include <map>
#include <set>
#include <optional>
#include <string>
#include <vector>

namespace grimoire {

struct ItemConstraint;   // defined below, with the other item classifiers

// The general-record types of an infusion, and of an option added to a class's lists (rules/OptionLists.h), that people make or packs bring.
inline const char* const kInfusionRecord = "dnd5e.infusion";
inline const char* const kOptionRecord = "dnd5e.option";

// The item definitions the native app knows: the `homebrew.items` of the content packs it has loaded. Item ids do not collide
// across the SRD 5.1 and SRD 5.2.1 packs, so a lookup is by id alone, as in the phone app.
class ItemCatalog {
public:
    // Adds every item of a pack file (the parsed pack). Later packs win on a repeated id.
    void addPack(const OrderedJson& pack);
    // The packs added, with what each says about itself (its manifest): used to record which versions a character was resolved against.
    struct PackInfo {
        std::string id, version, name, ruleset;
    };
    const std::vector<PackInfo>& packs() const { return packs_; }
    // The packs that carry a record of this type ("race", "subrace", "class", "subclass", "background", "feat", "spell", "item",
    // "monster", "condition") and id, in the order added.
    std::vector<const PackInfo*> packsCarrying(const std::string& type, const std::string& id) const;
    // The one whose record a ruleset gets: the last of them that serves it; null when no pack carries it.
    const PackInfo* packOf(const std::string& type, const std::string& id, const std::string& rulesetId) const;
    const OrderedJson* find(const std::string& id) const;
    size_t size() const { return items_.size(); }

    // Spells of the loaded packs. A spell id can appear in both rule sets (2014 and 2024); the one from the pack of the character's
    // ruleset is preferred, as the phone app resolves it, and any other is used only when that ruleset has none.
    const OrderedJson* findSpell(const std::string& id, const std::string& rulesetId) const;

    // The Wild Shape beast forms of the loaded packs (pack.rules.beastForms.records), in pack order.
    const OrderedJson* findBeastForm(const std::string& id) const;
    std::vector<const OrderedJson*> beastForms() const;
    // The infusions of the loaded packs (pack.rules.infusions.records), in pack order: what a class that infuses items can learn (rules/Infusions.h).
    const OrderedJson* findInfusion(const std::string& id) const;   // a person's own (a kInfusionRecord) stands in for a pack's of the same id
    std::vector<const OrderedJson*> infusions() const;

    // The person's own homebrew, over the packs: a record here wins over a pack record with the same id (the phone app's rule).
    // Types: "item", "spell", "feat", "class", "subclass"; any other type is accepted and ignored by the catalog.
    void setHomebrew(const std::string& type, const OrderedJson& record);
    bool removeHomebrew(const std::string& type, const std::string& id);
    void clearHomebrew();

    // Puts a record in the place the lookups read, so that what a character was pinned to (MIG-018) is what they find: it replaces the record of this
    // type and id wherever the catalog holds one (the person's own, the packs' of that ruleset), or is added as the person's own when the catalog has
    // none now. Meant for a private copy of the catalog made for one character, never the shared one. False for a type that cannot be pinned
    // ("item", "spell", "feat", "class", "subclass", "race", "subrace", "background" can).
    bool pinRecord(const std::string& type, const std::string& rulesetId, const std::string& id, const OrderedJson& record);
    bool isPinned(const std::string& type, const std::string& id) const { return pinned_.count(type + ":" + id) > 0; }
    // The records that say what a class or subclass is by its numbers: the one the lookups find and, when that one is an older version a character
    // keeps, the installed one behind it, which answers what the older one does not say.
    std::vector<const OrderedJson*> classRecords(const std::string& type, const std::string& id) const;

    // Class definitions of the loaded packs (preparation policy, casting ability, ritual policy), by class id.
    const OrderedJson* findClass(const std::string& id) const;
    // A subclass of a class by its id (its progression entries); empty classId matches any class.
    const OrderedJson* findSubclass(const std::string& classId, const std::string& subclassId) const;
    // The classes of the packs a ruleset can use (a class with no ruleset serves every ruleset), in pack order.
    std::vector<const OrderedJson*> classesFor(const std::string& rulesetId) const;
    // The subclasses a class offers, in pack order.
    std::vector<const OrderedJson*> subclassesOf(const std::string& classId) const;

    // True when an installed pack already has a record of this type ("race", "background", ...) with this id.
    bool packHasRecord(const std::string& type, const std::string& id) const;

    // Feats of the pack for a ruleset (in pack order), and one feat by id (the ruleset's own first).
    std::vector<const OrderedJson*> featsFor(const std::string& rulesetId) const;
    const OrderedJson* findFeat(const std::string& id, const std::string& rulesetId) const;
    // Every standalone homebrew Feature of a ruleset, reshaped as a bare custom Feat (no prerequisite/ability/skill
    // choice) -- mirrors src/components/AsiFeatPicker.tsx's own reshape exactly, so a player picks one the same way
    // as a real feat. Not merged into featsFor() itself: that function also backs the Library's Feats browse tab,
    // where mobile does not show standalone Features either.
    std::vector<OrderedJson> standaloneFeaturesAsFeats(const std::string& rulesetId) const;
    // findFeat(id, rulesetId), falling back to a reshaped standalone Feature of that id when no real feat matches.
    // By value (not a pointer like findFeat) since a reshaped entry has no stable storage to point into.
    std::optional<OrderedJson> findFeatOrStandaloneFeature(const std::string& id, const std::string& rulesetId) const;
    // Every spell of the pack that serves a ruleset, in pack order.
    std::vector<const OrderedJson*> spellsFor(const std::string& rulesetId) const;

    // A condition by id for a ruleset: the 2024 record for a 2024 character, the 2014 one otherwise.
    const OrderedJson* findCondition(const std::string& id, const std::string& rulesetId) const;

    // What the library lists, for a ruleset, in pack order, with the person's own homebrew of that kind after the pack's. An empty
    // ruleset id lists the homebrew of every ruleset.
    std::vector<const OrderedJson*> itemsFor(const std::string& rulesetId) const;
    // itemsFor(rulesetId), narrowed to items matching a starting-equipment item filter (category/weaponClass/weaponRange).
    std::vector<const OrderedJson*> itemsMatching(const std::string& rulesetId, const ItemConstraint& constraint) const;
    std::vector<const OrderedJson*> monstersFor(const std::string& rulesetId) const;
    std::vector<const OrderedJson*> conditionsFor(const std::string& rulesetId) const;
    // The weapon mastery properties of a ruleset, each {id, name, description}.
    std::vector<const OrderedJson*> masteryFor(const std::string& rulesetId) const;
    // A species ("race"), "background", "subrace" or "monster" record by id: the person's own homebrew first, then the packs.
    const OrderedJson* findRecord(const std::string& type, const std::string& id) const;
    // The name such a record goes by; empty when neither knows the id.
    std::string nameOf(const std::string& type, const std::string& id) const;
    // The subraces a species offers: its own (embedded in its record), the packs' standalone ones and the person's own attached to it.
    std::vector<const OrderedJson*> subracesOf(const std::string& raceId) const;
    // The records of a kind a ruleset can use, in pack order, with the person's own homebrew of that kind after them.
    std::vector<const OrderedJson*> recordsFor(const std::string& type, const std::string& rulesetId) const;
    // True when the record of this type and id is the person's own.
    bool isHomebrew(const std::string& type, const std::string& id) const;
    // One record of ANY browsable type ("spell", "item", "monster", "feat", "condition", "class", "subclass",
    // "race", "subrace", "background") by its id, for a ruleset -- the single general lookup "Start a homebrew
    // copy of this" needs, since each of those types is otherwise stored (and found) its own way (findSpell,
    // findCondition, a ruleset-keyed list with no by-id accessor at all for item/monster, ...).
    const OrderedJson* findBrowsable(const std::string& type, const std::string& rulesetId, const std::string& id) const;

private:
    std::vector<PackInfo> packs_;
    std::map<std::string, OrderedJson> items_;
    std::map<std::string, OrderedJson> classes_;
    std::map<std::string, OrderedJson> subclasses_;   // by subclass id
    std::vector<std::string> subclassOrder_;
    std::vector<std::string> classOrder_;
    // records of a pack's rule tables by id, and the order they came in
    struct RuleRecords {
        std::map<std::string, OrderedJson> byId;
        std::vector<std::string> order;
        void add(const OrderedJson& pack, const char* table);
        const OrderedJson* find(const std::string& id) const;
        std::vector<const OrderedJson*> all() const;
    };
    RuleRecords beastForms_, infusions_;
    std::map<std::string, std::map<std::string, OrderedJson>> packRecords_;   // "race" | "background" | "subrace": id -> record
    std::map<std::string, std::map<std::string, std::vector<std::string>>> packRecordOrder_;   // type -> ruleset -> ids in pack order
    std::map<std::string, std::map<std::string, std::vector<size_t>>> packOwners_;   // type -> id -> indexes into packs_
    std::map<std::string, std::set<std::string>> packIds_;   // type -> ids of the other record kinds the packs carry
    std::map<std::string, std::map<std::string, OrderedJson>> homebrew_;   // type -> id -> record
    std::set<std::string> pinned_;   // "type:id" of the records pinRecord() put in place
    std::map<std::string, OrderedJson> behindPinned_;   // "type:id" -> the installed class or subclass a pinned version took the place of
    std::map<std::string, std::vector<OrderedJson>> featsByRuleset_;
    std::map<std::string, std::vector<std::string>> spellOrder_;   // ruleset -> ids in pack order
    std::map<std::string, std::vector<OrderedJson>> conditions_;
    std::map<std::string, std::vector<OrderedJson>> itemsByRuleset_;   // ruleset -> the pack's items, in pack order
    std::map<std::string, std::vector<OrderedJson>> monstersByRuleset_;
    std::map<std::string, std::vector<OrderedJson>> masteryByRuleset_;
    std::map<std::string, std::map<std::string, OrderedJson>> spellsByRuleset_;   // ruleset -> id -> spell
};

// ── item classification (src/content/items/itemBrowse.ts, itemMechanics.ts) ───────────────────────────────────────────────

// The few facts the classifiers read from an item definition (toItemIndexEntry).
struct ItemEntry {
    std::string name;
    std::vector<std::string> properties;
    bool hasDamageEffect = false;
    std::string weaponRange;   // empty when there is none
};

ItemEntry itemEntryOf(const OrderedJson& item);

enum class ArmorWeight {
    None,
    Light,
    Medium,
    Heavy,
};
// A base armor's weight from the armor table; None for a name that is not one.
ArmorWeight baseArmorWeight(const std::string& base, const dnd5e::Vocabulary* vocabulary = nullptr);

ArmorWeight armorWeightOf(const ItemEntry& entry, const dnd5e::Vocabulary* vocabulary = nullptr);
bool isShield(const ItemEntry& entry);
bool isToolOrKit(const ItemEntry& entry);
// The AC effect a worn armor or shield gives when its definition carries none of its own (an item that only says "heavy armor, ac 18", or a
// magic armor named after its base): the class it states, otherwise its base armor's from the SRD table, plus a magic bonus in its name or text;
// a shield adds 2. Nothing for an item with an AC effect of its own, and nothing for what is not armor (itemMechanics.ts statedArmorAc).
// `chosenBase`, `chosenBonus`: what the owner picked on the copy (its `baseArmor`, `magicBonus`, the phone app's names) for an item whose rules leave
// them open; an unknown base is ignored, and a base in the name or the rules' heading wins over a pick.
// `plain`: only what the same armor or shield gives without its magic, for a copy its wearer is not attuned to.
// Given a vocabulary (dnd5eVocabulary), the armor types packs add count too, here and in the three armor functions around it.
std::optional<OrderedJson> statedArmorAc(const OrderedJson& item, const std::string& chosenBase = {}, std::optional<int> chosenBonus = std::nullopt,
                                         const dnd5e::Vocabulary* vocabulary = nullptr, bool plain = false);
// The bonuses the owner can pick for a record that covers several ("Armor, +1, +2, or +3"), or none. Until one is picked the name's first counts.
std::vector<int> bonusChoices(const OrderedJson& item);
// The base armors (the armor table's names: "plate", "chain shirt") the owner can pick for a magic armor whose rules leave the base open ("Armor (Any
// Medium or Heavy, Except Hide Armor)"), or none when the item fixes its own base or is not armor (itemMechanics.ts baseArmorChoices).
std::vector<std::string> baseArmorChoices(const OrderedJson& item, const dnd5e::Vocabulary* vocabulary = nullptr);
// The base weapons (item ids: "longsword") the owner can pick for a magic weapon whose rules leave it open ("Weapon (Any Simple or Martial)": Weapon
// +1/+2/+3, Vicious Weapon; "Weapon (Any Melee Weapon)": Flame Tongue), or none when the item names its base, attacks on its own, or is ammunition
// (itemMechanics.ts baseWeaponChoices).
std::vector<std::string> baseWeaponChoices(const OrderedJson& item);
// The same, then the weapons the catalog's packs add (a pack weapon type, as its item's id: see packWeapons), by the same rules.
std::vector<std::string> baseWeaponChoices(const OrderedJson& item, const ItemCatalog* catalog, const std::string& rulesetId);
// A weapon type a pack adds (a dnd5e.weapon_type record that is not the books'; a record with a books' id renames that weapon, it adds none),
// with the item of the same id, else of the same name (case-insensitive) among a ruleset's items. The item is what a chosen base attacks
// with, and carries the weapon's mastery ("mastery: vex" among its properties). A type with no such item is not here. The phone app's
// packWeapons.ts.
struct PackWeapon {
    dnd5e::VocabularyEntry type;
    const OrderedJson* item = nullptr;
};
std::vector<PackWeapon> packWeapons(const ItemCatalog& catalog, const std::string& rulesetId);
// The pack weapon whose name an item's name holds ("Katana +1": the Katana), the longest, unless a books' weapon name in it is longer
// ("Elven Katana Longsword" is a longsword). Such an item is that weapon: its dice, its mastery, no base to choose. The phone app's
// baseWeaponIdFromName.
std::optional<PackWeapon> packWeaponInName(const std::string& name, const ItemCatalog& catalog, const std::string& rulesetId);
// The kinds a magic ammunition whose rules leave it open ("Weapon (Any Ammunition)") can be: arrows, bolts, sling bullets, firearm bullets, needles.
std::vector<std::string> ammunitionKindChoices(const OrderedJson& item);
// The words in a weapon's name that say it fires this kind of ammunition ("arrows": longbow, shortbow); none for a kind that is not one.
std::vector<std::string> ammunitionLaunchers(const std::string& kind);
// Whether an item is a weapon, martial, ranged: by its effects, its properties and its name. The name is matched against the books' weapon
// names, then, given a vocabulary (dnd5eVocabulary), the weapon types packs add (the longest), then words like "sword" (the phone app's
// classifyWeaponByName). Without one, only the books' names count.
bool isWeapon(const ItemEntry& entry, const dnd5e::Vocabulary* vocabulary = nullptr);
bool isMartialWeapon(const ItemEntry& entry, const dnd5e::Vocabulary* vocabulary = nullptr);
bool isRangedWeapon(const ItemEntry& entry, const dnd5e::Vocabulary* vocabulary = nullptr);
// A magic weapon whose base its owner picks (a Defender is any sword): neither simple nor martial, melee nor ranged, until then.
bool isOpenWeapon(const ItemEntry& entry, const dnd5e::Vocabulary* vocabulary = nullptr);
std::string baseWeaponIdFromName(const std::string& name);   // empty when none
bool itemRequiresAttunement(const OrderedJson& item);   // a definition

// A starting-equipment choice option's itemFilter.constraint (src/engine/types.ts's ItemFilterConstraint). Every real
// occurrence in content only ever sets category:"weapon" with weaponClass and/or weaponRange, so that's all this checks;
// armorWeight and non-weapon categories are not constrained by anything authored today.
struct ItemConstraint {
    std::string category;   // "weapon" is the only value real content uses
    std::string weaponClass;   // "martial" | "simple" | ""
    std::string weaponRange;   // "melee" | "ranged" | ""
};
bool itemMatchesConstraint(const ItemEntry& entry, const ItemConstraint& constraint, const dnd5e::Vocabulary* vocabulary = nullptr);

}   // namespace grimoire
