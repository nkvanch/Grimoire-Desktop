// What the DM keeps hidden must not reach a player through ANY kind of payload (SESSION-002, LIVE-067): not only the state view, but the events, the log lines, the
// refusals and the data about the data (revision numbers, who did it, what kind of thing it was). The tests give every hidden thing a marker no other text contains,
// run a full session of DM actions, and read everything the room sent to each kind of viewer: live frames, a fresh view, a new join, a reconnect.
#include "tests/RoomScript.h"
#include "core/ruleset/dnd5e/live/SessionHost.h"

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <string>
#include <vector>

using namespace grimoire;
using namespace roomscript;

namespace {

const std::vector<std::string> kEverythingHidden = {kHiddenName, kHiddenHp, kHiddenAc, kHiddenCondition, kResource};
const std::vector<std::string> kAboutP1Only = {kSecretEffectId, kRequestLabel, kRewardLabel, kSuggestionNote, kPrivateEffectName};

}   // namespace

TEST_CASE("nothing the DM hides from the table reaches a player in any payload", "[session][secrets][req-SESSION-002]") {
    Table t;
    runTheSession(t);
    // p2 and a player who joins late are told nothing of the hidden monster, nor of anything done to p1; p1 is told nothing of the hidden monster either
    for (const char* viewer : {"c2", "c2b", "c3"}) {
        for (const auto& m : kEverythingHidden) {
            INFO(viewer << " was told " << m);
            CHECK_FALSE(t.leaks(viewer, m));
        }
    }
    for (const auto& m : kEverythingHidden) {
        INFO("p1 was told " << m);
        CHECK_FALSE(t.leaks("c1", m));
    }
}

TEST_CASE("what was done to one player is not told to another, in any payload", "[session][secrets][req-SESSION-002]") {
    Table t;
    runTheSession(t);
    for (const char* viewer : {"c2", "c2b", "c3"}) {
        for (const auto& m : kAboutP1Only) {
            INFO(viewer << " was told " << m);
            CHECK_FALSE(t.leaks(viewer, m));
        }
    }
    // and p1 is told what is theirs (the test would pass for the wrong reason if nothing was sent at all)
    CHECK(t.leaks("c1", kRequestLabel));
    CHECK(t.leaks("c1", kRewardLabel));
    CHECK(t.leaks("c1", kPrivateEffectName));
}

TEST_CASE("a computer that only hosts is told none of the table's game, in any payload", "[session][secrets][req-SESSION-002][req-LIVE-AUTH-001]") {
    Table t;
    runTheSession(t);
    for (const auto& m : kEverythingHidden) CHECK_FALSE(t.leaks("cobs", m));
    for (const auto& m : kAboutP1Only) CHECK_FALSE(t.leaks("cobs", m));
    CHECK_FALSE(t.leaks("cobs", "The vault"));
    CHECK_FALSE(t.leaks("cobs", "Goblin"));
    // what the DM sees is not emptied by any of this
    for (const auto& m : {kHiddenName, kHiddenHp, kHiddenCondition, kResource}) CHECK(t.leaks("dmc", m));
}

TEST_CASE("a log line about a hidden monster does not carry its name", "[session][secrets][req-SESSION-002]") {
    Table t;
    runTheSession(t);
    // the lines are still there for the table (that something came, hurt and left), without the name
    CHECK(t.leaks("c2", "Unknown Creature"));
    CHECK_FALSE(t.leaks("c2", kHiddenName));
    CHECK_FALSE(t.leaks("c3", kHiddenName));
}

TEST_CASE("an event the player may not see tells them only that the room moved on", "[session][secrets][req-SESSION-002]") {
    Table t;
    t.hello("dmc", "dm", {"dm"});
    t.hello("c2", "p2", {"player"});
    t.hello("c1", "p1", {"player"});
    t.seen["c2"].clear();
    REQUIRE(t.dm({{"kind", "dm.apply_effect"},
                  {"targets", nlohmann::json::array({"p1"})},
                  {"effect",
                   {{"id", kSecretEffectId},
                    {"name", nullptr},
                    {"description", nullptr},
                    {"source", nullptr},
                    {"visibility", "secret"},
                    {"components", nlohmann::json::array({{{"stat", "ac"}, {"operation", "add"}, {"value", -2}}})},
                    {"duration", {{"unit", "manual"}}}}}})["status"] == "applied");
    // the frame p2 got is a revision number and nothing else: no who, no what, no audit line
    std::vector<nlohmann::json> frames;
    size_t from = 0;
    const std::string& all = t.seen["c2"];
    while (from < all.size()) {
        const size_t end = all.find('\n', from);
        frames.push_back(nlohmann::json::parse(all.substr(from, end - from)));
        from = end + 1;
    }
    REQUIRE(frames.size() == 1);
    CHECK(frames[0]["type"] == "event");
    CHECK(frames[0]["event"].is_null());
    CHECK(frames[0].size() == 3);   // type, revision, event
}

TEST_CASE("a refusal says what is wrong with the request, not what the room holds", "[session][secrets][req-SESSION-002]") {
    Table t;
    runTheSession(t);
    t.seen.clear();
    // a player tries what only the DM may do, against the hidden monster, and with the hidden monster's id in every field
    const auto a = t.op("c2b", "p2", {{"kind", "dm.set_combatant_exact_hp"}, {"encounterId", "e"}, {"combatantId", "boss"}, {"current", 1}, {"max", 2}});
    CHECK(a["status"] == "forbidden");
    // garbage and unknown kinds, carrying markers of the player's own, are answered without repeating the room's state
    t.take(t.host.receive("c2b", R"({"type":"op","op":{"opId":"x","seq":9999,"body":{"kind":"player.nothing"}}})"));
    t.take(t.host.receive("c2b", "not json at all"));
    t.take(t.host.receive("c2b", R"({"type":"hello"})"));
    for (const auto& m : kEverythingHidden) CHECK_FALSE(t.leaks("c2b", m));
    for (const auto& m : kAboutP1Only) CHECK_FALSE(t.leaks("c2b", m));
}
