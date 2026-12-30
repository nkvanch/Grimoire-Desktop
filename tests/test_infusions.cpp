// The infusions a character knows and the items it puts them on (backlog 2/01, 2/02, 2/04, 2/07 and 2/13, 2026-12-28): what the phone app gives for the
// same steps, and what the desktop's windows and printed copies say. The class and the infusions are invented (tests/fixtures/synthetic/infusion-test-pack.json).
#include "tests/TestSupport.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/rules/CharacterText.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Infusions.h"
#include "core/ruleset/dnd5e/rules/WeaponMastery.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

const ItemCatalog& withInfusions() {
    static const ItemCatalog catalog = [] {
        ItemCatalog c = testsupport::srdItems();
        c.addPack(OrderedJson::parse(testsupport::readJsonFixture("synthetic/infusion-test-pack.json").dump()));
        return c;
    }();
    return catalog;
}

CharacterDocument gearwright(const std::string& fixture) { return testsupport::loadCharacter("synthetic/infusion-" + fixture + ".json"); }

void runOp(CharacterDocument& doc, const nlohmann::json& op) {
    const std::string name = op["name"].get<std::string>();
    const auto& a = op["args"];
    const std::string id = a.value("id", std::string());
    const ItemCatalog& catalog = withInfusions();
    // whether a step was taken is seen in the character that comes out
    if (name == "choose") (void)applyInfusionChoice(doc, a["choiceId"].get<std::string>(), a["ids"].get<std::vector<std::string>>(), catalog);
    else if (name == "learn") (void)learnInfusion(doc, id, &catalog);
    else if (name == "forget") (void)forgetInfusion(doc, id, &catalog);
    else if (name == "swap") (void)swapInfusion(doc, id, a["other"].get<std::string>(), &catalog);
    else if (name == "infuse") (void)infuseItem(doc, a["instanceId"].get<std::string>(), id, a.value("damageType", std::string()), &catalog);
    else if (name == "takeOff") (void)takeInfusionOff(doc, a["instanceId"].get<std::string>(), &catalog);
    else FAIL("unknown step " << name);
}

}   // namespace

TEST_CASE("infusions are learned, put on items and taken off as the phone app does", "[parity][infusions]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "infusion-operations") continue;
        INFO(c["id"].get<std::string>());
        CharacterDocument doc = testsupport::loadCharacter(c["character"].get<std::string>());
        for (const auto& op : c["operations"]) runOp(doc, op);
        nlohmann::json after = nlohmann::json::parse(doc.serialize())["entity"];
        after.erase("actionCards");
        const nlohmann::json diff = nlohmann::json::diff(c["expected"]["entity"], after);
        INFO("differences (expected -> native): " << diff.dump(1).substr(0, 4000));
        // a step that is refused leaves the character as it was, without the worked-out numbers of the phone's export
        CHECK(diff.empty());
        ++checked;
    }
    CHECK(checked == 18);
}

TEST_CASE("the pick of infusions offers those of the class's level that are not known", "[infusions][choices]") {
    CharacterDocument doc = gearwright("choose");
    const OrderedJson pending = describePendingChoices(doc, withInfusions());
    REQUIRE(pending.size() == 1);
    CHECK(textMember(pending[0], "mode") == "infusion");
    std::vector<std::string> ids;
    for (const auto& o : pending[0]["options"]) ids.push_back(textMember(o, "id"));
    CHECK(ids == std::vector<std::string>{"keen_edge", "plated_seams", "told_only"});
    CHECK(textMember(pending[0]["options"][0], "description") == "Keen Edge, in words.");
    CHECK(textMember(pending[0]["options"][0], "detail") == "Level 2 · weapon");

    CHECK_FALSE(applyInfusionChoice(doc, "ch_infusions", {"keen_edge"}, withInfusions()).done);   // two are asked for
    CHECK_FALSE(applyInfusionChoice(doc, "ch_infusions", {"keen_edge", "keen_edge"}, withInfusions()).done);   // each once
    CHECK_FALSE(applyInfusionChoice(doc, "ch_infusions", {"keen_edge", "high_craft"}, withInfusions()).done);   // of a level not reached
    CHECK(doc.entity()["knownInfusionIds"].empty());
}

TEST_CASE("the kind of item an infusion says it goes on is read as the phone app reads it", "[parity][infusions]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "infusion-fits") continue;
        for (const auto& row : c["expected"])
            for (const auto& item : row["items"]) {
                const std::string id = item["id"].get<std::string>(), itemType = row["itemType"].get<std::string>();
                const OrderedJson* definition = withInfusions().find(id);
                INFO(id << " for \"" << itemType << "\"");
                REQUIRE(definition);
                CHECK(infusionFits(itemType, definition) == item["fits"].get<bool>());
                ++checked;
            }
    }
    CHECK(checked == 110);
    CHECK_FALSE(infusionFits("weapon", nullptr));   // an item no installed pack knows
}

