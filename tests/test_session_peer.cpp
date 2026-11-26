// The joining side of a live session (G21, part 1): the connection/sync state machine only (core/ruleset/dnd5e/live/SessionPeerClient).
// No sockets anywhere in this file, same style as tests/test_session.cpp.
#include "core/ruleset/dnd5e/live/SessionHost.h"
#include "core/ruleset/dnd5e/live/SessionPeerClient.h"
#include "core/ruleset/dnd5e/live/SessionPrep.h"

#include <catch2/catch_test_macros.hpp>

#include <map>

using namespace grimoire;

namespace {

nlohmann::json frameOf(const std::string& text) { return nlohmann::json::parse(text); }

} // namespace

TEST_CASE("helloFrame carries the joining identity, and welcome/snapshot replace the view outright", "[session][peer][req-G21]") {
    SessionPeerClient peer(SessionPeerClient::Config{"p1", "Pat", {"player"}, std::nullopt});
    const auto hello = frameOf(peer.helloFrame());
    CHECK(hello["type"] == "hello");
    CHECK(hello["participantId"] == "p1");
    CHECK(hello["nickname"] == "Pat");
    CHECK(hello["requestedCapabilities"] == nlohmann::json::array({"player"}));
    CHECK(hello["token"].is_null());
    CHECK(hello["characterId"].is_null());   // no local character attached in this config
    CHECK(hello["lastRevision"] == 0);

    SessionPeerClient attached(SessionPeerClient::Config{"p1", "Pat", {"player"}, std::nullopt, std::string("char1")});
    CHECK(frameOf(attached.helloFrame())["characterId"] == "char1");

    CHECK(peer.status() == SessionPeerClient::Status::Disconnected);
    peer.connecting();
    CHECK(peer.status() == SessionPeerClient::Status::Connecting);

    const nlohmann::json view = {{"revision", 5},
                                 {"participants", nlohmann::json::object()},
                                 {"encounters", nlohmann::json::object()},
                                 {"sessionLog", nlohmann::json::array()},
                                 {"campaign", nullptr},
                                 {"ended", false}};
    const nlohmann::json welcome = {{"type", "welcome"}, {"participantId", "p1"}, {"token", "tok1"}, {"capabilities", nlohmann::json::array({"player"})},
                                    {"sessionId", "s"},  {"revision", 5},         {"view", view}};
    CHECK(peer.onFrame(welcome.dump()).empty());
    CHECK(peer.status() == SessionPeerClient::Status::Connected);
    REQUIRE(peer.token().has_value());
    CHECK(*peer.token() == "tok1");
    CHECK(peer.view()["revision"] == 5);

    const nlohmann::json snapView = {{"revision", 9},
                                     {"participants", nlohmann::json::object()},
                                     {"encounters", nlohmann::json::object()},
                                     {"sessionLog", nlohmann::json::array()},
                                     {"campaign", nullptr},
                                     {"ended", false}};
    const nlohmann::json snapshot = {{"type", "snapshot"}, {"revision", 9}, {"view", snapView}};
    CHECK(peer.onFrame(snapshot.dump()).empty());
    CHECK(peer.view()["revision"] == 9);
}

