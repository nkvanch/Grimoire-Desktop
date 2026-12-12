// The takeover (decision 2 of 2026-11-25; D7 Task 4; CONTRACTS.md "The takeover"): when the host's computer goes, the co-host starts a room
// from its replica on the address it announced, everyone follows with the tokens they hold, an action in flight is applied once, and the DM's
// device brings back what the players were never shown.
#include "core/io/Sha256.h"
#include "core/ruleset/dnd5e/live/RoomReplica.h"
#include "core/ruleset/dnd5e/live/SealedTransport.h"
#include "tests/CohostTable.h"
#include "tests/RoomScript.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;
using cohosttest::Table;

namespace {

const char* kStandbyAddress = "10.0.0.2";
constexpr int kStandbyPort = 7744;

// a co-host's standby: the key its room will have, and where it can be reached
struct Standby {
    sealed::Key32 seed = sealed::freshSeed();
    std::string publicKey() const {
        const sealed::RoomKey key = sealed::roomKeyFromSeed(seed);
        return sealed::base64Encode(key.publicKey.data(), key.publicKey.size());
    }
};

void readyWithStandby(Table& t, const std::string& id, const Standby& standby) {
    auto& seat = t.seats[id];
    seat.toHost.push_back(seat.client->wire(seat.client->buildOp(
        OrderedJson{{"kind", "cohost.ready"}, {"address", kStandbyAddress}, {"port", kStandbyPort}, {"roomPublicKey", standby.publicKey()}})));
    t.settle();
}

// the host's computer is gone: the co-host starts the room from its replica, keeping its own seat
void takeOver(Table& t, const std::string& cohost, const Standby& standby) {
    REQUIRE(t.seats[cohost].client->replica().has_value());
    const RoomReplica replica = *t.seats[cohost].client->replica();
    std::vector<std::string> keep;
    for (const auto& c : replica.state["participants"][cohost]["capabilities"])
        if (c == "dm" || c == "player") keep.push_back(c.get<std::string>());
    SessionHost::Options o;
    o.sessionId = "ignored: the replica's";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    o.now = [&t] { return t.clock; };
    o.takeOverFrom = replica;
    o.roomSeed = standby.seed;
    t.host = std::make_unique<SessionHost>(std::move(o));
    t.host->registerLocalHost(cohost, cohost, keep);
    t.seats.erase(cohost);   // it is the host now, not a guest
    for (auto& [id, seat] : t.seats) {
        seat.toHost.clear();
        seat.toPeer.clear();
        seat.client->closed();
    }
}

// a guest follows the co-host it was told of: a new connection to the new room, with the key it was given
void follow(Table& t, const std::string& id) {
    auto& seat = t.seats[id];
    const auto where = seat.client->followCohost();
    REQUIRE(where.has_value());
    CHECK(where->first == kStandbyAddress);
    CHECK(where->second == kStandbyPort);
    seat.conn += "-after";
    seat.client->connecting();
    seat.toHost.push_back(seat.client->openingFrame());
    t.settle();
}

// the usual table: this computer only hosts; the DM's device "d" is co-host (the rule prefers it), so its replica is the DM's whole view
void dmCohostTable(Table& t, const Standby& standby) {
    t.join("d");
    t.route(t.host->localOp("host", OrderedJson{{"kind", "host.assign_capabilities"}, {"participantId", "d"}, {"capabilities", {"dm"}}}));
    t.settle();
    t.join("b");
    readyWithStandby(t, "d", standby);
    REQUIRE(t.cohost() == std::optional<std::string>("d"));
}

OrderedJson suggest(const std::string& id) {
    return OrderedJson{{"kind", "player.suggest_rule"}, {"suggestionId", id}, {"rule", "flanking"}, {"proposedValue", "on"}, {"note", "n"}};
}

}   // namespace

