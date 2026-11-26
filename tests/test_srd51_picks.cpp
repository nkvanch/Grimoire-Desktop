// SRD 5.1 class features that ask for a pick carry one, and features that only named themselves say what they do. Found 2026-11-11 with a
// level-7 Ranger: Fighting Style, Favored Enemy and Natural Explorer had nothing to pick, and the Acolyte's Shelter of the Faithful never said
// what it gives. The content comes from the phone app's packs (src/content/classes/srd51Options.ts there).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument make(const std::string& classId, const std::string& subclassId, int level) {
    CharacterSpec spec;
    spec.id = "srd51-" + classId;
    spec.name = "Picks";
    spec.classId = classId;
    spec.subclassId = subclassId;
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.level = level;
    for (const char* a : {"str", "dex", "con", "int", "wis", "cha"}) spec.stats[a] = 14;
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    return std::move(*made.character);
}

// the waiting feature picks whose id holds `part`
std::vector<std::string> waiting(const CharacterDocument& doc, const std::string& part) {
    std::vector<std::string> out;
    for (const auto& c : doc.entity()["choices"]) {
        const std::string id = c.value("id", std::string());
        if (!c.value("resolved", false) && c["definition"].value("kind", std::string()) == "feature_pool" && id.find(part) != std::string::npos)
            out.push_back(id);
    }
    return out;
}

bool hasFeatureNamed(const CharacterDocument& doc, const std::string& name) {
    for (const auto& f : doc.entity()["features"])
        if (f.value("name", std::string()) == name) return true;
    return false;
}

std::string featureText(const CharacterDocument& doc, const std::string& id) {
    for (const auto& f : doc.entity()["features"])
        if (f.value("id", std::string()) == id) return f.value("description", std::string());
    return std::string();
}

} // namespace

TEST_CASE("a level-7 Hunter ranger is asked for its Fighting Style, favored enemies and favored terrains", "[srd51-picks]") {
    CharacterDocument doc = make("ranger", "ranger.hunter", 7);
    CHECK(waiting(doc, "fighting_style").size() == 1);
    CHECK(waiting(doc, "favored_enemy").size() == 2);    // 1st and 6th level
    CHECK(waiting(doc, "favored_terrain").size() == 2);  // 1st and 6th level
    CHECK(waiting(doc, "hunters_prey").size() == 1);
    CHECK(waiting(doc, "defensive_tactics").size() == 1);

    // each can be taken; the same enemy cannot be taken twice
    const auto enemies = waiting(doc, "favored_enemy");
    REQUIRE(enemies.size() == 2);
    REQUIRE(applyPoolChoice(doc, enemies[0], {"favored_enemy_undead"}, srdItems()).done);
    CHECK(hasFeatureNamed(doc, "Favored Enemy: Undead"));
    CHECK_FALSE(applyPoolChoice(doc, enemies[1], {"favored_enemy_undead"}, srdItems()).done);
    CHECK(applyPoolChoice(doc, enemies[1], {"favored_enemy_fey"}, srdItems()).done);

    const auto style = waiting(doc, "fighting_style");
    REQUIRE(applyPoolChoice(doc, style[0], {"fs_defense"}, srdItems()).done);
    CHECK(hasFeatureNamed(doc, "Fighting Style: Defense"));

    CHECK(featureText(doc, "natural_explorer").find("proficiency bonus is doubled") != std::string::npos);
}

TEST_CASE("Fighter, Paladin, Sorcerer and Warlock picks, and the Champion's second style", "[srd51-picks]") {
    CHECK(waiting(make("fighter", "", 1), "fighting_style").size() == 1);
    CHECK(waiting(make("paladin", "", 2), "fighting_style").size() == 1);
    CHECK(waiting(make("sorcerer", "", 10), "metamagic").size() == 2);   // 3rd and 10th level
    CHECK(waiting(make("warlock", "", 3), "pact_boon").size() == 1);

    CharacterDocument champion = make("fighter", "champion", 10);
    const auto styles = waiting(champion, "fighting_style");
    REQUIRE(styles.size() == 2);   // the fighter's own, and the Champion's at 10th level
    REQUIRE(applyPoolChoice(champion, styles[0], {"fs_archery"}, srdItems()).done);
    CHECK_FALSE(applyPoolChoice(champion, styles[1], {"fs_archery"}, srdItems()).done);   // not the same style twice
    CHECK(applyPoolChoice(champion, styles[1], {"fs_protection"}, srdItems()).done);
}

TEST_CASE("the Acolyte's Shelter of the Faithful says what it gives", "[srd51-picks]") {
    CHECK(featureText(make("fighter", "", 1), "shelter_of_faithful").find("free healing and care at a temple") != std::string::npos);
}
