// What a resource is for, shown when its name is clicked on the sheet (the phone app's resourceDescription, 53bd35f; found 2026-11-15: the desktop
// showed a resource's name and numbers only).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/CharacterText.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace grimoire;

namespace {

using testsupport::srd51Items;

CharacterDocument fighter2() {
    CharacterSpec s;
    s.id = "f2";
    s.name = "F";
    s.rulesetId = "dnd5e-2014";
    s.classId = "fighter";
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 15}, {"dex", 13}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 8}};
    s.level = 2;
    CreationResult r = createCharacter(s, testsupport::ids(), srd51Items(), LevelRules{});
    REQUIRE(r.character.has_value());
    return std::move(*r.character);
}

} // namespace

TEST_CASE("each of a fighter's resources says what it is for, from the feature named like it or the one that spends it", "[resources][description]") {
    const CharacterDocument d = fighter2();
    int pools = 0;
    for (const auto& r : d.entity()["resources"]["custom"]) {
        ++pools;
        const OrderedJson about = resourceDescription(d.entity(), r.value("id", std::string()), r.value("name", std::string()));
        INFO(r.value("id", std::string()));
        REQUIRE_FALSE(about.empty());
        CHECK_FALSE(about[0].value("text", std::string()).empty());
        if (r.value("id", std::string()) == "action_surge_pool") CHECK(about[0].value("name", std::string()) == "Action Surge");
    }
    CHECK(pools >= 2);   // Second Wind and Action Surge
}

TEST_CASE("a resource nothing on the character mentions has no description", "[resources][description]") {
    const CharacterDocument d = fighter2();
    CHECK(resourceDescription(d.entity(), "mystery_pool", "Mystery Points").empty());
}
