// The replica (decision 2 of 2026-11-25; D7 Task 3; CONTRACTS.md "The replica"): what the co-host keeps to take the room over. It is the
// room as the co-host already sees it, the proofs of everyone's tokens (never the tokens), the op numbering and the answers already given.
// Sent only to the co-host, only on its sealed connection; never DM content.
#include "core/io/Sha256.h"
#include "core/ruleset/dnd5e/live/RoomReplica.h"
#include "core/ruleset/dnd5e/live/SessionHost.h"
#include "core/ruleset/dnd5e/live/SessionPeerClient.h"
#include "tests/CohostTable.h"
#include "tests/RoomScript.h"

#include <catch2/catch_test_macros.hpp>

#include <deque>

using namespace grimoire;
using namespace roomscript;

namespace {

// a sealed app joined to RoomScript's room as a player, ready to take over; frames to and from it go through the table's own books
struct SealedGuest {
    Table& t;
    SessionPeerClient client;
    std::deque<std::string> inbox;
    bool pumping = false;

    SealedGuest(Table& table, const std::string& id)
        : t(table), client([&] {
              SessionPeerClient::Config c{id, id, {"player"}, std::nullopt};
              c.resumeSecret = "resume-secret-of-the-co-host-0123456789";
              return c;
          }()) {
        const auto before = t.onSent;
        t.onSent = [this, before](const Outbound& o) {
            if (before) before(o);
            if (o.conn == "cco") inbox.push_back(o.frame);
        };
        client.connecting();
        t.take(t.host.receive("cco", client.openingFrame()));
        pump();
        sendRaw(client.cohostReadyFrame());
    }
    void sendRaw(const std::string& frame) {
        const std::string wire = client.wire(frame);
        if (!wire.empty()) t.take(t.host.receive("cco", wire));
        pump();
    }
    void pump() {
        if (pumping) return;
        pumping = true;
        while (!inbox.empty()) {
            const std::string f = inbox.front();
            inbox.pop_front();
            for (const auto& reply : client.onFrame(f)) {
                const std::string wire = client.wire(reply);
                if (!wire.empty()) t.take(t.host.receive("cco", wire));
            }
        }
        pumping = false;
    }
};

}   // namespace

TEST_CASE("the replica carries no DM content", "[session][replica][decision2]") {
    Table t;
    SealedGuest co(t, "co");
    t.afterOp = [&](const std::string&) { co.pump(); };
    runTheSession(t);
    t.take(t.host.checkCohost());   // what changed since the last replica is sent
    co.pump();
    REQUIRE(t.host.cohostId() == std::optional<std::string>("co"));
    REQUIRE(co.client.replica().has_value());
    const std::string sent = replicaToJson(*co.client.replica()).dump();
    for (const auto& m :
         {kHiddenName, kHiddenHp, kHiddenAc, kHiddenCondition, kResource, kSecretEffectId, kRequestLabel, kRewardLabel, kSuggestionNote, kPrivateEffectName}) {
        INFO("the replica holds " << m);
        CHECK(sent.find(m) == std::string::npos);
    }
    // and it is the room as players see it, not an empty one
    CHECK(sent.find("The vault") != std::string::npos);
    CHECK(sent.find("Goblin") != std::string::npos);
    CHECK(co.client.replica()->revision == t.host.state()["revision"].get<int64_t>());
}

TEST_CASE("the replica carries proofs, never tokens or resume keys", "[session][replica][decision2]") {
    Table t;
    t.hello("c1", "p1", {"player"});
    SealedGuest co(t, "co");
    t.take(t.host.checkCohost());
    co.pump();
    REQUIRE(co.client.replica().has_value());
    const RoomReplica& replica = *co.client.replica();
    const std::string sent = replicaToJson(replica).dump();
    for (const auto& [id, token] : t.tokens) CHECK(sent.find(token) == std::string::npos);
    CHECK(sent.find(*co.client.token()) == std::string::npos);
    CHECK(sent.find("resume-secret-of-the-co-host") == std::string::npos);
    CHECK(replica.tokenProofs.at("p1") == sha256Hex(t.tokens.at("p1")));
    CHECK(replica.tokenProofs.at("co") == sha256Hex(*co.client.token()));
    CHECK(replica.entryOrder == std::vector<std::string>{"host", "p1", "co"});
}

