#pragma once

// A room and its joining apps on in-memory links, for the co-host's tests (decision 2): every frame delivered in order until nothing is left.
#include "core/ruleset/dnd5e/live/SessionHost.h"
#include "core/ruleset/dnd5e/live/SessionPeerClient.h"

#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace grimoire::cohosttest {

struct Table {
    int64_t clock = 1000;
    std::unique_ptr<SessionHost> host;
    std::string hostToken;   // what the host's own participant was given, as the window keeps it
    struct Seat {
        std::unique_ptr<SessionPeerClient> client;
        std::string conn;
        std::deque<std::string> toHost, toPeer;
    };
    std::map<std::string, Seat> seats;

    explicit Table(bool hostIsDm, bool hostIsNetwork = false) {
        SessionHost::Options o;
        o.sessionId = "s";
        o.dmPolicy = SessionHost::DmPolicy::Manual;
        o.now = [this] { return clock; };
        o.hostIsNetwork = hostIsNetwork;
        host = std::make_unique<SessionHost>(std::move(o));
        hostToken = host->registerLocalHost("host", "Table", hostIsDm ? std::vector<std::string>{"dm"} : std::vector<std::string>{});
    }
    void route(const std::vector<Outbound>& outs) {
        for (const auto& out : outs)
            for (auto& [id, seat] : seats)
                if (seat.conn == out.conn) seat.toPeer.push_back(out.frame);
    }
    void settle() {
        for (bool moved = true; moved;) {
            moved = false;
            for (auto& [id, seat] : seats) {
                while (!seat.toHost.empty()) {
                    const std::string f = seat.toHost.front();
                    seat.toHost.pop_front();
                    route(host->receive(seat.conn, f));
                    moved = true;
                }
                while (!seat.toPeer.empty()) {
                    const std::string f = seat.toPeer.front();
                    seat.toPeer.pop_front();
                    for (const auto& reply : seat.client->onFrame(f)) {
                        const std::string wire = seat.client->wire(reply);
                        if (!wire.empty()) seat.toHost.push_back(wire);
                    }
                    moved = true;
                }
            }
        }
    }
    // joins, sealed or plain; a plain one cannot be co-host
    void join(const std::string& id, bool sealedLink = true) {
        SessionPeerClient::Config c{id, id, {"player"}, std::nullopt};
        c.sealed = sealedLink;
        Seat seat;
        seat.client = std::make_unique<SessionPeerClient>(c);
        seat.conn = "c-" + id;
        seat.client->connecting();
        seat.toHost.push_back(seat.client->openingFrame());
        seats[id] = std::move(seat);
        settle();
    }
    void ready(const std::string& id, bool isReady = true) {
        Seat& seat = seats[id];
        seat.toHost.push_back(seat.client->wire(isReady ? seat.client->cohostReadyFrame() : seat.client->cohostUnreadyFrame()));
        settle();
    }
    void leave(const std::string& id) {
        route(host->closed(seats[id].conn));
        seats.erase(id);
        settle();
    }
    std::optional<std::string> cohost() const { return host->cohostId(); }
};

}   // namespace grimoire::cohosttest
