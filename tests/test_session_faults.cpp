// A room and a joining app on a connection that fails (LIVE-FAULT-001): the connection is cut at every point of a session and at random points, the room is
// restarted from what it kept, an app leaves and comes back or is closed and reopened. Whatever happens, every action must be applied exactly once, none silently
// dropped, the person must be able to tell what was accepted, and what the app shows must end up what the room holds.
//
// The link is a TCP connection as the program uses it: frames arrive in order and none is lost or doubled while it is up; when it is cut, what was in flight in both
// directions is lost. (Loss, doubling and reordering within a live connection cannot happen on TCP; on a sealed one they end the connection by design, which is a cut.)
#include "core/ruleset/dnd5e/live/SessionHost.h"
#include "core/ruleset/dnd5e/live/SessionPeerClient.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <deque>
#include <memory>
#include <random>

using namespace grimoire;

namespace {

OrderedJson suggestBody(int i) {
    return OrderedJson{{"kind", "player.suggest_rule"},
                       {"suggestionId", "sg" + std::to_string(i)},
                       {"rule", "rule " + std::to_string(i)},
                       {"proposedValue", "v"},
                       {"note", "n"}};
}
OrderedJson logBody(int i) {
    return OrderedJson{
        {"kind", "dm.add_session_log"}, {"entryId", "lg" + std::to_string(i)}, {"logKind", "custom_note"}, {"text", "note " + std::to_string(i)}};
}

struct Faulty {
    bool sealed = true;
    SessionHost::Options options;
    std::unique_ptr<SessionHost> host;
    std::unique_ptr<SessionPeerClient> peer;
    std::string token;   // what the app keeps between runs, as the window does
    std::deque<std::string> toHost, toPeer;   // in flight on the current connection
    std::string conn;
    int connNo = 0;
    bool up = false;
    int deliveries = 0;
    std::set<int> cutAfter;   // cut the connection after this many frames delivered in all
    std::mt19937 rng;
    int actionsThisRun = 0;   // the actions the app in memory has built (it is a new one after the app is reopened)
    std::map<std::string, int> keptCounters;   // what the app keeps between runs: the last operation number, by room session
    int cuts = 0;
    std::optional<std::string> characterId;   // the character the app joins with, for the cases that report one

    explicit Faulty(bool sealedLinks, unsigned seed = 1) : sealed(sealedLinks), rng(seed) {
        options.sessionId = "s";
        options.dmPolicy = SessionHost::DmPolicy::Manual;
        options.newToken = [n = 0]() mutable { return "tok" + std::to_string(++n); };
        options.sealed = sealed ? SessionHost::Sealing::Optional : SessionHost::Sealing::Off;
        startHost(std::nullopt);
        newPeer();
    }

    SessionPeerClient::Config config() const {
        SessionPeerClient::Config c{"p1", "Pat", {"player"}, token.empty() ? std::nullopt : std::optional<std::string>(token)};
        c.sealed = sealed;
        c.characterId = characterId;
        c.resumeSecret = "resume-secret-0123456789abcdef";   // chosen once and kept, as the window keeps its identity; each room is sent a key made from it
        auto* kept = const_cast<std::map<std::string, int>*>(&keptCounters);
        c.keptOpCounter = [kept](const std::string& session) { return (*kept)[session]; };
        c.keepOpCounter = [kept](const std::string& session, int counter) { (*kept)[session] = counter; };
        return c;
    }
    void newPeer() {
        peer = std::make_unique<SessionPeerClient>(config());
        actionsThisRun = 0;
    }
    void startHost(const std::optional<OrderedJson>& restore) {
        SessionHost::Options o = options;
        o.restoreFrom = restore;
        host = std::make_unique<SessionHost>(std::move(o));
        host->registerLocalHost("host", "Table", {"dm"});
    }

