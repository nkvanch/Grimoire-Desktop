// CRE-04: an equipment option is shown as a card, so what it gives is told as data and not only as a sentence: the items with their counts, the pick it still asks
// for (two martial weapons), and which group of the starting gear the choice belongs to. The figures are the SRD fighter's, written out apart from the code.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

OrderedJson fighterChoices() {
    CharacterSpec s;
    s.id = "equip";
    s.name = "Equip";
    s.rulesetId = "dnd5e-2014";
    s.classId = "fighter";
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 15}, {"dex", 13}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 8}};
    s.level = 1;
    CreationResult r = createCharacter(s, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(r.character.has_value());
    return describePendingChoices(*r.character, srdItems());
}

// the equipment choice whose prompt contains `text`
const OrderedJson& choiceWith(const OrderedJson& rows, const std::string& text) {
    for (const auto& row : rows) {
        if (row.value("kind", std::string()) == "equipment" && row.value("prompt", std::string()).find(text) != std::string::npos) return row;
    }
    FAIL("no equipment choice mentions " << text);
    static const OrderedJson none;
    return none;
}

const OrderedJson& optionNamed(const OrderedJson& choice, const std::string& id) {
    for (const auto& o : choice["options"]) {
        if (o.value("id", std::string()) == id) return o;
    }
    FAIL("no option " << id);
    static const OrderedJson none;
    return none;
}

}   // namespace

TEST_CASE("an equipment option tells its items with their counts", "[choices][equipment][cre-04]") {
    const OrderedJson rows = fighterChoices();
    const OrderedJson& armor = choiceWith(rows, "armor");
    const OrderedJson& chain = optionNamed(armor, "chain");
    REQUIRE(chain["items"].size() == 1);
    CHECK(chain["items"][0].value("name", std::string()) == "Chain mail");
    CHECK(chain["items"][0].value("quantity", 0) == 1);

    const OrderedJson& leather = optionNamed(armor, "leather");
    REQUIRE(leather["items"].size() == 3);
    CHECK(leather["items"][0].value("name", std::string()) == "Leather Armor");
    CHECK(leather["items"][1].value("name", std::string()) == "Longbow");
    // "arrows_20" is a pack of twenty arrows, one item with its own name: it is not a count of twenty
    REQUIRE(srdItems().find("arrows_20") != nullptr);
    CHECK(leather["items"][2].value("name", std::string()) == srdItems().find("arrows_20")->value("name", std::string()));
    CHECK(leather["items"][2].value("quantity", 0) == 1);
}

TEST_CASE("the same item twice is one entry with a count", "[choices][equipment][cre-04]") {
    const OrderedJson rows = fighterChoices();
    const OrderedJson& handaxes = optionNamed(choiceWith(rows, "crossbow"), "handaxes");
    REQUIRE(handaxes["items"].size() == 1);
    CHECK(handaxes["items"][0].value("name", std::string()) == "Handaxe");
    CHECK(handaxes["items"][0].value("quantity", 0) == 2);
    CHECK(handaxes.value("detail", std::string()) == "Handaxe, Handaxe");   // the sentence is as it was
}

TEST_CASE("an option that still asks for a pick says so, apart from the items it gives", "[choices][equipment][cre-04]") {
    const OrderedJson rows = fighterChoices();
    const OrderedJson& weapons = choiceWith(rows, "martial weapon");
    const OrderedJson& withShield = optionNamed(weapons, "weapon_shield");
    REQUIRE(withShield["items"].size() == 1);
    CHECK(withShield["items"][0].value("name", std::string()) == "Shield");
    CHECK(withShield.value("filterNote", std::string()) == "choose 1 martial weapon");
    const OrderedJson& two = optionNamed(weapons, "two_martial");
    CHECK(two["items"].empty());
    CHECK(two.value("filterNote", std::string()) == "choose 2 martial weapons");
    // an option with no pick left to make has no note
    CHECK(optionNamed(choiceWith(rows, "armor"), "chain").value("filterNote", std::string()).empty());
}

TEST_CASE("a choice of equipment says which group of the starting gear it is, and its style", "[choices][equipment][cre-04]") {
    const OrderedJson rows = fighterChoices();
    CHECK(choiceWith(rows, "armor").value("group", std::string()) == "Armor");
    CHECK(choiceWith(rows, "martial weapon").value("group", std::string()) == "Weapons");
    CHECK(choiceWith(rows, "pack").value("group", std::string()) == "Pack");
    CHECK(choiceWith(rows, "pack").value("style", std::string()) == "bundle_options");
}

TEST_CASE("a choice that is not equipment has options without items", "[choices][equipment][cre-04]") {
    const OrderedJson rows = fighterChoices();
    bool sawSkills = false;
    for (const auto& row : rows) {
        if (row.value("kind", std::string()) != "skill") continue;
        sawSkills = true;
        for (const auto& o : row["options"]) CHECK_FALSE(o.contains("items"));
    }
    CHECK(sawSkills);
}
