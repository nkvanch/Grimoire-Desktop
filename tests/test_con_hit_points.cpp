// Maximum hit points follow the character's Constitution modifier, whatever changed it (found 2026-11-15: only an improvement or a feat moved them, so an
// item, a condition or a granted feature that changed Constitution left them stale). As the phone app (pipeline.ts followConModifier, HPBlock.conModApplied).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/HitPointPlaceholder.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"
#include "core/ruleset/dnd5e/rules/WildShape.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

using testsupport::maxHp;

using namespace grimoire;

namespace {

// the SRD 5.1 content and an amulet that makes Constitution 19 (the SRD packs carry no Amulet of Health)
const ItemCatalog& catalog() {
    static const ItemCatalog c = [] {
        ItemCatalog cat;
        cat.addPack(OrderedJson::parse(testsupport::readFixture("packs/grimoire.srd.5.1.json")));
        cat.setHomebrew("item",
                        OrderedJson::parse(R"({"id":"test_con_amulet","name":"Amulet of Sturdiness","weight":1,"cost":"1 gp","properties":["wondrous item"],
            "features":[{"id":"test_con_amulet_f","name":"Amulet of Sturdiness","description":"Your Constitution is 19.","source":{"kind":"item","refId":"test_con_amulet"},
            "level":null,"effects":[{"type":"stat_modifier","target":"con","operation":"set","value":19}],"actions":[],"choices":[],"passive":true}]})"));
        return cat;
    }();
    return c;
}

CharacterDocument made(const std::string& classId, int level, int con) {
    CharacterSpec s;
    s.id = classId + "-" + std::to_string(level);
    s.name = "Probe";
    s.rulesetId = "dnd5e-2014";
    s.classId = classId;
    s.raceId = "dwarf";   // +2 CON; no subrace needed
    s.backgroundId = "acolyte";
    s.stats = {{"str", 12}, {"dex", 12}, {"con", con}, {"int", 10}, {"wis", 14}, {"cha", 8}};
    s.level = level;
    const CreationResult r = createCharacter(s, testsupport::ids(), catalog(), LevelRules{});
    INFO(r.error);
    REQUIRE(r.character.has_value());
    return *r.character;
}

int curHp(const CharacterDocument& d) { return d.entity()["resources"]["hp"]["current"].get<int>(); }

std::string carriedInstance(const CharacterDocument& d, const std::string& itemId) {
    for (const auto& it : d.entity()["inventory"]["carried"])
        if (it.value("itemId", std::string()) == itemId) return it.value("id", std::string());
    return {};
}

} // namespace

TEST_CASE("an item that changes Constitution moves max hit points by the modifier change times the level, and back when taken off", "[hp][con]") {
    CharacterDocument doc = made("fighter", 5, 12);   // CON 14 with the dwarf's +2: modifier +2
    reconcileEntity(doc, &catalog());
    const int before = maxHp(doc);
    REQUIRE(addItem(doc, testsupport::ids(), "test_con_amulet", &catalog()).changed);
    const std::string inst = carriedInstance(doc, "test_con_amulet");
    REQUIRE(equipItem(doc, testsupport::ids(), "test_con_amulet", inst, &catalog()).changed);
    reconcileEntity(doc, &catalog());
    CHECK(maxHp(doc) == before + (4 - 2) * 5);   // CON 19: +4
    CHECK(curHp(doc) == maxHp(doc));
    REQUIRE(unequipItem(doc, "test_con_amulet", inst, &catalog()).changed);
    reconcileEntity(doc, &catalog());
    CHECK(maxHp(doc) == before);
    reconcileEntity(doc, &catalog());
    CHECK(maxHp(doc) == before);   // asking again changes nothing
}

TEST_CASE("a character saved before the rule, already wearing the item, is put right at its next change", "[hp][con]") {
    CharacterDocument doc = made("fighter", 5, 12);
    REQUIRE(addItem(doc, testsupport::ids(), "test_con_amulet", &catalog()).changed);
    REQUIRE(equipItem(doc, testsupport::ids(), "test_con_amulet", carriedInstance(doc, "test_con_amulet"), &catalog()).changed);
    doc.entity()["resources"]["hp"].erase("conModApplied");   // as an old save: the maximum never counted the amulet
    const int stale = maxHp(doc);
    followConModifier(doc, &catalog());
    CHECK(maxHp(doc) == stale + (4 - 2) * 5);
}

TEST_CASE("an improvement to Constitution moves max hit points once, not twice", "[hp][con]") {
    CharacterDocument doc = made("fighter", 4, 13);   // CON 15: +2
    reconcileEntity(doc, &catalog());
    const int before = maxHp(doc);
    std::string asi;
    for (const auto& row : describePendingChoices(doc, catalog()))
        if (row.value("kind", std::string()) == "asi") asi = row["id"].get<std::string>();
    REQUIRE_FALSE(asi.empty());
    REQUIRE(applyAsi(doc, asi, {{"con", 2}}, 20, catalog()).done);   // CON 17: +3
    CHECK(maxHp(doc) == before + 4);
}

TEST_CASE("a Wild Shape beast's Constitution leaves the druid's max hit points alone", "[hp][con]") {
    CharacterDocument doc = made("druid", 2, 12);   // CON 14: +2
    reconcileEntity(doc, &catalog());
    const int before = maxHp(doc);
    REQUIRE(startWildShape(doc, "wolf", &catalog()));   // a wolf's CON is 12
    reconcileEntity(doc, &catalog());
    CHECK(maxHp(doc) == before);
}

TEST_CASE("a level taken, or the hit points recounted, in a beast form counts the druid's own Constitution", "[hp][con]") {
    CharacterDocument plain = made("druid", 4, 14);   // CON 16 with the dwarf's two: +3. A wolf's is 12: +1
    reconcileEntity(plain, &catalog());
    CharacterDocument shaped = plain;
    REQUIRE(startWildShape(shaped, "wolf", &catalog()));
    reconcileEntity(shaped, &catalog());

    // the recount: what the levels give is the same in the form as out of it, and recounting changes nothing
    const HitPointCheck asDruid = checkHitPoints(plain, catalog(), LevelRules{});
    const HitPointCheck asWolf = checkHitPoints(shaped, catalog(), LevelRules{});
    REQUIRE(asDruid.known);
    CHECK(asWolf.fromLevels == asDruid.fromLevels);
    const int before = maxHp(shaped);
    recalculateHitPoints(shaped, catalog(), LevelRules{});
    CHECK(maxHp(shaped) == before);

    // the level: the same hit points whether it is taken in the form or not
    REQUIRE(levelUpClass(plain, testsupport::ids(), "druid", catalog(), LevelRules{}, std::nullopt).done);
    REQUIRE(levelUpClass(shaped, testsupport::ids(), "druid", catalog(), LevelRules{}, std::nullopt).done);
    CHECK(maxHp(shaped) == maxHp(plain));
}
