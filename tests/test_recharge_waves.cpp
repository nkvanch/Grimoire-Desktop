// Monster recharge and reinforcement waves in the tracker (phone features, Task 5; the phone's engine/combat.ts and its prepared encounter's waves).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/live/Campaign.h"
#include "core/ruleset/dnd5e/live/Encounter.h"
#include "core/ruleset/dnd5e/live/PreparedFight.h"
#include "core/ruleset/dnd5e/live/MonsterRecharge.h"
#include <set>

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

const OrderedJson& monster(const char* id) {
    INFO(id);
    const OrderedJson* found = srdItems().findRecord("monster", id);
    REQUIRE(found != nullptr);
    return *found;
}

} // namespace

// ── the tag ──────────────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("the strict recharge tag: Recharge N, or Recharge N-6, with N from 2 to 6", "[recharge]") {
    CHECK(rechargeThreshold("Recharge 5-6") == 5);
    CHECK(rechargeThreshold("Recharge 6") == 6);
    CHECK(rechargeThreshold("recharge 3 - 6") == 3);
    CHECK(rechargeThreshold("Recharge 4\xE2\x80\x93"
                            "6") == 4);   // an en dash, as printed stat blocks have it
    CHECK(rechargeThreshold("  Recharge 2-6  ") == 2);
    CHECK_FALSE(rechargeThreshold("Recharge 4-5").has_value());      // it must run to 6
    CHECK_FALSE(rechargeThreshold("junk Recharge 5-6").has_value());
    CHECK_FALSE(rechargeThreshold("Recharge 5-6 after a rest").has_value());
    CHECK_FALSE(rechargeThreshold("Recharge 1").has_value());
    CHECK_FALSE(rechargeThreshold("Recharge 7").has_value());
    CHECK_FALSE(rechargeThreshold("Recharge").has_value());
    CHECK_FALSE(rechargeThreshold("Recharges after a short or long rest").has_value());
}

TEST_CASE("a feature's tag comes from its name suffix, else the start of its description, and not from the middle of its prose", "[recharge]") {
    CHECK(rechargeTagOf("Fire Breath (Recharge 5-6)", "Anything.") == "Recharge 5-6");
    CHECK(rechargeTagOf("Fire Breath", "Recharge 5-6. The dragon exhales fire.") == "Recharge 5-6");
    CHECK(rechargeTagOf("Possession (Recharge 6)", "") == "Recharge 6");
    CHECK(rechargeTagOf("Fire Breath", "The dragon exhales. Recharge 5-6. Later.").empty());
    CHECK(rechargeTagOf("Leadership (Recharges After a Short/Long Rest)", "For 1 minute").empty());
    CHECK(rechargeTagOf("Fire Breath", "Recharge 5-7. Nope.").empty());
}

TEST_CASE("a monster's rechargeable abilities are the ones with a real tag", "[recharge]") {
    const auto abilities = rechargeAbilitiesOf(monster("adult_red_dragon"));
    REQUIRE(abilities.size() == 1);
    CHECK(abilities[0].name == "Fire Breath (Recharge 5-6)");
    CHECK(abilities[0].threshold == 5);
    const auto revised = rechargeAbilitiesOf(monster("adult_red_dragon_2024"));
    REQUIRE(revised.size() == 1);
    CHECK(revised[0].name == "Fire Breath (Recharge 5-6)");   // as printed: the mark that it is spent is kept under it
    CHECK(revised[0].threshold == 5);
    CHECK(rechargeAbilitiesOf(monster("ghost")).at(0).threshold == 6);          // the tag is in the name: "Possession (Recharge 6)"
    CHECK(rechargeAbilitiesOf(monster("water_elemental")).at(0).threshold == 4);
    CHECK(rechargeAbilitiesOf(monster("knight")).empty());                       // "Recharges After a Short/Long Rest" is not one
    // every one found has a threshold in range and a name
    for (const auto& a : abilities) {
        CHECK_FALSE(a.name.empty());
        CHECK(a.threshold >= 2);
        CHECK(a.threshold <= 6);
    }
}