TEST_CASE("the co-host announcement is signed by the room and checked by the client", "[session][takeover][decision2]") {
    const sealed::Key32 roomSeed = sealed::freshSeed();
    const sealed::RoomKey room = sealed::roomKeyFromSeed(roomSeed);
    const Standby standby;
    const OrderedJson a = signedCohostAnnouncement(room, "s", "a", kStandbyAddress, kStandbyPort, standby.publicKey());
    CHECK(checkCohostAnnouncement(room.publicKey, "s", a));
    CHECK_FALSE(checkCohostAnnouncement(room.publicKey, "another-session", a));   // signed for one session only
    // a field with a line break could be read two ways: never signed, never accepted
    const std::string twoLines = std::string(kStandbyAddress) + "\n7744";
    OrderedJson split = signedCohostAnnouncement(room, "s", "a", twoLines, kStandbyPort, standby.publicKey());
    CHECK_FALSE(checkCohostAnnouncement(room.publicKey, "s", split));
    for (const auto& [member, value] : std::vector<std::pair<std::string, OrderedJson>>{
             {"sessionId", "s2"}, {"participantId", "b"}, {"address", "10.6.6.6"}, {"port", 1}, {"roomPublicKey", Standby().publicKey()}}) {
        OrderedJson tampered = a;
        tampered[member] = value;
        INFO(member);
        CHECK_FALSE(checkCohostAnnouncement(room.publicKey, "s", tampered));
    }
    CHECK_FALSE(checkCohostAnnouncement(sealed::roomKeyFromSeed(sealed::freshSeed()).publicKey, "s", a));   // another room's

    // in a room: every sealed guest is told where the co-host can be reached, signed by the room it already trusts
    Table t(true);
    t.join("a");
    t.join("b");
    readyWithStandby(t, "a", standby);
    REQUIRE(t.cohost() == std::optional<std::string>("a"));
    // a ready whose address has a line break is refused
    auto& aSeat = t.seats["a"];
    aSeat.toHost.push_back(aSeat.client->wire(aSeat.client->cohostReadyFrame(twoLines, kStandbyPort, standby.publicKey())));
    t.settle();
    bool malformed = false;
    for (const auto& [opId, outcome] : aSeat.client->outcomes()) malformed = malformed || outcome.reason == "malformed";
    CHECK(malformed);
    REQUIRE(t.seats["b"].client->cohostAnnouncement().has_value());
    CHECK((*t.seats["b"].client->cohostAnnouncement())["address"] == kStandbyAddress);
    // how long a guest waits for the host before following, set by the host (a phone that may sleep asks for longer); not signed, the channel is
    CHECK((*t.seats["b"].client->cohostAnnouncement())["graceSeconds"] == 5);
    OrderedJson longer = a;
    longer["graceSeconds"] = 15;
    CHECK(checkCohostAnnouncement(room.publicKey, "s", longer));
    // a co-host that has not said where it can be reached is announced to no one, and a guest forgets one that is no longer co-host
    t.ready("a", false);
    CHECK_FALSE(t.seats["b"].client->cohostAnnouncement().has_value());
}

TEST_CASE("a room taken over accepts everyone's token and keeps their seats", "[session][takeover][decision2]") {
    Table t(false);   // this computer only hosts
    t.join("d");
    t.route(t.host->localOp("host", OrderedJson{{"kind", "host.assign_capabilities"}, {"participantId", "d"}, {"capabilities", {"dm"}}}));
    t.settle();
    t.join("a");
    t.join("b");
    const Standby standby;
    readyWithStandby(t, "a", standby);
    REQUIRE(t.cohost() == std::optional<std::string>("a"));   // d is not ready: the earliest ready one
    const std::string bToken = *t.seats["b"].client->token();
    takeOver(t, "a", standby);
    follow(t, "b");
    REQUIRE(t.seats["b"].client->status() == SessionPeerClient::Status::Connected);
    CHECK(*t.seats["b"].client->token() == bToken);   // the same identity, the same token
    const auto caps = [&](const std::string& id) { return t.host->state()["participants"][id]["capabilities"].dump(); };
    CHECK(caps("b") == R"(["player"])");
    CHECK(caps("a") == R"(["host","player"])");
    CHECK(caps("d") == R"(["dm"])");   // still the DM, back when its device is
    CHECK(caps("host") == "[]");   // the computer that is gone hosts nothing now
    follow(t, "d");
    CHECK(t.seats["d"].client->status() == SessionPeerClient::Status::Connected);
    // a hello with a wrong token for someone in the room is turned away
    const auto out = t.host->receive("raw", nlohmann::json{{"type", "hello"},
                                                           {"participantId", "b"},
                                                           {"token", "not-the-token"},
                                                           {"nickname", "b"},
                                                           {"requestedCapabilities", {"player"}},
                                                           {"lastRevision", 0}}
                                                .dump());
    bool refused = false;
    for (const auto& o : out)   // on a plain connection it is turned away before its token is even read: the room takes sealed ones only
        refused = refused || o.frame.find("authentication failed") != std::string::npos || o.frame.find("unsupported-packet") != std::string::npos;
    CHECK(refused);
}