    void route(const std::vector<Outbound>& outs) {
        for (const auto& out : outs) {
            if (out.conn != conn || !up) continue;
            if (out.close) {
                // the room closes the connection on purpose (it has said why): what it sent before reaches the app, as on TCP, and then the connection ends
                while (!toPeer.empty()) {
                    const std::string frame = toPeer.front();
                    toPeer.pop_front();
                    peer->onFrame(frame);
                }
                cut();
                return;
            }
            toPeer.push_back(out.frame);
        }
    }
    void connect() {
        ++connNo;
        conn = "c" + std::to_string(connNo);
        toHost.clear();
        toPeer.clear();
        peer->connecting();
        toHost.push_back(peer->openingFrame());
        up = true;
    }
    void cut() {
        if (!up) return;
        ++cuts;
        host->closed(conn);   // the room finds out; whatever was in flight, either way, is lost
        peer->closed();
        toHost.clear();
        toPeer.clear();
        up = false;
    }
    void ensureUp() {
        if (!up) connect();
    }
    void restartHost() {
        const OrderedJson kept = host->toPersisted();
        cut();
        startHost(kept);
    }
    // the app is closed and opened again: the same identity and the token it kept, nothing else of the last run in memory
    void reopenApp() {
        if (peer->token()) token = *peer->token();
        cut();
        newPeer();
    }
    // one frame delivered, from either end, picking the end at random when both have something in flight
    bool deliverOne() {
        if (!up) return false;
        const bool hostSide = !toHost.empty() && (toPeer.empty() || (rng() & 1));
        if (hostSide) {
            const std::string frame = toHost.front();
            toHost.pop_front();
            route(host->receive(conn, frame));
        } else if (!toPeer.empty()) {
            const std::string frame = toPeer.front();
            toPeer.pop_front();
            for (const auto& reply : peer->onFrame(frame)) {
                const std::string wire = peer->wire(reply);
                if (!wire.empty()) toHost.push_back(wire);
            }
            if (peer->broken()) {
                cut();
                return true;
            }
        } else {
            return false;
        }
        if (peer->token()) token = *peer->token();
        if (cutAfter.count(++deliveries)) cut();
        return true;
    }
    void deliver(int n) {
        for (int i = 0; i < n && deliverOne(); ++i) {}
    }
    void settle() {
        for (int attempt = 0; attempt < 12; ++attempt) {
            ensureUp();
            for (int i = 0; i < 4000 && deliverOne(); ++i) {}
            if (up && toHost.empty() && toPeer.empty() && peer->status() == SessionPeerClient::Status::Connected && peer->pendingOps() == 0) return;
        }
    }

    // what the person does: an action. It is built whether or not the connection is up, and sent when it is.
    void act(int i) {
        const std::string frame = peer->buildOp(suggestBody(i));
        ++actionsThisRun;
        if (up) {
            const std::string wire = peer->wire(frame);
            if (!wire.empty()) toHost.push_back(wire);
        }
    }
    // what the DM does on the host's own computer
    void dmDoes(int i) { route(host->localOp("host", logBody(i))); }
};

// what must hold once things have settled. The one exception, a stated limit: on a PLAIN connection the app sends no resume key (it would be sent in the clear, and to a room that
// may be another's), so a connection cut after the room registered it and before its welcome arrived cannot be recovered, as with the phone app. The person is told; it never
// happens on a sealed one. Returns false when that happened.
bool checkEverything(Faulty& f, int suggestions, int logs, const std::string& what) {
    INFO(what << " (cuts " << f.cuts << ")");
    f.settle();
    if (!f.sealed && !f.up && !f.peer->token() && f.peer->lastError() == "authentication failed") return false;   // the stated limit, and the app has said so
    REQUIRE(f.up);
    CHECK(f.peer->status() == SessionPeerClient::Status::Connected);
    CHECK(f.peer->pendingOps() == 0);   // every action was answered: none left waiting
    CHECK(static_cast<int>(f.peer->outcomes().size()) == f.actionsThisRun);   // each action has its answer
    for (const auto& [id, outcome] : f.peer->outcomes()) {
        INFO(id);
        CHECK(outcome.status == "applied");   // and answered as it was: not refused for having been sent twice, nor taken for an old one
        CHECK(outcome.reason.empty());
    }
    const OrderedJson& state = f.host->state();
    CHECK(static_cast<int>(state["ruleSuggestions"].size()) == suggestions);   // each action applied, once
    int audited = 0;
    for (const auto& a : state["audit"]) audited += a.value("kind", "") == "rule_suggestion" ? 1 : 0;
    CHECK(audited == suggestions);   // and said once
    CHECK(static_cast<int>(state["sessionLog"].size()) == logs);
    // and what the app shows is what the room holds for it
    const OrderedJson mine = f.host->projectState("p1");
    for (const char* part : {"ruleSuggestions", "sessionLog", "encounters", "effects", "requests", "rewards", "campaign", "ended"}) {
        INFO(part);
        CHECK(f.peer->view().value(part, OrderedJson(nullptr)) == mine.value(part, OrderedJson(nullptr)));
    }
    return true;
}

constexpr int kActions = 4;

// the same session whatever the faults: four actions by the player, two things done by the DM, in a fixed order with a few frames delivered between
void session(Faulty& f, const std::function<void(int)>& between = nullptr) {
    f.connect();
    int step = 0;
    const auto tick = [&] {
        if (between) between(step++);
        f.deliver(2);
    };
    f.act(0);
    tick();
    f.dmDoes(0);
    tick();
    f.act(1);
    tick();
    f.act(2);
    tick();
    f.dmDoes(1);
    tick();
    f.act(3);
    tick();
}

}   // namespace

