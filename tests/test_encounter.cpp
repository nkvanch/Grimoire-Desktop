// The encounter a DM runs: order, turns and rounds, hit points, an area effect, and saving.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/live/Encounter.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

Combatant monster(const std::string& name, const std::string& ref, int hp, int bonus = 0) {
    Combatant c;
    c.name = name;
    c.kind = "monster";
    c.refId = ref;
    c.hp = c.maxHp = hp;
    c.initBonus = bonus;
    c.hideHp = true;
    return c;
}

Combatant player(const std::string& name, int hp, int bonus = 0) {
    Combatant c;
    c.name = name;
    c.kind = "player";
    c.refId = "pc_" + name;
    c.hp = c.maxHp = hp;
    c.initBonus = bonus;
    return c;
}

} // namespace

TEST_CASE("several monsters of one kind are told apart by a letter", "[encounter][req-ENC-001]") {
    Encounter e;
    e.add(monster("Goblin", "goblin", 7));
    CHECK(e.combatants[0].name == "Goblin");
    e.add(monster("Goblin", "goblin", 7));
    CHECK(e.combatants[0].name == "Goblin A");
    CHECK(e.combatants[1].name == "Goblin B");
    e.add(monster("Goblin", "goblin", 7));
    CHECK(e.combatants[2].name == "Goblin C");
    // another kind is not lettered, and a player is never renamed
    e.add(monster("Wolf", "wolf", 11));
    e.add(player("Goblin", 20));
    CHECK(e.combatants[3].name == "Wolf");
    CHECK(e.combatants[4].name == "Goblin");
    // ids are unique and stable
    CHECK(e.combatants[0].id != e.combatants[1].id);
}

TEST_CASE("initiative orders the fight, ties go to the higher bonus, and the turn moves round by round", "[encounter][req-ENC-001]") {
    Encounter e;
    const auto a = e.add(player("Aster", 30, 3));
    const auto b = e.add(monster("Boss", "boss", 40, 1));
    const auto c = e.add(player("Cass", 25, 4));
    e.setInitiative(a, 15);
    e.setInitiative(b, 15);
    e.setInitiative(c, 18);

    // 18 first, then the two 15s with the higher bonus (Aster, +3) before the boss (+1)
    REQUIRE(e.combatants.size() == 3);
    CHECK(e.combatants[0].id == c);
    CHECK(e.combatants[1].id == a);
    CHECK(e.combatants[2].id == b);

    CHECK(e.nextTurn() == c);
    CHECK(e.round == 1);
    CHECK(e.nextTurn() == a);
    CHECK(e.nextTurn() == b);
    CHECK(e.round == 1);
    // the order wraps: round 2 begins
    CHECK(e.nextTurn() == c);
    CHECK(e.round == 2);
    CHECK(e.log.back().text == "Round 2 begins.");
}

TEST_CASE("a monster at 0 is passed over, a player at 0 is not", "[encounter][req-ENC-001]") {
    Encounter e;
    const auto a = e.add(player("Aster", 30));
    const auto g = e.add(monster("Goblin", "goblin", 7));
    const auto b = e.add(player("Brindle", 30));
    e.setInitiative(a, 20);
    e.setInitiative(g, 10);
    e.setInitiative(b, 5);
    e.nextTurn();   // Aster
    e.damage(g, 50);
    e.damage(b, 50);
    CHECK(e.nextTurn() == b);   // the goblin is skipped, the player at 0 is not
    CHECK(e.nextTurn() == a);
    CHECK(e.round == 2);
}

// backlog 2/01 (found 2026-11-16): removing the last in the order on its own turn wrapped to the first without a new round
TEST_CASE("removing whoever has the turn passes it on as the next turn would, a new round included", "[encounter][req-ENC-001]") {
    Encounter e;
    const auto a = e.add(player("Aster", 30));
    const auto g = e.add(monster("Goblin", "goblin", 7));
    const auto b = e.add(player("Brindle", 30));
    e.setInitiative(a, 20);
    e.setInitiative(g, 10);
    e.setInitiative(b, 5);
    e.nextTurn();
    e.nextTurn();
    CHECK(e.nextTurn() == b);   // the last in the order
    REQUIRE(e.round == 1);
    e.remove(b);
    CHECK(e.activeId == a);
    CHECK(e.round == 2);
    CHECK(e.log.back().text == "Round 2 begins.");

    // in the middle of the order: the next one, same round
    e.remove(a);
    CHECK(e.activeId == g);
    CHECK(e.round == 2);
    // the last one left: nobody has the turn
    e.remove(g);
    CHECK(e.activeId.empty());
    CHECK(e.combatants.empty());
}

