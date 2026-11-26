// CRE-10: what the equipment step lets a person do besides take the class's options as they stand: give a choice up and take it back, take extra gear on
// top of what the class gives, and make a simple custom item. The phone app's equipment step has all three.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument fighter() {
    CharacterSpec s;
    s.id = "extras";
    s.name = "Extras";
    s.rulesetId = "dnd5e-2014";
    s.classId = "fighter";
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 15}, {"dex", 14}, {"con", 13}, {"int", 12}, {"wis", 10}, {"cha", 8}};
    s.level = 1;
    CreationResult made = createCharacter(s, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    return std::move(*made.character);
}

// the ids of the equipment choices waiting, in order
std::vector<std::string> waitingEquipment(const CharacterDocument& doc) {
    std::vector<std::string> ids;
    for (const auto& c : describePendingChoices(doc, srdItems()))
        if (c.value("kind", std::string()) == "equipment") ids.push_back(c.value("id", std::string()));
    return ids;
}

int carriedCount(const CharacterDocument& doc, const std::string& itemId) {
    int n = 0;
    for (const char* list : {"carried", "equipped"})
        for (const auto& row : doc.entity()["inventory"][list])
            if (row.value("itemId", std::string()) == itemId) n += row.value("quantity", 1);
    return n;
}

int rowsOf(const CharacterDocument& doc, const std::string& itemId) {
    int n = 0;
    for (const char* list : {"carried", "equipped"})
        for (const auto& row : doc.entity()["inventory"][list])
            if (row.value("itemId", std::string()) == itemId) ++n;
    return n;
}

// the first option of a choice that gives a fixed item, and the item
struct Pick {
    std::string option;
    std::string item;
};
Pick fixedOption(const CharacterDocument& doc, const std::string& choiceId) {
    for (const auto& c : describePendingChoices(doc, srdItems())) {
        if (c.value("id", std::string()) != choiceId) continue;
        for (const auto& o : c["options"]) return {o.value("id", std::string()), o.value("label", std::string())};
    }
    return {};
}

} // namespace

TEST_CASE("an equipment choice can be given up, and it counts as made with nothing granted", "[equipment][cre-10]") {
    CharacterDocument doc = fighter();
    const std::vector<std::string> before = waitingEquipment(doc);
    REQUIRE(before.size() >= 2);
    const int itemsBefore = static_cast<int>(doc.entity()["inventory"]["carried"].size());

    const ChoiceResult r = skipEquipmentChoice(doc, before[0], srdItems());
    CHECK(r.done);
    const std::vector<std::string> after = waitingEquipment(doc);
    CHECK(after.size() == before.size() - 1);
    CHECK(std::find(after.begin(), after.end(), before[0]) == after.end());
    CHECK(doc.entity()["inventory"]["carried"].size() == static_cast<size_t>(itemsBefore));   // nothing was given

    // it is not a choice that can be given up twice, and not one that was already made
    CHECK_FALSE(skipEquipmentChoice(doc, before[0], srdItems()).done);
    CHECK_FALSE(skipEquipmentChoice(doc, "no-such-choice", srdItems()).done);
}

TEST_CASE("only an equipment choice can be given up", "[equipment][cre-10]") {
    CharacterDocument doc = fighter();
    std::string skills;
    for (const auto& c : describePendingChoices(doc, srdItems()))
        if (c.value("kind", std::string()) == "skill") skills = c.value("id", std::string());
    REQUIRE_FALSE(skills.empty());
    CHECK_FALSE(skipEquipmentChoice(doc, skills, srdItems()).done);
    CHECK_FALSE(reopenEquipmentChoice(doc, skills, srdItems()).done);
}