TEST_CASE("cut at any point of a session, the connection comes back and every action is applied once, answered once and shown",
          "[session][faults][req-LIVE-FAULT-001]") {
    int lockedOutPlain = 0;
    for (const bool sealed : {false, true}) {
        // cut after every possible number of frames delivered, one cut at a time
        for (int cutAfter = 0; cutAfter <= 70; ++cutAfter) {
            Faulty f(sealed);
            f.cutAfter = {cutAfter};
            session(f);
            const bool recovered = checkEverything(f, kActions, 2, std::string(sealed ? "sealed" : "plain") + ", cut after " + std::to_string(cutAfter));
            if (sealed) CHECK(recovered);   // a sealed link always comes back
            lockedOutPlain += recovered ? 0 : 1;
        }
    }
    CHECK(lockedOutPlain <= 3);   // only the few cut points between the room registering the app and its welcome arriving, and on a plain link only
}

TEST_CASE("cut twice, three times, at once and again, with the room restarted from what it kept, nothing is lost or doubled",
          "[session][faults][req-LIVE-FAULT-001]") {
    for (const bool sealed : {false, true}) {
        for (unsigned seed = 1; seed <= 150; ++seed) {
            Faulty f(sealed, seed);
            std::mt19937 dice(seed * 7919u);
            std::set<int> cuts;
            for (int i = 0, n = 1 + static_cast<int>(dice() % 4); i < n; ++i) cuts.insert(static_cast<int>(dice() % 60));
            f.cutAfter = cuts;
            session(f, [&](int step) {
                if (dice() % 5 == 0) f.restartHost();   // the room closed and opened again from its file, mid-session
                if (dice() % 4 == 0) f.cut();
                if (step % 2 == 0) f.ensureUp();   // the app reconnects some of the time before going on, and acts offline some of the time
            });
            const bool recovered = checkEverything(f, kActions, 2, std::string(sealed ? "sealed" : "plain") + ", seed " + std::to_string(seed));
            if (sealed) CHECK(recovered);
        }
    }
}

TEST_CASE("an app that leaves a room and rejoins it, or is closed and reopened, does not have its new actions taken for the old ones",
          "[session][faults][req-LIVE-FAULT-001]") {
    for (const bool sealed : {false, true}) {
        Faulty f(sealed);
        f.connect();
        f.act(0);
        f.act(1);
        f.settle();
        REQUIRE(f.peer->pendingOps() == 0);
        f.reopenApp();   // left and rejoined, or closed and opened again: the same person, a new copy of the app in memory
        f.connect();
        f.act(2);   // before this copy has been welcomed: never sent, and numbered after the first run's
        f.act(3);
        checkEverything(f, 4, 0, std::string(sealed ? "sealed" : "plain") + ", reopened");
    }
}