TEST_CASE("an action in flight is applied once across a takeover", "[session][takeover][decision2]") {
    Table t(false);
    const Standby standby;
    dmCohostTable(t, standby);
    auto& b = t.seats["b"];
    // applied by the old room, its answer lost with it
    b.toHost.push_back(b.client->wire(b.client->buildOp(suggest("sg1"))));
    while (!b.toHost.empty()) {
        const std::string f = b.toHost.front();
        b.toHost.pop_front();
        for (const auto& out : t.host->receive(b.conn, f))   // what the room sent b is lost; the others get theirs
            if (out.conn != b.conn) t.route({out});
    }
    t.route(t.host->checkCohost());   // a second later the co-host has it
    while (!t.seats["d"].toPeer.empty()) {
        const std::string f = t.seats["d"].toPeer.front();
        t.seats["d"].toPeer.pop_front();
        t.seats["d"].client->onFrame(f);
    }
    REQUIRE(t.seats["d"].client->replica()->state["ruleSuggestions"].contains("sg1"));
    takeOver(t, "d", standby);
    // built while the room was gone: the old room never saw it
    t.seats["b"].client->buildOp(suggest("sg2"));
    follow(t, "b");
    const auto& outcomes = t.seats["b"].client->outcomes();
    REQUIRE(outcomes.size() == 2);
    for (const auto& [opId, outcome] : outcomes) CHECK(outcome.status == "applied");
    int duplicates = 0;
    for (const auto& [opId, outcome] : outcomes) duplicates += outcome.duplicate ? 1 : 0;
    CHECK(duplicates == 1);   // sg1, answered from what the old room had answered
    CHECK(t.host->state()["ruleSuggestions"].size() == 2);
}

TEST_CASE("the DM's device brings back the hidden parts", "[session][takeover][decision2]") {
    Table t(false);
    t.join("d");
    t.route(t.host->localOp("host", OrderedJson{{"kind", "host.assign_capabilities"}, {"participantId", "d"}, {"capabilities", {"dm"}}}));
    t.settle();
    t.join("a");
    t.join("b");
    const Standby standby;
    readyWithStandby(t, "a", standby);
    const nlohmann::json nothing = {{"name", false}, {"hpState", false}, {"exactHp", false}, {"ac", false}, {"conditions", false}};
    auto& d = t.seats["d"];
    d.toHost.push_back(d.client->wire(d.client->buildOp(OrderedJson{
        {"kind", "dm.activate_encounter"},
        {"encounter",
         {{"id", "e"},
          {"name", "The vault"},
          {"combatants", OrderedJson::array({{{"id", "boss"}, {"name", roomscript::kHiddenName}, {"hpState", "healthy"}, {"visibility", nothing}}})}}}})));
    t.settle();
    t.route(t.host->checkCohost());
    t.settle();
    CHECK(replicaToJson(*t.seats["a"].client->replica()).dump().find(roomscript::kHiddenName) == std::string::npos);
    const OrderedJson dmState = t.seats["d"].client->view();
    takeOver(t, "a", standby);
    follow(t, "b");
    follow(t, "d");
    CHECK(t.host->state().dump().find(roomscript::kHiddenName) == std::string::npos);   // the new room was never told
    // a player cannot send it
    auto& b = t.seats["b"];
    b.toHost.push_back(b.client->wire(b.client->buildOp(OrderedJson{{"kind", "dm.restore"}, {"state", dmState}})));
    t.settle();
    bool forbidden = false;
    for (const auto& [opId, outcome] : b.client->outcomes()) forbidden = forbidden || outcome.status == "forbidden";
    CHECK(forbidden);
    // the DM's device sends what it kept
    auto& dm = t.seats["d"];
    dm.toHost.push_back(dm.client->wire(dm.client->buildOp(OrderedJson{{"kind", "dm.restore"}, {"state", dmState}})));
    t.settle();
    CHECK(t.host->projectState("d").dump().find(roomscript::kHiddenName) != std::string::npos);
    CHECK(t.host->projectState("b").dump().find(roomscript::kHiddenName) == std::string::npos);
    CHECK(t.seats["b"].client->view().dump().find(roomscript::kHiddenName) == std::string::npos);
    CHECK(t.host->state()["participants"]["a"]["capabilities"].dump() == R"(["host","player"])");   // who is here is the room's, not the DM's copy
}

