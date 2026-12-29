// Worn armor changes AC even when its data carries no AC effect of its own (the phone app since ef03a9c, 83b8500 and 74c0bfb; found on the
// desktop 2026-11-18: an armor that only says "heavy armor, ac 18", and the SRD 5.2.1 magic armors and shields, added nothing when worn).
#include "tests/TestSupport.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

using namespace grimoire;

namespace {

using testsupport::srd51Items;

OrderedJson item(const std::string& id, const std::string& name, const std::vector<std::string>& properties, const std::string& description = {},
                 const OrderedJson& effects = OrderedJson::array()) {
    return OrderedJson{{"id", id},
                       {"name", name},
                       {"weight", 0},
                       {"cost", "-"},
                       {"properties", properties},
                       {"features", OrderedJson::array({OrderedJson{{"id", id + "_desc"},
                                                                    {"name", name},
                                                                    {"description", description},
                                                                    {"source", {{"kind", "item"}, {"refId", id}}},
                                                                    {"level", nullptr},
                                                                    {"effects", effects},
                                                                    {"actions", OrderedJson::array()},
                                                                    {"choices", OrderedJson::array()},
                                                                    {"passive", true}}})}};
}

// the AC of a 3rd-level SRD 5.1 fighter with DEX 14 (+2) wearing exactly these: a heavy armor ignores the Dexterity, a medium one takes up to 2
int acWearing(const std::vector<OrderedJson>& items, bool attuned = true) {
    ItemCatalog catalog = srd51Items();
    for (const auto& i : items) catalog.setHomebrew("item", i);
    CharacterSpec s;
    s.id = "armor-probe";
    s.name = "Probe";
    s.rulesetId = "dnd5e-2014";
    s.classId = "fighter";
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 15}, {"dex", 13}, {"con", 13}, {"int", 9}, {"wis", 9}, {"cha", 7}};   // DEX 14 with the human's +1
    s.level = 3;
    const CreationResult r = createCharacter(s, testsupport::ids(), catalog, LevelRules{});
    INFO(r.error);
    REQUIRE(r.character.has_value());
    CharacterDocument doc = *r.character;
    OrderedJson worn = OrderedJson::array();
    for (const auto& i : items)
        worn.push_back(OrderedJson{
            {"id", "inst-" + i["id"].get<std::string>()}, {"itemId", i["id"]}, {"quantity", 1}, {"attuned", attuned}, {"features", OrderedJson::array()}});
    doc.entity()["inventory"]["carried"] = OrderedJson::array();
    doc.entity()["inventory"]["equipped"] = worn;
    const auto derived = recomputeDerived(doc, &catalog);
    return derived.derived["ac"].get<int>();
}

} // namespace

TEST_CASE("an armor that only states its armor class gives it", "[armor][stated-ac]") {
    CHECK(acWearing({}) == 12);
    CHECK(acWearing({item("t_plate_armor", "Plate Armor", {"heavy armor", "ac 18"})}) == 18);
}

TEST_CASE("an armor known only by its name takes its base armor's class, and a stated one is read as stated", "[armor][stated-ac]") {
    CHECK(acWearing({item("t_gleaming_plate", "Gleaming Plate Armor", {})}) == 18);
    CHECK(acWearing({item("t_half", "Test Half Plate", {"medium armor", "ac 15 + dexterity modifier (max 2)"})}) == 15 + 2);
    CHECK(acWearing({item("t_scale", "Dragon Scale Mail", {"magic item", "very rare"})}) == 14 + 1 + 2);   // scale mail, its +1, Dexterity
}

TEST_CASE("a magic bonus in an armor's name or text is added", "[armor][stated-ac]") {
    CHECK(acWearing({item("t_dwarven", "Dwarven Plate", {"magic item", "armor"}, "While wearing this armor, you gain a +2 bonus to Armor Class.")}) == 20);
    CHECK(acWearing({item("t_plate1", "Mithral Plate +1", {})}) == 19);
}