TEST_CASE("a revision gap asks for exactly one resync, and draining a filled gap applies every event in order", "[session][peer][req-G21]") {
    SessionPeerClient peer(SessionPeerClient::Config{"p1", "Pat", {"player"}, std::nullopt});
    const nlohmann::json view = {{"revision", 5},
                                 {"participants", nlohmann::json::object()},
                                 {"encounters", nlohmann::json::object()},
                                 {"sessionLog", nlohmann::json::array()},
                                 {"campaign", nullptr},
                                 {"ended", false}};
    REQUIRE(peer.onFrame(nlohmann::json{{"type", "welcome"},
                                        {"participantId", "p1"},
                                        {"token", nullptr},
                                        {"capabilities", nlohmann::json::array()},
                                        {"sessionId", "s"},
                                        {"revision", 5},
                                        {"view", view}}
                             .dump())
                .empty());

    auto eventFrame = [](int revision, const nlohmann::json& body) {
        return nlohmann::json{
            {"type", "event"}, {"revision", revision}, {"event", {{"revision", revision}, {"at", 0}, {"actorId", "dm"}, {"body", body}, {"audit", nullptr}}}}
            .dump();
    };
    auto tickFrame = [](int revision) { return nlohmann::json{{"type", "event"}, {"revision", revision}, {"event", nullptr}}.dump(); };

    // revision 6 is missing: 7 arrives first and asks for a resync
    const auto resync1 = peer.onFrame(eventFrame(7, {{"t", "session_log_added"}, {"entry", {{"id", "log2"}, {"text", "b"}}}}));
    REQUIRE(resync1.size() == 1);
    CHECK(frameOf(resync1[0])["type"] == "resync");
    CHECK(peer.view()["revision"] == 5);   // not applied yet -- still waiting on 6

    // a second gapped event (8) does not ask again
    CHECK(peer.onFrame(tickFrame(8)).empty());

    // 6 finally arrives, contiguous: it applies, then drains 7 and 8 in order
    CHECK(peer.onFrame(eventFrame(6, {{"t", "session_log_added"}, {"entry", {{"id", "log1"}, {"text", "a"}}}})).empty());
    CHECK(peer.view()["revision"] == 8);
    REQUIRE(peer.view()["sessionLog"].size() == 2);
    CHECK(peer.view()["sessionLog"][0]["text"] == "a");
    CHECK(peer.view()["sessionLog"][1]["text"] == "b");

    // the gap is resolved: a later, perfectly contiguous event asks for nothing
    CHECK(peer.onFrame(tickFrame(9)).empty());
    CHECK(peer.view()["revision"] == 9);
}

TEST_CASE("a peer joining a real host sees the same participants and the active encounter it set up", "[session][peer][req-G21]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    auto tokens = std::make_shared<int>(0);
    o.newToken = [tokens] { return "tok" + std::to_string(++*tokens); };
    SessionHost host(std::move(o));
    host.registerLocalHost("dm", "DM", {"dm"});

    host.localOp("dm", OrderedJson{{"kind", "dm.activate_encounter"},
                                   {"encounter", OrderedJson{{"id", "e1"},
                                                             {"name", "Ambush"},
                                                             {"combatants", OrderedJson::array({OrderedJson{
                                                                                {"id", "c1"}, {"name", "Goblin"}, {"hpState", "healthy"}, {"ac", 13}}})}}}});

    SessionPeerClient peer(SessionPeerClient::Config{"p1", "Pat", {"player"}, std::nullopt});
    peer.connecting();
    bool sawWelcome = false;
    for (const auto& out : host.receive("peerconn", peer.helloFrame())) {
        if (out.conn != "peerconn") continue;
        peer.onFrame(out.frame);
        sawWelcome = true;
    }
    REQUIRE(sawWelcome);
    CHECK(peer.status() == SessionPeerClient::Status::Connected);
    CHECK(peer.view()["participants"] == host.participants());
    REQUIRE(peer.view()["encounters"].contains("e1"));
    CHECK(peer.view()["encounters"]["e1"]["name"] == "Ambush");
    REQUIRE(peer.view()["encounters"]["e1"]["combatants"].size() == 1);
    CHECK(peer.view()["encounters"]["e1"]["combatants"][0]["name"] == "Goblin");
    CHECK(peer.view()["encounters"]["e1"]["combatants"][0]["hpState"] == "healthy");

    // a live change after joining arrives as an event, not just in the initial view
    for (const auto& out :
         host.localOp("dm", OrderedJson{{"kind", "dm.set_combatant_hp"}, {"encounterId", "e1"}, {"combatantId", "c1"}, {"hpState", "bloodied"}})) {
        if (out.conn == "peerconn") peer.onFrame(out.frame);
    }
    CHECK(peer.view()["encounters"]["e1"]["combatants"][0]["hpState"] == "bloodied");
}