// backlog 2/01: a total of 0 is a roll like any other, not "not rolled yet"
TEST_CASE("an initiative of 0 counts as rolled: Roll the rest leaves it, and it survives a save", "[encounter][req-ENC-001]") {
    Encounter e;
    const auto a = e.add(player("Aster", 30));
    const auto g = e.add(monster("Goblin", "goblin", 7, -3));
    e.setInitiative(g, 0);   // a 3 on the die, -3
    CHECK(e.find(g)->rolled);
    CHECK_FALSE(e.find(a)->rolled);
    Rng rng(7);
    e.rollInitiative(rng, true);   // Roll the rest
    CHECK(e.find(g)->initiative == 0);
    CHECK(e.find(a)->rolled);

    const Encounter back = Encounter::fromJson(e.toJson());
    CHECK(back.find(g)->rolled);
    CHECK(back.find(g)->initiative == 0);
    // a fight saved before the flag existed: a 0 there was "not rolled", anything else was rolled, and it is written back as it was
    OrderedJson old = e.toJson();
    for (auto& c : old["combatants"]) {
        c.erase("initiativeRolled");
    }
    old["combatants"][0]["initiative"] = 0;
    const Encounter fromOld = Encounter::fromJson(old);
    CHECK_FALSE(fromOld.combatants[0].rolled);
    CHECK(fromOld.toJson() == old);
}

TEST_CASE("damage uses temporary hit points first, healing stops at the maximum", "[encounter][req-ENC-002]") {
    Encounter e;
    Combatant c = player("Aster", 20);
    c.tempHp = 5;
    const auto id = e.add(c);

    const HpResult hit = e.damage(id, 8, "fire");
    CHECK(hit.changed);
    CHECK(e.find(id)->tempHp == 0);
    CHECK(e.find(id)->hp == 17);
    CHECK_FALSE(hit.down);

    const HpResult big = e.damage(id, 100);
    CHECK(big.down);
    CHECK(e.find(id)->hp == 0);
    CHECK(e.log.back().text.find("is down") != std::string::npos);

    const HpResult heal = e.heal(id, 500);
    CHECK(heal.applied == 20);
    CHECK(e.find(id)->hp == 20);
    CHECK_FALSE(e.damage(id, 0).changed);
    CHECK_FALSE(e.damage("nobody", 5).changed);
}

TEST_CASE("an area effect with a halving save is previewed, then applied", "[encounter][req-ENC-002]") {
    Encounter e;
    const auto boss = e.add(monster("Boss", "boss", 21));
    const auto a = e.add(monster("Goblin", "goblin", 7));
    const auto b = e.add(monster("Goblin", "goblin", 7));

    const std::vector<AreaTarget> targets = {{boss, true}, {a, false}, {b, true}};
    const auto rows = e.previewArea(28, true, targets);
    REQUIRE(rows.size() == 3);
    CHECK(rows[0].takes == 14);
    CHECK(rows[0].hpAfter == 7);
    CHECK_FALSE(rows[0].down);
    CHECK(rows[1].takes == 28);
    CHECK(rows[1].down);
    CHECK(rows[2].takes == 14);   // half of 28 still drops a 7 hit point goblin
    CHECK(rows[2].down);

    // a preview changes nothing
    CHECK(e.find(boss)->hp == 21);
    e.applyArea(28, true, targets, "fire", "Fireball");
    CHECK(e.find(boss)->hp == 7);
    CHECK(e.find(a)->hp == 0);
    CHECK(e.find(b)->hp == 0);

    // no damage on a save when the effect does not halve
    Encounter f;
    const auto x = f.add(monster("Ogre", "ogre", 59));
    CHECK(f.previewArea(10, false, {{x, true}})[0].takes == 0);
}

TEST_CASE("an encounter saves and reads back exactly", "[encounter][req-PERSIST-003]") {
    Encounter e;
    e.name = "Ambush on the Cinder Road";
    Combatant p = player("Aster", 31);
    p.passives = {11, 14};
    p.conditions = {"poisoned"};
    const auto a = e.add(p);
    const auto g = e.add(monster("Goblin", "goblin", 7, 2));
    e.setInitiative(a, 12);
    e.setInitiative(g, 17);
    e.nextTurn();
    e.damage(a, 4, "slashing");
    e.note("A hidden Perception check, 17.", true);

    const Encounter back = Encounter::fromJson(OrderedJson::parse(e.toJson().dump()));
    CHECK(back.toJson() == e.toJson());
    CHECK(back.name == "Ambush on the Cinder Road");
    CHECK(back.activeId == e.activeId);
    CHECK(back.combatants[1].passives == std::vector<int>({11, 14}));
    CHECK(back.log.back().hidden);

    // ids continue where they left off
    Encounter next = back;
    const auto fresh = next.add(monster("Wolf", "wolf", 11));
    CHECK(fresh != a);
    CHECK(fresh != g);
}

