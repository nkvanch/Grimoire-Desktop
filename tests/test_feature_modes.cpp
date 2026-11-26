// Modes: a feature (a character's or an item's) works in one of several named ways, switched on the sheet; the active mode's effects apply on top of
// the feature's own, the first until another is chosen (the phone app since 1172904, featureModes.test.ts; found 2026-11-15: the desktop kept the
// data but applied none of it, so a character made on the phone with a mode switched read differently here).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/FeatureModes.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace grimoire;

namespace {

const OrderedJson& belt() {
    static const OrderedJson b =
        OrderedJson::parse(R"({"id":"test_twisted_belt","name":"Belt of the Twisted Giant","weight":1,"cost":"-","properties":["wondrous item"],
      "features":[{"id":"tb_f","name":"Belt of the Twisted Giant","description":"","source":{"kind":"item","refId":"test_twisted_belt"},"level":null,
        "effects":[],"actions":[],"choices":[],"passive":true,
        "modes":[{"id":"worn","name":"Worn","effects":[{"type":"stat_modifier","target":"str","operation":"set","value":21}]},
                 {"id":"twisted","name":"Twisted","effects":[{"type":"stat_modifier","target":"str","operation":"set","value":4}]}]}]})");
    return b;
}

const ItemCatalog& catalog() {
    static const ItemCatalog c = [] {
        ItemCatalog cat;
        cat.addPack(OrderedJson::parse(testsupport::readFixture("packs/grimoire.srd.5.1.json")));
        cat.setHomebrew("item", belt());
        return cat;
    }();
    return c;
}

CharacterDocument fighter() {
    CharacterSpec s;
    s.id = "m";
    s.name = "M";
    s.rulesetId = "dnd5e-2014";
    s.classId = "fighter";
    s.raceId = "dwarf";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 12}, {"dex", 12}, {"con", 12}, {"int", 10}, {"wis", 10}, {"cha", 8}};
    s.level = 1;
    CreationResult r = createCharacter(s, testsupport::ids(), catalog(), LevelRules{});
    REQUIRE(r.character.has_value());
    return std::move(*r.character);
}

int score(const CharacterDocument& d, const char* ability) { return recomputeDerived(d, &catalog()).abilityScores[ability].get<int>(); }

std::string wearBelt(CharacterDocument& d) {
    REQUIRE(addItem(d, testsupport::ids(), "test_twisted_belt", &catalog()).changed);
    std::string inst;
    for (const auto& it : d.entity()["inventory"]["carried"])
        if (it.value("itemId", std::string()) == "test_twisted_belt") inst = it.value("id", std::string());
    REQUIRE(equipItem(d, testsupport::ids(), "test_twisted_belt", inst, &catalog()).changed);
    return inst;
}

} // namespace

TEST_CASE("an item's first mode is in force until another is chosen, and each switch changes the numbers", "[modes]") {
    CharacterDocument d = fighter();
    const std::string inst = wearBelt(d);
    const OrderedJson& feature = belt()["features"][0];
    const std::string key = modeKey("tb_f", inst);
    CHECK(activeModeId(feature, d.entity(), key) == "worn");
    CHECK(score(d, "str") == 21);

    REQUIRE(setFeatureMode(d.entity(), feature, key, "twisted"));
    CHECK(d.entity()["featureModes"][key] == "twisted");
    CHECK(score(d, "str") == 4);

    CHECK_FALSE(setFeatureMode(d.entity(), feature, key, "twisted"));   // already the one in force
    CHECK_FALSE(setFeatureMode(d.entity(), feature, key, "inverted"));  // not one of its modes
    REQUIRE(setFeatureMode(d.entity(), feature, key, "worn"));
    CHECK(score(d, "str") == 21);
}

TEST_CASE("a character's own feature with modes adds its active mode's effects to its own", "[modes]") {
    CharacterDocument d = fighter();
    const int con = score(d, "con");
    OrderedJson stance = OrderedJson::parse(R"({"id":"stone_stance","name":"Stone Stance","description":"","source":{"kind":"custom","refId":"stone_stance"},
        "level":1,"isActive":true,"passive":true,"actions":[],"choices":[],
        "effects":[{"type":"stat_modifier","target":"wis","operation":"add","value":1}],
        "modes":[{"id":"rooted","name":"Rooted","effects":[{"type":"stat_modifier","target":"con","operation":"add","value":2}]},
                 {"id":"loose","name":"Loose","effects":[]}]})");
    const int wis = score(d, "wis");
    d.entity()["features"].push_back(stance);
    CHECK(score(d, "con") == con + 2);   // the first mode
    CHECK(score(d, "wis") == wis + 1);   // and the feature's own effect
    REQUIRE(setFeatureMode(d.entity(), stance, modeKey("stone_stance"), "loose"));
    CHECK(score(d, "con") == con);
    CHECK(score(d, "wis") == wis + 1);
}