TEST_CASE("a choice that was made can be reopened: what it gave goes, and it waits again", "[equipment][cre-10]") {
    CharacterDocument doc = fighter();
    const std::string choice = waitingEquipment(doc)[0];
    const Pick first = fixedOption(doc, choice);
    REQUIRE_FALSE(first.option.empty());
    const int rowsBefore = static_cast<int>(doc.entity()["inventory"]["carried"].size());
    REQUIRE(resolveChoice(doc, testsupport::ids(), choice, {first.option}, srdItems()).done);
    CHECK(doc.entity()["inventory"]["carried"].size() > static_cast<size_t>(rowsBefore));   // it gave something

    const std::vector<std::string> waiting = waitingEquipment(doc);
    CHECK(std::find(waiting.begin(), waiting.end(), choice) == waiting.end());

    const ChoiceResult r = reopenEquipmentChoice(doc, choice, srdItems());
    CHECK(r.done);
    // what it gave is gone, and it is waiting again
    CHECK(doc.entity()["inventory"]["carried"].size() == static_cast<size_t>(rowsBefore));
    const std::vector<std::string> again = waitingEquipment(doc);
    CHECK(std::find(again.begin(), again.end(), choice) != again.end());
    // and the other option can be taken now
    CHECK(resolveChoice(doc, testsupport::ids(), choice, {fixedOption(doc, choice).option}, srdItems()).done);
}

TEST_CASE("a choice that was given up can be reopened too, and one that is waiting cannot", "[equipment][cre-10]") {
    CharacterDocument doc = fighter();
    const std::string choice = waitingEquipment(doc)[0];
    CHECK_FALSE(reopenEquipmentChoice(doc, choice, srdItems()).done);   // still waiting: nothing to take back
    REQUIRE(skipEquipmentChoice(doc, choice, srdItems()).done);
    CHECK(reopenEquipmentChoice(doc, choice, srdItems()).done);
    const std::vector<std::string> waiting = waitingEquipment(doc);
    CHECK(std::find(waiting.begin(), waiting.end(), choice) != waiting.end());
}

TEST_CASE("reopening takes away exactly what the choice gave, wherever the item has gone", "[equipment][cre-10]") {
    CharacterDocument doc = fighter();
    const std::string choice = waitingEquipment(doc)[0];
    const Pick pick = fixedOption(doc, choice);
    REQUIRE(resolveChoice(doc, testsupport::ids(), choice, {pick.option}, srdItems()).done);
    // the person equips what they were given, then reopens the choice
    OrderedJson& inv = doc.entity()["inventory"];
    REQUIRE_FALSE(inv["carried"].empty());
    const OrderedJson given = inv["carried"].back();
    inv["equipped"].push_back(given);
    inv["carried"].erase(inv["carried"].size() - 1);
    const std::string itemId = given.value("itemId", std::string());
    const int copies = carriedCount(doc, itemId);
    REQUIRE(reopenEquipmentChoice(doc, choice, srdItems()).done);
    CHECK(carriedCount(doc, itemId) == copies - given.value("quantity", 1));
}

TEST_CASE("reopening gives the gold a choice granted back, and not below nothing", "[equipment][cre-10]") {
    CharacterDocument doc = fighter();
    const std::string choice = waitingEquipment(doc)[0];
    REQUIRE(skipEquipmentChoice(doc, choice, srdItems()).done);
    // as a resolved choice that took gold instead of gear would be left: the gold is in the purse and the choice remembers how much
    OrderedJson& entity = doc.entity();
    for (auto& c : entity["choices"]) {
        if (c.value("id", std::string()) != choice) continue;
        c["grantedGold"] = 100;
        c.erase("skipped");
    }
    entity["inventory"]["currency"]["gp"] = 130;
    REQUIRE(reopenEquipmentChoice(doc, choice, srdItems()).done);
    CHECK(doc.entity()["inventory"]["currency"]["gp"] == 30);

    // spent in the meantime: it does not go negative
    REQUIRE(skipEquipmentChoice(doc, choice, srdItems()).done);
    OrderedJson& again = doc.entity();
    for (auto& c : again["choices"]) {
        if (c.value("id", std::string()) == choice) c["grantedGold"] = 100;
    }
    again["inventory"]["currency"]["gp"] = 40;
    REQUIRE(reopenEquipmentChoice(doc, choice, srdItems()).done);
    CHECK(doc.entity()["inventory"]["currency"]["gp"] == 0);
}

TEST_CASE("every equipment choice still waiting can be given up at once", "[equipment][cre-10]") {
    CharacterDocument doc = fighter();
    REQUIRE_FALSE(waitingEquipment(doc).empty());
    const ChoiceResult r = skipRemainingEquipment(doc, srdItems());
    CHECK(r.done);
    CHECK(waitingEquipment(doc).empty());
    // the other kinds of choice are left waiting
    bool skillsWaiting = false;
    for (const auto& c : describePendingChoices(doc, srdItems())) skillsWaiting = skillsWaiting || c.value("kind", std::string()) == "skill";
    CHECK(skillsWaiting);
    // with nothing waiting it is a no-op that says so
    CHECK_FALSE(skipRemainingEquipment(doc, srdItems()).done);
}

