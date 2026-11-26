// A joining app keeps its own copy of the room, built from the welcome and then from each event the room sends it. Backlog 2/02 (found 2026-11-16):
// the client applied events with a reducer of its own that knew 7 fewer kinds than the host's and left the turn order alone when a combatant left, so
// its copy drifted from the room until the next full snapshot. Here a whole session is run (RoomScript.h) with a real SessionPeerClient on every
// connection, and after every action each client's copy must be what the room would show that participant (SessionHost::projectState).
#include "tests/RoomScript.h"
#include "core/ruleset/dnd5e/live/SessionPeerClient.h"

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <memory>
#include <set>

using namespace grimoire;
using namespace roomscript;

TEST_CASE("every joining app's copy of the room is the room's view for it, after every action", "[session][peer][drift]") {
    Table t;
    std::map<std::string, std::unique_ptr<SessionPeerClient>> peers;   // by connection
    std::set<std::string> closed;
    t.onSent = [&](const Outbound& o) {
        if (o.close) {
            closed.insert(o.conn);
            return;
        }
        if (o.frame.empty() || !t.who.count(o.conn)) return;
        auto& peer = peers[o.conn];
        if (!peer) {
            SessionPeerClient::Config config{t.who[o.conn], t.who[o.conn], {}, std::nullopt};
            config.sealed = false;
            peer = std::make_unique<SessionPeerClient>(config);
            peer->connecting();
        }
        for (const auto& reply : peer->onFrame(o.frame)) t.take(t.host.receive(o.conn, reply));   // a resync it asks for is answered
    };
    std::vector<std::string> drift;
    t.afterOp = [&](const std::string& kind) {
        for (const auto& [conn, peer] : peers) {
            if (closed.count(conn) || peer->status() != SessionPeerClient::Status::Connected) continue;
            OrderedJson mine = peer->view();
            OrderedJson room = t.host.projectState(t.who[conn]);
            if (mine != room) {
                std::string diff;
                for (auto it = room.begin(); it != room.end(); ++it)
                    if (!mine.contains(it.key()) || mine[it.key()] != it.value()) diff += " " + it.key();
                drift.push_back(kind + " -> " + conn + " (" + t.who[conn] + "):" + diff);
            }
        }
    };
    runTheSession(t);
    REQUIRE(peers.size() >= 4);   // the DM's, both players', and the computer that only hosts
    std::string all;
    for (const auto& d : drift) all += d + "\n";
    INFO(all);
    CHECK(drift.empty());
}
