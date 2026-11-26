// A spent hit die heals with the character's own Constitution modifier, the one its hit point maximum counts, a DM's override included (backlog
// "constitution and level are read in more than one way", found 2026-11-16: it read the effects alone, overrides left out, unlike the maximum).
// Revision 2 of short_rest; revision 1 and the phone app read the effects alone.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Overrides.h"
#include "core/ruleset/dnd5e/rules/Rest.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

TEST_CASE("a spent hit die heals with the Constitution the maximum counts, a DM's override included", "[rest][hitdice][con]") {
    auto withDmCon = [] {
        CharacterDocument doc = testsupport::loadCharacter("synthetic/hitdie-spend.json");
        OverrideSpec con;
        con.stat = "con";
        con.operation = "set";
        con.value = 20.0;   // +5
        con.label = "DM Constitution";
        applyDmOverride(doc, testsupport::ids(), con, &testsupport::srdItems());
        return doc;
    };
    CharacterDocument doc = withDmCon();
    REQUIRE(ownConModifier(doc, &testsupport::srdItems()) == 5);
    doc.entity()["resources"]["hp"]["current"] = 1;
    const HpChange c = spendHitDie(doc, 3, std::nullopt, &testsupport::srdItems());
    CHECK(c.applied == 8);   // 3 + 5

    CharacterDocument old = withDmCon();
    old.entity()["resources"]["hp"]["current"] = 1;
    const HpChange before = spendHitDie(old, 3, std::nullopt, &testsupport::srdItems(), {}, false);
    CHECK(before.applied != 8);   // revision 1: the override left out
}