// ── additional equipment ───────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("extra gear is its own row, never stacked into what the class gave", "[equipment][cre-10]") {
    CharacterDocument doc = fighter();
    // a dagger the class might also give: take it from the class first, then as extra gear
    const std::string dagger = "dagger";
    REQUIRE(srdItems().find(dagger) != nullptr);
    REQUIRE(addItem(doc, testsupport::ids(), dagger, &srdItems()).changed);   // as a class would
    const int classRows = rowsOf(doc, dagger);
    const int classCopies = carriedCount(doc, dagger);

    const SheetResult added = addAdditionalItem(doc, testsupport::ids(), dagger, &srdItems());
    CHECK(added.changed);
    CHECK(rowsOf(doc, dagger) == classRows + 1);               // its own row
    CHECK(carriedCount(doc, dagger) == classCopies + 1);

    const auto extras = additionalItems(doc.entity());
    REQUIRE(extras.size() == 1);
    CHECK(extras[0].itemId == dagger);
    CHECK_FALSE(extras[0].instanceId.empty());

    // the same extra twice is refused, as the phone does ("already added")
    const SheetResult again = addAdditionalItem(doc, testsupport::ids(), dagger, &srdItems());
    CHECK_FALSE(again.changed);
    CHECK(again.note.find("already") != std::string::npos);
    CHECK(rowsOf(doc, dagger) == classRows + 1);

    // an item the catalog does not know is refused
    CHECK_FALSE(addAdditionalItem(doc, testsupport::ids(), "not-an-item", &srdItems()).changed);
}

TEST_CASE("extra gear is taken back by its row, and only extra gear is", "[equipment][cre-10]") {
    CharacterDocument doc = fighter();
    REQUIRE(addItem(doc, testsupport::ids(), "torch", &srdItems()).changed);   // not an extra: it came some other way
    const std::string other = doc.entity()["inventory"]["carried"].back().value("id", std::string());
    REQUIRE(addAdditionalItem(doc, testsupport::ids(), "dagger", &srdItems()).changed);
    const auto extras = additionalItems(doc.entity());
    REQUIRE(extras.size() == 1);

    CHECK_FALSE(removeAdditionalItem(doc, other, &srdItems()).changed);          // not extra gear
    CHECK(removeAdditionalItem(doc, extras[0].instanceId, &srdItems()).changed);
    CHECK(additionalItems(doc.entity()).empty());
    CHECK_FALSE(removeAdditionalItem(doc, extras[0].instanceId, &srdItems()).changed);   // already gone
    CHECK(carriedCount(doc, "torch") >= 1);                   // what was not extra is untouched
}

// ── a simple custom item ───────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a simple custom item is a name, some properties and a description", "[equipment][cre-10]") {
    const OrderedJson item = simpleCustomItem("Grandfather's Pocket Watch", " Fine, Heirloom ,", "It stopped the day he died.", 1700000000000LL);
    CHECK(item["name"] == "Grandfather's Pocket Watch");
    CHECK(item["id"].get<std::string>().rfind("hb_grandfather_s_pocket_watch_", 0) == 0);
    CHECK(item["weight"] == 0);
    CHECK(item["cost"] == "\xE2\x80\x94");   // an em dash: it has no price
    REQUIRE(item["properties"].size() == 2);
    CHECK(item["properties"][0] == "fine");
    CHECK(item["properties"][1] == "heirloom");
    REQUIRE(item["features"].size() == 1);
    CHECK(item["features"][0]["description"] == "It stopped the day he died.");
    CHECK(item["features"][0]["source"]["kind"] == "item");
    CHECK(item["features"][0]["source"]["refId"] == item["id"]);
    CHECK(item["features"][0]["passive"] == true);

    // nothing typed for the properties or the description: no properties, and the name stands for the description
    const OrderedJson plain = simpleCustomItem("Lucky Coin", "", "   ", 1700000000001LL);
    CHECK(plain["properties"].empty());
    CHECK(plain["features"][0]["description"] == "Lucky Coin");

    // the same name made at another moment is another item
    CHECK(simpleCustomItem("Lucky Coin", "", "", 1700000000002LL)["id"] != plain["id"]);
}
