// Prepared fights (phone-parity wave 4, D6): a fight built from the monster library ahead of time, kept as a campaign's saved fight, and exported in
// the phone app's PreparedEncounter shape (src/engine/types.ts).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/live/Campaign.h"
#include "core/ruleset/dnd5e/live/PreparedFight.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

int averageHpOf(const char* id) {
    for (const OrderedJson* m : srdItems().monstersFor("dnd5e-2014")) {
        if (m->value("id", std::string()) == id) return (*m)["hp"].value("average", 0);
    }
    return -1;
}

} // namespace

TEST_CASE("a prepared fight is its monsters at their average hit points", "[prepared-fight]") {
    const Encounter fight = prepareFight("Ambush", {{"goblin", 3}, {"wolf", 1}}, srdItems());
    CHECK(fight.name == "Ambush");
    REQUIRE(fight.combatants.size() == 4);
    for (const auto& c : fight.combatants) CHECK(c.kind == "monster");
    CHECK(fight.combatants[0].refId == "goblin");
    CHECK(fight.combatants[0].hp == averageHpOf("goblin"));
    CHECK(fight.combatants[0].maxHp == averageHpOf("goblin"));
    CHECK(fight.combatants[0].name == "Goblin A");
    CHECK(fight.combatants[2].name == "Goblin C");
    CHECK(prepareFight("Horde", {{"goblin", 99}}, srdItems()).combatants.size() == 20);
    CHECK(prepareFight("One", {{"goblin", 0}}, srdItems()).combatants.size() == 1);
}

TEST_CASE("a prepared fight takes monsters of both editions", "[prepared-fight][editions]") {
    const Encounter fight = prepareFight("Depths", {{"aboleth_2024", 1}, {"goblin", 1}}, srdItems());
    REQUIRE(fight.combatants.size() == 2);
    CHECK(fight.combatants[0].name == "Aboleth");
    CHECK(fight.combatants[0].maxHp == 150);
    CHECK(fight.combatants[0].note.empty());
    CHECK(fight.combatants[1].name == "Goblin");
    CHECK(fight.combatants[1].note.empty());
}

TEST_CASE("a monster that is no longer installed is kept by id", "[prepared-fight]") {
    const Encounter fight = prepareFight("Lost", {{"gone_beast", 2}}, srdItems());
    REQUIRE(fight.combatants.size() == 2);
    CHECK(fight.combatants[0].refId == "gone_beast");
    CHECK(fight.combatants[0].note == "Not installed");
    const auto monsters = fightMonsters(fight.toJson());
    REQUIRE(monsters.size() == 1);
    CHECK(monsters[0].monsterId == "gone_beast");
    CHECK(monsters[0].count == 2);
}

TEST_CASE("the monsters of a fight are grouped, players left out", "[prepared-fight]") {
    Encounter fight = prepareFight("Mixed", {{"goblin", 2}}, srdItems());
    Combatant player;
    player.name = "Aldric";
    player.kind = "player";
    player.refId = "aldric";
    fight.add(player);
    fight.add(prepareFight("x", {{"goblin", 1}}, srdItems()).combatants[0]);
    const auto monsters = fightMonsters(fight.toJson());
    REQUIRE(monsters.size() == 1);
    CHECK(monsters[0].monsterId == "goblin");
    CHECK(monsters[0].count == 3);
}

TEST_CASE("the export is the phone's prepared encounter", "[prepared-fight]") {
    SavedEncounter fight;
    fight.id = "enc3";
    fight.name = "Ambush";
    fight.notes = "At the bridge";
    fight.savedAt = 100;
    fight.prepared = true;
    fight.data = prepareFight("Ambush", {{"goblin", 3}, {"wolf", 1}}, srdItems()).toJson();
    const OrderedJson e = toPreparedEncounter(fight, "camp1");
    std::vector<std::string> keys;
    for (const auto& [k, v] : e.items()) keys.push_back(k);
    CHECK(keys == std::vector<std::string>{"id", "campaignId", "name", "dmNotes", "tags", "status", "combatants", "groups", "waves", "environment", "rewards",
                                           "createdAt", "updatedAt"});
    CHECK(e["id"] == "enc_enc3");
    CHECK(e["campaignId"] == "camp1");
    CHECK(e["dmNotes"] == "At the bridge");
    CHECK(e["status"] == "ready");
    CHECK(e["createdAt"] == 100000);
    CHECK(e["combatants"] == OrderedJson::parse(R"([{"id":"pc_1","monsterId":"goblin","quantity":3,"hpMode":"average"},
                                                    {"id":"pc_2","monsterId":"wolf","quantity":1,"hpMode":"average"}])"));
    fight.notes.clear();
    CHECK_FALSE(toPreparedEncounter(fight, "camp1").contains("dmNotes"));

    const OrderedJson file = OrderedJson::parse(exportPreparedEncounter(fight, "camp1", 5));
    CHECK(file["format"] == "grimoire-prepared-encounter");
    CHECK(file["version"] == 1);
    CHECK(file["exportedAt"] == 5);
    CHECK(file["encounter"]["name"] == "Ambush");
}

TEST_CASE("a fight saved from the tracker cannot be edited as a prepared one", "[prepared-fight]") {
    CampaignBook book;
    const std::string camp = book.create("The Ash Road", 1);
    const OrderedJson tracked = prepareFight("Live", {{"goblin", 1}}, srdItems()).toJson();
    const std::string live = book.saveEncounter(camp, "Live", tracked, 2);
    CHECK_FALSE(book.updateEncounter(camp, live, "Renamed", "notes", OrderedJson::object(), 3));
    CHECK(book.find(camp)->encounters[0].name == "Live");

    const std::string prepared = book.saveEncounter(camp, "Ambush", tracked, 4);
    book.find(camp)->encounters[1].prepared = true;
    const OrderedJson bigger = prepareFight("Ambush", {{"goblin", 4}}, srdItems()).toJson();
    CHECK(book.updateEncounter(camp, prepared, "Ambush at dusk", "At the bridge", bigger, 5));
    const SavedEncounter& e = book.find(camp)->encounters[1];
    CHECK(e.name == "Ambush at dusk");
    CHECK(e.notes == "At the bridge");
    CHECK(e.combatants == 4);

    const CampaignBook back = CampaignBook::fromJson(book.toJson());
    CHECK(back.find(camp)->encounters[1].prepared);
    CHECK(back.find(camp)->encounters[1].notes == "At the bridge");
    CHECK_FALSE(book.toJson()["campaigns"][0]["encounters"][0].contains("prepared"));
    CHECK_FALSE(book.toJson()["campaigns"][0]["encounters"][0].contains("notes"));
}