TEST_CASE("an op stays unacked and is replayed after a fresh welcome, until a result settles it", "[session][peer][req-G21]") {
    SessionPeerClient peer(SessionPeerClient::Config{"p1", "Pat", {"player"}, std::nullopt});
    const nlohmann::json view = {{"revision", 1},
                                 {"participants", nlohmann::json::object()},
                                 {"encounters", nlohmann::json::object()},
                                 {"requests", nlohmann::json::object()},
                                 {"sessionLog", nlohmann::json::array()},
                                 {"campaign", nullptr},
                                 {"ended", false}};
    auto welcomeFrame = [&] {
        return nlohmann::json{{"type", "welcome"}, {"participantId", "p1"}, {"token", "tok1"}, {"capabilities", nlohmann::json::array()},
                              {"sessionId", "s"},  {"revision", 1},         {"view", view}}
            .dump();
    };
    REQUIRE(peer.onFrame(welcomeFrame()).empty());

    const std::string op1 = peer.respondFrame("req1", "accept");
    const auto parsed1 = frameOf(op1);
    CHECK(parsed1["type"] == "op");
    CHECK(parsed1["op"]["body"]["kind"] == "player.respond");
    CHECK(parsed1["op"]["seq"] == 1);

    // a second welcome (e.g. a reconnect) replays the still-unacked op, with its original seq
    const auto replays = peer.onFrame(welcomeFrame());
    REQUIRE(replays.size() == 1);
    CHECK(frameOf(replays[0])["op"]["opId"] == parsed1["op"]["opId"]);
    CHECK(frameOf(replays[0])["op"]["seq"] == 1);

    // a "result" settles it -- rejected or applied, either way it is not replayed again
    const std::string opId = parsed1["op"]["opId"].get<std::string>();
    CHECK(peer.onFrame(nlohmann::json{{"type", "result"}, {"result", {{"opId", opId}, {"status", "rejected"}, {"reason", "unknown-request"}}}}.dump()).empty());
    CHECK(peer.onFrame(welcomeFrame()).empty());
}

TEST_CASE("drainAcceptedRequests hands out an approved or modified request's changes exactly once", "[session][peer][req-G21]") {
    SessionPeerClient peer(SessionPeerClient::Config{"p1", "Pat", {"player"}, std::nullopt});
    const nlohmann::json view = {{"revision", 1},
                                 {"participants", nlohmann::json::object()},
                                 {"encounters", nlohmann::json::object()},
                                 {"requests", nlohmann::json::object()},
                                 {"sessionLog", nlohmann::json::array()},
                                 {"campaign", nullptr},
                                 {"ended", false}};
    REQUIRE(peer.onFrame(nlohmann::json{{"type", "welcome"},
                                        {"participantId", "p1"},
                                        {"token", nullptr},
                                        {"capabilities", nlohmann::json::array()},
                                        {"sessionId", "s"},
                                        {"revision", 1},
                                        {"view", view}}
                             .dump())
                .empty());

    auto eventFrame = [](int revision, const nlohmann::json& body) {
        return nlohmann::json{
            {"type", "event"}, {"revision", revision}, {"event", {{"revision", revision}, {"at", 0}, {"actorId", "dm"}, {"body", body}, {"audit", nullptr}}}}
            .dump();
    };
    auto requestOf = [](const std::string& id, const nlohmann::json& original) {
        return nlohmann::json{{"id", id},
                              {"requesterId", "dm"},
                              {"targetId", "p1"},
                              {"characterId", nullptr},
                              {"label", "Take damage"},
                              {"baseRevision", 0},
                              {"original", original},
                              {"status", "PENDING"},
                              {"createdAtRevision", 2},
                              {"resolvedAtRevision", nullptr},
                              {"finalApplied", nullptr},
                              {"playerModified", nullptr},
                              {"acknowledgedStale", false},
                              {"staleAgainst", nullptr}};
    };
    const nlohmann::json original = nlohmann::json::array({{{"kind", "hp"}, {"delta", -5}}});
    const nlohmann::json modified = nlohmann::json::array({{{"kind", "hp"}, {"delta", -2}}});

    CHECK(peer.onFrame(eventFrame(2, {{"t", "request_created"}, {"request", requestOf("req1", original)}})).empty());
    CHECK(peer.onFrame(eventFrame(3, {{"t", "request_created"}, {"request", requestOf("req2", original)}})).empty());
    CHECK(peer.drainAcceptedRequests().empty());   // both still pending: nothing to drain

    CHECK(peer.onFrame(eventFrame(4, {{"t", "request_resolved"},
                                      {"requestId", "req1"},
                                      {"status", "ACCEPTED"},
                                      {"finalApplied", original},
                                      {"playerModified", nullptr},
                                      {"acknowledgedStale", false}}))
              .empty());
    CHECK(peer.onFrame(eventFrame(5, {{"t", "request_resolved"},
                                      {"requestId", "req2"},
                                      {"status", "MODIFIED"},
                                      {"finalApplied", modified},
                                      {"playerModified", modified},
                                      {"acknowledgedStale", false}}))
              .empty());

    auto drained = peer.drainAcceptedRequests();
    REQUIRE(drained.size() == 2);
    std::map<std::string, OrderedJson> byId(drained.begin(), drained.end());
    CHECK(byId.at("req1") == OrderedJson::parse(original.dump()));
    CHECK(byId.at("req2") == OrderedJson::parse(modified.dump()));
    CHECK(peer.drainAcceptedRequests().empty());   // not handed out twice
}

