#pragma once

#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"
#include "core/ruleset/dnd5e/content/Ids.h"   // toId, used by the callers of this header too

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace grimoire {

// Homebrew authoring, the part that is pure data: what a builder's draft compiles to, and whether the result is acceptable. A port of
// src/content/traitCompiler.ts, src/content/homebrewCompile.ts and src/engine/homebrewValidator.ts; the parity fixtures
// (homebrew-* cases) hold both to the same results.
//
// A draft is the JSON the phone app's builders keep in `homebrewDraft` (a DraftTrait for one trait, the Feat/Spell/Item drafts of
// homebrewCompile.ts), so a record authored here stays editable there.

// ── traits ───────────────────────────────────────────────────────────────────────────────────────────────────────────────────

struct TraitBuildOptions {
    std::string idPrefix;
    std::string sourceKind;               // race | class | subclass | feat | item | background ...
    std::string sourceRefId;
    std::optional<int> level;             // none = null (a feature with no level)
};

// What one build of several traits shares: ids already taken under the prefix, and the pools earlier traits created (so a later trait
// can spend from `local:<localId>`).
struct TraitBuildContext {
    std::set<std::string> usedIds;
    std::map<std::string, std::string> localResources;
    bool trackLocalResources = true;   // false: a pool one trait makes cannot be spent from by a later one (races and subraces)
};

struct BuiltTrait {
    OrderedJson feature = OrderedJson::object();
    OrderedJson resource = nullptr;                          // a ResourceGrant or null
    OrderedJson extraFeatures = nullptr;                     // array or null
    OrderedJson extraResources = nullptr;                    // array or null
    OrderedJson resourceUpgrades = nullptr;                  // array or null
};

BuiltTrait buildTraitFeature(const OrderedJson& draftTrait, const TraitBuildOptions& options, TraitBuildContext& context);

// A new, empty draft trait: the same defaults the phone app's trait editor starts from.
OrderedJson newDraftTrait(const std::string& name, const std::string& localId);

// ── feats, spells, items ───────────────────────────────────────────────────────────────────────────────────────────────────

// `feature` (when given) replaces the compiled trait, as an edit that kept the original mechanics does.
OrderedJson compileFeatFields(const OrderedJson& draft, const std::string& id, const OrderedJson* feature = nullptr,
                              const dnd5e::Vocabulary& vocabulary = dnd5e::bookVocabulary());
OrderedJson compileSpellFields(const OrderedJson& draft, const std::string& id);
OrderedJson compileItemFields(const OrderedJson& draft, const std::string& id);

// A class the person made: the fields its draft compiles to (what the builder writes; features, level choices and a full progression are
// not authored here), the progression those fields make (levels 1 to 20), and the one a class actually uses (its own full progression
// when it has one).
OrderedJson compileClassFields(const OrderedJson& draft, const std::string& id, const dnd5e::Vocabulary& vocabulary = dnd5e::bookVocabulary());
OrderedJson buildProgressionFromClass(const OrderedJson& characterClass);
OrderedJson classProgression(const OrderedJson& characterClass);

// A simple custom item, as the phone app builds one (buildSimpleCustomItem): a name, properties typed as a comma-separated list (kept lowercase, blanks dropped),
// and a description (the name stands for it when none is given). No weight and no price. `stamp` (milliseconds) makes its id, so the same name made at another
// moment is another item: "hb_<name as a slug>_<stamp in base 36>".
OrderedJson simpleCustomItem(const std::string& name, const std::string& propertiesText, const std::string& description, int64_t stamp);

// A resource pool a subclass feature could spend from or raise, named rather than typed by its raw id (H06):
// {id, label}. src/content/classes/knownResources.ts's classResourceChoices -- every resource grant in the class's
// own progression, once each, in the order the class gets them (Ki, Rage, Sorcery Points, ...).
struct ResourceChoice {
    std::string id, label;
};
std::vector<ResourceChoice> classResourceChoices(const OrderedJson& characterClass);

// Choices a thing asks of the player (expertise, tool, language), authored as drafts:
//   {localId, kind, count, prompt, poolMode: "all"|"category"|"restricted", categories[], restrictedIds[]} (+ level for a class).
// `validateDraftChoice` lists what makes a draft unusable; the runtime rules (already proficient, no duplicates) are not repeated here.
//
// A "feature pool" draft ("pick N options, each granting a different feature": Fighting Style, maneuvers, Hunter's Prey) is
//   {localId, kind: "feature_pool", count, prompt, options: [{trait: <draft trait>, minLevel}], replaceTiming: ""|"level_up"|"rest"|"long_rest",
//    replaceRule}
// and compiles each option's trait to a feature attributed to `owner`; the option drafts ride along in the definition (`authoredOptions`)
// so the choice reopens as it was written. A pool the editor did not write has none and is kept untouched.
// A "spell" draft (a spell pick for a class or subclass: a Mystic-Arcanum-like spell of one level, two cantrips from another list) is
//   {localId, kind: "spell", count, prompt, spellLists: [class ids] (none: the class's own list), spellLevels: [0..9] (none: what the slots reach)}
// and compiles to a spell choice with the `spellFilter` the engine reads (a level named outright ignores the slot cap), marked `authoredSpellPick` so that
// only these reopen as drafts: the spell choices a class's spellcasting makes are kept untouched. A free casting, where wanted, is a trait with uses.
struct ChoiceOwner {
    std::string sourceKind;   // race | class | subclass | feat | background ...
    std::string sourceRefId;
    std::string classId;   // a class's own pool: its minimum-level gates count levels in this class
};

// The vocabulary is the skills, tools and languages a pool may name (dnd5eVocabulary: the books' and the installed packs'). Every
// compile function here takes it; without it they know the books' alone.
std::vector<std::string> validateDraftChoice(const OrderedJson& draft, const dnd5e::Vocabulary& vocabulary = dnd5e::bookVocabulary());
// A choice can wait for an answer to an earlier one (engine gaps, Task 2): its draft carries `unlockedByChoice` (the earlier choice's localId) and
// `unlockedByOption` (the name of the option that opens it). This checks a whole list of drafts for what one draft cannot see: a choice or option that
// does not exist, one that waits for itself or in a circle, a chain longer than 8, an earlier choice that is not a feature pool.
std::vector<std::string> validateChoiceChains(const OrderedJson& drafts);
OrderedJson draftChoiceToDefinition(const OrderedJson& draft, const std::string& idPrefix, const ChoiceOwner& owner = {},
                                    const dnd5e::Vocabulary& vocabulary = dnd5e::bookVocabulary());
// The draft a saved choice reopens as; none for a kind the editor does not author (such a choice is kept untouched).
std::optional<OrderedJson> definitionToDraftChoice(const OrderedJson& definition, const std::string& idPrefix,
                                                   const dnd5e::Vocabulary& vocabulary = dnd5e::bookVocabulary());
// The definitions for a list of drafts, or null when there are none; and the same grouped by level for a class (`id` is the class id).
OrderedJson compileChoiceDefinitions(const OrderedJson& drafts, const std::string& idPrefix, const ChoiceOwner& owner = {},
                                     const dnd5e::Vocabulary& vocabulary = dnd5e::bookVocabulary());
OrderedJson compileLeveledChoices(const OrderedJson& drafts, const std::string& id, const ChoiceOwner& owner = {},
                                  const dnd5e::Vocabulary& vocabulary = dnd5e::bookVocabulary());

// A new subclass for a draft: every authored feature at its own level, each entry carrying the parent class's hit die.
OrderedJson compileSubclassFields(const OrderedJson& draft, const std::string& id, int parentHitDie,
                                  const dnd5e::Vocabulary& vocabulary = dnd5e::bookVocabulary());

// Reconstructs a passthrough levelFeatures draft from a compiled subclass that has no homebrewDraft (an imported
// one, G18 follow-up): one row per "feature"-kind grant, effectKind "none", each carrying ITS WHOLE LEVEL's
// original grants/choices array (not just the bare feature), so an untouched save through compileSubclassFields
// can restore everything that level originally granted -- a resource pool riding along with the feature included,
// not just the feature itself.
OrderedJson decompileSubclassLevelFeatures(const OrderedJson& compiledSubclass);
// The levels of that subclass that grant no feature (only a choice, a resource, a spell), which get no row above:
// [{level, grants, choices}] as they came, for the draft's hidden `keptLevels`, which compileSubclassFields puts back first at its level.
OrderedJson decompileSubclassKeptLevels(const OrderedJson& compiledSubclass);

// A race or background for a draft (a new one, nothing earlier to merge with): the features its builder makes itself, then the authored
// traits; a race carries its subraces. The authoring drafts ride along in `homebrewDraft`, in the shape the phone app keeps.
OrderedJson compileRaceFields(const OrderedJson& draft, const std::string& id, const dnd5e::Vocabulary& vocabulary = dnd5e::bookVocabulary());
OrderedJson compileBackgroundFields(const OrderedJson& draft, const std::string& id, const dnd5e::Vocabulary& vocabulary = dnd5e::bookVocabulary());
// A condition for a draft: its name and description, and one feature per trait (a trait's own extra features follow it). A condition has
// no resource pools. `features` (when given) replaces the compiled traits, as an edit that kept the record's own mechanics does.
OrderedJson compileConditionFields(const OrderedJson& draft, const std::string& id, const OrderedJson* features = nullptr);
// A spell list for a draft: {name, description, classId (the class it is suggested for), spellIds}.
OrderedJson compileSpellListFields(const OrderedJson& draft, const std::string& id);
// An infusion, and an option for a class's lists (rules/OptionLists.h), for a draft {name, description, minLevel, itemType | lists, trait}: records of the
// types kInfusionRecord and kOptionRecord. An infusion that is only words has a null feature.
OrderedJson compileInfusionFields(const OrderedJson& draft, const std::string& id);
OrderedJson compileOptionFields(const OrderedJson& draft, const std::string& id);
// A monster's stat block for a draft: its numbers read the way the builder reads them (a number that does not parse falls back to a
// default), each trait compiled to a feature, and the limited-use pools those traits make. An edit passes what the builder has no field
// for back in: `featureFor` gives the feature a trait already is (null: compile it), `keptResources` are the pools the monster had, which
// the traits' own join (one of the same id is replaced), `keptSkills` are the printed skill bonuses.
using FeatureForTrait = std::function<OrderedJson(const OrderedJson& trait, const std::set<std::string>& usedIds)>;
OrderedJson compileMonsterFields(const OrderedJson& draft, const std::string& id, const FeatureForTrait& featureFor = {},
                                 const OrderedJson* keptResources = nullptr, const OrderedJson* keptSkills = nullptr);
// A subrace attached to an existing species (one of the packs', or the person's own): {name, abiBonuses, traits, pendingChoices, origin,
// rulesetId}. Its id is the species' id and its name; its draft rides along for editing.
OrderedJson compileSubraceFields(const OrderedJson& draft, const std::string& parentId, const dnd5e::Vocabulary& vocabulary = dnd5e::bookVocabulary());
// A subrace of `parentId` for one draft subrace.
OrderedJson buildSubrace(const OrderedJson& draftSubrace, const std::string& parentId);

// ── validation ───────────────────────────────────────────────────────────────────────────────────────────────────────────────

struct [[nodiscard]] ValidationResult {
    bool valid = true;
    std::vector<std::string> errors;
    std::vector<std::string> warnings;
};

ValidationResult validateFeat(const OrderedJson& feat);
ValidationResult validateSpell(const OrderedJson& spell);
ValidationResult validateItem(const OrderedJson& item);
ValidationResult validateClass(const OrderedJson& characterClass);
ValidationResult validateRace(const OrderedJson& race);   // also what a background and a subrace are checked with
ValidationResult validateSubclass(const OrderedJson& subclass);
ValidationResult validateSpellList(const OrderedJson& list);
ValidationResult validateMonster(const OrderedJson& monster);
ValidationResult validateOwnOption(const std::string& type, const OrderedJson& draft);   // the draft of an infusion or option, by its record type
// The check for a record of any homebrew type ("race", "subrace", "class", ..., "feature", "spellList"), as a package import runs it.
ValidationResult validateContent(const std::string& type, const OrderedJson& record);

}   // namespace grimoire
