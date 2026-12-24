// What the table screen is given: the room's own player view of the fight, never the tracker itself (docs/architecture/CAMPAIGN_PAGES.md).
#include "core/ruleset/dnd5e/live/TableView.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

Combatant fighter(const std::string& name, const std::string& kind, int hp, int maxHp, int initiative, bool hideHp) {
    Combatant c;
    c.name = name;
    c.kind = kind;
    c.hp = hp;
    c.maxHp = maxHp;
    c.ac = 13;
    c.initiative = initiative;
    c.hideHp = hideHp;
    c.note = "SECRET weakness";
    return c;
}

}   // namespace

TEST_CASE("the table sees the order, whose turn it is, and only what players may know", "[live][table]") {
    Encounter e;
    e.name = "The bridge";
    e.add(fighter("Ogre", "monster", 17, 59, 12, true));
    e.add(fighter("Mira", "player", 9, 20, 18, false));
    e.sortByInitiative();
    e.nextTurn();
    const TableView view = tableViewOf(e, MonsterVisibility());
    CHECK(view.round == 1);
    REQUIRE(view.rows.size() == 2);
    CHECK(view.rows[0].name == "Mira");
    CHECK(view.rows[0].active);
    CHECK(view.rows[0].hp == "9 / 20");
    CHECK(view.rows[1].name == "Ogre");
    CHECK(view.rows[1].hp == "Bloodied");   // the exact number is hidden, its state is not
    CHECK_FALSE(view.rows[1].active);
}

TEST_CASE("a campaign that hides monsters' health hides it on the table too", "[live][table]") {
    Encounter e;
    e.add(fighter("Ogre", "monster", 17, 59, 12, true));
    MonsterVisibility hidden;
    hidden.hpDisplay = "off";
    hidden.acReveal = "never";
    const TableView view = tableViewOf(e, hidden);
    REQUIRE(view.rows.size() == 1);
    CHECK(view.rows[0].hp.empty());
    CHECK(view.rows[0].ac.empty());
}

TEST_CASE("without a fight the table has nothing to show", "[live][table]") { CHECK(tableViewOf(Encounter(), MonsterVisibility()).rows.empty()); }
