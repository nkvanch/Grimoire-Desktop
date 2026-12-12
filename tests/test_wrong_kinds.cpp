// Data from outside with a member of the wrong kind, or without a member, is read as "not there": it never ends the program (audit of
// 2026-12-07, finding 3). A read of a missing member of a read-only value is undefined in a normal build, so these cases fail before the fix
// only in the build with GRIMOIRE_JSON_CHECKS on, where such a read throws.
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/live/ProtocolWords.h"
#include "core/ruleset/dnd5e/live/RoomReducer.h"
#include "core/ruleset/dnd5e/rules/RequestChanges.h"
#include "tests/TestSupport.h"

#include <catch2/catch_test_macros.hpp>

#include <climits>

using namespace grimoire;

TEST_CASE("a change from the room without its number changes nothing, and a huge one stays inside the limits", "[requestchanges][security]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    const OrderedJson before = doc.entity();
    const OrderedJson noNumbers = OrderedJson::array(
        {OrderedJson{{"kind", "hp"}}, OrderedJson{{"kind", "max_hp"}}, OrderedJson{{"kind", "temp_hp"}}, OrderedJson{{"kind", "ability"}, {"ability", "str"}},
         OrderedJson{{"kind", "exhaustion"}}, OrderedJson{{"kind", "hp"}, {"delta", "5"}}, OrderedJson{{"kind", "condition_add"}}, OrderedJson{{"kind", 7}}});
    REQUIRE_NOTHROW(applyRequestedChanges(doc, noNumbers, &testsupport::srdItems()));
    CHECK(doc.entity()["resources"]["hp"] == before["resources"]["hp"]);
    CHECK(doc.entity()["stats"] == before["stats"]);

    // the largest numbers a message can carry: added without running over, then held to the limits
    const OrderedJson huge = OrderedJson::array({OrderedJson{{"kind", "max_hp"}, {"delta", INT_MAX}}, OrderedJson{{"kind", "max_hp"}, {"delta", INT_MAX}},
                                                 OrderedJson{{"kind", "hp"}, {"delta", INT_MAX}}, OrderedJson{{"kind", "hp"}, {"delta", INT_MAX}},
                                                 OrderedJson{{"kind", "ability"}, {"ability", "str"}, {"delta", INT_MAX}},
                                                 OrderedJson{{"kind", "ability"}, {"ability", "str"}, {"delta", INT_MAX}}});
    REQUIRE_NOTHROW(applyRequestedChanges(doc, huge, &testsupport::srdItems()));
    CHECK(doc.entity()["resources"]["hp"]["maximum"] == INT_MAX);
    CHECK(doc.entity()["resources"]["hp"]["current"] == INT_MAX);
    CHECK(doc.entity()["stats"]["str"] == INT_MAX);
}

TEST_CASE("a class whose casting abilities are not text still gives its levels", "[homebrew][security]") {
    const OrderedJson cls = OrderedJson::parse(R"({"id":"c","name":"C","hitDie":8,"spellcastingStyle":"full","spellcastingAbilityOptions":[7]})");
    OrderedJson progression;
    REQUIRE_NOTHROW(progression = buildProgressionFromClass(cls));
    CHECK(progression.is_object());
}

TEST_CASE("a room event without the member it is about changes nothing", "[session][security]") {
    OrderedJson state = OrderedJson{{"participants", OrderedJson::object()}, {"revision", 0}};
    const OrderedJson event = OrderedJson{{"revision", 1}, {"body", OrderedJson{{"t", protocol::event::kParticipantUpsert}}}};
    REQUIRE_NOTHROW(applyRoomEvent(state, event));
    CHECK(state["participants"].empty());
}