TEST_CASE("when the host was the DM the room goes on with the players' view, and the DM restores on coming back", "[session][takeover][decision2]") {
    Table t(true);   // the host's computer is the DM's
    t.join("a");
    t.join("b");
    const Standby standby;
    readyWithStandby(t, "a", standby);
    const nlohmann::json nothing = {{"name", false}, {"hpState", false}, {"exactHp", false}, {"ac", false}, {"conditions", false}};
    t.route(t.host->localOp(
        "host", OrderedJson{{"kind", "dm.activate_encounter"},
                            {"encounter",
                             {{"id", "e"},
                              {"name", "The vault"},
                              {"combatants",
                               OrderedJson::array({{{"id", "boss"}, {"name", roomscript::kHiddenName}, {"hpState", "healthy"}, {"visibility", nothing}}})}}}}));
    t.settle();
    t.route(t.host->checkCohost());
    t.settle();
    const OrderedJson oldRoom = t.host->state();
    const std::string hostToken = t.hostToken;
    takeOver(t, "a", standby);
    follow(t, "b");
    for (const auto& [id, p] : t.host->state()["participants"].items())
        if (p.value("connected", false)) CHECK(p["capabilities"].dump().find("\"dm\"") == std::string::npos);   // no DM here now
    CHECK(t.host->projectState("b").dump().find(roomscript::kHiddenName) == std::string::npos);
    // the old host's computer comes back: it joins the new room as the participant it was, with its own token, and restores
    SessionPeerClient::Config c{"host", "Table", {}, hostToken};
    c.knownRoomKey = standby.publicKey();
    Table::Seat seat;
    seat.client = std::make_unique<SessionPeerClient>(c);
    seat.conn = "c-host-back";
    seat.client->connecting();
    seat.toHost.push_back(seat.client->openingFrame());
    t.seats["host"] = std::move(seat);
    t.settle();
    REQUIRE(t.seats["host"].client->status() == SessionPeerClient::Status::Connected);
    CHECK(t.host->state()["participants"]["host"]["capabilities"].dump() == R"(["dm"])");
    auto& back = t.seats["host"];
    back.toHost.push_back(back.client->wire(back.client->buildOp(OrderedJson{{"kind", "dm.restore"}, {"state", oldRoom}})));
    t.settle();
    CHECK(t.host->projectState("host").dump().find(roomscript::kHiddenName) != std::string::npos);
    CHECK(t.seats["b"].client->view().dump().find(roomscript::kHiddenName) == std::string::npos);
}

TEST_CASE("a takeover keeps every action exactly once, wherever the host's computer goes", "[session][takeover][faults][decision2]") {
    // the host is cut after every number of frames delivered; when the co-host has a replica and the guest was told where it is, it takes over
    int takeovers = 0;
    for (int cutAt = 0; cutAt < 80; ++cutAt) {
        Table t(false);
        const Standby standby;
        dmCohostTable(t, standby);
        auto& b = t.seats["b"];
        for (int i = 1; i <= 3; ++i) b.toHost.push_back(b.client->wire(b.client->buildOp(suggest("s" + std::to_string(i)))));
        // deliver one frame at a time, the window's second-by-second replica after each
        int delivered = 0;
        bool moved = true;
        while (moved && delivered < cutAt) {
            moved = false;
            for (auto& [id, seat] : t.seats) {
                if (!seat.toHost.empty()) {
                    const std::string f = seat.toHost.front();
                    seat.toHost.pop_front();
                    t.route(t.host->receive(seat.conn, f));
                    moved = true;
                    break;
                }
                if (!seat.toPeer.empty()) {
                    const std::string f = seat.toPeer.front();
                    seat.toPeer.pop_front();
                    for (const auto& reply : seat.client->onFrame(f)) {
                        const std::string wire = seat.client->wire(reply);
                        if (!wire.empty()) seat.toHost.push_back(wire);
                    }
                    moved = true;
                    break;
                }
            }
            if (moved) ++delivered;
            t.route(t.host->checkCohost());
        }
        if (!t.seats["d"].client->replica() || !t.seats["b"].client->cohostAnnouncement()) continue;
        ++takeovers;
        takeOver(t, "d", standby);
        follow(t, "b");
        INFO("cut after " << cutAt << " frames");
        for (const auto& [opId, outcome] : t.seats["b"].client->outcomes()) UNSCOPED_INFO(opId << " " << outcome.status << " " << outcome.reason);
        UNSCOPED_INFO("pending " << t.seats["b"].client->pendingOps() << " status " << int(t.seats["b"].client->status()) << " error "
                                 << t.seats["b"].client->lastError());
        REQUIRE(t.seats["b"].client->outcomes().size() == 3);
        for (const auto& [opId, outcome] : t.seats["b"].client->outcomes()) CHECK(outcome.status == "applied");
        CHECK(t.host->state()["ruleSuggestions"].size() == 3);
        CHECK(t.seats["b"].client->pendingOps() == 0);
    }
    CHECK(takeovers > 20);
}