TEST_CASE("a refused infusion says why", "[infusions][sheet]") {
    CharacterDocument doc = gearwright("no-more-than-two");
    const ItemCatalog* catalog = &withInfusions();
    REQUIRE(infuseItem(doc, "i-a", "keen_edge", "", catalog).changed);
    CHECK(infuseItem(doc, "i-b", "keen_edge", "", catalog).note == "Keen Edge is on your Longsword. Take it off there first.");
    REQUIRE(infuseItem(doc, "i-b", "told_only", "", catalog).changed);
    CHECK(infuseItem(doc, "i-spare", "plated_seams", "", catalog).note == "2 items are infused, which is all you can have at once. Take one off first.");
    CharacterDocument lining = gearwright("asks-for-the-type");
    CHECK(infuseItem(lining, "i-chain", "warded_lining", "", catalog).note == "Pick the damage type Warded Lining guards against.");
}

TEST_CASE("the known infusions say what they do and where they are", "[infusions][sheet]") {
    CharacterDocument doc = gearwright("no-more-than-two");
    REQUIRE(infuseItem(doc, "i-b", "keen_edge", "", &withInfusions()).changed);
    const auto known = knownInfusions(doc.entity(), &withInfusions());
    REQUIRE(known.size() == 3);
    CHECK(known[0].name == "Keen Edge");
    CHECK(known[0].applied);
    CHECK(known[0].instanceId == "i-b");
    CHECK(known[0].itemId == "longsword");
    CHECK(known[1].name == "Told Only");
    CHECK_FALSE(known[1].applied);   // played from its text
    CHECK(known[1].instanceId.empty());
    // its pack is not installed: known by its id, nothing else to say
    const auto bare = knownInfusions(doc.entity(), &testsupport::srdItems());
    REQUIRE(bare.size() == 3);
    CHECK(bare[0].name == "keen_edge");
}

TEST_CASE("the text and the printed sheet name the infusions, every picked option and the mastered weapons", "[infusions][text]") {
    CharacterDocument doc = gearwright("no-more-than-two");
    OrderedJson& e = doc.entity();
    REQUIRE(infuseItem(doc, "i-b", "keen_edge", "", &withInfusions()).changed);
    auto feature = [](const std::string& id, const std::string& name) {
        return OrderedJson{
            {"id", id},         {"name", name},     {"description", name + " text."},  {"source", OrderedJson{{"kind", "class"}, {"refId", "x"}}},
            {"passive", false}, {"isActive", true}, {"effects", OrderedJson::array()}, {"activation", OrderedJson{{"actionType", "action"}}}};
    };
    e["features"].push_back(feature("swift_cut", "Swift Cut"));   // picked, though it is played from its card
    e["features"].push_back(feature("far_reach::fire_bolt", "Far Reach (Fire Bolt)"));
    e["features"].push_back(feature("war_cry", "War Cry"));   // of the class: played from its card, not printed
    auto option = [&](const std::string& id, const std::string& featureId) {
        return OrderedJson{{"id", id}, {"label", id}, {"value", OrderedJson{{"id", featureId}}}};
    };
    e["choices"].push_back(
        OrderedJson{{"id", "ch_moves"},
                    {"resolved", true},
                    {"selections", OrderedJson::array({"o_swift", "o_reach::fire_bolt"})},
                    {"definition",
                     OrderedJson{{"id", "moves"},
                                 {"kind", "feature_pool"},
                                 {"count", 2},
                                 {"pool", OrderedJson::array({option("o_swift", "swift_cut"), option("o_reach", "far_reach"), option("o_cry", "war_cry")})}}}});

    const std::string text = characterText(doc, withInfusions());
    CHECK(text.find("Infusion: Keen Edge (on Longsword)") != std::string::npos);
    CHECK(text.find("Infusion: Told Only") != std::string::npos);
    CHECK(text.find("Swift Cut") != std::string::npos);
    CHECK(text.find("Far Reach (Fire Bolt)") != std::string::npos);
    CHECK(text.find("War Cry") == std::string::npos);
    std::vector<std::string> names;
    const OrderedJson sheet = characterSheetModel(doc, withInfusions());
    for (const auto& f : sheet["features"]) names.push_back(textMember(f, "name"));
    CHECK(names == std::vector<std::string>{"Swift Cut", "Far Reach (Fire Bolt)", "Infusion: Keen Edge (on Longsword)", "Infusion: Told Only",
                                            "Infusion: Plated Seams"});
}

TEST_CASE("a 2024 fighter's printed sheet names the mastered weapons with their mastery", "[text][mastery]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e24-fighter_2024-L8.json");
    setWeaponMasteryPicks(doc, {"longsword", "greataxe"}, &testsupport::srdItems());
    REQUIRE(masteredWeaponIds(doc, &testsupport::srdItems()).size() == 2);
    const std::string text = characterText(doc, testsupport::srdItems());
    CHECK(text.find("Mastered weapons. Longsword (Sap: ") != std::string::npos);
    CHECK(text.find("Greataxe (Cleave: ") != std::string::npos);
}