TEST_CASE("a roll at or above the threshold recharges, below it does not, and it is a d6", "[recharge]") {
    Rng rng(12345);
    bool recharged = false, notRecharged = false;
    for (int i = 0; i < 200; ++i) {
        const RechargeRoll r = rollRecharge(5, rng);
        CHECK(r.roll >= 1);
        CHECK(r.roll <= 6);
        CHECK(r.recharged == (r.roll >= 5));
        recharged = recharged || r.recharged;
        notRecharged = notRecharged || !r.recharged;
    }
    CHECK(recharged);
    CHECK(notRecharged);
}

TEST_CASE("using an ability marks it spent; Recharged restores it; the marks survive the file", "[recharge]") {
    Encounter fight;
    const std::string id = fight.add(monsterCombatant(monster("adult_red_dragon")));
    REQUIRE(fight.markSpent(id, "Fire Breath"));
    CHECK(fight.find(id)->spent == std::vector<std::string>{"Fire Breath"});
    REQUIRE(fight.markSpent(id, "Fire Breath"));            // already spent: still one mark
    CHECK(fight.find(id)->spent.size() == 1);
    const Encounter again = Encounter::fromJson(fight.toJson());
    CHECK(again.find(id)->spent == std::vector<std::string>{"Fire Breath"});
    REQUIRE(fight.markRecharged(id, "Fire Breath"));
    CHECK(fight.find(id)->spent.empty());
    CHECK_FALSE(fight.markRecharged(id, "Fire Breath"));    // nothing to restore
    CHECK_FALSE(fight.markSpent("nobody", "Fire Breath"));
    // a fight with nothing spent is written as it was before this existed
    CHECK_FALSE(fight.toJson()["combatants"][0].contains("spent"));
}

// ── waves ────────────────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a monster in a wave is not in the fight until the wave is deployed, then it is, with initiative", "[waves]") {
    Encounter fight =
        prepareFight("Ambush", {{"goblin", 2, ""}, {"orc", 1, "w1"}}, srdItems(), {{"w1", "Orc reinforcements", "round", 3, "when the horn sounds"}});
    REQUIRE(fight.combatants.size() == 2);                 // the two goblins only
    REQUIRE(fight.waves.size() == 1);
    CHECK(fight.waves[0].name == "Orc reinforcements");
    CHECK(fight.waves[0].trigger == "round");
    CHECK(fight.waves[0].triggerRound == 3);
    CHECK(fight.waves[0].waiting.size() == 1);

    Rng rng(7);
    const std::vector<std::string> added = fight.deployWave("w1", rng);
    REQUIRE(added.size() == 1);
    CHECK(fight.combatants.size() == 3);
    CHECK(fight.find(added[0])->refId == "orc");
    CHECK(fight.waves.empty());                            // deployed once
    CHECK(fight.log.back().text.find("Orc reinforcements") != std::string::npos);
    CHECK(fight.deployWave("w1", rng).empty());            // not again
    CHECK(fight.deployWave("nope", rng).empty());
}

TEST_CASE("a deployed wave's monsters are lettered against the ones already in the fight and go in by initiative", "[waves]") {
    Encounter fight = prepareFight("Ambush", {{"goblin", 1, ""}, {"goblin", 2, "w1"}}, srdItems(), {{"w1", "More goblins", "manual", 0, ""}});
    Rng rng(99);
    fight.rollInitiative(rng, false);
    const auto added = fight.deployWave("w1", rng);
    REQUIRE(added.size() == 2);
    std::set<std::string> names;
    for (const auto& c : fight.combatants) names.insert(c.name);
    CHECK(names.size() == 3);                              // Goblin A, B, C: none shares a name
    for (size_t i = 1; i < fight.combatants.size(); ++i) CHECK(fight.combatants[i - 1].initiative >= fight.combatants[i].initiative);
}

TEST_CASE("the active turn is kept when a wave comes in", "[waves]") {
    Encounter fight = prepareFight("Ambush", {{"goblin", 2, ""}, {"orc", 1, "w1"}}, srdItems(), {{"w1", "Orc", "manual", 0, ""}});
    Rng rng(3);
    fight.rollInitiative(rng, false);
    fight.nextTurn();
    const std::string active = fight.activeId;
    fight.deployWave("w1", rng);
    CHECK(fight.activeId == active);
}