// found by the security review of 2026-11-26: the answers held the room's reasons for everyone's actions, and the DM's device id
TEST_CASE("the replica keeps the reasons of the co-host's own answers only, and not the DM's device", "[session][replica][decision2]") {
    cohosttest::Table t(false);
    t.join("d");
    t.route(t.host->localOp("host", OrderedJson{{"kind", "host.assign_capabilities"}, {"participantId", "d"}, {"capabilities", {"dm"}}}));
    t.settle();
    t.join("a");
    t.join("b");
    t.ready("a");
    // b and a each have an action refused (a player may not end the session), and the DM one
    for (const char* id : {"a", "b", "d"}) {
        auto& seat = t.seats[id];
        seat.toHost.push_back(seat.client->wire(seat.client->buildOp(OrderedJson{{"kind", "host.end_session"}})));
    }
    t.settle();
    t.route(t.host->checkCohost());
    t.settle();
    REQUIRE(t.cohost() == std::optional<std::string>("a"));
    const RoomReplica& replica = *t.seats["a"].client->replica();
    const auto reasons = [&](const std::string& id) {
        int n = 0;
        for (const auto& answer : replica.answered.at(id)) n += answer.contains("reason") ? 1 : 0;
        return n;
    };
    CHECK(reasons("a") == 1);   // its own refusal, with why
    CHECK(reasons("b") == 0);   // another's: the id and the outcome only
    CHECK(reasons("d") == 0);
    CHECK(replica.answered.at("b").size() == 1);
    CHECK(replica.deviceIds.count("d") == 0);   // the DM's device is not told to the co-host
}

TEST_CASE("the replica follows the room, and only the co-host is sent it", "[session][replica][decision2]") {
    cohosttest::Table t(true);
    t.join("a");
    t.join("b");
    t.ready("a");
    REQUIRE(t.cohost() == std::optional<std::string>("a"));
    REQUIRE(t.seats["a"].client->replica().has_value());   // sent at once to a new co-host
    const int64_t first = t.seats["a"].client->replica()->revision;
    t.route(t.host->localOp("host", OrderedJson{{"kind", "dm.add_session_log"}, {"entryId", "x"}, {"logKind", "custom_note"}, {"text", "n"}}));
    t.settle();
    t.route(t.host->checkCohost());   // the window does this every second: replicas are sent at most that often
    t.settle();
    CHECK(t.seats["a"].client->replica()->revision > first);
    CHECK(t.seats["a"].client->replica()->answered.count("a") == 1);   // the ready it said, answered
    CHECK_FALSE(t.seats["b"].client->replica().has_value());   // not the co-host: sent none
    // a that stops being co-host keeps nothing and is sent nothing after
    t.ready("a", false);
    CHECK_FALSE(t.seats["a"].client->replica().has_value());
    t.route(t.host->localOp("host", OrderedJson{{"kind", "dm.add_session_log"}, {"entryId", "y"}, {"logKind", "custom_note"}, {"text", "m"}}));
    t.settle();
    t.route(t.host->checkCohost());
    t.settle();
    CHECK_FALSE(t.seats["a"].client->replica().has_value());
}

TEST_CASE("a plain or phone-shaped peer is never sent a replica", "[session][replica][decision2]") {
    cohosttest::Table t(true);
    t.join("plain", false);
    t.ready("plain");
    CHECK_FALSE(t.cohost());
    CHECK_FALSE(t.seats["plain"].client->replica().has_value());
    // a raw hello that does not say it reads the co-host packets, on any connection: never co-host, never sent one
    auto out = t.host->receive("raw", nlohmann::json{{"type", "hello"},
                                                     {"participantId", "phone"},
                                                     {"token", nullptr},
                                                     {"nickname", "Phone"},
                                                     {"requestedCapabilities", {"player"}},
                                                     {"lastRevision", 0}}
                                          .dump());
    out = t.host->receive("raw", nlohmann::json{{"type", "op"}, {"op", {{"opId", "phone:1"}, {"seq", 1}, {"body", {{"kind", "cohost.ready"}}}}}}.dump());
    const auto more = t.host->checkCohost();
    out.insert(out.end(), more.begin(), more.end());
    for (const auto& o : out) CHECK(o.frame.find("\"replica\"") == std::string::npos);
    CHECK_FALSE(t.cohost());
}

TEST_CASE("a replica round-trips, and a malformed one is refused", "[session][replica][decision2]") {
    RoomReplica r;
    r.state = OrderedJson{{"revision", 4}, {"participants", OrderedJson::object()}};
    r.tokenProofs["p1"] = std::string(64, 'a');
    r.deviceIds["p1"] = "dev-1";
    r.entryOrder = {"host", "p1"};
    r.nextSeq["p1"] = 3;
    r.answered["p1"] = {OrderedJson{{"opId", "p1:2"}, {"status", "applied"}}};
    r.revision = 4;
    const auto again = replicaFromJson(OrderedJson::parse(replicaToJson(r).dump()));
    REQUIRE(again.has_value());
    CHECK(replicaToJson(*again).dump() == replicaToJson(r).dump());

    CHECK_FALSE(replicaFromJson(OrderedJson::array()));
    CHECK_FALSE(replicaFromJson(OrderedJson{{"state", 1}}));
    OrderedJson badProof = replicaToJson(r);
    badProof["tokenProofs"]["p1"] = "not a proof";
    CHECK_FALSE(replicaFromJson(badProof));
    OrderedJson badSeq = replicaToJson(r);
    badSeq["nextSeq"]["p1"] = "three";
    CHECK_FALSE(replicaFromJson(badSeq));
    OrderedJson badOrder = replicaToJson(r);
    badOrder["entryOrder"] = OrderedJson::array({1, 2});
    CHECK_FALSE(replicaFromJson(badOrder));
}