// The 2024 stat blocks print an initiative of their own (an aboleth's +7, with a Dexterity of -1): the record holds what it adds to Dexterity.
TEST_CASE("a monster rolls the initiative its stat block prints", "[encounter][editions]") {
    const auto bonusOf = [](const char* id) {
        const OrderedJson* found = testsupport::srdItems().findRecord("monster", id);
        REQUIRE(found != nullptr);
        return monsterCombatant(*found).initBonus;
    };
    CHECK(bonusOf("aboleth_2024") == 7);
    CHECK(bonusOf("adult_red_dragon_2024") == 12);
    CHECK(bonusOf("wolf_2024") == 2);   // nothing beside its Dexterity of 15
    CHECK(bonusOf("aboleth") == -1);    // the 2014 rules know Dexterity only
}

TEST_CASE("a monster and a character become combatants with their own numbers", "[encounter][req-ENC-001]") {
    ItemCatalog catalog;
    catalog.addPack(OrderedJson::parse(testsupport::readFixture("packs/grimoire.srd.5.1.json")));
    const auto pack = OrderedJson::parse(testsupport::readFixture("packs/grimoire.srd.5.1.json"));
    OrderedJson goblin;
    for (const auto& m : pack["homebrew"]["monsters"]) {
        if (m.value("id", std::string()) == "goblin") goblin = m;
    }
    REQUIRE(goblin.is_object());
    const Combatant g = monsterCombatant(goblin);
    CHECK(g.name == "Goblin");
    CHECK(g.kind == "monster");
    CHECK(g.maxHp == 7);
    CHECK(g.hp == 7);
    CHECK(g.ac == 15);
    CHECK(g.initBonus == 2);   // Dexterity 14
    CHECK(g.hideHp);
    CHECK(g.info == "Small humanoid (goblinoid), challenge 1/4");

    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-wizard-L8.json"));
    REQUIRE(parsed.ok());
    const Combatant w = characterCombatant(*parsed.document, &catalog);
    CHECK(w.kind == "player");
    CHECK(w.name == "Test wizard");
    CHECK(w.maxHp == 50);
    CHECK(w.ac == 12);
    CHECK(w.initBonus == 2);
    CHECK(w.passives.size() == 2);
    CHECK_FALSE(w.hideHp);
}

#include "core/ruleset/dnd5e/live/Campaign.h"

TEST_CASE("a campaign keeps a party, fights and notes, and reads back exactly", "[campaign][req-PERSIST-004]") {
    CampaignBook book;
    const auto id = book.create("  The Cinder Road  ", 100);
    REQUIRE_FALSE(id.empty());
    CHECK(book.find(id)->name == "The Cinder Road");
    CHECK(book.create("   ", 100) != id);   // a blank name still makes a campaign
    CHECK(book.campaigns[1].name == "New campaign");

    // the party: a character once
    CHECK(book.addMember(id, "aster", 110));
    CHECK_FALSE(book.addMember(id, "aster", 111));
    CHECK(book.addMember(id, "brindle", 112));
    CHECK(book.find(id)->party.size() == 2);
    CHECK(book.removeMember(id, "aster", 113));
    CHECK_FALSE(book.removeMember(id, "aster", 114));
    CHECK(book.find(id)->party == std::vector<std::string>({"brindle"}));

    // a fight kept in it, with the name made unique
    Encounter fight;
    fight.name = "Ambush";
    fight.add(player("Brindle", 34));
    fight.add(monster("Goblin", "goblin", 7));
    fight.round = 3;
    const auto first = book.saveEncounter(id, "Ambush", fight.toJson(), 120);
    const auto second = book.saveEncounter(id, "Ambush", fight.toJson(), 121);
    REQUIRE_FALSE(first.empty());
    CHECK(first != second);
    const Campaign& c = *book.find(id);
    REQUIRE(c.encounters.size() == 2);
    CHECK(c.encounters[0].name == "Ambush");
    CHECK(c.encounters[1].name == "Ambush 2");
    CHECK(c.encounters[0].combatants == 2);
    CHECK(c.encounters[0].round == 3);
    CHECK(Encounter::fromJson(c.encounters[0].data).combatants.size() == 2);
    CHECK(book.saveEncounter("nope", "x", fight.toJson(), 1).empty());

    CHECK(book.setNotes(id, "Session 1: they met a talking crow.", 130));
    CHECK(book.setDescription(id, "A road, a debt, a fire.", 131));
    CHECK(book.rename(id, "Cinder Road", 132));
    CHECK_FALSE(book.rename(id, "   ", 133));
    CHECK(book.find(id)->name == "Cinder Road");

    const CampaignBook back = CampaignBook::fromJson(OrderedJson::parse(book.toJson().dump()));
    CHECK(back.toJson() == book.toJson());
    CHECK(back.find(id)->notes == "Session 1: they met a talking crow.");

    // ids go on from where they were
    CampaignBook again = back;
    CHECK(again.create("Another", 200) != id);

    CHECK(book.removeEncounter(id, first, 140));
    CHECK(book.find(id)->encounters.size() == 1);
    CHECK(book.remove(id));
    CHECK_FALSE(book.remove(id));
}