TEST_CASE("respondFrame carries acknowledgeStale, and the three new player op builders carry the right wire shape", "[session][peer][req-G21]") {
    SessionPeerClient peer(SessionPeerClient::Config{"p1", "Pat", {"player"}, std::nullopt});

    const auto plain = frameOf(peer.respondFrame("req1", "accept"));
    CHECK_FALSE(plain["op"]["body"].contains("acknowledgeStale"));
    const auto stale = frameOf(peer.respondFrame("req1", "accept", nullptr, true));
    CHECK(stale["op"]["body"]["acknowledgeStale"] == true);
    const auto modified = frameOf(peer.respondFrame("req1", "modify", nlohmann::json::array({{{"kind", "hp"}, {"delta", -2}}}), true));
    CHECK(modified["op"]["body"]["decision"] == "modify");
    CHECK(modified["op"]["body"]["modified"] == nlohmann::json::array({{{"kind", "hp"}, {"delta", -2}}}));
    CHECK(modified["op"]["body"]["acknowledgeStale"] == true);

    const auto persona = frameOf(peer.setPersonaFrame(true, "Cover", 10, 20, 15));
    CHECK(persona["op"]["body"]["kind"] == "player.set_persona");
    CHECK(persona["op"]["body"]["persona"] == nlohmann::json{{"enabled", true}, {"name", "Cover"}, {"hp", 10}, {"maxHp", 20}, {"ac", 15}});

    const auto suggest1 = frameOf(peer.suggestRuleFrame("Flanking", "Grant advantage", "my reasoning"));
    CHECK(suggest1["op"]["body"]["kind"] == "player.suggest_rule");
    CHECK(suggest1["op"]["body"]["rule"] == "Flanking");
    CHECK(suggest1["op"]["body"]["proposedValue"] == "Grant advantage");
    CHECK(suggest1["op"]["body"]["note"] == "my reasoning");
    const std::string id1 = suggest1["op"]["body"]["suggestionId"].get<std::string>();
    REQUIRE_FALSE(id1.empty());
    const auto suggest2 = frameOf(peer.suggestRuleFrame("Flanking", "Grant advantage", "my reasoning"));
    CHECK(suggest2["op"]["body"]["suggestionId"].get<std::string>() != id1);   // each call mints a fresh id

    const auto rewardPlain = frameOf(peer.respondRewardFrame("rwd1", "accept"));
    CHECK(rewardPlain["op"]["body"]["kind"] == "player.respond_reward");
    CHECK_FALSE(rewardPlain["op"]["body"].contains("note"));
    const auto rewardModify = frameOf(peer.respondRewardFrame("rwd1", "modify", "my version"));
    CHECK(rewardModify["op"]["body"]["note"] == "my version");
}

