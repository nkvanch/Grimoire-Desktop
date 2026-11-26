// "Why is my AC / speed what it is" for the numbers at the top of the sheet (asked 2026-11-19: a click on AC or Speed should explain it, as one on
// Initiative does). The parts always add up to the number the sheet shows.
#include "tests/TestSupport.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument fighter(const std::string& rulesetId = "dnd5e-2014") {
    CharacterSpec s;
    s.id = "explain";
    s.name = "Probe";
    s.rulesetId = rulesetId;
    s.classId = rulesetId == "dnd5e-2024" ? "fighter_2024" : "fighter";
    s.raceId = rulesetId == "dnd5e-2024" ? "human_2024" : "human";
    s.backgroundId = rulesetId == "dnd5e-2024" ? "soldier_2024" : "acolyte";
    s.stats = {{"str", 15}, {"dex", 13}, {"con", 13}, {"int", 9}, {"wis", 9}, {"cha", 7}};
    s.level = 1;
    const CreationResult r = createCharacter(s, testsupport::ids(), srdItems(), LevelRules{});
    INFO(r.error);
    REQUIRE(r.character.has_value());
    CharacterDocument doc = *r.character;
    doc.entity()["inventory"]["carried"] = OrderedJson::array();
    doc.entity()["inventory"]["equipped"] = OrderedJson::array();
    return doc;
}

int sum(const std::vector<ValuePart>& parts) {
    int total = 0;
    for (const auto& p : parts) total += p.value;
    return total;
}

int derivedOf(const CharacterDocument& doc, const char* stat) {
    const auto native = recomputeDerived(doc, &srdItems());
    return intMember(native.derived, stat);
}

bool has(const std::vector<ValuePart>& parts, const std::string& label, int value) {
    for (const auto& p : parts)
        if (p.label.find(label) != std::string::npos && p.value == value) return true;
    return false;
}

void addSpeedFeature(CharacterDocument& doc, const std::string& name, const std::string& operation, double value) {
    doc.entity()["features"].push_back(OrderedJson{
        {"id", "t_" + name},
        {"name", name},
        {"description", ""},
        {"source", {{"kind", "custom"}, {"refId", "t"}}},
        {"level", 1},
        {"effects",
         OrderedJson::array({OrderedJson{{"type", "stat_modifier"}, {"target", "speed"}, {"operation", operation}, {"value", value}, {"condition", nullptr}}})},
        {"actions", OrderedJson::array()},
        {"choices", OrderedJson::array()},
        {"passive", true},
        {"isActive", true}});
}

} // namespace

TEST_CASE("the armor class is explained part by part, and the parts add up to it", "[explain][ac]") {
    CharacterDocument doc = fighter();
    auto parts = explainStat(doc, "ac", &srdItems());
    REQUIRE(parts.has_value());
    CHECK(sum(*parts) == derivedOf(doc, "ac"));
    CHECK(sum(*parts) == 12);   // 10, Dexterity +2

    REQUIRE(addItem(doc, testsupport::ids(), "chain_mail", &srdItems()).changed);
    const std::string instance = textMember(doc.entity()["inventory"]["carried"].back(), "id");
    REQUIRE(equipItem(doc, testsupport::ids(), "chain_mail", instance, &srdItems()).changed);
    parts = explainStat(doc, "ac", &srdItems());
    REQUIRE(parts.has_value());
    CHECK(sum(*parts) == 16);
    CHECK(sum(*parts) == derivedOf(doc, "ac"));
}

TEST_CASE("the speed is explained part by part, and the parts add up to it", "[explain][speed]") {
    CharacterDocument doc = fighter();
    auto parts = explainStat(doc, "speed", &srdItems());
    REQUIRE(parts.has_value());
    CHECK(sum(*parts) == 30);
    CHECK(has(*parts, "Base", 30));

    addSpeedFeature(doc, "Quick Feet", "add", 10);
    parts = explainStat(doc, "speed", &srdItems());
    REQUIRE(parts.has_value());
    CHECK(sum(*parts) == derivedOf(doc, "speed"));
    CHECK(sum(*parts) == 40);
    CHECK(has(*parts, "Quick Feet", 10));
}

TEST_CASE("a speed set outright is explained by what set it, not added to the base", "[explain][speed]") {
    CharacterDocument doc = fighter();
    addSpeedFeature(doc, "Rooted", "set", 15);
    const auto parts = explainStat(doc, "speed", &srdItems());
    REQUIRE(parts.has_value());
    CHECK(sum(*parts) == derivedOf(doc, "speed"));
    CHECK(sum(*parts) == 15);
    CHECK_FALSE(has(*parts, "Base", 30));
}

TEST_CASE("exhaustion under the 2024 rules is a line of the speed's explanation", "[explain][speed]") {
    CharacterDocument doc = fighter("dnd5e-2024");
    doc.entity()["conditionMonitor"]["exhaustion"] = 2;
    const auto parts = explainStat(doc, "speed", &srdItems());
    REQUIRE(parts.has_value());
    CHECK(sum(*parts) == derivedOf(doc, "speed"));
    CHECK(has(*parts, "Exhaustion", -10));
}
