#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/rules/AbilityBonuses.h"

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <string>
#include <vector>

using namespace grimoire;

// The ability scores a species, subrace or background raises: the same words and lists as the phone app's content/abilityBonuses.ts.

namespace {

OrderedJson feature(const std::string& name, const std::vector<std::pair<std::string, int>>& bonuses = {}) {
    OrderedJson effects = OrderedJson::array();
    for (const auto& [target, value] : bonuses)
        effects.push_back({{"type", "stat_modifier"}, {"target", target}, {"operation", "add"}, {"value", value}, {"condition", nullptr}});
    return {{"id", name}, {"name", name}, {"effects", effects}};
}

OrderedJson record(const std::vector<OrderedJson>& features, const OrderedJson& mode = nullptr) {
    OrderedJson out = {{"features", OrderedJson(features)}};
    if (mode.is_object()) out["flexibleAsi"] = {{"prompt", ""}, {"mode", mode}};
    return out;
}

const std::vector<std::pair<std::string, int>> kAll = {{"str", 1}, {"dex", 1}, {"con", 1}, {"int", 1}, {"wis", 1}, {"cha", 1}};
using Words = std::vector<std::string>;

}   // namespace

TEST_CASE("the ability bonuses of a record are said in a few words", "[ability-bonuses]") {
    CHECK(abilityBonusText(record({feature("Ability Score Increase", {{"dex", 2}, {"cha", 1}})})) == "+2 DEX, +1 CHA");
    CHECK(abilityBonusText(record({feature("Ability Score Increase", kAll)})) == "+1 to all");
    CHECK(abilityBonusText(record({feature("Darkvision")})).empty());
    CHECK(abilityBonusText(record({}, {{"kind", "two_and_one"}})) == "+2 and +1 of your choice");
    CHECK(abilityBonusText(record({}, {{"kind", "two_one_or_three_one"}})) == "+2 and +1, or +1 to three, of your choice");
    CHECK(abilityBonusText(record({}, {{"kind", "two_one_or_three_one"}, {"restrictTo", {"int", "wis", "cha"}}})) ==
          "+2 and +1, or +1 to three, from INT, WIS, CHA");
    CHECK(abilityBonusText(record({}, {{"kind", "two_distinct_plus_one"}})) == "+1 to two of your choice");
    CHECK(abilityBonusText(record({feature("Ability Score Increase", {{"cha", 2}})},
                                  {{"kind", "two_distinct_plus_one"}, {"exclude", OrderedJson::array({"cha"})}})) == "+2 CHA, +1 to two others of your choice");
}

TEST_CASE("the features that only raise abilities are left out of a list of names", "[ability-bonuses]") {
    CHECK(otherFeatureNames(record({feature("Ability Score Increase", {{"dex", 2}}), feature("Darkvision")})) == Words{"Darkvision"});
    OrderedJson mixed = feature("Sea Born", {{"con", 1}});
    mixed["effects"].push_back({{"type", "grant_movement"}, {"movementType", "swim"}, {"value", 30}});
    CHECK(otherFeatureNames(record({mixed})) == Words{"Sea Born"});
    CHECK(otherFeatureNames(OrderedJson::object()).empty());
}

TEST_CASE("the abilities a record can raise count its subraces and the player's choice", "[ability-bonuses]") {
    CHECK(abilitiesRaised({record({feature("A", {{"cha", 2}})})}) == Words{"cha"});
    CHECK(abilitiesRaised({record({feature("A", {{"dex", 2}})}), record({feature("B", {{"cha", 1}})})}) == Words{"dex", "cha"});
    CHECK(abilitiesRaised({record({}, {{"kind", "two_and_one"}})}) == Words{"str", "dex", "con", "int", "wis", "cha"});
    CHECK(abilitiesRaised({record({}, {{"kind", "two_distinct_plus_one"}, {"exclude", OrderedJson::array({"cha"})}})}) ==
          Words{"str", "dex", "con", "int", "wis"});
    CHECK(abilitiesRaised({record({}, {{"kind", "two_one_or_three_one"}, {"restrictTo", {"int", "wis"}}})}) == Words{"int", "wis"});
    CHECK(abilitiesRaised({record({feature("A", {{"con", -2}})})}).empty());
}

TEST_CASE("a homebrew species and subrace say which abilities they raise", "[ability-bonuses][homebrew]") {
    CHECK(abilityBonusSentence(feature("A", {{"wis", 1}})["effects"]) == "Your Wisdom score increases by 1.");
    CHECK(abilityBonusSentence(feature("A", {{"str", 1}, {"dex", 1}, {"con", 2}})["effects"]) ==
          "Your Strength score increases by 1, your Dexterity score increases by 1, and your Constitution score increases by 2.");
    CHECK(abilityBonusSentence(feature("A", kAll)["effects"]) == "Your ability scores each increase by 1.");

    const std::string said = "Your Dexterity score increases by 2, and your Charisma score increases by 1.";
    const OrderedJson draft = {{"name", "Deep"}, {"abiBonuses", {{"dex", "2"}, {"cha", "1"}}}, {"traits", OrderedJson::array()}};
    for (const OrderedJson& made : {compileRaceFields(draft, "deep"), buildSubrace(draft, "wave"), compileSubraceFields(draft, "wave")})
        CHECK(made["features"][0]["description"] == said);
}