TEST_CASE("applyEvent updates rewards and rule suggestions, pre-filtered to this participant already", "[session][peer][req-G21]") {
    SessionPeerClient peer(SessionPeerClient::Config{"p1", "Pat", {"player"}, std::nullopt});
    const nlohmann::json view = {{"revision", 1},
                                 {"participants", nlohmann::json::object()},
                                 {"encounters", nlohmann::json::object()},
                                 {"ruleSuggestions", nlohmann::json::object()},
                                 {"rewards", nlohmann::json::object()},
                                 {"sessionLog", nlohmann::json::array()},
                                 {"campaign", nullptr},
                                 {"ended", false}};
    REQUIRE(peer.onFrame(nlohmann::json{{"type", "welcome"},
                                        {"participantId", "p1"},
                                        {"token", nullptr},
                                        {"capabilities", nlohmann::json::array()},
                                        {"sessionId", "s"},
                                        {"revision", 1},
                                        {"view", view}}
                             .dump())
                .empty());

    auto eventFrame = [](int revision, const nlohmann::json& body) {
        return nlohmann::json{
            {"type", "event"}, {"revision", revision}, {"event", {{"revision", revision}, {"at", 0}, {"actorId", "dm"}, {"body", body}, {"audit", nullptr}}}}
            .dump();
    };

    const nlohmann::json suggestion = {{"id", "sug1"},        {"playerId", "p1"},      {"rule", "Flanking"},     {"proposedValue", "Advantage"}, {"note", ""},
                                       {"status", "PENDING"}, {"dmResponse", nullptr}, {"createdAtRevision", 2}, {"resolvedAtRevision", nullptr}};
    CHECK(peer.onFrame(eventFrame(2, {{"t", "rule_suggestion_created"}, {"suggestion", suggestion}})).empty());
    REQUIRE(peer.view()["ruleSuggestions"].contains("sug1"));
    CHECK(peer.view()["ruleSuggestions"]["sug1"]["status"] == "PENDING");
    CHECK(peer.onFrame(eventFrame(3, {{"t", "rule_suggestion_resolved"}, {"suggestionId", "sug1"}, {"status", "MODIFIED"}, {"dmResponse", "half advantage"}}))
              .empty());
    CHECK(peer.view()["ruleSuggestions"]["sug1"]["status"] == "MODIFIED");
    CHECK(peer.view()["ruleSuggestions"]["sug1"]["dmResponse"] == "half advantage");

    const nlohmann::json reward = {{"id", "rwd1"},          {"requesterId", "dm"},     {"targetId", "p1"},       {"kind", "campaign_boon"},
                                   {"label", "A Favor"},    {"description", nullptr},  {"tierTrack", nullptr},   {"status", "PENDING"},
                                   {"playerNote", nullptr}, {"supersededBy", nullptr}, {"createdAtRevision", 4}, {"resolvedAtRevision", nullptr}};
    CHECK(peer.onFrame(eventFrame(4, {{"t", "reward_granted"}, {"reward", reward}})).empty());
    REQUIRE(peer.view()["rewards"].contains("rwd1"));
    CHECK(peer.view()["rewards"]["rwd1"]["status"] == "PENDING");
    CHECK(peer.onFrame(eventFrame(5, {{"t", "reward_resolved"}, {"rewardId", "rwd1"}, {"status", "ACCEPTED"}, {"playerNote", nullptr}})).empty());
    CHECK(peer.view()["rewards"]["rwd1"]["status"] == "ACCEPTED");
    CHECK(peer.onFrame(eventFrame(6, {{"t", "reward_superseded"}, {"rewardId", "rwd1"}, {"supersededBy", "rwd2"}})).empty());
    CHECK(peer.view()["rewards"]["rwd1"]["status"] == "SUPERSEDED");
    CHECK(peer.view()["rewards"]["rwd1"]["supersededBy"] == "rwd2");
}

TEST_CASE("a reward grant and a rule suggestion both round-trip through a real host", "[session][peer][req-G21]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    auto tokens = std::make_shared<int>(0);
    o.newToken = [tokens] { return "tok" + std::to_string(++*tokens); };
    SessionHost host(std::move(o));
    host.registerLocalHost("dm", "DM", {"dm"});

    SessionPeerClient peer(SessionPeerClient::Config{"p1", "Pat", {"player"}, std::nullopt});
    peer.connecting();
    for (const auto& out : host.receive("peerconn", peer.helloFrame())) {
        if (out.conn == "peerconn") peer.onFrame(out.frame);
    }
    REQUIRE(peer.status() == SessionPeerClient::Status::Connected);

    for (const auto& out : host.localOp(
             "dm", OrderedJson{{"kind", "dm.grant_reward"}, {"rewardId", "rwd1"}, {"targetId", "p1"}, {"rewardKind", "campaign_boon"}, {"label", "A Favor"}})) {
        if (out.conn == "peerconn") peer.onFrame(out.frame);
    }
    REQUIRE(peer.view()["rewards"].contains("rwd1"));
    CHECK(peer.view()["rewards"]["rwd1"]["status"] == "PENDING");

    for (const auto& out : host.receive("peerconn", peer.respondRewardFrame("rwd1", "accept"))) {
        if (out.conn == "peerconn") peer.onFrame(out.frame);
    }
    CHECK(peer.view()["rewards"]["rwd1"]["status"] == "ACCEPTED");

    for (const auto& out : host.receive("peerconn", peer.suggestRuleFrame("Flanking", "Grant advantage", ""))) {
        if (out.conn == "peerconn") peer.onFrame(out.frame);
    }
    REQUIRE(peer.view()["ruleSuggestions"].size() == 1);
    const std::string suggestionId = peer.view()["ruleSuggestions"].begin().key();
    CHECK(peer.view()["ruleSuggestions"][suggestionId]["status"] == "PENDING");

    for (const auto& out : host.localOp("dm", OrderedJson{{"kind", "dm.resolve_rule_suggestion"}, {"suggestionId", suggestionId}, {"decision", "accept"}})) {
        if (out.conn == "peerconn") peer.onFrame(out.frame);
    }
    CHECK(peer.view()["ruleSuggestions"][suggestionId]["status"] == "ACCEPTED");
}