// found by the security review of 2026-11-26: a DM's app restored what it hid to whoever took the room over, a player's device included; and then
// that it decided from the capabilities the new host claims in its own view, which that host could forge. It now decides from what this device
// trusted before the takeover: the co-host the old room announced (signed), and whether it held dm in this device's own view then.
TEST_CASE("the DM's app restores by itself only to a room its own side hosts", "[session][takeover][decision2]") {
    const auto view = [](const char* otherCaps) {
        return OrderedJson{
            {"participants",
             {{"me", {{"capabilities", {"dm"}}}}, {"other", {{"capabilities", OrderedJson::parse(otherCaps)}}}, {"p", {{"capabilities", {"player"}}}}}}};
    };
    // before the takeover: was the announced co-host a DM in this device's own view?
    CHECK(trustedRestoreHost(view(R"(["dm"])"), "other") == "other");
    CHECK(trustedRestoreHost(view(R"(["player"])"), "other").empty());   // a player
    CHECK(trustedRestoreHost(view(R"(["dm"])"), "nobody").empty());
    // after: the room must be hosted by that one, or by this device, and by one host only
    CHECK(restoreGoesToDm(view(R"(["host","dm"])"), "me", "other"));
    CHECK_FALSE(restoreGoesToDm(view(R"(["host","dm"])"), "me", ""));   // it claims dm now, but was not a DM this device knew: never by itself
    CHECK_FALSE(restoreGoesToDm(view(R"(["host","player"])"), "me", ""));
    // a guest is never its own host: a view that says so is forged, and gets a question, not the DM's secrets (security review, 2026-11-26)
    OrderedJson selfHosts = view(R"(["player"])");
    selfHosts["participants"]["me"]["capabilities"] = OrderedJson::array({"host", "dm"});
    CHECK_FALSE(restoreGoesToDm(selfHosts, "me", ""));
    CHECK_FALSE(restoreGoesToDm(selfHosts, "me", "other"));
    OrderedJson twoHosts = view(R"(["host","dm"])");
    twoHosts["participants"]["p"]["capabilities"] = OrderedJson::array({"host", "player"});
    CHECK_FALSE(restoreGoesToDm(twoHosts, "me", "other"));   // more than one host: not a room to trust
    CHECK_FALSE(restoreGoesToDm(OrderedJson::object(), "me", "other"));   // nothing known: never
}

