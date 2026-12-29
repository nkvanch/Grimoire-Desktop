#pragma once

#include "core/io/CharacterDocument.h"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace grimoire {
class ItemCatalog;
}

namespace grimoire::dnd5e {

// One word of the game's vocabulary: a skill (with its ability), a tool or a language (with its group), or a weapon type (martial,
// ranged; its name, lower-cased, is what an item's name is matched against).
struct VocabularyEntry {
    std::string id;
    std::string name;
    std::string group;
    std::string ability;
    bool martial = false;
    bool ranged = false;
    // an armour type's: its weight ("light" | "medium" | "heavy"), its armour class, how much Dexterity it adds (none: all of it; 0: none), and
    // whether its name alone is not enough to make an item armour (it also names other things: leather, hide)
    std::string weight;
    int ac = 0;
    std::optional<int> dexCap;
    bool needsArmorWord = false;
};

// A magic armour whose bonus or base the rules fix, for data that states neither (the phone app's NAMED_MAGIC_ARMOR): read only when the item's
// own name and text give no bonus or base.
struct NamedMagicArmor {
    std::string words;    // whole words in the lower-cased name
    int bonus = 0;
    std::string base;     // empty: none fixed
    std::string anyOf;    // the weights the player's base may have when the rules leave it open ("medium heavy"); empty: any
    std::string except;   // base armours it may not be
};

struct Vocabulary {
    std::vector<VocabularyEntry> armorTypes;   // weight, ac, dexCap and needsArmorWord set
    std::vector<VocabularyEntry> skills;
    std::vector<VocabularyEntry> tools;
    std::vector<VocabularyEntry> languages;
    std::vector<VocabularyEntry> weaponTypes;
    std::vector<std::string> toolGroups;
    std::vector<std::string> languageGroups;
    std::vector<std::string> selectableLanguageGroups;   // the language groups a choice offers when its pool is "all" (not the secret ones)
};

// What the D&D rules must know about their editions (and, later, the books' content), as each edition's declaration states it in its
// `facts` block (Dnd5eRulesets.cpp). The rules ask these functions instead of writing an edition test or a content id (rules A-18, A-20).
// How a class casts: its style ("full", "half", "pact", "none") and the slot table it uses, named by the table's shape ("full", "half",
// "half_from_first", "pact", "pact_from_third", "pact_slow"; "" for none).
struct ClassCasting {
    std::string style;
    std::string table;
};

// A class's "Cantrips Known" and "Spells Known" columns, by class level 1..20 (empty when the class has no such column).
struct KnownSpells {
    std::vector<int> cantrips;
    std::vector<int> spells;
    bool spellbook = false;   // the spells known are a spellbook's: written in at each level, not swapped
};

// A Martial Arts feature: the class whose level counts, and the die from each level on ({1, "1d4"}, {5, "1d6"}, ...).
struct MartialArts {
    std::string classId;
    std::vector<std::pair<int, std::string>> dieByLevel;
    bool kiSaveDC = false;   // the feature also gives the ki save DC (8 + proficiency + Wisdom)
};

// A feature that adds half the proficiency bonus to a check that uses none (Jack of All Trades, Remarkable Athlete).
struct HalfProficiency {
    bool roundUp = false;
    std::vector<std::string> abilities;   // the abilities of the checks it reaches; empty: every one
    bool initiative = false;              // initiative counts (a 2014 Dexterity check; the 2024 Bard's only reaches a check with a skill)
};

struct Dnd5eFacts {
    bool isDefault = false;                    // the edition a document without a rulesetId belongs to
    std::string idSuffix;                      // what this edition's own records add to a shared id ("_2024"); "" for none
    std::map<std::string, OrderedJson> rules;  // the edition's rule differences by name: a flag (true/false) or a word
    // the books' classes, by class id
    std::map<std::string, ClassCasting> casting;
    std::map<std::string, std::map<std::string, std::string>> pactTables;  // class -> subclass -> the pact table that subclass casts from
    std::map<std::string, std::set<std::string>> thirdCasters;              // class -> the subclasses that cast as a third caster
    std::set<std::string> halfPreparers;                                     // classes that prepare spells as a half caster (half their level)
    int multiclassMinimum = 0;                                               // the score each ability a class needs must reach
    std::map<std::string, std::vector<std::vector<std::string>>> multiclassNeeds;  // class -> alternatives, each the abilities it needs
    std::map<std::string, KnownSpells> knownSpells;
    // the books' features and name lists
    std::map<std::string, MartialArts> martialArts;            // feature id -> its Martial Arts
    std::map<std::string, HalfProficiency> halfProficiency;    // feature id -> what half proficiency it gives
    std::set<std::string> extraActionFeatures;                 // features whose use gives one more action this turn (Action Surge)
    std::set<std::string> armouredDefenceStyles;               // fighting styles that hold only while armour is worn (Defense)
    std::set<std::string> wildShapeClasses;                    // classes whose level gives Wild Shape (base ids)
    std::set<std::string> incapacitatingConditions;            // conditions under which a creature can take no action
    std::vector<VocabularyEntry> weaponWords;                  // words in a weapon's name that say its kind when it names no type (id, martial, ranged)
    std::set<std::string> weaponsWithoutBase;                  // weapon types a magic weapon is never built on (lower-case names)
    std::set<std::string> weaponsOnlyAsWords;                  // weapon types a longer word never ends with: a coronet is no net (lower-case names)
    std::vector<std::string> swordHeadingBases;                // what a "Weapon (Any Sword)" may be: names holding one of these words
    std::vector<std::string> armorNameWords;                   // words that say an item is armour though no type is named
    std::vector<NamedMagicArmor> namedMagicArmor;
    std::string blankTraitConditionImmunity;                   // the condition a new condition-immunity trait in the builder starts on
    std::map<std::string, std::vector<std::string>> cardKindNames;   // card kind -> words in a spell's name that make it that kind
    std::vector<std::pair<std::string, std::vector<std::string>>> ammunitionLaunchers;   // ammunition -> words naming its launchers
    Vocabulary vocabulary;
};

// The facts of one declaration document; a member that is missing or of the wrong kind reads as absent. Never throws.
Dnd5eFacts parseDnd5eFacts(const OrderedJson& declaration);

// The edition a document without a rulesetId belongs to, and a ruleset id with that default put in for an empty one.
const std::string& defaultRulesetId();
std::string rulesetOrDefault(const std::string& rulesetId);

// An id without any edition's suffix ("rogue_2024" -> "rogue"), and the id an edition's own record of it has ("longsword" -> "longsword_2024"
// in 2024, "longsword" in 2014). Whether the catalog holds that record is the caller's to check.
std::string baseRecordId(const std::string& id);
// The suffix an edition's own records carry ("_2024"); "" for an edition without one, or one this build does not ship.
std::string editionSuffix(const std::string& rulesetId);
std::string editionRecordId(const std::string& id, const std::string& rulesetId);

// One of an edition's rule differences: as a flag (false when the edition does not say), or as a word ("" when it does not say).
bool editionRule(const std::string& rulesetId, const std::string& name);
std::string editionRuleText(const std::string& rulesetId, const std::string& name);

// The books' class facts, searched in every shipped edition by the exact id given (a caller that wants an edition's record to count as
// the base class strips the suffix with baseRecordId first). None / "" / false when no edition declares it.
std::optional<ClassCasting> declaredCasting(const std::string& classId);
std::string declaredPactTable(const std::string& classId, const std::string& subclassId);
bool isDeclaredThirdCaster(const std::string& classId, const std::string& subclassId);
const KnownSpells* declaredKnownSpells(const std::string& classId);
// Searched by the class's base id: every edition's record of a class shares these.
bool preparesAsHalfCaster(const std::string& classId);
// Each class's alternatives of abilities it needs to multiclass into it (by base class id; the first edition that declares a class
// says it), and the score each must reach (0 when no edition declares one).
const std::map<std::string, std::vector<std::vector<std::string>>>& declaredMulticlassNeeds();
int declaredMulticlassMinimum();

// The books' features, by feature id, and the name lists; searched in every shipped edition.
std::optional<MartialArts> declaredMartialArts(const std::string& featureId);
std::string martialArtsDie(const MartialArts& martialArts, int classLevel);   // "" below the first declared level
std::optional<HalfProficiency> declaredHalfProficiency(const std::string& featureId);
bool givesExtraAction(const std::string& featureId);   // the phone app's EXTRA_ACTION_FEATURE_IDS; the turn counts them in extraActions
bool isArmouredDefenceStyle(const std::string& featureId);
bool isWildShapeClass(const std::string& classId);     // every edition's record of the class counts
bool conditionIncapacitates(const std::string& conditionId);   // no actions, no reactions, no bonus actions while it lasts
const std::vector<VocabularyEntry>& declaredWeaponWords();
bool isWeaponWithoutBase(const std::string& lowerName);
bool isWeaponOnlyAsWord(const std::string& lowerName);
const std::vector<std::string>& declaredSwordHeadingBases();
const std::vector<std::string>& declaredArmorNameWords();
const std::vector<NamedMagicArmor>& declaredNamedMagicArmor();
std::string blankTraitConditionImmunity();   // the homebrew builder's first pick for a new condition immunity (the phone's blankTrait)
const std::vector<std::string>& cardKindNames(const std::string& kind);
const std::vector<std::pair<std::string, std::vector<std::string>>>& declaredAmmunitionLaunchers();   // in declaration order

// The books' vocabulary, as the first shipped edition that declares one says it.
const Vocabulary& bookVocabulary();
// The vocabulary a catalog's content speaks: the books', then the catalog's records of the types dnd5e.skill, dnd5e.tool,
// dnd5e.language and dnd5e.weapon_type (a record with a books' id replaces that entry in place); a new group goes after the books'
// groups, and a new language group is one a choice may offer.
Vocabulary dnd5eVocabulary(const ItemCatalog& catalog);

} // namespace grimoire::dnd5e