TEST_CASE("a stale change request is refused until the player resends with acknowledgeStale", "[session][peer][req-G21]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    auto tokens = std::make_shared<int>(0);
    o.newToken = [tokens] { return "tok" + std::to_string(++*tokens); };
    SessionHost host(std::move(o));
    host.registerLocalHost("dm", "DM", {"dm"});

    SessionPeerClient peer(SessionPeerClient::Config{"p1", "Pat", {"player"}, std::nullopt});
    peer.connecting();
    for (const auto& out : host.receive("peerconn", peer.helloFrame())) {
        if (out.conn == "peerconn") peer.onFrame(out.frame);
    }
    REQUIRE(peer.status() == SessionPeerClient::Status::Connected);

    // the character report the DM saw was revision 0; it has since changed to 1 by the time the player responds
    for (const auto& out : host.receive("peerconn", peer.reportCharacterFrame(OrderedJson{{"name", "Pat"}, {"hp", 10}, {"maxHp", 10}, {"ac", 15}}))) {
        if (out.conn == "peerconn") peer.onFrame(out.frame);
    }

    const OrderedJson changes = OrderedJson::array({OrderedJson{{"kind", "hp"}, {"delta", -5}}});
    for (const auto& out : host.localOp("dm", OrderedJson{{"kind", "dm.request_change"},
                                                          {"requestId", "req1"},
                                                          {"targetId", "p1"},
                                                          {"baseRevision", 0},
                                                          {"label", "Take damage"},
                                                          {"changes", changes}})) {
        if (out.conn == "peerconn") peer.onFrame(out.frame);
    }
    REQUIRE(peer.view()["requests"].contains("req1"));

    // a plain accept is refused as stale (currentRevision 1 != baseRevision 0) and leaves it PENDING
    for (const auto& out : host.receive("peerconn", peer.respondFrame("req1", "accept"))) {
        if (out.conn == "peerconn") peer.onFrame(out.frame);
    }
    CHECK(peer.view()["requests"]["req1"]["status"] == "PENDING");

    // resending with acknowledgeStale succeeds
    for (const auto& out : host.receive("peerconn", peer.respondFrame("req1", "accept", nullptr, true))) {
        if (out.conn == "peerconn") peer.onFrame(out.frame);
    }
    CHECK(peer.view()["requests"]["req1"]["status"] == "ACCEPTED");
}