TEST_CASE("the base armor can come from the Armor heading of the text, and Any means the player picks it, so nothing is guessed", "[armor][stated-ac]") {
    CHECK(acWearing({item("t_heading", "Armor of Something", {"armor"}, "Armor (Plate Armor), Legendary. Shiny.")}) == 18);
    CHECK_FALSE(statedArmorAc(item("t_any", "Demon Armor", {"armor"}, "Armor (Any Light, Medium, or Heavy), Very Rare. You gain a +1 bonus to Armor Class."))
                    .has_value());
}

TEST_CASE("a shield with no armor class effect adds 2 on top of the armor", "[armor][stated-ac]") {
    CHECK(acWearing({item("t_plate_armor", "Plate Armor", {"heavy armor", "ac 18"}), item("t_shield", "Oak Shield", {"shield"})}) == 20);
}

TEST_CASE("an armor that carries its own armor class effect is left to it, and what is not armor gives nothing", "[armor][stated-ac]") {
    const OrderedJson own =
        item("t_own", "Odd Plate", {"heavy armor", "ac 18"}, "",
             OrderedJson::array({OrderedJson{{"type", "base_ac_formula"}, {"target", "ac"}, {"operation", "set"}, {"value", 17}, {"condition", nullptr}}}));
    CHECK(acWearing({own}) == 17);
    CHECK_FALSE(statedArmorAc(own).has_value());
    CHECK_FALSE(statedArmorAc(item("t_rope", "Rope", {})).has_value());
}

TEST_CASE("a tool or a belt is never taken for armor, and a bonus that counts only sometimes is not added", "[armor][stated-ac]") {
    CHECK_FALSE(statedArmorAc(item("t_tools", "Leatherworker's Tools", {"tool"})).has_value());
    CHECK_FALSE(statedArmorAc(item("t_belt", "Snakeskin Belt +1", {"magic item", "uncommon"})).has_value());
    CHECK(armorWeightOf(itemEntryOf(item("t_hide_belt", "Gauntlets of Ogre Power", {"magic item"}))) == ArmorWeight::None);
    CHECK(armorWeightOf(itemEntryOf(item("t_hide", "Hide Armor", {}))) == ArmorWeight::Medium);
    const auto arrows =
        statedArmorAc(item("t_arrows", "Arrow-Catching Shield", {"shield"}, "You gain a +2 bonus to AC against ranged attacks while you wield this shield."));
    REQUIRE(arrows.has_value());
    CHECK(intMember(*arrows, "value") == 2);
}

TEST_CASE("magic armor or a shield nobody is attuned to still counts as a plain one", "[armor][stated-ac][attunement]") {
    const OrderedJson plate =
        item("t_ward_plate", "Plate Armor of Wards +1", {"heavy armor", "ac 18", "requires attunement"}, "",
             OrderedJson::array({OrderedJson{{"type", "base_ac_formula"}, {"target", "ac"}, {"operation", "set"}, {"value", 20}, {"condition", nullptr}}}));
    CHECK(acWearing({plate}, true) == 20);
    CHECK(acWearing({plate}, false) == 18);
    const OrderedJson shield = item("t_ward_shield", "Shield of Wards +2", {"shield", "requires attunement"});
    CHECK(acWearing({shield}, true) == 12 + 4);
    CHECK(acWearing({shield}, false) == 12 + 2);
    CHECK(acWearing({item("t_ward_ring", "Ring of Wards", {"ring", "requires attunement"})}, false) == 12);
}

TEST_CASE("the shipped magic armors and shields that state no armor class now give one", "[armor][stated-ac]") {
    const ItemCatalog& all = testsupport::srdItems();
    for (const char* id : {"dwarven_plate", "plate_armor_of_etherealness_2024", "glamoured_studded_leather", "sentinel_shield_2024"}) {
        INFO(id);
        const OrderedJson* def = all.find(id);
        REQUIRE(def != nullptr);
        CHECK(statedArmorAc(*def).has_value());
    }
}
