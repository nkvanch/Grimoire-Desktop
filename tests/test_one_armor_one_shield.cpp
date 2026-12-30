// One suit of armor and one shield at a time (the phone app since 8595992; found on the desktop 2026-11-18: chain mail and plate could be worn
// together). Equipping armor or a shield takes off the one already worn there; other gear stays.
#include "tests/TestSupport.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"
#include "core/ruleset/dnd5e/rules/Simulate.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

using namespace grimoire;

namespace {

ItemCatalog catalogWithBelt() {
    ItemCatalog catalog = testsupport::srd51Items();
    catalog.setHomebrew("item", OrderedJson{{"id", "t_dragonhide_belt"},
                                            {"name", "Gauntlets of Ogre Power"},
                                            {"weight", 1},
                                            {"cost", "-"},
                                            {"properties", {"magic item"}},
                                            {"features", OrderedJson::array()}});
    return catalog;
}

CharacterDocument carrying(const ItemCatalog& catalog, const std::vector<std::string>& ids) {
    CharacterSpec s;
    s.id = "one-armor";
    s.name = "Probe";
    s.rulesetId = "dnd5e-2014";
    s.classId = "fighter";
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 15}, {"dex", 13}, {"con", 13}, {"int", 9}, {"wis", 9}, {"cha", 7}};
    s.level = 3;
    const CreationResult r = createCharacter(s, testsupport::ids(), catalog, LevelRules{});
    INFO(r.error);
    REQUIRE(r.character.has_value());
    CharacterDocument doc = *r.character;
    OrderedJson carried = OrderedJson::array();
    for (const auto& id : ids)
        carried.push_back(OrderedJson{{"id", "i-" + id}, {"itemId", id}, {"quantity", 1}, {"attuned", false}, {"features", OrderedJson::array()}});
    doc.entity()["inventory"]["carried"] = carried;
    doc.entity()["inventory"]["equipped"] = OrderedJson::array();
    return doc;
}