TEST_CASE("a peer's accepted change request round-trips through a real host and drains the approved changes", "[session][peer][req-G21]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    auto tokens = std::make_shared<int>(0);
    o.newToken = [tokens] { return "tok" + std::to_string(++*tokens); };
    SessionHost host(std::move(o));
    host.registerLocalHost("dm", "DM", {"dm"});

    SessionPeerClient peer(SessionPeerClient::Config{"p1", "Pat", {"player"}, std::nullopt});
    peer.connecting();
    for (const auto& out : host.receive("peerconn", peer.helloFrame())) {
        if (out.conn == "peerconn") peer.onFrame(out.frame);
    }
    REQUIRE(peer.status() == SessionPeerClient::Status::Connected);

    const OrderedJson changes = OrderedJson::array({OrderedJson{{"kind", "hp"}, {"delta", -5}}});
    for (const auto& out : host.localOp("dm", OrderedJson{{"kind", "dm.request_change"},
                                                          {"requestId", "req1"},
                                                          {"targetId", "p1"},
                                                          {"baseRevision", 0},
                                                          {"label", "Take damage"},
                                                          {"changes", changes}})) {
        if (out.conn == "peerconn") peer.onFrame(out.frame);
    }
    REQUIRE(peer.view()["requests"].contains("req1"));
    CHECK(peer.view()["requests"]["req1"]["status"] == "PENDING");

    for (const auto& out : host.receive("peerconn", peer.respondFrame("req1", "accept"))) {
        if (out.conn == "peerconn") peer.onFrame(out.frame);
    }
    CHECK(peer.view()["requests"]["req1"]["status"] == "ACCEPTED");

    const auto drained = peer.drainAcceptedRequests();
    REQUIRE(drained.size() == 1);
    CHECK(drained[0].first == "req1");
    CHECK(drained[0].second == changes);
}

// ── LIVE-SEC-001: this app says which packet formats it reads and learns which the room reads ───────────────────────────────────────────────

TEST_CASE("the joining side says which packet formats it reads, learns the room's, and takes a room that says nothing as reading format 1 of everything",
          "[session][peer][packets][req-LIVE-SEC-001]") {
    SessionPeerClient peer(SessionPeerClient::Config{"p1", "Pat", {"player"}, std::nullopt});
    CHECK(frameOf(peer.helloFrame())["packets"]["peek_result"] == 2);
    CHECK(peer.roomPackets().highestOf("peek_result") == 1);   // nothing known before a welcome

    // a room of this kind: the welcome says which formats it reads
    SessionHost::Options o;
    o.sessionId = "s";
    SessionHost host(std::move(o));
    host.registerLocalHost("host", "Table", {"dm"});
    peer.connecting();
    for (const auto& out : host.receive("c", peer.helloFrame())) {
        if (!out.frame.empty()) peer.onFrame(out.frame);
    }
    CHECK(peer.status() == SessionPeerClient::Status::Connected);
    CHECK(peer.roomPackets().highestOf("peek_result") == 2);

    // the phone app's host announces nothing: it reads format 1 of every packet, and the join works as it always did
    SessionPeerClient other(SessionPeerClient::Config{"p2", "Quinn", {"player"}, std::nullopt});
    other.connecting();
    other.onFrame(nlohmann::json({{"type", "welcome"},
                                  {"participantId", "p2"},
                                  {"token", "t"},
                                  {"capabilities", nlohmann::json::array({"player"})},
                                  {"sessionId", "s"},
                                  {"revision", 1},
                                  {"view", {{"participants", nlohmann::json::object()}, {"encounters", nlohmann::json::object()}, {"revision", 1}}}})
                      .dump());
    CHECK(other.status() == SessionPeerClient::Status::Connected);
    CHECK(other.roomPackets().highestOf("peek_result") == 1);
    CHECK(other.roomPackets().highestOf("op") == 1);

    // a room that needs a packet in a format this app cannot read says which, and the person gets those words
    SessionHost::Options strict;
    strict.sessionId = "s";
    strict.minPacketFormats = {{"event", 9}};   // a format this app does not read
    SessionHost newer(std::move(strict));
    newer.registerLocalHost("host", "Table", {"dm"});
    SessionPeerClient third(SessionPeerClient::Config{"p3", "Riley", {"player"}, std::nullopt});
    third.connecting();
    for (const auto& out : newer.receive("c", third.helloFrame())) {
        if (!out.frame.empty()) third.onFrame(out.frame);
    }
    CHECK(third.status() != SessionPeerClient::Status::Connected);
    CHECK(third.lastError().find("\"event\" packets") != std::string::npos);
    CHECK(third.lastError().find("Update the app") != std::string::npos);
}

