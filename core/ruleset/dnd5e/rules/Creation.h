#pragma once

#include "core/state/IdSource.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/PointBuy.h"
#include "core/ruleset/dnd5e/rules/RuleProfiles.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

#include <map>
#include <optional>
#include <string>

namespace grimoire {

// A new character, built the way the phone app's createCharacter does (src/content/provider/createCharacter.ts) from the installed
// content: species, background with its Origin feat, the class and its levels, the subclass once it is offered. What the character is
// still to choose (skills, equipment, spells, a language...) is left as pending choices, the same ones the phone app shows.

// A further class taken at creation, after the first (CRE-01): the class, how many levels of it, and its subclass when it is to have one.
struct ExtraClass {
    std::string classId;
    int level = 1;
    std::string subclassId;
};

struct CharacterSpec {
    std::string id;                          // the id the character is kept under
    std::string name;
    std::string rulesetId = dnd5e::defaultRulesetId();    // "dnd5e-2014" | "dnd5e-2024"
    std::string classId;
    std::string raceId;                      // the species
    std::string backgroundId;
    std::map<std::string, int> stats;        // str, dex, con, int, wis, cha
    int level = 1;                           // 1..20
    std::string subclassId;                  // taken as soon as the class offers one
    std::string subraceId;                   // one the species offers (its own, or one attached to it)
    // What was picked where the species (or its subrace) and the background ask for it (OriginPicks.h): an ancestry, and the abilities raised in the
    // order picked. Left empty, nothing is given for that question; an answer that does not fit it is refused.
    std::string ancestryId;
    std::vector<std::string> speciesAbilities;
    std::vector<std::string> backgroundAbilities;
    // Further classes, taken in this order after every level of the first: the character's levels are `level` plus theirs, at most 20 in all, and no class twice.
    std::vector<ExtraClass> extraClasses;
    // A table that rolls its hit points: the die result of each level after the very first, in the order the levels are taken (the first class's, then each
    // extra class's). Needed, and checked against the die, when the rules roll; ignored when they do not.
    std::vector<int> hpRolls;
    // how the scores were chosen: "pointbuy" holds them to `pointBuy` (the table's budget, range and prices); any other value is not checked
    std::string scoreMethod;
    PointBuyConfig pointBuy;
};

struct [[nodiscard]] CreationResult {
    std::optional<CharacterDocument> character;   // empty when the character could not be made (see `error`)
    std::string error;
};

// The class level at which a class offers a subclass, or 0 when it offers none. A class record says so in one of two ways: a grant of kind
// "subclass_unlock" (what the homebrew builder writes) or a pending choice of kind "subclass" (what the SRD classes carry); the earlier level counts.
// The Builder asks this to decide whether a starting level already unlocks one (CRE-08).
int subclassUnlockLevel(const OrderedJson& classRecord);

// What each level of a character made from this spec gave, taken one at a time as creation takes them, as an array in the order taken:
// {level, classId, classLevel, hitPoints, features: [names], choices: [prompts]}. `hitPoints` is what the level added to the maximum; `features` and `choices` are
// what it brought. A rolling table without rolls is told with the average, as it would be made. Empty when the spec cannot be made.
OrderedJson describeCreationLevels(const CharacterSpec& spec, const ItemCatalog& catalog, const LevelRules& rules);

CreationResult createCharacter(const CharacterSpec& spec, IdSource& ids, const ItemCatalog& catalog, const LevelRules& rules,
                               const std::string& exportedAt = "1970-01-01T00:00:00.000Z");

// A character made the way the Builder makes one, under a table's rules: a name is required; the profile named (empty: as written) must be
// among `profiles` and for the same game; the table's rules decide the point buy the scores are held to and how the hit points are taken (a
// table that rolls is made with the average, since creation asks for no rolls); and the finished character names the profile. Nothing is made
// when any of that is refused, and `error` says why. `spec.pointBuy` is replaced by the table's.
// What each level gave, as describeCreationLevels, under the table's rules: the same rules createCharacterUnderProfile makes the character with.
OrderedJson describeCreationLevelsUnderProfile(CharacterSpec spec, const std::string& profileId, const std::vector<RuleProfile>& profiles,
                                               const std::string& fallbackHpMode, const ItemCatalog& catalog);

CreationResult createCharacterUnderProfile(CharacterSpec spec, IdSource& ids, const std::string& profileId, const std::vector<RuleProfile>& profiles,
                                           const std::string& fallbackHpMode, const ItemCatalog& catalog,
                                           const std::string& exportedAt = "1970-01-01T00:00:00.000Z");

// A character being built, made from `previous` scores and otherwise from a spec like this one, takes the spec's scores in place, so what was
// already chosen for it is kept. Each score moves by the difference, so an improvement taken on the draft stays on top of the new score; the hit
// points follow the Constitution modifier (followConModifier). The spec is checked as createCharacter checks it, and a score it would refuse, or one
// that would leave 1..30 with what was taken on top, changes nothing; `error` says why. `character` is always empty: the draft itself is the result.
CreationResult setDraftScores(CharacterDocument& draft, const CharacterSpec& spec, const std::map<std::string, int>& previous, const ItemCatalog& catalog,
                              const LevelRules& rules);
// The same under a table's rules, checked as createCharacterUnderProfile checks them.
CreationResult setDraftScoresUnderProfile(CharacterDocument& draft, CharacterSpec spec, const std::map<std::string, int>& previous,
                                          const std::string& profileId, const std::vector<RuleProfile>& profiles, const std::string& fallbackHpMode,
                                          const ItemCatalog& catalog);

}   // namespace grimoire