std::vector<std::string> idsIn(const CharacterDocument& doc, const char* where) {
    std::vector<std::string> out;
    for (const auto& i : doc.entity()["inventory"][where]) out.push_back(textMember(i, "itemId"));
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace

TEST_CASE("a second suit of armor takes the first one off", "[armor][one-armor]") {
    const ItemCatalog catalog = catalogWithBelt();
    CharacterDocument doc = carrying(catalog, {"chain_mail", "plate_mail"});
    REQUIRE(equipItem(doc, testsupport::ids(), "chain_mail", "i-chain_mail", &catalog).changed);
    const SheetResult second = equipItem(doc, testsupport::ids(), "plate_mail", "i-plate_mail", &catalog);
    REQUIRE(second.changed);
    CHECK(idsIn(doc, "equipped") == std::vector<std::string>{"plate_mail"});
    CHECK(idsIn(doc, "carried") == std::vector<std::string>{"chain_mail"});
    CHECK(second.note.find("Chain mail") != std::string::npos);   // the person is told what came off
    const auto derived = recomputeDerived(doc, &catalog);
    CHECK(derived.derived["ac"].get<int>() == 18);
}

TEST_CASE("a second shield takes the first off, and armor and a shield are worn together", "[armor][one-armor]") {
    const ItemCatalog catalog = catalogWithBelt();
    CharacterDocument doc = carrying(catalog, {"leather_armor", "shield"});
    REQUIRE(equipItem(doc, testsupport::ids(), "leather_armor", "i-leather_armor", &catalog).changed);
    REQUIRE(equipItem(doc, testsupport::ids(), "shield", "i-shield", &catalog).changed);
    CHECK(idsIn(doc, "equipped") == std::vector<std::string>{"leather_armor", "shield"});
    doc.entity()["inventory"]["carried"].push_back(
        OrderedJson{{"id", "i-shield-2"}, {"itemId", "shield"}, {"quantity", 1}, {"attuned", false}, {"features", OrderedJson::array()}});
    REQUIRE(equipItem(doc, testsupport::ids(), "shield", "i-shield-2", &catalog).changed);
    std::vector<std::string> shields;
    for (const auto& i : doc.entity()["inventory"]["equipped"])
        if (textMember(i, "itemId") == "shield") shields.push_back(textMember(i, "id"));
    CHECK(shields == std::vector<std::string>{"i-shield-2"});
    CHECK(idsIn(doc, "equipped") == std::vector<std::string>{"leather_armor", "shield"});
}

TEST_CASE("a belt named with hide is not armor and takes nothing off", "[armor][one-armor]") {
    const ItemCatalog catalog = catalogWithBelt();
    CharacterDocument doc = carrying(catalog, {"chain_mail", "t_dragonhide_belt"});
    REQUIRE(equipItem(doc, testsupport::ids(), "chain_mail", "i-chain_mail", &catalog).changed);
    const SheetResult belt = equipItem(doc, testsupport::ids(), "t_dragonhide_belt", "i-t_dragonhide_belt", &catalog);
    REQUIRE(belt.changed);
    CHECK(belt.note.empty());
    CHECK(idsIn(doc, "equipped") == std::vector<std::string>{"chain_mail", "t_dragonhide_belt"});
}

// 2026-12-30: the preview of the Goggles of Night listed nothing, and darkvision went from 60 ft to 120 ft
TEST_CASE("the equip preview names a sense, an ability score, a saving throw and an immunity", "[armor][simulate][equip-preview]") {
    const auto effectItem = [](const char* id, OrderedJson effect) {
        return OrderedJson{{"id", id},
                           {"name", id},
                           {"weight", 0},
                           {"cost", ""},
                           {"properties", OrderedJson::array()},
                           {"features", OrderedJson::array({OrderedJson{{"id", std::string(id) + "_f"},
                                                                        {"name", id},
                                                                        {"description", ""},
                                                                        {"source", {{"kind", "item"}, {"refId", id}}},
                                                                        {"level", nullptr},
                                                                        {"effects", OrderedJson::array({std::move(effect)})},
                                                                        {"actions", OrderedJson::array()},
                                                                        {"choices", OrderedJson::array()},
                                                                        {"passive", true}}})}};
    };
    const auto sense = [](const char* how) {
        OrderedJson e{{"type", "grant_sense"}, {"target", "senses"}, {"operation", "add"}, {"value", nullptr}, {"condition", nullptr}};
        e["senseType"] = "darkvision";
        e["senseRange"] = 60;
        if (std::string(how) == "extends") e["senseExtends"] = 60;
        return e;
    };
    const auto modifier = [](const char* target, const char* operation, int value) {
        return OrderedJson{{"type", "stat_modifier"}, {"target", target}, {"operation", operation}, {"value", value}, {"condition", nullptr}};
    };
    ItemCatalog catalog = catalogWithBelt();
    catalog.setHomebrew("item", effectItem("t_eyes", sense("grants")));
    catalog.setHomebrew("item", effectItem("t_goggles", sense("extends")));
    catalog.setHomebrew("item", effectItem("t_gauntlets", modifier("str", "set", 19)));
    catalog.setHomebrew("item", effectItem("t_ring", modifier("savingThrows.wis", "add", 1)));
    catalog.setHomebrew(
        "item",
        effectItem("t_amulet",
                   OrderedJson{{"type", "grant_immunity"}, {"target", "poison"}, {"operation", "immunity"}, {"value", nullptr}, {"condition", nullptr}}));
    CharacterDocument doc = carrying(catalog, {"t_eyes", "t_goggles", "t_gauntlets", "t_ring", "t_amulet"});
    const auto rowsFor = [&](const std::string& itemId) {
        const SimulationResult result =
            simulate(doc, &catalog, [&](CharacterDocument& d) { (void)equipItem(d, testsupport::ids(), itemId, "i-" + itemId, &catalog); });
        std::vector<std::string> out;
        for (const auto& row : buildEquipmentPreviewRows(result, &catalog)) out.push_back(row.label + ": " + row.before + " > " + row.after);
        return out;
    };
    const auto has = [](const std::vector<std::string>& rows, const std::string& row) { return std::count(rows.begin(), rows.end(), row) == 1; };
    CHECK(rowsFor("t_eyes") == std::vector<std::string>{"Darkvision: None > 60 ft"});
    CHECK(has(rowsFor("t_gauntlets"), "STR: 16 > 19"));
    CHECK(rowsFor("t_ring") == std::vector<std::string>{"Wis save: 0 > 1"});
    CHECK(rowsFor("t_amulet") == std::vector<std::string>{"Poison damage: None > Immunity"});
    REQUIRE(equipItem(doc, testsupport::ids(), "t_eyes", "i-t_eyes", &catalog).changed);
    CHECK(rowsFor("t_goggles") == std::vector<std::string>{"Darkvision: 60 ft > 120 ft"});
}

TEST_CASE("the equip preview says what will be taken off, and nothing of the kind when nothing is", "[armor][one-armor][simulate]") {
    const ItemCatalog catalog = catalogWithBelt();
    CharacterDocument doc = carrying(catalog, {"chain_mail", "plate_mail", "shield"});
    REQUIRE(equipItem(doc, testsupport::ids(), "chain_mail", "i-chain_mail", &catalog).changed);
    const auto takenOffIn = [&](const std::string& itemId) {
        const SimulationResult result =
            simulate(doc, &catalog, [&](CharacterDocument& d) { (void)equipItem(d, testsupport::ids(), itemId, "i-" + itemId, &catalog); });
        std::string names;
        for (const auto& row : buildEquipmentPreviewRows(result, &catalog))
            if (row.label == "Taken off") names = row.after;
        return names;
    };
    CHECK(takenOffIn("plate_mail") == "Chain mail");
    CHECK(takenOffIn("shield").empty());   // a shield goes beside the armor
}