TEST_CASE("waves are written to the file and read back, and the phone's prepared fight names them", "[waves]") {
    Encounter fight = prepareFight("Ambush", {{"goblin", 1, ""}, {"orc", 2, "w1"}}, srdItems(), {{"w1", "Orcs", "descriptive", 0, "when the alarm rings"}});
    const Encounter again = Encounter::fromJson(fight.toJson());
    REQUIRE(again.waves.size() == 1);
    CHECK(again.waves[0].triggerNote == "when the alarm rings");
    CHECK(again.waves[0].waiting.size() == 2);

    SavedEncounter saved;
    saved.id = "e1";
    saved.name = "Ambush";
    saved.data = fight.toJson();
    const OrderedJson prepared = toPreparedEncounter(saved, "camp");
    REQUIRE(prepared["waves"].size() == 1);
    CHECK(prepared["waves"][0].value("name", std::string()) == "Orcs");
    CHECK(prepared["waves"][0].value("triggerKind", std::string()) == "descriptive");
    CHECK(prepared["waves"][0].value("triggerNote", std::string()) == "when the alarm rings");
    bool orcsInWave = false, goblinFromStart = false;
    for (const auto& c : prepared["combatants"]) {
        if (c.value("monsterId", std::string()) == "orc")
            orcsInWave = c.value("waveId", std::string()) == prepared["waves"][0].value("id", std::string()) && c.value("quantity", 0) == 2;
        if (c.value("monsterId", std::string()) == "goblin") goblinFromStart = !c.contains("waveId");
    }
    CHECK(orcsInWave);
    CHECK(goblinFromStart);
}

TEST_CASE("a fight with no waves is written and read as it was before waves existed", "[waves]") {
    Encounter fight = prepareFight("Plain", {{"goblin", 1, ""}}, srdItems());
    CHECK_FALSE(fight.toJson().contains("waves"));
    CHECK(fightMonsters(fight.toJson()).size() == 1);
}

TEST_CASE("the monsters of a fight list the waiting ones with their wave", "[waves]") {
    Encounter fight = prepareFight("Ambush", {{"goblin", 1, ""}, {"orc", 2, "w1"}}, srdItems(), {{"w1", "Orcs", "manual", 0, ""}});
    const auto monsters = fightMonsters(fight.toJson());
    REQUIRE(monsters.size() == 2);
    bool found = false;
    for (const auto& m : monsters)
        if (m.monsterId == "orc") found = m.wave == "w1" && m.count == 2;
    CHECK(found);
    const auto waves = fightWaves(fight.toJson());
    REQUIRE(waves.size() == 1);
    CHECK(waves[0].id == "w1");
}

TEST_CASE("a recharge tag with a no-break space still reads, as the phone's whitespace does", "[recharge]") {
    CHECK(rechargeThreshold("Recharge\xC2\xA0"
                            "5\xE2\x80\x93"
                            "6") == 5);
    CHECK(rechargeTagOf("Breath (Recharge\xC2\xA0"
                        "6)",
                        "")
              .size() > 0);
}

TEST_CASE("deploying a wave with no monsters removes it and says so", "[waves]") {
    Encounter fight = prepareFight("Ambush", {{"goblin", 1, ""}}, srdItems(), {{"w1", "Nobody", "manual", 0, ""}});
    Rng rng(5);
    CHECK(fight.deployWave("w1", rng).empty());
    CHECK(fight.waves.empty());
    CHECK(fight.log.back().text.find("had no monsters") != std::string::npos);
}

TEST_CASE("before anyone has rolled, a wave goes on the end and the order is not shuffled; the log names them as lettered", "[waves]") {
    Encounter fight = prepareFight("Ambush", {{"goblin", 1, ""}, {"orc", 1, ""}, {"orc", 2, "w1"}}, srdItems(), {{"w1", "Orcs", "manual", 0, ""}});
    const std::vector<std::string> before = {fight.combatants[0].id, fight.combatants[1].id};
    Rng rng(5);
    fight.deployWave("w1", rng);
    REQUIRE(fight.combatants.size() == 4);
    CHECK(fight.combatants[0].id == before[0]);
    CHECK(fight.combatants[1].id == before[1]);
    const std::string said = fight.log.back().text;
    CHECK(said.find("Orc B") != std::string::npos);
    CHECK(said.find("Orc C") != std::string::npos);
}