// from the phone's security review (2026-11-26): a restore that took every member let a DM rewrite what is not theirs (the room's history, the
// players' characters, their device keys, the room's settings), and one bad record broke every view for good. It now takes the fights and the
// effects only, from a DM of the room the replica came from, once, each record checked.
TEST_CASE("dm.restore takes the fights and effects only, once, from a DM of the room that was taken over", "[session][takeover][decision2]") {
    Table t(false);
    const Standby standby;
    t.join("d");
    t.route(t.host->localOp("host", OrderedJson{{"kind", "host.assign_capabilities"}, {"participantId", "d"}, {"capabilities", {"dm"}}}));
    t.settle();
    t.join("a");
    t.join("b");
    readyWithStandby(t, "a", standby);
    REQUIRE(t.cohost() == std::optional<std::string>("a"));   // d is not ready: a player's device holds the replica
    t.route(t.host->checkCohost());
    t.settle();
    const auto answer = [&](const std::string& id) { return t.seats[id].client->outcomes(); };
    const auto lastOutcome = [&](const std::string& id) {
        SessionPeerClient::OpOutcome latest;
        for (const auto& [opId, o] : answer(id))
            if (o.seq >= latest.seq) latest = o;
        return latest;
    };
    const auto restore = [&](const std::string& id, const OrderedJson& state) {
        auto& seat = t.seats[id];
        seat.toHost.push_back(seat.client->wire(seat.client->buildOp(OrderedJson{{"kind", "dm.restore"}, {"state", state}})));
        t.settle();
        return lastOutcome(id);
    };
    // in a room that was never taken over there is nothing to restore
    CHECK(restore("d", t.seats["d"].client->view()).reason == "not-restorable");

    OrderedJson kept = t.seats["d"].client->view();
    kept["encounters"]["e"] = OrderedJson{{"id", "e"},
                                          {"name", "The vault"},
                                          {"active", true},
                                          {"combatants", OrderedJson::array({{{"id", "boss"}, {"name", "Kept"}}})},
                                          {"turnOrder", OrderedJson::array()},
                                          {"currentTurnIndex", nullptr},
                                          {"round", 1}};
    kept["roomName"] = "Taken by the DM";   // not the DM's to change
    kept["ended"] = true;
    takeOver(t, "a", standby);
    follow(t, "b");
    follow(t, "d");
    // a record not of its kind: the whole restore is refused
    OrderedJson bad = kept;
    bad["encounters"]["e"]["id"] = "not-e";
    CHECK(restore("d", bad).reason == "malformed");
    OrderedJson noTurn = kept;   // a fight with no turn pointer at all: the phone's check refuses it too (cohost.ts)
    noTurn["encounters"]["e"].erase("currentTurnIndex");
    CHECK(restore("d", noTurn).reason == "malformed");
    CHECK(restore("d", kept).status == "applied");
    CHECK(t.host->state()["encounters"]["e"]["combatants"][0]["name"] == "Kept");
    CHECK(t.host->state()["ended"] == false);   // the room's own
    CHECK(t.host->state().value("roomName", OrderedJson()) != "Taken by the DM");
    CHECK(restore("d", kept).reason == "not-restorable");   // once
    // one made DM in the new room was not a DM of the room the replica came from
    t.route(t.host->localOp("a", OrderedJson{{"kind", "host.assign_capabilities"}, {"participantId", "b"}, {"capabilities", {"dm"}}}));
    t.settle();
    CHECK(restore("b", kept).reason == "not-restorable");
}

// from the phone's review (2026-11-26): the co-host cannot know whether the old room let plain devices in, and followers come sealed, so a room
// taken over takes sealed connections only
TEST_CASE("a room taken over takes sealed connections only", "[session][takeover][decision2]") {
    Table t(true);
    t.join("a");
    t.join("plain", false);
    const Standby standby;
    readyWithStandby(t, "a", standby);
    t.route(t.host->checkCohost());
    t.settle();
    takeOver(t, "a", standby);
    auto& plain = t.seats["plain"];
    plain.conn += "-after";
    plain.client->connecting();
    plain.toHost.push_back(plain.client->openingFrame());
    t.settle();
    CHECK(plain.client->status() != SessionPeerClient::Status::Connected);
}

// The old host's "taken over" check: something answering where the co-host said it would be counts only when it answers as this very room
// (its peek_result names the same session and it has not ended), so a stale address, or another room there now, says nothing (backlog: the
// check was firmed up as the phone's runtime.checkTakenOver did)
TEST_CASE("a peek answer shows the room taken over only when it is the same session, not ended", "[session][takeover]") {
    const OrderedJson same = OrderedJson::parse(R"({"type":"peek_result","sessionId":"s1","ended":false,"roomName":"Table"})");
    CHECK(peekShowsRoom(same, "s1"));
    CHECK(peekShowsRoom(OrderedJson::parse(R"({"type":"peek_result","sessionId":"s1"})"), "s1"));   // an old room that says nothing of ending
    CHECK_FALSE(peekShowsRoom(same, "s2"));   // another room answers at that address now
    CHECK_FALSE(peekShowsRoom(OrderedJson::parse(R"({"type":"peek_result","sessionId":"s1","ended":true})"), "s1"));
    CHECK_FALSE(peekShowsRoom(OrderedJson::parse(R"({"type":"error","message":"hello required"})"), "s1"));
    CHECK_FALSE(peekShowsRoom(OrderedJson(nullptr), "s1"));
    CHECK_FALSE(peekShowsRoom(same, ""));
}