TEST_CASE("the person can tell an action that was accepted from one that was refused, and from one that has not reached the room yet",
          "[session][faults][req-LIVE-FAULT-001]") {
    Faulty f(false);
    f.connect();
    f.settle();
    // an action taken before the room has welcomed the app is not sent in between: only the hello is on its way
    Faulty early(false);
    early.connect();
    early.act(0);
    CHECK(early.toHost.size() == 1);
    CHECK(early.peer->pendingOps() == 1);
    early.settle();
    CHECK(early.peer->outcomes().size() == 1);
    CHECK(early.host->state()["ruleSuggestions"].size() == 1);
    f.cut();   // the connection is gone, and the person acts anyway
    f.act(0);
    CHECK(f.peer->pendingOps() == 1);   // not reached the room yet: waiting, to be sent when it is back
    CHECK(f.peer->outcomes().empty());
    f.settle();
    CHECK(f.peer->pendingOps() == 0);
    REQUIRE(f.peer->outcomes().size() == 1);
    CHECK(f.peer->outcomes().begin()->second.status == "applied");
    // the same suggestion again, as a new action: the room refuses it, and says why
    const std::string frame = f.peer->buildOp(suggestBody(0));
    const std::string refusedId = OrderedJson::parse(frame)["op"]["opId"].get<std::string>();
    f.toHost.push_back(f.peer->wire(frame));
    f.settle();
    REQUIRE(f.peer->outcomes().count(refusedId) == 1);
    CHECK(f.peer->outcomes().at(refusedId).status == "rejected");
    CHECK(f.peer->outcomes().at(refusedId).reason == "suggestion-exists");
    // and an action the person's role does not allow is told as forbidden
    const std::string forbidden = f.peer->buildOp(OrderedJson{{"kind", "dm.next_turn"}});
    const std::string forbiddenId = OrderedJson::parse(forbidden)["op"]["opId"].get<std::string>();
    f.toHost.push_back(f.peer->wire(forbidden));
    f.settle();
    CHECK(f.peer->outcomes().at(forbiddenId).status == "forbidden");
}

TEST_CASE("a suggestion made after leaving a room and joining it again is not refused as the one made before", "[session][faults][req-LIVE-FAULT-001]") {
    for (const bool sealed : {false, true}) {
        Faulty f(sealed);
        f.connect();
        f.settle();
        const auto send = [&](const std::string& frame) {
            ++f.actionsThisRun;
            const std::string wire = f.peer->wire(frame);
            if (!wire.empty()) f.toHost.push_back(wire);
        };
        send(f.peer->suggestRuleFrame("first rule", "v", "n"));
        f.settle();
        f.reopenApp();   // the same person, a new copy of the app: its own idea of "the first suggestion" starts again
        f.connect();
        send(f.peer->suggestRuleFrame(
            "second rule", "v", "n"));   // before the room has welcomed this copy: held, numbered after the first copy's, and not mistaken for its suggestion
        checkEverything(f, 2, 0, std::string(sealed ? "sealed" : "plain") + ", suggestions across a rejoin");
    }
}

// ── what another machine can do to the room or to the app (review findings, 2026-11-16) ──────────────────────────────────────────────────────────

TEST_CASE("an action built while the connection was down and gone with the app does not hold up the ones after it", "[session][faults]") {
    for (const bool sealed : {false, true}) {
        Faulty f(sealed);
        f.connect();
        f.act(0);
        f.settle();
        f.cut();
        f.act(1);   // numbered, and the number kept, but never sent
        f.reopenApp();   // a new copy of the app: that action is gone, its number is not
        f.connect();
        f.act(2);   // must be taken by the room, which is still waiting for the number of the lost one
        checkEverything(f, 2, 0, std::string(sealed ? "sealed" : "plain") + ", an unsent action lost with the app");
    }
}

TEST_CASE("the room does not hold operations numbered far ahead of the one it is waiting for", "[session][faults]") {
    Faulty f(false);
    f.connect();
    f.settle();
    const auto op = [](int seq) {
        return OrderedJson{{"type", "op"}, {"op", OrderedJson{{"opId", "p1:" + std::to_string(seq)}, {"seq", seq}, {"body", suggestBody(seq)}}}}.dump();
    };
    const auto far = f.host->receive(f.conn, op(1 + kMaxOpsHeldAhead + 1));
    REQUIRE(far.size() == 1);
    CHECK(OrderedJson::parse(far[0].frame)["result"]["reason"] == "sequence-gap");
    CHECK(f.host->receive(f.conn, op(2)).empty());   // a near neighbour is still held for the one before it
    CHECK(f.host->state()["ruleSuggestions"].empty());
    const auto huge = f.host->receive(f.conn, R"({"type":"op","op":{"opId":"p1:x","seq":1e300,"body":{"kind":"player.suggest_rule"}}})");
    REQUIRE(huge.size() == 1);
    CHECK(OrderedJson::parse(huge[0].frame)["result"]["reason"] == "malformed-op");
}

