// The progression planner (phone-parity wave 2, Task 6): what a character gains level by level up to a chosen level, on a copy, changing nothing.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Projection.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument fighterAt(int level, int intelligence = 8) {
    CharacterSpec spec;
    spec.id = "plan-fighter";
    spec.name = "Plan Fighter";
    spec.rulesetId = "dnd5e-2014";
    spec.classId = "fighter";
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.level = level;
    spec.stats = {{"str", 15}, {"dex", 12}, {"con", 14}, {"int", intelligence}, {"wis", 10}, {"cha", 10}};
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    return std::move(*made.character);
}

bool lists(const std::vector<std::string>& names, const std::string& name) {
    for (const auto& n : names)
        if (n == name) return true;
    return false;
}

} // namespace

TEST_CASE("a fighter projected to level 5 gains its features level by level and is not changed", "[projection]") {
    CharacterDocument doc = fighterAt(1);
    const std::string before = doc.serialize();
    const Projection p = projectLevels(doc, {"fighter", "fighter", "fighter", "fighter"}, srdItems(), LevelRules{});
    REQUIRE(p.ok);
    REQUIRE(p.steps.size() == 4);
    CHECK(p.steps[0].characterLevel == 2);
    CHECK(p.steps[0].classId == "fighter");
    CHECK(p.steps[0].classLevel == 2);
    CHECK(lists(p.steps[0].newFeatures, "Action Surge"));
    CHECK(p.steps[2].newChoices >= 1);   // level 4: an ability score improvement
    CHECK(lists(p.steps[3].newFeatures, "Extra Attack"));
    bool levelRow = false;
    for (const auto& r : p.rows)
        if (r.label == "Character level") levelRow = r.before == "1" && r.after == "5";
    CHECK(levelRow);
    CHECK(doc.serialize() == before);
}

TEST_CASE("a projection stops at the first level that cannot be taken and says why", "[projection]") {
    const Projection p = projectLevels(fighterAt(20), {"fighter"}, srdItems(), LevelRules{});
    CHECK_FALSE(p.ok);
    CHECK(p.steps.empty());
    CHECK(p.note.find("20") != std::string::npos);
    CHECK_FALSE(projectLevels(fighterAt(1), {}, srdItems(), LevelRules{}).ok);   // nothing to project
}

TEST_CASE("a projection on a rolled table uses the average roll", "[projection]") {
    LevelRules rolled;
    rolled.hpMode = "rolled";
    LevelRules fixed;
    const Projection a = projectLevels(fighterAt(1), {"fighter", "fighter"}, srdItems(), rolled);
    const Projection b = projectLevels(fighterAt(1), {"fighter", "fighter"}, srdItems(), fixed);
    REQUIRE(a.ok);
    REQUIRE(b.ok);
    auto maxHp = [](const Projection& p) {
        for (const auto& r : p.rows)
            if (r.label == "Max HP") return r.after;
        return std::string();
    };
    CHECK_FALSE(maxHp(a).empty());
    CHECK(maxHp(a) == maxHp(b));
}

TEST_CASE("a projection mixing classes takes each step's class, and stops at one the character may not take, saying why", "[projection]") {
    const Projection short_ = projectLevels(fighterAt(1), {"fighter", "wizard"}, srdItems(), LevelRules{});
    CHECK_FALSE(short_.ok);
    CHECK(short_.steps.size() == 1);
    CHECK(short_.note.find("level 2") != std::string::npos);
    CHECK(short_.note.find("multiclassing") != std::string::npos);

    const Projection mixed = projectLevels(fighterAt(1, 13), {"fighter", "wizard", "wizard"}, srdItems(), LevelRules{});
    REQUIRE(mixed.ok);
    REQUIRE(mixed.steps.size() == 3);
    CHECK(mixed.steps[1].classId == "wizard");
    CHECK(mixed.steps[1].classLevel == 1);
    CHECK(lists(mixed.steps[1].newFeatures, "Spellcasting"));
    bool wizardRow = false;
    for (const auto& r : mixed.rows)
        if (r.label == "Wizard level") wizardRow = r.before == "0" && r.after == "2";
    CHECK(wizardRow);
}

TEST_CASE("planning a character already at the highest level says so", "[projection][cleanup]") {
    const Projection p = projectLevels(fighterAt(20), {}, srdItems(), LevelRules{});
    CHECK_FALSE(p.ok);
    CHECK(p.note == "This character is at level 20, the highest there is.");
    CHECK(projectLevels(fighterAt(3), {}, srdItems(), LevelRules{}).note == "Choose a level to plan to.");
}
