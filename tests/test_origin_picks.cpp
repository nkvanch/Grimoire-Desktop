// What a species and a background ask while a character is made: abilities of the player's choice and an ancestry. The whole characters are held to the phone
// app's by the shared creation cases (test_parity.cpp); here are the answers that are refused, and what changing the scores of a draft does.
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/OriginPicks.h"
#include "tests/TestSupport.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;
using testsupport::srdItems;

namespace {

CharacterSpec halfElf() {
    CharacterSpec spec;
    spec.id = "origin-picks";
    spec.name = "Mira";
    spec.classId = "bard";
    spec.raceId = "half_elf";
    spec.backgroundId = "acolyte";
    spec.stats = {{"str", 8}, {"dex", 14}, {"con", 13}, {"int", 10}, {"wis", 12}, {"cha", 15}};
    spec.speciesAbilities = {"dex", "con"};
    return spec;
}

int scoreOf(const CharacterDocument& doc, const char* ability) {
    CharacterDocument copy = doc;
    return recomputeDerived(copy, &srdItems()).abilityScores.value(ability, 0);
}

std::string refusal(const CharacterSpec& spec) {
    const CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules{});
    return made.character ? "" : made.error;
}

}   // namespace

TEST_CASE("a half-elf raises the two abilities picked beside Charisma", "[creation][origin-picks]") {
    const CreationResult made = createCharacter(halfElf(), testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character);
    CHECK(scoreOf(*made.character, "dex") == 15);
    CHECK(scoreOf(*made.character, "con") == 14);
    CHECK(scoreOf(*made.character, "cha") == 17);
    CHECK(scoreOf(*made.character, "wis") == 12);
}

TEST_CASE("an answer that does not fit the question is refused", "[creation][origin-picks]") {
    CharacterSpec spec = halfElf();
    spec.speciesAbilities = {"dex", "cha"};   // Charisma is not among its two others
    CHECK_FALSE(refusal(spec).empty());
    spec.speciesAbilities = {"dex", "dex"};
    CHECK_FALSE(refusal(spec).empty());
    spec.speciesAbilities = {"dex"};
    CHECK_FALSE(refusal(spec).empty());
    spec = halfElf();
    spec.ancestryId = "black";   // a dragonborn's
    CHECK_FALSE(refusal(spec).empty());
    spec.raceId = "dragonborn";
    spec.speciesAbilities.clear();
    CHECK(refusal(spec).empty());
    spec.ancestryId = "none_such";
    CHECK_FALSE(refusal(spec).empty());
    spec = halfElf();
    spec.backgroundAbilities = {"wis", "cha"};   // a 2014 background raises nothing
    CHECK_FALSE(refusal(spec).empty());
    CHECK(refusal(halfElf()).empty());
}

TEST_CASE("the abilities raised stop at the cap, and follow the scores of a draft", "[creation][origin-picks]") {
    CharacterSpec spec = halfElf();
    spec.rulesetId = "dnd5e-2024";
    spec.classId = "fighter_2024";
    spec.raceId = "human_2024";
    spec.backgroundId = "soldier_2024";
    spec.speciesAbilities.clear();
    spec.backgroundAbilities = {"str", "con"};
    spec.stats["str"] = 19;
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character);
    CHECK(scoreOf(*made.character, "str") == 20);
    const auto before = spec.stats;
    spec.stats["str"] = 15;
    CHECK(setDraftScores(*made.character, spec, before, srdItems(), LevelRules{}).error.empty());
    CHECK(scoreOf(*made.character, "str") == 17);
    CHECK(scoreOf(*made.character, "con") == 14);
}