TEST_CASE("a character report says which rules version the character plays, when the app knows it", "[session][peer][lock]") {
    SessionPeerClient peer(SessionPeerClient::Config{"p1", "Pat", {"player"}, std::nullopt});
    const auto bodyOf = [](const std::string& frame) { return OrderedJson::parse(frame)["op"]["body"]; };
    const OrderedJson summary = {{"name", "Pat"}, {"hp", 10}, {"maxHp", 10}, {"ac", 15}};
    CHECK(bodyOf(peer.reportCharacterFrame(summary, nullptr, "dnd5e-2024"))["rulesetId"] == "dnd5e-2024");
    CHECK_FALSE(bodyOf(peer.reportCharacterFrame(summary))["rulesetId"].is_string());   // not known: not sent
    CHECK_FALSE(bodyOf(peer.reportCharacterFrame(summary)).contains("rulesetId"));
}

TEST_CASE("a character report lists what the character holds that the room's campaign does not allow, when there is any", "[session][peer][packages]") {
    SessionPeerClient peer(SessionPeerClient::Config{"p1", "Pat", {"player"}, std::nullopt});
    const auto bodyOf = [](const std::string& frame) { return OrderedJson::parse(frame)["op"]["body"]; };
    const OrderedJson summary = {{"name", "Pat"}, {"hp", 10}, {"maxHp", 10}, {"ac", 15}};
    const OrderedJson held = OrderedJson::array({{{"type", "item"}, {"id", "hb_blade"}, {"name", "Pack Blade"}}});
    CHECK(bodyOf(peer.reportCharacterFrame(summary, nullptr, "", held))["notAllowed"] == held);
    CHECK_FALSE(bodyOf(peer.reportCharacterFrame(summary)).contains("notAllowed"));   // not known: not sent
}

// Decision 3 of 2026-11-25: the joining app says which device it is and gives its key, reads `prep` packets, and a prep the DM seals to it
// arrives through a real room and opens with its own secret.
TEST_CASE("a peer gives its device and key, and a prep the DM seals to it arrives through the room and opens", "[session][peer][prep][decision3]") {
    SessionHost::Options o;
    o.sessionId = "s";
    SessionHost host(std::move(o));
    host.registerLocalHost("dm", "DM", {"dm"});
    const sealed::KeyPair device = sealed::freshKeyPair();
    const sealed::KeyPair dmDevice = sealed::freshKeyPair();
    SessionPeerClient::Config config{"p1", "Pat", {"player"}, std::nullopt};
    config.sealed = false;
    config.deviceId = "dev-pat";
    config.devicePublicKey = sealed::base64Encode(device.publicKey.data(), device.publicKey.size());
    SessionPeerClient peer(config);
    peer.connecting();
    const OrderedJson hello = OrderedJson::parse(peer.helloFrame());
    CHECK(hello["deviceId"] == "dev-pat");
    CHECK(hello["devicePublicKey"] == config.devicePublicKey);
    CHECK(hello["packets"]["prep"] == 1);   // it reads them
    for (const auto& out : host.receive("pc", peer.helloFrame()))
        if (out.conn == "pc") peer.onFrame(out.frame);
    REQUIRE(peer.status() == SessionPeerClient::Status::Connected);
    REQUIRE(host.projectState("dm")["devices"]["p1"] == config.devicePublicKey);   // what the DM seals to

    const std::string envelope = R"({"format":"grimoire-session-prep"})";
    const std::string box = sealPrepToDevice(envelope, *sealed::key32FromBase64(host.projectState("dm")["devices"]["p1"].get<std::string>()), dmDevice);
    for (const auto& out : host.localOp("dm", OrderedJson{{"kind", "dm.send_prep"}, {"to", "p1"}, {"sealed", box}}))
        if (out.conn == "pc") peer.onFrame(out.frame);
    const auto received = peer.drainReceivedPreps();
    REQUIRE(received.size() == 1);
    CHECK(received[0].from == "dm");
    const auto opened = openPrepFromDevice(received[0].sealedBox, device.secret);
    REQUIRE(opened);
    CHECK(opened->text == envelope);
    CHECK(opened->senderPublicKey == dmDevice.publicKey);
    CHECK(peer.drainReceivedPreps().empty());   // handed out once
}

TEST_CASE("a peer with no device configured says nothing of one", "[session][peer][prep][decision3]") {
    SessionPeerClient peer(SessionPeerClient::Config{"p1", "Pat", {"player"}, std::nullopt});
    const OrderedJson hello = OrderedJson::parse(peer.helloFrame());
    CHECK_FALSE(hello.contains("deviceId"));
    CHECK_FALSE(hello.contains("devicePublicKey"));
}
