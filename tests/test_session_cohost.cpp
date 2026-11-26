// The co-host (decision 2 of 2026-11-25; D7 Task 2; CONTRACTS.md, "The co-host"): one participant ready to take the room over if the
// host's computer goes, picked by a rule or by the host, with no DM powers. Eligible only when connected, sealed, reading the replica and
// cohost packets, and ready (cohost.ready in the last 30 seconds, no cohost.unready since).
#include "core/ruleset/dnd5e/live/SessionHost.h"
#include "core/ruleset/dnd5e/live/SessionPeerClient.h"
#include "tests/CohostTable.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

using namespace grimoire;

using cohosttest::Table;

TEST_CASE("the DM is the co-host by default when the host is not the DM", "[session][cohost][decision2]") {
    Table t(false);
    t.join("a");
    t.ready("a");
    CHECK(t.cohost() == std::optional<std::string>("a"));   // the earliest eligible while no DM is here
    t.join("b");
    t.ready("b");
    t.route(t.host->localOp("host", OrderedJson{{"kind", "host.assign_capabilities"}, {"participantId", "b"}, {"capabilities", {"dm"}}}));
    t.settle();
    CHECK(t.cohost() == std::optional<std::string>("b"));   // the DM, being eligible
    bool said = false;
    for (const auto& a : t.host->state()["audit"]) said = said || a.value("text", std::string()) == "b is the co-host";
    CHECK(said);
}

TEST_CASE("when the host is the DM the earliest eligible joiner is the co-host, and the next takes over when it leaves", "[session][cohost][decision2]") {
    Table t(true);
    t.join("plain", false);   // a plain connection: never eligible
    t.join("a");
    t.join("b");
    t.ready("b");
    CHECK(t.cohost() == std::optional<std::string>("b"));   // a is not ready yet
    t.ready("a");
    CHECK(t.cohost() == std::optional<std::string>("b"));   // the co-host does not move while it stays eligible
    t.leave("b");
    CHECK(t.cohost() == std::optional<std::string>("a"));
    t.ready("a", false);   // gone to the background
    CHECK_FALSE(t.cohost());
}

TEST_CASE("a ready lapses after 30 seconds without renewal", "[session][cohost][decision2]") {
    Table t(true);
    t.join("a");
    t.ready("a");
    REQUIRE(t.cohost() == std::optional<std::string>("a"));
    t.clock += 29000;
    t.host->checkCohost();
    CHECK(t.cohost() == std::optional<std::string>("a"));
    t.clock += 2000;
    t.route(t.host->checkCohost());
    CHECK_FALSE(t.cohost());
}

TEST_CASE("the host may choose another co-host, and the rule returns when that one is no longer eligible", "[session][cohost][decision2]") {
    Table t(true);
    t.join("a");
    t.join("b");
    t.ready("a");
    t.ready("b");
    REQUIRE(t.cohost() == std::optional<std::string>("a"));
    t.route(t.host->localOp("host", OrderedJson{{"kind", "host.assign_capabilities"}, {"participantId", "b"}, {"capabilities", {"player", "cohost"}}}));
    t.settle();
    CHECK(t.cohost() == std::optional<std::string>("b"));
    const auto caps = t.host->state()["participants"]["a"]["capabilities"].dump();
    CHECK(caps.find("cohost") == std::string::npos);   // only one
    t.leave("b");
    CHECK(t.cohost() == std::optional<std::string>("a"));
}

TEST_CASE("a hello cannot ask to be co-host, a co-host has no DM powers, and a hotspot room has none", "[session][cohost][decision2]") {
    Table t(true);
    t.join("a");
    t.ready("a");
    REQUIRE(t.cohost() == std::optional<std::string>("a"));
    CHECK(t.host->projectState("a").value("encounters", OrderedJson::object()).empty());   // a player's view
    std::string answer;
    t.seats["a"].toHost.push_back(t.seats["a"].client->wire(
        t.seats["a"].client->buildOp(OrderedJson{{"kind", "dm.add_session_log"}, {"entryId", "x"}, {"logKind", "custom_note"}, {"text", "n"}})));
    t.settle();
    for (const auto& [id, outcome] : t.seats["a"].client->outcomes()) answer = outcome.status;
    CHECK(answer == "forbidden");

    Table hotspot(true, true);
    hotspot.join("a");
    hotspot.ready("a");
    CHECK_FALSE(hotspot.cohost());   // losing the host loses the network: no takeover offered

    // asking for it in hello does nothing
    SessionHost::Options o;
    o.sessionId = "s2";
    SessionHost plain(std::move(o));
    plain.receive("c", nlohmann::json{{"type", "hello"},
                                      {"participantId", "x"},
                                      {"token", nullptr},
                                      {"nickname", "x"},
                                      {"requestedCapabilities", {"player", "cohost"}},
                                      {"lastRevision", 0}}
                           .dump());
    CHECK(plain.state()["participants"]["x"]["capabilities"].dump().find("cohost") == std::string::npos);
}

// from the phone's review (2026-11-26): a device still waiting to be let in (it asked for DM and holds no role) could make itself co-host and be
// sent the replica
TEST_CASE("a participant with no role is never the co-host", "[session][cohost][decision2]") {
    Table t(true);
    SessionPeerClient::Config c{"w", "w", {}, std::nullopt};   // asks for nothing it is given: no player, no dm
    Table::Seat seat;
    seat.client = std::make_unique<SessionPeerClient>(c);
    seat.conn = "c-w";
    seat.client->connecting();
    seat.toHost.push_back(seat.client->openingFrame());
    t.seats["w"] = std::move(seat);
    t.settle();
    t.ready("w");
    CHECK_FALSE(t.cohost());
    CHECK_FALSE(t.seats["w"].client->replica().has_value());
}

// a co-host checks token proofs offline, so a token must not be guessable from its proof: at least 120 bits of randomness (phone review, 2026-11-26)
TEST_CASE("a room's tokens carry at least 120 bits", "[session][cohost][decision2]") {
    SessionHost::Options o;
    o.sessionId = "s";
    SessionHost host(std::move(o));
    const std::string token = host.registerLocalHost("h", "h");
    const std::string random = token.substr(token.find('_') + 1);
    CHECK(static_cast<double>(random.size()) * std::log2(36.0) >= 120.0);
}