TEST_CASE("a connection that has joined cannot join again as someone else", "[session][faults]") {
    Faulty f(false);
    f.connect();
    f.settle();
    const OrderedJson hello = {
        {"type", "hello"},        {"participantId", "p2"}, {"nickname", "Sam"}, {"token", nullptr}, {"requestedCapabilities", OrderedJson::array({"player"})},
        {"characterId", nullptr}, {"lastRevision", 0}};
    const auto outs = f.host->receive(f.conn, hello.dump());
    CHECK_FALSE(f.host->state()["participants"].contains("p2"));
    CHECK(std::any_of(outs.begin(), outs.end(), [](const Outbound& o) { return o.close; }));
    CHECK(f.host->state()["participants"]["p1"]["connected"] == false);   // and the one it was is no longer counted as here
}

TEST_CASE("a room that sends a view of the wrong shape ends the connection and does not bring the app down", "[session][faults]") {
    const auto welcome = [](const std::string& view) {
        return R"({"type":"welcome","participantId":"p1","token":"t","capabilities":["player"],"sessionId":"s","revision":0,"view":)" + view + "}";
    };
    {
        Faulty f(false);
        f.connect();
        REQUIRE_NOTHROW(f.peer->onFrame(welcome("[]")));
        REQUIRE_NOTHROW(f.peer->drainAcceptedRequests());
        CHECK(f.peer->view().is_object());
    }
    {
        Faulty f(false);
        f.connect();
        REQUIRE_NOTHROW(f.peer->onFrame(welcome(R"({"participants":[]})")));
        REQUIRE_NOTHROW(
            f.peer->onFrame(R"({"type":"event","revision":1,"event":{"body":{"t":"participant_upsert","participant":{"id":"x","nickname":"X"}}}})"));
        CHECK(f.peer->broken());
        CHECK_FALSE(f.peer->lastError().empty());
    }
}

TEST_CASE("a character reported after leaving a room and joining it again is not refused as older than the room's", "[session][faults]") {
    for (const bool sealed : {false, true}) {
        Faulty f(sealed);
        f.characterId = "c1";
        f.newPeer();
        f.connect();
        f.settle();
        const auto report = [&](int hp) {
            ++f.actionsThisRun;
            const std::string wire = f.peer->wire(f.peer->reportCharacterFrame(OrderedJson{{"name", "Aria"}, {"hp", hp}, {"maxHp", 30}, {"ac", 15}}));
            if (!wire.empty()) f.toHost.push_back(wire);
        };
        for (int hp = 30; hp > 25; --hp) report(hp);   // five reports: the room's count stands at five
        f.settle();
        f.reopenApp();   // a new copy of the app counts its reports from nothing
        f.connect();
        f.settle();
        report(12);
        f.settle();
        for (const auto& [id, outcome] : f.peer->outcomes()) {
            INFO(id << " " << outcome.reason);
            CHECK(outcome.status == "applied");
        }
        CHECK(f.host->state()["characters"]["p1"]["summary"]["hp"] == 12);
    }
}

TEST_CASE("an action the room took whose answer was lost in a cut is answered again on rejoin, not applied twice", "[session][faults][req-LIVE-FAULT-001]") {
    for (const bool sealed : {false, true}) {
        INFO((sealed ? "sealed" : "plain"));
        Faulty f(sealed);
        f.connect();
        f.act(0);
        f.settle();   // welcomed, and the first action answered: the room now expects the second
        REQUIRE(f.peer->pendingOps() == 0);
        f.act(1);
        REQUIRE(f.toHost.size() == 1);
        f.route(f.host->receive(f.conn, f.toHost.front()));   // the room takes it and applies it
        f.toHost.clear();
        REQUIRE(f.host->state()["ruleSuggestions"].size() == 2);
        f.cut();   // and its answer is lost with the connection
        REQUIRE(f.peer->pendingOps() == 1);
        f.connect();   // the same copy of the app joins again and sends the action once more
        f.settle();
        CHECK(f.host->state()["ruleSuggestions"].size() == 2);   // applied once
        const auto& outcomes = f.peer->outcomes();
        const auto answered = std::find_if(outcomes.begin(), outcomes.end(), [](const auto& o) { return o.second.seq == 2; });
        REQUIRE(answered != outcomes.end());
        CHECK(answered->second.status == "applied");
        CHECK(answered->second.duplicate);   // the room's stored answer, sent again
    }
}