TEST_CASE("a campaign's rules, quests and session log read back exactly (G23)", "[campaign][req-G23]") {
    CampaignBook book;
    const auto id = book.create("The Ash Road", 100);

    CHECK_FALSE(book.setRules("nope", OrderedJson{{"a", 1}}, 1));
    const OrderedJson rules = OrderedJson{{"rulesetId", "dnd5e-2024"}, {"maxLevel", 10}, {"bannedPackIds", OrderedJson::array({"pack_x"})}};
    CHECK(book.setRules(id, rules, 110));
    CHECK(book.find(id)->rules == rules);
    // anything that isn't an object is ignored, left as an empty object, not stored verbatim
    CHECK(book.setRules(id, OrderedJson::array(), 111));
    CHECK(book.find(id)->rules.is_object());
    CHECK(book.find(id)->rules.empty());
    CHECK(book.setRules(id, rules, 112));   // put it back for the round-trip check below

    CHECK(book.addQuest("nope", "x", 1).empty());
    CHECK(book.addQuest(id, "   ", 1).empty());   // a blank title makes no quest
    const auto q1 = book.addQuest(id, "Find the missing caravan", 120);
    const auto q2 = book.addQuest(id, "Clear the old mine", 121);
    REQUIRE_FALSE(q1.empty());
    CHECK(q1 != q2);
    REQUIRE(book.find(id)->quests.size() == 2);
    CHECK(book.find(id)->quests[0].status == "active");

    CHECK(book.updateQuest(id, q1, "Find the missing caravan", "completed", "Found at the old mill.", 130));
    CHECK_FALSE(book.updateQuest(id, "nope", "x", "completed", "", 131));
    CHECK_FALSE(book.updateQuest(id, q1, "   ", "completed", "", 131));   // a blank title refuses
    CHECK(book.find(id)->quests[0].status == "completed");
    CHECK(book.find(id)->quests[0].notes == "Found at the old mill.");

    CHECK(book.removeQuest(id, q2, 140));
    CHECK_FALSE(book.removeQuest(id, q2, 141));
    CHECK(book.find(id)->quests.size() == 1);

    CHECK(book.addSessionLogEntry("nope", "note", "x", 1).empty());
    CHECK(book.addSessionLogEntry(id, "note", "   ", 1).empty());   // blank text makes no entry
    const auto l1 = book.addSessionLogEntry(id, "note", "They crossed the ford.", 150);
    const auto l2 = book.addSessionLogEntry(id, "milestone", "Reached Ashford.", 151);
    REQUIRE_FALSE(l1.empty());
    CHECK(l1 != l2);
    REQUIRE(book.find(id)->sessionLog.size() == 2);
    CHECK(book.find(id)->sessionLog[0].kind == "note");
    CHECK(book.find(id)->sessionLog[1].kind == "milestone");

    CHECK(book.removeSessionLogEntry(id, l1, 160));
    CHECK_FALSE(book.removeSessionLogEntry(id, l1, 161));
    CHECK(book.find(id)->sessionLog.size() == 1);

    // a member a future version adds survives a round trip, the same convention as every other field on this struct
    OrderedJson j = book.toJson();
    j["campaigns"][0]["quests"][0]["dueSession"] = 42;
    j["campaigns"][0]["sessionLog"][0]["authorId"] = "p1";
    const CampaignBook back = CampaignBook::fromJson(j);
    CHECK(back.toJson() == j);
}
