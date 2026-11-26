// The level-up preview (phone-parity wave 2, Task 5): what the next level gives, from the real level-up run on a copy (simulate), changing nothing.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Simulate.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument fighterAt(int level) {
    CharacterSpec spec;
    spec.id = "preview-fighter";
    spec.name = "Preview Fighter";
    spec.rulesetId = "dnd5e-2014";
    spec.classId = "fighter";
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.level = level;
    spec.stats = {{"str", 15}, {"dex", 12}, {"con", 14}, {"int", 8}, {"wis", 10}, {"cha", 10}};
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    return std::move(*made.character);
}

const PreviewRow* rowNamed(const std::vector<PreviewRow>& rows, const std::string& label) {
    for (const auto& r : rows)
        if (r.label == label) return &r;
    return nullptr;
}

} // namespace

TEST_CASE("a level-up preview lists what the next level gives and changes nothing", "[levelup][preview]") {
    CharacterDocument doc = fighterAt(1);
    const std::string before = doc.serialize();
    const SimulationResult result =
        simulate(doc, &srdItems(), [&](CharacterDocument& d) { (void)levelUpClass(d, testsupport::ids(), "fighter", srdItems(), LevelRules{}); });
    const auto rows = buildLevelUpPreviewRows(result, &srdItems());

    const PreviewRow* level = rowNamed(rows, "Character level");
    REQUIRE(level != nullptr);
    CHECK(level->before == "1");
    CHECK(level->after == "2");
    const PreviewRow* hp = rowNamed(rows, "Max HP");
    REQUIRE(hp != nullptr);
    CHECK(std::stoi(hp->after) > std::stoi(hp->before));
    const PreviewRow* dice = rowNamed(rows, "Hit dice (d10)");
    REQUIRE(dice != nullptr);
    CHECK(dice->after == "2");
    const PreviewRow* features = rowNamed(rows, "New features");
    REQUIRE(features != nullptr);
    CHECK(features->after.find("Action Surge") != std::string::npos);
    CHECK(rowNamed(rows, "Proficiency bonus") == nullptr);   // +2 at both levels: an unchanged value is not listed

    CHECK(doc.serialize() == before);   // the character itself is untouched
}

TEST_CASE("a level-up preview says when a level gives a better proficiency bonus, new spell slots and choices to make", "[levelup][preview]") {
    CharacterDocument doc = fighterAt(4);
    const SimulationResult result =
        simulate(doc, &srdItems(), [&](CharacterDocument& d) { (void)levelUpClass(d, testsupport::ids(), "fighter", srdItems(), LevelRules{}); });
    const auto rows = buildLevelUpPreviewRows(result, &srdItems());
    const PreviewRow* pb = rowNamed(rows, "Proficiency bonus");
    REQUIRE(pb != nullptr);
    CHECK(pb->before == "2");
    CHECK(pb->after == "3");
    CHECK(rowNamed(rows, "New features")->after.find("Extra Attack") != std::string::npos);

    // a wizard's second level gives a 1st-level slot; its third, the improvement-free 2nd-level slots
    CharacterSpec spec;
    spec.id = "preview-wizard";
    spec.name = "Preview Wizard";
    spec.rulesetId = "dnd5e-2014";
    spec.classId = "wizard";
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.level = 2;
    spec.stats = {{"str", 8}, {"dex", 14}, {"con", 13}, {"int", 15}, {"wis", 12}, {"cha", 10}};
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    const SimulationResult wiz =
        simulate(*made.character, &srdItems(), [&](CharacterDocument& d) { (void)levelUpClass(d, testsupport::ids(), "wizard", srdItems(), LevelRules{}); });
    const auto wizRows = buildLevelUpPreviewRows(wiz, &srdItems());
    const PreviewRow* second = rowNamed(wizRows, "Spell slots (2nd)");
    REQUIRE(second != nullptr);
    CHECK(second->before == "0");
    CHECK(second->after == "2");
    const PreviewRow* choices = rowNamed(wizRows, "Choices to make");
    REQUIRE(choices != nullptr);   // the wizard's third level asks for its new spells
    CHECK(std::stoi(choices->after) > std::stoi(choices->before));
}
