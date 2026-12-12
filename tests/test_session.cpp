// The live session host. The phone app's real host is driven through a scripted session (tests/fixtures/parity/session.json); this host,
// given the same frames, must send back the same ones, in the same order, to the same connections.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/live/SessionHost.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

SessionHost makeHost(const nlohmann::json& options) {
    SessionHost::Options o;
    o.sessionId = options["sessionId"].get<std::string>();
    o.roomName = options["roomName"].get<std::string>();
    o.maxParticipants = options["maxParticipants"].get<int>();
    o.dmPolicy = SessionHost::dmPolicyNamed(options["dmPolicy"].get<std::string>()).value();
    auto clock = std::make_shared<int64_t>(1000);
    o.now = [clock] { return *clock += 10; };
    auto tokens = std::make_shared<int>(0);
    o.newToken = [tokens] { return "tok" + std::to_string(++*tokens); };
    return SessionHost(std::move(o));
}

} // namespace

TEST_CASE("the host answers a scripted session exactly as the phone app's host does", "[session][parity][req-SESSION-001]") {
    const auto fixture = testsupport::readJsonFixture("parity/session.json");
    SessionHost host = makeHost(fixture["options"]);

    // what the real host sent, in order
    std::vector<nlohmann::json> expected;
    for (const auto& e : fixture["expected"]) expected.push_back(e);

    size_t at = 0;
    int stepIndex = 0;
    auto check = [&](const std::vector<Outbound>& produced) {
        for (const auto& o : produced) {
            INFO("step " << stepIndex << ", output " << at);
            // a frame addressed to the local participant has no socket; the phone app's host never sent one
            if (o.conn.rfind("local:", 0) == 0) continue;
            REQUIRE(at < expected.size());
            const auto& want = expected[at];
            CHECK(want["conn"].get<std::string>() == o.conn);
            if (o.close) {
                CHECK(want.contains("close"));
            } else {
                REQUIRE(want.contains("frame"));
                const auto got = nlohmann::json::parse(o.frame);
                const auto wanted = nlohmann::json::parse(want["frame"].get<std::string>());
                INFO("differences: " << nlohmann::json::diff(wanted, got).dump(1).substr(0, 3000));
                CHECK(got == wanted);
            }
            ++at;
        }
    };

    for (const auto& step : fixture["steps"]) {
        const std::string kind = step["kind"].get<std::string>();
        if (kind == "registerLocalHost") {
            std::vector<std::string> extra;
            for (const auto& e : step["extra"]) extra.push_back(e.get<std::string>());
            const std::string token = host.registerLocalHost(step["id"].get<std::string>(), step["nickname"].get<std::string>(), extra);
            CHECK(token == step["token"].get<std::string>());
        } else if (kind == "frame") {
            check(host.receive(step["conn"].get<std::string>(), step["frame"].get<std::string>()));
        } else if (kind == "close") {
            check(host.closed(step["conn"].get<std::string>()));
        }
        ++stepIndex;
    }
    CHECK(at == expected.size());
    CHECK(expected.size() > 100);
}

TEST_CASE("a player never learns what the DM keeps hidden", "[session][req-SESSION-002]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::AutoFirst;
    o.newToken = [n = 0]() mutable { return "tok" + std::to_string(++n); };
    SessionHost host(std::move(o));
    host.registerLocalHost("host", "Table");

    auto frame = [](const nlohmann::json& j) { return j.dump(); };
    auto hello = [&](const std::string& conn, const std::string& id, const std::string& caps) {
        return host.receive(conn, frame({{"type", "hello"},
                                         {"participantId", id},
                                         {"token", nullptr},
                                         {"nickname", id},
                                         {"requestedCapabilities", nlohmann::json::array({caps})},
                                         {"characterId", nullptr},
                                         {"lastRevision", 0}}));
    };
    hello("dmc", "dm", "dm");
    hello("pc", "p", "player");

    int seq = 0;
    auto dm = [&](const nlohmann::json& body) {
        return host.receive("dmc", frame({{"type", "op"}, {"op", {{"opId", "o" + std::to_string(seq)}, {"seq", ++seq}, {"body", body}}}}));
    };
    auto everythingSentTo = [](const std::vector<Outbound>& out, const std::string& conn) {
        std::string all;
        for (const auto& o : out)
            if (o.conn == conn) all += o.frame;
        return all;
    };

    std::vector<Outbound> sent;
    auto take = [&](std::vector<Outbound> v) { sent.insert(sent.end(), v.begin(), v.end()); };
    take(dm({{"kind", "dm.activate_encounter"},
             {"encounter",
              {{"id", "e"},
               {"name", "Fight"},
               {"combatants", nlohmann::json::array(
                                  {{{"id", "boss"},
                                    {"name", "The Lich of Harrow"},
                                    {"hpState", "healthy"},
                                    {"ac", 21},
                                    {"visibility", {{"name", false}, {"hpState", false}, {"exactHp", false}, {"ac", false}, {"conditions", false}}}}})}}}}));
    // a number no random token or timestamp in a frame will contain by chance ("123" did, now and then, which made this test fail once in a while)
    take(dm({{"kind", "dm.set_combatant_exact_hp"}, {"encounterId", "e"}, {"combatantId", "boss"}, {"current", 47213}, {"max", 47300}}));
    take(dm({{"kind", "dm.set_combatant_resources"},
             {"encounterId", "e"},
             {"combatantId", "boss"},
             {"resources", nlohmann::json::array({{{"id", "r"}, {"name", "Legendary resistance"}, {"current", 3}, {"maximum", 3}}})}}));

    const std::string toPlayer = everythingSentTo(sent, "pc");
    CHECK(toPlayer.find("Lich") == std::string::npos);
    CHECK(toPlayer.find("47213") == std::string::npos);
    CHECK(toPlayer.find("Legendary") == std::string::npos);
    CHECK(toPlayer.find("Unknown Creature") != std::string::npos);
    // while the DM sees everything
    const std::string toDm = everythingSentTo(sent, "dmc");
    CHECK(toDm.find("Lich") != std::string::npos);
    CHECK(toDm.find("47213") != std::string::npos);

    // and a fresh view of the room is no different
    const auto resync = host.receive("pc", frame({{"type", "resync"}}));
    const std::string view = everythingSentTo(resync, "pc");
    CHECK(view.find("Lich") == std::string::npos);
    CHECK(view.find("Legendary") == std::string::npos);
}

TEST_CASE("an op this host does not know is refused, not half done", "[session][req-SESSION-003]") {
    SessionHost::Options o;
    o.sessionId = "s";
    SessionHost host(std::move(o));
    host.registerLocalHost("host", "Table", {"dm"});
    const auto result = host.localOp("host", OrderedJson{{"kind", "dm.summon_dragon"}, {"where", "here"}});
    bool refused = false;
    for (const auto& out : result) {
        const auto j = nlohmann::json::parse(out.frame);
        if (j.value("type", "") == "result") refused = j["result"].value("status", "") == "rejected" && j["result"].value("reason", "") == "unknown-op";
    }
    CHECK(refused);
}

TEST_CASE("a local participant without the dm capability cannot run a dm op (G22 host-only)", "[session][req-G22]") {
    SessionHost::Options o;
    o.sessionId = "s";
    SessionHost host(std::move(o));
    host.registerLocalHost("host", "Table");   // no extra capabilities at all -- the "host-only" case
    const auto result = host.localOp("host", OrderedJson{{"kind", "dm.activate_encounter"},
                                                         {"encounter", OrderedJson{{"id", "e1"}, {"name", "Fight"}, {"combatants", OrderedJson::array()}}}});
    bool refused = false;
    for (const auto& out : result) {
        const auto j = nlohmann::json::parse(out.frame);
        if (j.value("type", "") == "result")
            refused = j["result"].value("status", "") == "forbidden" && j["result"].value("reason", "") == "requires-capability:dm";
    }
    CHECK(refused);
}

TEST_CASE("room codes carry an address and read back", "[session][req-SESSION-005][req-LIVE-DISC-001]") {
    CHECK(encodeRoomCode("192.168.1.42") == "DALSAKL");   // what the phone app makes of the same address
    CHECK(encodeRoomCode("10.0.0.1") == "AFAAAAB");
    CHECK(encodeRoomCode("255.255.255.255") == "D999999");
    for (const char* ip : {"192.168.1.42", "10.0.0.1", "172.16.254.3", "0.0.0.0", "255.255.255.255"}) {
        const auto back = decodeRoomCode(encodeRoomCode(ip));
        REQUIRE(back.has_value());
        CHECK(*back == ip);
    }
    // no look-alike letters, so lower case and spaces still read
    CHECK(decodeRoomCode(" " + encodeRoomCode("192.168.1.42").substr(0, 3) + " " + encodeRoomCode("192.168.1.42").substr(3) + " ").has_value());
    CHECK_FALSE(decodeRoomCode("0O1IL00").has_value());
    CHECK_FALSE(decodeRoomCode("ABC").has_value());
    CHECK_THROWS(encodeRoomCode("300.1.1.1"));
    CHECK_THROWS(encodeRoomCode("1.2.3"));
}

#include "core/ruleset/dnd5e/live/EncounterBridge.h"

namespace {

// runs ops as the local DM; returns the status of each
std::vector<std::string> run(SessionHost& host, const std::string& dm, const std::vector<OrderedJson>& ops) {
    std::vector<std::string> statuses;
    for (const auto& body : ops) {
        for (const auto& out : host.localOp(dm, body)) {
            if (out.close || out.frame.empty()) continue;
            const auto j = nlohmann::json::parse(out.frame);
            if (j.value("type", "") == "result")
                statuses.push_back(j["result"].value("status", "") + (j["result"].contains("reason") ? ":" + j["result"]["reason"].get<std::string>() : ""));
        }
    }
    return statuses;
}

Combatant monsterNamed(const std::string& name, const std::string& ref, int hp, bool hide) {
    Combatant c;
    c.name = name;
    c.kind = "monster";
    c.refId = ref;
    c.hp = c.maxHp = hp;
    c.ac = 13;
    c.hideHp = hide;
    return c;
}

} // namespace

TEST_CASE("the DM's tracker is mirrored into the room with only what players may see", "[session][bridge][req-SESSION-002]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    SessionHost host(std::move(o));
    host.registerLocalHost("grimoire", "DM", {"dm"});
    host.receive("pc", nlohmann::json({{"type", "hello"},
                                       {"participantId", "p1"},
                                       {"token", nullptr},
                                       {"nickname", "Aster"},
                                       {"requestedCapabilities", nlohmann::json::array({"player"})},
                                       {"characterId", "char-aster"},
                                       {"lastRevision", 0}})
                           .dump());

    Encounter e;
    e.name = "Ford";
    Combatant pc;
    pc.name = "Aster Vale";
    pc.kind = "player";
    pc.refId = "char-aster";
    pc.hp = pc.maxHp = 38;
    const auto aster = e.add(pc);
    const auto goblin = e.add(monsterNamed("Goblin", "goblin", 7, true));
    const auto boss = e.add(monsterNamed("Ogre", "ogre", 59, false));
    e.setInitiative(aster, 15);
    e.setInitiative(goblin, 12);
    e.setInitiative(boss, 9);
    e.nextTurn();   // Aster

    // the first sync
    auto ops = encounterOps(e, host.state());
    for (const auto& s : run(host, "grimoire", ops)) CHECK(s.rfind("applied", 0) == 0);
    {
        const auto view = nlohmann::json::parse(host.receive("pc", R"({"type":"resync"})").front().frame)["view"];
        const auto& live = view["encounters"]["live"];
        CHECK(live["turnOrder"] == nlohmann::json::array({"p1", goblin, boss}));
        CHECK(live["currentTurnIndex"] == 0);
        CHECK(live["round"] == 1);
        const auto find = [&](const std::string& id) -> nlohmann::json {
            for (const auto& c : live["combatants"])
                if (c["id"] == id) return c;
            return nullptr;
        };
        // the player is the participant, not a combatant; the goblin shows how hurt it is but not how many hit points it has
        CHECK(find(aster).is_null());
        CHECK(find(goblin)["hpState"] == "healthy");
        CHECK_FALSE(find(goblin).contains("exactHp"));
        CHECK(find(boss).contains("exactHp"));
        CHECK(find(boss)["exactHp"]["current"] == 59);
    }

    // nothing changed: nothing to say
    CHECK(encounterOps(e, host.state()).empty());

    // damage, a condition and the next turn each become the smallest op that says it
    e.damage(goblin, 4);
    e.toggleCondition(goblin, "poisoned");
    e.nextTurn();
    ops = encounterOps(e, host.state());
    std::vector<std::string> kinds;
    for (const auto& b : ops) kinds.push_back(b["kind"].get<std::string>());
    CHECK(kinds == std::vector<std::string>({"dm.set_combatant_hp", "dm.set_combatant_conditions", "dm.next_turn"}));
    for (const auto& s : run(host, "grimoire", ops)) CHECK(s.rfind("applied", 0) == 0);
    CHECK(encounterOps(e, host.state()).empty());

    // a whole round later
    e.nextTurn();
    e.nextTurn();
    CHECK(e.round == 2);
    for (const auto& s : run(host, "grimoire", encounterOps(e, host.state()))) CHECK(s.rfind("applied", 0) == 0);
    CHECK(host.state()["encounters"]["live"]["round"] == 2);
    CHECK(encounterOps(e, host.state()).empty());

    // someone leaves, the fight ends, and a new one is a new room encounter
    e.remove(boss);
    for (const auto& s : run(host, "grimoire", encounterOps(e, host.state()))) CHECK(s.rfind("applied", 0) == 0);
    e.remove(goblin);
    e.remove(aster);
    const auto ending = encounterOps(e, host.state());
    REQUIRE(ending.size() == 1);
    CHECK(ending[0]["kind"] == "dm.end_encounter");
    run(host, "grimoire", ending);
    e.add(monsterNamed("Wolf", "wolf", 11, true));
    const auto again = encounterOps(e, host.state());
    REQUIRE_FALSE(again.empty());
    CHECK(again[0]["kind"] == "dm.activate_encounter");
    CHECK(again[0]["encounter"]["id"] == "live-2");
    for (const auto& s : run(host, "grimoire", again)) CHECK(s.rfind("applied", 0) == 0);
}

// found 2026-12-04 (audit): a room fight with no turn pointer; read as missing, not past the end of the fight (seen in a JSON_CHECKS build)
TEST_CASE("the tracker's sync reads the room's turn pointer only where it is there", "[session][bridge][robustness]") {
    Encounter e;
    e.name = "Ford";
    e.add(monsterNamed("Goblin", "goblin", 7, true));
    e.nextTurn();
    const OrderedJson fight = {{"id", "live"}, {"name", "Ford"}, {"active", true}, {"combatants", OrderedJson::array()}, {"turnOrder", OrderedJson::array()},
                               {"round", 1}};
    const OrderedJson state = {{"encounters", {{"live", fight}}}};
    CHECK_NOTHROW(encounterOps(e, state));
}

// backlog 1/02 (found 2026-11-16): a combatant leaving from before the current turn moved the room's turn back one, so players saw the wrong turn
TEST_CASE("when combatants leave from before the current turn, the room and the tracker still name the same turn", "[session][bridge]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    SessionHost host(std::move(o));
    host.registerLocalHost("grimoire", "DM", {"dm"});

    Encounter e;
    e.name = "Ford";
    std::vector<std::string> ids;
    for (int i = 0; i < 5; ++i) {
        ids.push_back(e.add(monsterNamed("Goblin " + std::to_string(i + 1), "goblin", 7, false)));
        e.setInitiative(ids.back(), 20 - i);
    }
    e.nextTurn();
    e.nextTurn();
    e.nextTurn();   // the third goblin's turn
    for (const auto& s : run(host, "grimoire", encounterOps(e, host.state()))) CHECK(s.rfind("applied", 0) == 0);
    auto roomTurn = [&] {
        const auto& live = host.state()["encounters"]["live"];
        return live["turnOrder"][live["currentTurnIndex"].get<size_t>()].get<std::string>();
    };
    REQUIRE(roomTurn() == ids[2]);

    e.remove(ids[0]);   // one before the current turn
    for (const auto& s : run(host, "grimoire", encounterOps(e, host.state()))) CHECK(s.rfind("applied", 0) == 0);
    CHECK(roomTurn() == e.activeId);
    CHECK(e.activeId == ids[2]);
    CHECK(host.state()["encounters"]["live"]["round"] == e.round);

    e.remove(ids[1]);   // two in one sync: one before the turn, one after it
    e.remove(ids[4]);
    for (const auto& s : run(host, "grimoire", encounterOps(e, host.state()))) CHECK(s.rfind("applied", 0) == 0);
    CHECK(roomTurn() == e.activeId);
    CHECK(host.state()["encounters"]["live"]["round"] == e.round);
    CHECK(encounterOps(e, host.state()).empty());   // and nothing is left to say
}

TEST_CASE("a request that went stale can be withdrawn and asked again against the character as it is now", "[session][req-SESSION-004]") {
    SessionHost::Options o;
    o.sessionId = "s";
    SessionHost host(std::move(o));
    host.registerLocalHost("dm", "DM", {"dm"});
    auto send = [&](const std::string& conn, const nlohmann::json& m) { return host.receive(conn, m.dump()); };
    send("pc", {{"type", "hello"},
                {"participantId", "p"},
                {"token", nullptr},
                {"nickname", "Aster"},
                {"requestedCapabilities", nlohmann::json::array({"player"})},
                {"characterId", "c"},
                {"lastRevision", 0}});
    int seq = 0;
    auto player = [&](const nlohmann::json& body) {
        nlohmann::json last;
        for (const auto& out : send("pc", {{"type", "op"}, {"op", {{"opId", "p" + std::to_string(seq)}, {"seq", ++seq}, {"body", body}}}})) {
            const auto j = nlohmann::json::parse(out.frame);
            if (j.value("type", "") == "result") last = j["result"];
        }
        return last;
    };
    auto dm = [&](const nlohmann::json& body) {
        nlohmann::json last;
        for (const auto& out : host.localOp("dm", OrderedJson::parse(body.dump()))) {
            const auto j = nlohmann::json::parse(out.frame);
            if (j.value("type", "") == "result") last = j["result"];
        }
        return last;
    };

    player(
        {{"kind", "player.report_character"}, {"characterId", "c"}, {"revision", 1}, {"summary", {{"name", "Aster"}, {"hp", 30}, {"maxHp", 30}, {"ac", 12}}}});
    CHECK(dm({{"kind", "dm.request_change"},
              {"requestId", "r1"},
              {"targetId", "p"},
              {"baseRevision", 1},
              {"label", "Fireball"},
              {"changes", nlohmann::json::array({{{"kind", "hp"}, {"delta", -8}}})}})["status"] == "applied");

    // the character changes before they answer
    player(
        {{"kind", "player.report_character"}, {"characterId", "c"}, {"revision", 2}, {"summary", {{"name", "Aster"}, {"hp", 24}, {"maxHp", 30}, {"ac", 12}}}});
    const auto stale = player({{"kind", "player.respond"}, {"requestId", "r1"}, {"decision", "accept"}, {"currentRevision", 2}});
    CHECK(stale["status"] == "stale");
    CHECK(host.state()["requests"]["r1"]["staleAgainst"] == 2);
    CHECK(host.state()["requests"]["r1"]["status"] == "PENDING");

    // withdrawn, and asked again with what the phone has now
    CHECK(dm({{"kind", "dm.cancel_request"}, {"requestId", "r1"}})["status"] == "applied");
    CHECK(host.state()["requests"]["r1"]["status"] == "CANCELLED");
    const auto original = nlohmann::json::parse(host.state()["requests"]["r1"]["original"].dump());
    CHECK(dm({{"kind", "dm.request_change"},
              {"requestId", "r2"},
              {"targetId", "p"},
              {"baseRevision", 2},
              {"label", "Fireball"},
              {"changes", original}})["status"] == "applied");
    CHECK(player({{"kind", "player.respond"}, {"requestId", "r2"}, {"decision", "accept"}, {"currentRevision", 2}})["status"] == "applied");
    CHECK(host.state()["requests"]["r2"]["status"] == "ACCEPTED");
    CHECK(host.state()["requests"]["r2"]["acknowledgedStale"] == false);
}

TEST_CASE("a room that was kept comes back: the same players rejoin with their tokens, and what was said is not repeated", "[session][req-PERSIST-005]") {
    OrderedJson kept;
    std::string token;
    {
        SessionHost::Options o;
        o.sessionId = "s";
        o.roomName = "Cinder Road";
        o.dmPolicy = SessionHost::DmPolicy::Manual;
        SessionHost host(std::move(o));
        host.registerLocalHost("dm", "DM", {"dm"});
        const auto welcome = host.receive("pc", nlohmann::json({{"type", "hello"},
                                                                {"participantId", "p"},
                                                                {"token", nullptr},
                                                                {"nickname", "Aster"},
                                                                {"requestedCapabilities", nlohmann::json::array({"player"})},
                                                                {"characterId", "c"},
                                                                {"lastRevision", 0}})
                                                    .dump());
        for (const auto& out : welcome) {
            const auto j = nlohmann::json::parse(out.frame);
            if (j["type"] == "welcome") token = j["token"].get<std::string>();
        }
        REQUIRE_FALSE(token.empty());
        host.receive("pc", nlohmann::json({{"type", "op"},
                                           {"op",
                                            {{"opId", "a1"},
                                             {"seq", 1},
                                             {"body",
                                              {{"kind", "player.report_character"},
                                               {"characterId", "c"},
                                               {"revision", 1},
                                               {"summary", {{"name", "Aster"}, {"hp", 20}, {"maxHp", 30}, {"ac", 12}}}}}}}})
                               .dump());
        host.localOp("dm", OrderedJson{{"kind", "dm.add_session_log"}, {"entryId", "l1"}, {"logKind", "milestone"}, {"text", "They crossed the ford."}});
        kept = OrderedJson::parse(host.toPersisted().dump());   // as it would be written to a file and read back
    }

    SessionHost::Options o;
    o.sessionId = "ignored";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    o.restoreFrom = kept;
    SessionHost host(std::move(o));
    CHECK(host.state()["sessionId"] == "s");
    CHECK(host.state()["roomName"] == "Cinder Road");
    CHECK(host.state()["characters"]["p"]["summary"]["hp"] == 20);
    CHECK(host.state()["sessionLog"].size() == 1);
    CHECK(host.connectedCount() == 0);   // no one is connected until they come back
    CHECK(host.registerLocalHost("dm", "DM", {"dm"}) == kept["tokens"]["dm"].get<std::string>());

    // the player returns with the token they were given, and sees the room as it was
    const auto back = host.receive("pc2", nlohmann::json({{"type", "hello"},
                                                          {"participantId", "p"},
                                                          {"token", token},
                                                          {"nickname", "Aster"},
                                                          {"requestedCapabilities", nlohmann::json::array({"player"})},
                                                          {"characterId", "c"},
                                                          {"lastRevision", 0}})
                                              .dump());
    bool welcomed = false;
    for (const auto& out : back) {
        const auto j = nlohmann::json::parse(out.frame);
        if (j["type"] == "welcome") {
            welcomed = true;
            CHECK(j["view"]["characters"]["p"]["summary"]["hp"] == 20);
            CHECK(j["view"]["sessionLog"].size() == 1);
        }
        CHECK(j["type"] != "error");
    }
    CHECK(welcomed);

    // an op they already sent is answered from the ledger, not applied twice
    const auto again = host.receive("pc2", nlohmann::json({{"type", "op"},
                                                           {"op",
                                                            {{"opId", "a1"},
                                                             {"seq", 1},
                                                             {"body",
                                                              {{"kind", "player.report_character"},
                                                               {"characterId", "c"},
                                                               {"revision", 1},
                                                               {"summary", {{"name", "Aster"}, {"hp", 20}, {"maxHp", 30}, {"ac", 12}}}}}}}})
                                               .dump());
    bool duplicate = false;
    for (const auto& out : again) {
        const auto j = nlohmann::json::parse(out.frame);
        if (j["type"] == "result") duplicate = j["result"].value("duplicate", false);
    }
    CHECK(duplicate);

    // a stranger's token is still refused
    const auto wrong = host.receive("pc3", nlohmann::json({{"type", "hello"},
                                                           {"participantId", "p"},
                                                           {"token", "nope"},
                                                           {"nickname", "x"},
                                                           {"requestedCapabilities", nlohmann::json::array()},
                                                           {"characterId", nullptr},
                                                           {"lastRevision", 0}})
                                               .dump());
    CHECK(nlohmann::json::parse(wrong.front().frame)["message"] == "authentication failed");
}

// ── what a stranger who connects can and cannot do ─────────────────────────────────────────────────────────────────────────

TEST_CASE("a token the host makes itself is long, in the right alphabet, and not repeated", "[session][security]") {
    // shape and distinctness only: that the characters come from the system's random source is read from the code, not shown by a test
    std::set<std::string> seen;
    for (int i = 0; i < 200; ++i) {
        SessionHost::Options o;
        o.sessionId = "s";
        SessionHost host(std::move(o));
        const std::string token = host.registerLocalHost("h", "Host");
        REQUIRE(token.rfind("t1_", 0) == 0);
        const std::string tail = token.substr(3);
        CHECK(tail.size() == 24);   // 124 bits: a co-host checks proofs of tokens offline (2026-11-26)
        CHECK(tail.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789") == std::string::npos);
        seen.insert(token);
    }
    CHECK(seen.size() == 200);
}

// The character's id is the third: it had no limit, and two hellos with one of 3 MB made every welcome larger than a frame may be (audit of
// 2026-12-07, finding 6).
TEST_CASE("a hello with an id, a nickname or a character id longer than any name is refused and adds no one", "[session][security]") {
    SessionHost::Options o;
    o.sessionId = "s";
    SessionHost host(std::move(o));
    host.registerLocalHost("h", "Host");
    const size_t before = host.participants().size();
    auto hello = [&](const char* which, size_t length) {
        nlohmann::json msg = {{"type", "hello"},
                              {"participantId", "p1"},
                              {"token", nullptr},
                              {"nickname", "Aster"},
                              {"requestedCapabilities", nlohmann::json::array({"player"})}};
        if (which) msg[which] = std::string(length, 'x');
        return host.receive("c1", msg.dump());
    };
    for (const char* which : {"participantId", "nickname", "characterId"}) {
        const auto out = hello(which, kMaxIdentityChars + 1);
        REQUIRE(out.size() == 1);
        CHECK(nlohmann::json::parse(out[0].frame)["message"] == "malformed hello");
        CHECK(host.participants().size() == before);
    }
    // at the limit is a name like any other
    const auto fine = hello("nickname", kMaxIdentityChars);
    REQUIRE_FALSE(fine.empty());
    CHECK(nlohmann::json::parse(fine.back().frame)["type"] == "welcome");
}

// ── LIVE-AUTH-002, LIVE-AUTH-003: the room code gets a person in as a player, and gives no authority beyond that ──────────────────────────────

TEST_CASE("someone who joined with only the room code can run no DM or Host operation, and asking for the DM role waits for the host",
          "[session][req-LIVE-AUTH-002][req-LIVE-AUTH-003]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    o.newToken = [n = 0]() mutable { return "tok" + std::to_string(++n); };
    SessionHost host(std::move(o));
    host.registerLocalHost("host", "Table", {"dm"});
    const auto frame = [](const nlohmann::json& j) { return j.dump(); };
    const auto join = [&](const std::string& conn, const nlohmann::json& requested) {
        return host.receive(conn, frame({{"type", "hello"},
                                         {"participantId", conn},
                                         {"token", nullptr},
                                         {"nickname", conn},
                                         {"requestedCapabilities", requested},
                                         {"characterId", nullptr},
                                         {"lastRevision", 0}}));
    };
    const auto capabilitiesAfter = [&](const std::vector<Outbound>& out) {
        for (const auto& o : out) {
            const auto j = nlohmann::json::parse(o.frame);
            if (j.value("type", "") == "welcome") return j["capabilities"];
        }
        return nlohmann::json();
    };

    // a player, and one who asks for every role there is
    CHECK(capabilitiesAfter(join("pc", nlohmann::json::array({"player"}))) == nlohmann::json::array({"player"}));
    const auto greedy = capabilitiesAfter(join("greedy", nlohmann::json::array({"host", "dm", "player"})));
    CHECK(std::find(greedy.begin(), greedy.end(), "host") == greedy.end());
    CHECK(std::find(greedy.begin(), greedy.end(), "dm") == greedy.end());   // manual policy: the host decides

    // every operation the host knows, from each: refused for want of the role, and the room is as it was
    const std::vector<std::string> kinds = {"dm.activate_encounter",
                                            "dm.end_encounter",
                                            "dm.set_turn_order",
                                            "dm.next_turn",
                                            "dm.previous_turn",
                                            "dm.add_combatant",
                                            "dm.remove_combatant",
                                            "dm.set_combatant_hp",
                                            "dm.set_combatant_exact_hp",
                                            "dm.set_combatant_conditions",
                                            "dm.set_combatant_resources",
                                            "dm.set_combatant_visibility",
                                            "dm.select_campaign",
                                            "dm.unlink_campaign",
                                            "dm.apply_effect",
                                            "dm.mark_due",
                                            "dm.tick_rounds",
                                            "dm.end_effect",
                                            "dm.convert_effect_visibility",
                                            "dm.add_effect_target",
                                            "dm.request_change",
                                            "dm.cancel_request",
                                            "dm.resolve_rule_suggestion",
                                            "dm.grant_reward",
                                            "dm.cancel_reward",
                                            "dm.add_session_log",
                                            "host.assign_capabilities",
                                            "host.end_session"};
    const auto roomNow = [&] { return host.state()["encounters"].dump() + host.state()["participants"].dump() + host.state()["ended"].dump(); };
    const std::string before = roomNow();
    int seq = 0;
    for (const char* who : {"pc", "greedy"}) {
        seq = 0;   // each participant's operations are numbered from 1
        for (const auto& kind : kinds) {
            INFO(who << " " << kind);
            const auto out =
                host.receive(who, frame({{"type", "op"}, {"op", {{"opId", "o" + std::to_string(++seq)}, {"seq", seq}, {"body", {{"kind", kind}}}}}}));
            bool refused = false;
            for (const auto& sent : out) {
                const auto j = nlohmann::json::parse(sent.frame);
                if (j.value("type", "") == "result")
                    refused = j["result"].value("status", "") == "forbidden" && j["result"].value("reason", "").rfind("requires-capability:", 0) == 0;
            }
            CHECK(refused);
        }
    }
    CHECK(roomNow() == before);   // nothing was added, ended or changed by any of them
}

// ── LIVE-AUTH-004: a participant that only hosts is never sent the DM's secrets ──────────────────────────────────────────────────────────────

TEST_CASE("what a participant that only hosts is sent, and may read, holds none of the DM's secrets", "[session][req-LIVE-AUTH-004]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::AutoFirst;
    o.newToken = [n = 0]() mutable { return "tok" + std::to_string(++n); };
    SessionHost host(std::move(o));
    host.registerLocalHost("host", "Table");   // hosts, and has no DM role
    const auto frame = [](const nlohmann::json& j) { return j.dump(); };
    const auto join = [&](const std::string& id, const char* role) {
        host.receive(id, frame({{"type", "hello"},
                                {"participantId", id},
                                {"token", nullptr},
                                {"nickname", id},
                                {"requestedCapabilities", nlohmann::json::array({role})},
                                {"characterId", nullptr},
                                {"lastRevision", 0}}));
    };
    join("dm", "dm");
    join("p2", "player");

    std::string toHost, toDm;
    int seq = 0;
    const auto dm = [&](const nlohmann::json& body) {
        for (const auto& out : host.receive("dm", frame({{"type", "op"}, {"op", {{"opId", "o" + std::to_string(seq)}, {"seq", ++seq}, {"body", body}}}}))) {
            if (out.conn.rfind("local:", 0) == 0) toHost += out.frame;
            if (out.conn == "dm") toDm += out.frame;
        }
    };
    dm({{"kind", "dm.activate_encounter"},
        {"encounter",
         {{"id", "e"},
          {"name", "Vault"},
          {"combatants",
           nlohmann::json::array({{{"id", "boss"},
                                   {"name", "The Lich of Harrow"},
                                   {"hpState", "healthy"},
                                   {"ac", 21},
                                   {"visibility", {{"name", false}, {"hpState", false}, {"exactHp", false}, {"ac", false}, {"conditions", false}}}}})}}}});
    dm({{"kind", "dm.set_combatant_exact_hp"}, {"encounterId", "e"}, {"combatantId", "boss"}, {"current", 47213}, {"max", 47300}});
    dm({{"kind", "dm.set_combatant_resources"},
        {"encounterId", "e"},
        {"combatantId", "boss"},
        {"resources", nlohmann::json::array({{{"id", "r"}, {"name", "Legendary resistance"}, {"current", 3}, {"maximum", 3}}})}});
    dm({{"kind", "dm.grant_reward"}, {"rewardId", "r1"}, {"targetId", "p2"}, {"rewardKind", "campaign_boon"}, {"label", "Ring of the Ash Queen"}});

    // the DM, as a control, was told all of it
    CHECK(toDm.find("Lich") != std::string::npos);
    CHECK(toDm.find("47213") != std::string::npos);
    CHECK(toDm.find("Ash Queen") != std::string::npos);
    // the host's own participant was sent none of it, in any event
    for (const char* secret : {"Lich", "47213", "Legendary", "Ash Queen"}) {
        INFO(secret);
        CHECK(toHost.find(secret) == std::string::npos);
    }
    // and the picture it may read of the room is without the DM's parts
    const OrderedJson view = host.projectState("host");
    const std::string whole = view.dump();
    for (const char* secret : {"Lich", "47213", "Legendary", "Ash Queen"}) {
        INFO(secret);
        CHECK(whole.find(secret) == std::string::npos);
    }
    for (const char* part : {"encounters", "effects", "requests", "ruleSuggestions", "characters", "rewards"}) {
        INFO(part);
        CHECK(view[part].empty());
    }
    CHECK(view["participants"].size() == 3);   // who is in the room is the host's to know
}

// ── LIVE-SEC-001: compatibility is decided by packet, not by app version; an app is told to update only when a packet it is sent is in a format it cannot read ──

namespace {

nlohmann::json helloWith(const std::string& id, const nlohmann::json& extra = nlohmann::json::object(), const nlohmann::json& token = nullptr) {
    nlohmann::json hello = {
        {"type", "hello"},        {"participantId", id}, {"token", token}, {"nickname", id}, {"requestedCapabilities", nlohmann::json::array({"player"})},
        {"characterId", nullptr}, {"lastRevision", 0}};
    for (auto it = extra.begin(); it != extra.end(); ++it) hello[it.key()] = it.value();
    return hello;
}

nlohmann::json answerTo(const std::vector<Outbound>& out, const char* type) {
    for (const auto& o : out) {
        if (o.frame.empty()) continue;   // a connection being closed carries no frame
        const auto j = nlohmann::json::parse(o.frame);
        if (j.value("type", "") == type) return j;
    }
    return nlohmann::json();
}

SessionHost roomWith(std::function<void(SessionHost::Options&)> adjust = nullptr) {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    if (adjust) adjust(o);
    return SessionHost(std::move(o));
}

}   // namespace

TEST_CASE("a peer that announces no packet formats reads format 1 of every packet and is answered as it always was, and one that announces is answered with "
          "the room's",
          "[session][packets][req-LIVE-SEC-001]") {
    SessionHost host = roomWith();
    host.registerLocalHost("host", "Table", {"dm"});
    // today's phone app announces nothing: the welcome is exactly what it always was
    const auto legacy = answerTo(host.receive("a", helloWith("a").dump()), "welcome");
    REQUIRE_FALSE(legacy.empty());
    CHECK_FALSE(legacy.contains("packets"));
    // a peer that announces what it reads is told what the room reads
    const auto modern = answerTo(host.receive("b", helloWith("b", {{"packets", {{"peek_result", 2}}}}).dump()), "welcome");
    REQUIRE(modern.contains("packets"));
    CHECK(modern["packets"]["peek_result"] == 2);
    CHECK(answerTo(host.receive("c", helloWith("c", {{"packets", nlohmann::json::object()}}).dump()), "welcome")
              .contains("packets"));   // an empty table is still saying it
    // a table that is not packet types with whole-number formats from 1 is not a hello
    for (const nlohmann::json& bad : {nlohmann::json(2), nlohmann::json("peek_result"), nlohmann::json::array({1}), nlohmann::json(nullptr),
                                      nlohmann::json({{"op", 0}}), nlohmann::json({{"op", -1}}), nlohmann::json({{"op", "2"}}), nlohmann::json({{"op", 1.5}}),
                                      nlohmann::json({{"op", true}}), nlohmann::json({{"", 1}})}) {
        INFO(bad.dump());
        const auto out = host.receive("bad" + bad.dump(), helloWith("bad", {{"packets", bad}}).dump());
        CHECK(answerTo(out, "error")["message"] == "malformed hello");
        CHECK(answerTo(out, "welcome").empty());
    }
    CHECK(host.participants().size() == 4);   // the host and three who were let in; none of the bad ones
}

TEST_CASE("a room that needs a packet in a newer format turns away a peer that cannot read it, naming the packet, and lets in one that can",
          "[session][packets][req-LIVE-SEC-001]") {
    SessionHost host = roomWith([](SessionHost::Options& o) { o.minPacketFormats = {{"event", 2}}; });
    host.registerLocalHost("host", "Table", {"dm"});
    const size_t before = host.participants().size();
    const auto refused = host.receive("old", helloWith("old").dump());   // announces nothing: reads format 1 of event
    const auto error = answerTo(refused, "error");
    REQUIRE_FALSE(error.empty());
    CHECK(error["code"] == "unsupported-packet");
    CHECK(error["packet"] == "event");
    CHECK(error["needs"] == 2);
    CHECK(error["has"] == 1);
    const std::string words = error["message"].get<std::string>();
    CHECK(words.find("\"event\" packets") != std::string::npos);   // what is unreadable, not which version of the app the person has
    CHECK(words.find("Update the app") != std::string::npos);
    CHECK(words.find("version of Grimoire") == std::string::npos);
    bool closed = false;
    for (const auto& o : refused) closed = closed || (o.conn == "old" && o.close);
    CHECK(closed);
    CHECK(host.participants().size() == before);   // nobody was added by it
    // a peer that reads the format is let in, whatever else it does or does not read
    CHECK_FALSE(answerTo(host.receive("new", helloWith("new", {{"packets", {{"event", 2}}}}).dump()), "welcome").empty());
    CHECK(answerTo(host.receive("lower", helloWith("lower", {{"packets", {{"event", 1}}}}).dump()), "error")["code"] == "unsupported-packet");
}

TEST_CASE("a peek that says it reads the new peek answer gets only what is needed to choose a room; a peek that does not is what the phone app always got",
          "[session][packets][req-LIVE-SEC-001][req-LIVE-SEC-002]") {
    SessionHost host = roomWith();
    host.registerLocalHost("host", "The Hostess", {"dm"});
    const auto legacy = answerTo(host.receive("p", R"({"type":"peek"})"), "peek_result");
    CHECK(legacy.contains("hostNickname"));   // unchanged, as the phone's own host sends it
    CHECK(legacy.contains("campaign"));
    CHECK_FALSE(legacy.contains("packets"));
    // a peek that only reads the old answer is given the old answer
    CHECK(answerTo(host.receive("o", R"({"type":"peek","packets":{"peek_result":1}})"), "peek_result").contains("hostNickname"));
    // a table that is not one is no reason to say more
    CHECK(answerTo(host.receive("m", R"({"type":"peek","packets":7})"), "peek_result").contains("hostNickname"));

    const auto modern = answerTo(host.receive("q", R"({"type":"peek","packets":{"peek_result":2}})"), "peek_result");
    REQUIRE_FALSE(modern.empty());
    CHECK(modern["packets"]["peek_result"] == 2);   // and which packets the room reads
    CHECK(modern.contains("roomName"));
    CHECK(modern.contains("participantCount"));
    CHECK(modern.contains("dmApprovalRequired"));
    CHECK_FALSE(modern.contains("hostNickname"));   // who the host is and what the campaign holds are for those who join
    CHECK_FALSE(modern.contains("campaign"));
}

// ── LIVE-SEC-002: a participant is who their token says, and a role is granted only by the host's policy or the host ────────────────────────────

TEST_CASE("only the holder of a participant's token can be that participant, the host's own included", "[session][protocol][req-LIVE-SEC-002]") {
    SessionHost host = roomWith();
    host.registerLocalHost("host", "Table", {"dm"});
    const auto first = answerTo(host.receive("c1", helloWith("p1").dump()), "welcome");
    const auto second = answerTo(host.receive("c2", helloWith("p2").dump()), "welcome");
    const std::string t1 = first["token"], t2 = second["token"];
    CHECK(t1 != t2);
    CHECK(t1.size() >= 20);   // not guessable

    const auto refused = [&](const std::string& conn, const std::string& id, const nlohmann::json& token) {
        const auto out = host.receive(conn, helloWith(id, {}, token).dump());
        bool closed = false;
        for (const auto& o : out) closed = closed || (o.conn == conn && o.close);
        return answerTo(out, "error").value("message", "") == "authentication failed" && closed && answerTo(out, "welcome").empty();
    };
    CHECK(refused("x1", "p1", nullptr));   // no token
    CHECK(refused("x2", "p1", ""));   // an empty one
    CHECK(refused("x3", "p1", "tnot-the-token"));   // a wrong one
    CHECK(refused("x4", "p1", t2));   // another participant's
    CHECK(refused("x5", "host", nullptr));   // the host's own identity
    CHECK(refused("x6", "host", t1));
    // the real p1 is untouched by all of it, and the token holder gets back in, replacing the old connection
    const auto back = host.receive("c1b", helloWith("p1", {}, t1).dump());
    CHECK(answerTo(back, "welcome")["participantId"] == "p1");
    bool oldClosed = false;
    for (const auto& o : back) oldClosed = oldClosed || (o.conn == "c1" && o.close);
    CHECK(oldClosed);
}

TEST_CASE("a participant's token is in nothing that is sent to anyone else, or to anyone who only asks", "[session][protocol][req-LIVE-SEC-002]") {
    SessionHost host = roomWith([](SessionHost::Options& o) { o.dmPolicy = SessionHost::DmPolicy::AutoFirst; });
    host.registerLocalHost("host", "Table", {"dm"});
    std::map<std::string, std::string> tokens;
    std::map<std::string, std::string> heard;   // everything each connection was sent
    const auto take = [&](const std::vector<Outbound>& out) {
        for (const auto& o : out) heard[o.conn] += o.frame;
    };
    for (const char* id : {"p1", "p2", "dm"}) {
        const auto out = host.receive(id, helloWith(id).dump());
        take(out);
        tokens[id] = answerTo(out, "welcome")["token"];
    }
    // some traffic: a resync, a rule suggestion, a peek of either kind
    take(host.receive("p1", R"({"type":"resync"})"));
    take(host.receive(
        "p2", nlohmann::json({{"type", "op"},
                              {"op",
                               {{"opId", "o1"},
                                {"seq", 1},
                                {"body", {{"kind", "player.suggest_rule"}, {"suggestionId", "s"}, {"rule", "r"}, {"proposedValue", "v"}, {"note", "n"}}}}}})
                  .dump()));
    take(host.receive("looker", R"({"type":"peek"})"));
    take(host.receive("looker2", R"({"type":"peek","packets":{"peek_result":2}})"));
    for (const auto& [owner, token] : tokens) {
        for (const auto& [conn, text] : heard) {
            if (conn == owner) continue;
            INFO(owner << "'s token, heard by " << conn);
            CHECK(text.find(token) == std::string::npos);
        }
    }
    // and not in the picture of the room any participant may read
    for (const char* viewer : {"p1", "p2", "dm", "host"}) {
        const std::string picture = host.projectState(viewer).dump();
        for (const auto& [owner, token] : tokens) CHECK(picture.find(token) == std::string::npos);
    }
}

TEST_CASE("coming back with a token gains no role, and an operation is the connection's participant's whatever it says",
          "[session][protocol][req-LIVE-SEC-002]") {
    SessionHost host = roomWith();   // manual: the host decides who is DM
    host.registerLocalHost("host", "Table", {"dm"});
    const auto joined = answerTo(host.receive("c1", helloWith("p1").dump()), "welcome");
    const std::string token = joined["token"];
    host.receive("c2", helloWith("p2").dump());

    // back again, asking for every role there is: a player still, with the DM seat waiting on the host
    nlohmann::json greedy = helloWith("p1", {{"requestedCapabilities", nlohmann::json::array({"host", "dm", "player"})}}, token);
    const auto again = answerTo(host.receive("c1b", greedy.dump()), "welcome");
    CHECK(again["capabilities"] == nlohmann::json::array({"player"}));
    CHECK(host.state()["participants"]["p1"].value("requestedDm", false));
    CHECK(answerTo(host.receive("c1b", nlohmann::json({{"type", "op"}, {"op", {{"opId", "x"}, {"seq", 1}, {"body", {{"kind", "dm.next_turn"}}}}}}).dump()),
                   "result")["result"]["status"] == "forbidden");

    // an operation that names someone else as its author is still its sender's
    host.receive("c2", nlohmann::json({{"type", "op"},
                                       {"op",
                                        {{"opId", "o1"},
                                         {"seq", 1},
                                         {"playerId", "p1"},
                                         {"actorId", "p1"},
                                         {"body",
                                          {{"kind", "player.suggest_rule"},
                                           {"suggestionId", "s1"},
                                           {"playerId", "p1"},
                                           {"actorId", "p1"},
                                           {"rule", "r"},
                                           {"proposedValue", "v"},
                                           {"note", "n"}}}}}})
                           .dump());
    REQUIRE(host.state()["ruleSuggestions"].contains("s1"));
    CHECK(host.state()["ruleSuggestions"]["s1"]["playerId"] == "p2");
    // and a connection that never said hello has no one to be
    CHECK(answerTo(host.receive("ghost", nlohmann::json({{"type", "op"}, {"op", {{"opId", "g"}, {"seq", 1}, {"body", {{"kind", "dm.next_turn"}}}}}}).dump()),
                   "error")["message"] == "hello required");
}

// backlog "small faults in the room code": a monster added mid-fight carries its visibility in the add, and was given it a second time, which made the
// room send everyone a whole new view
TEST_CASE("a combatant added mid-fight is sent once, with its visibility", "[session][bridge]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    SessionHost host(std::move(o));
    host.registerLocalHost("grimoire", "DM", {"dm"});
    Encounter e;
    e.name = "Ford";
    e.add(monsterNamed("Goblin", "goblin", 7, true));
    for (const auto& s : run(host, "grimoire", encounterOps(e, host.state()))) CHECK(s.rfind("applied", 0) == 0);
    e.add(monsterNamed("Wolf", "wolf", 11, true));
    const auto ops = encounterOps(e, host.state());
    int adds = 0, visibility = 0;
    for (const auto& op : ops) {
        if (op["kind"] == "dm.add_combatant") ++adds;
        if (op["kind"] == "dm.set_combatant_visibility") ++visibility;
    }
    CHECK(adds == 1);
    CHECK(visibility == 0);
    for (const auto& s : run(host, "grimoire", ops)) CHECK(s.rfind("applied", 0) == 0);
    CHECK(encounterOps(e, host.state()).empty());   // and the room has it as the tracker does
}

// Audit of 2026-12-07, finding 14: the DM's tracker follows a report by its character id, and the host took any id from anyone: player q
// could report p's character at 0 hit points, or say hello as it and be sent what the DM sends to p's player.
TEST_CASE("a player cannot speak for a character another player in the room holds", "[session][live]") {
    SessionHost::Options o;
    o.sessionId = "s";
    SessionHost host(std::move(o));
    host.registerLocalHost("dm", "DM", {"dm"});
    auto send = [&](const std::string& conn, const nlohmann::json& m) { return host.receive(conn, m.dump()); };
    auto hello = [&](const std::string& who, const std::string& characterId) {
        std::string error;
        for (const auto& out : send("c-" + who, {{"type", "hello"},
                                                 {"participantId", who},
                                                 {"token", nullptr},
                                                 {"nickname", who},
                                                 {"requestedCapabilities", nlohmann::json::array({"player"})},
                                                 {"characterId", characterId},
                                                 {"lastRevision", 0}})) {
            if (out.close) continue;   // the room closing the connection, after it said why
            const auto j = nlohmann::json::parse(out.frame);
            if (j.value("type", "") == "error") error = j.value("message", "");
        }
        return error;
    };
    REQUIRE(hello("p", "ch-p").empty());
    REQUIRE(hello("q", "ch-q").empty());
    std::map<std::string, int> sent;   // each player numbers its own actions
    auto report = [&](const std::string& who, const std::string& characterId, const nlohmann::json& hp) {
        const int seq = ++sent[who];
        const nlohmann::json body = {{"kind", "player.report_character"},
                                     {"characterId", characterId},
                                     {"revision", seq},
                                     {"summary", {{"name", "Aster"}, {"hp", hp}, {"maxHp", 30}, {"ac", 12}}}};
        nlohmann::json last;
        for (const auto& out : send("c-" + who, {{"type", "op"}, {"op", {{"opId", who + ":" + std::to_string(seq)}, {"seq", seq}, {"body", body}}}})) {
            const auto j = nlohmann::json::parse(out.frame);
            if (j.value("type", "") == "result") last = j["result"];
        }
        return last;
    };

    CHECK(report("p", "ch-p", 30)["status"] == "applied");
    const nlohmann::json q = report("q", "ch-p", 0);   // q speaks for p's character
    CHECK(q["status"] == "rejected");
    CHECK(q["reason"] == "character-taken");
    CHECK_FALSE(host.state()["characters"].contains("q"));
    CHECK(host.state()["characters"]["p"]["summary"]["hp"] == 30);
    CHECK(report("q", "ch-q", 20)["status"] == "applied");   // its own is fine
    CHECK(report("q", "ch-p", 20)["reason"] == "character-taken");   // nor can it switch to p's afterwards

    // the numbers are whole numbers an int holds, not any number
    CHECK(report("q", "ch-q", 1e300)["reason"] == "malformed");
    CHECK(report("q", "ch-q", 12.5)["reason"] == "malformed");

    // a hello as a character someone here holds is turned away; once that player has gone, it is taken
    CHECK_FALSE(hello("r", "ch-p").empty());
    CHECK_FALSE(host.state()["participants"].contains("r"));
    host.closed("c-p");
    CHECK(hello("s", "ch-p").empty());
    CHECK(host.state()["participants"].contains("s"));
}

TEST_CASE("a character's rules version, reported by a player, is the DM's to see and no other player's", "[session][campaign][lock]") {
    SessionHost::Options o;
    o.sessionId = "s";
    SessionHost host(std::move(o));
    host.registerLocalHost("dm", "DM", {"dm"});
    auto send = [&](const std::string& conn, const nlohmann::json& m) { return host.receive(conn, m.dump()); };
    for (const char* who : {"p", "q"}) {
        send(std::string("c-") + who, {{"type", "hello"},
                                       {"participantId", who},
                                       {"token", nullptr},
                                       {"nickname", who},
                                       {"requestedCapabilities", nlohmann::json::array({"player"})},
                                       {"characterId", std::string("ch-") + who},
                                       {"lastRevision", 0}});
    }
    int seq = 0;
    auto report = [&](const nlohmann::json& rulesetId) {
        nlohmann::json body = {{"kind", "player.report_character"},
                               {"characterId", "ch-p"},
                               {"revision", ++seq},
                               {"summary", {{"name", "Aster"}, {"hp", 30}, {"maxHp", 30}, {"ac", 12}}}};
        if (!rulesetId.is_null()) body["rulesetId"] = rulesetId;
        nlohmann::json last;
        for (const auto& out : send("c-p", {{"type", "op"}, {"op", {{"opId", "p:" + std::to_string(seq)}, {"seq", seq}, {"body", body}}}})) {
            const auto j = nlohmann::json::parse(out.frame);
            if (j.value("type", "") == "result") last = j["result"];
        }
        return last;
    };

    CHECK(report("dnd5e-2024")["status"] == "applied");
    CHECK(host.state()["characters"]["p"]["rulesetId"] == "dnd5e-2024");   // the DM's computer holds it
    CHECK(host.projectState("p")["characters"]["p"]["rulesetId"] == "dnd5e-2024");   // the player's own
    CHECK_FALSE(host.projectState("q")["characters"]["p"].contains("rulesetId"));   // another player's view leaves it out

    CHECK(report("dnd5e-2014")["status"] == "applied");   // only the version changed: not a no-op
    CHECK(host.state()["characters"]["p"]["rulesetId"] == "dnd5e-2014");
    CHECK(report(nullptr)["status"] == "applied");   // an app that does not say: nothing kept
    CHECK_FALSE(host.state()["characters"]["p"].contains("rulesetId"));

    CHECK(report(7)["reason"] == "malformed");   // not text
    CHECK(report(std::string(65, 'x'))["reason"] == "malformed");   // longer than 64
}

TEST_CASE("what a player's character holds that the campaign does not allow is the DM's to see and no other player's", "[session][campaign][packages]") {
    SessionHost::Options o;
    o.sessionId = "s";
    SessionHost host(std::move(o));
    host.registerLocalHost("dm", "DM", {"dm"});
    auto send = [&](const std::string& conn, const nlohmann::json& m) { return host.receive(conn, m.dump()); };
    for (const char* who : {"p", "q"}) {
        send(std::string("c-") + who, {{"type", "hello"},
                                       {"participantId", who},
                                       {"token", nullptr},
                                       {"nickname", who},
                                       {"requestedCapabilities", nlohmann::json::array({"player"})},
                                       {"characterId", std::string("ch-") + who},
                                       {"lastRevision", 0}});
    }
    int seq = 0;
    auto report = [&](const nlohmann::json& notAllowed) {
        nlohmann::json body = {{"kind", "player.report_character"},
                               {"characterId", "ch-p"},
                               {"revision", ++seq},
                               {"summary", {{"name", "Aster"}, {"hp", 30}, {"maxHp", 30}, {"ac", 12}}}};
        if (!notAllowed.is_null()) body["notAllowed"] = notAllowed;
        nlohmann::json last;
        for (const auto& out : send("c-p", {{"type", "op"}, {"op", {{"opId", "p:" + std::to_string(seq)}, {"seq", seq}, {"body", body}}}})) {
            const auto j = nlohmann::json::parse(out.frame);
            if (j.value("type", "") == "result") last = j["result"];
        }
        return last;
    };
    const nlohmann::json blade = {{"type", "item"}, {"id", "hb_blade"}, {"name", "Pack Blade"}};

    CHECK(report(nlohmann::json::array({blade}))["status"] == "applied");
    CHECK(host.state()["characters"]["p"]["notAllowed"] == OrderedJson::array({OrderedJson::parse(blade.dump())}));
    CHECK(host.projectState("p")["characters"]["p"].contains("notAllowed"));   // the player's own
    CHECK_FALSE(host.projectState("q")["characters"]["p"].contains("notAllowed"));   // another player's view leaves it out

    CHECK(report(nlohmann::json::array())["status"] == "applied");   // only the list changed: not a no-op
    CHECK(host.state()["characters"]["p"]["notAllowed"].empty());
    CHECK(report(nullptr)["status"] == "applied");   // an app that does not say: nothing kept
    CHECK_FALSE(host.state()["characters"]["p"].contains("notAllowed"));

    CHECK(report("item")["reason"] == "malformed");   // not a list
    CHECK(report(nlohmann::json::array({{{"type", "item"}, {"id", "x"}}}))["reason"] == "malformed");   // no name
    CHECK(report(nlohmann::json::array({7}))["reason"] == "malformed");
    nlohmann::json tooMany = nlohmann::json::array();
    for (int i = 0; i < 65; ++i) tooMany.push_back(blade);
    CHECK(report(tooMany)["reason"] == "malformed");   // more than 64
}

// Decision 3 of 2026-11-25 (CONTRACTS.md, "Session prep and device identity"): a device says who it is and gives its public key in hello; the
// DM's view lists the keys; a prep sealed to a device travels through the room from the DM only, and the room keeps nothing of it.
TEST_CASE("a session prep travels sealed through the room, only from a DM, and leaves nothing behind", "[session][prep][decision3]") {
    SessionHost::Options o;
    o.sessionId = "s";
    SessionHost host(std::move(o));
    host.registerLocalHost("dm", "DM", {"dm"});
    const std::string key = std::string(43, 'A') + "=";   // base64 of 32 zero bytes: a key's shape is all the room checks
    auto hello = [&](const std::string& conn, const std::string& who, bool readsPrep, const nlohmann::json& extra) {
        nlohmann::json m = {
            {"type", "hello"},  {"participantId", who}, {"token", nullptr}, {"nickname", who}, {"requestedCapabilities", nlohmann::json::array({"player"})},
            {"lastRevision", 0}};
        if (readsPrep) m["packets"] = {{"prep", 1}};
        for (auto it = extra.begin(); it != extra.end(); ++it) m[it.key()] = it.value();
        return host.receive(conn, m.dump());
    };
    hello("c-p", "p", true, {{"deviceId", "dev-p"}, {"devicePublicKey", key}});
    hello("c-q", "q", false, nlohmann::json::object());

    CHECK(host.projectState("dm")["devices"]["p"] == key);   // the DM can seal to it
    CHECK_FALSE(host.projectState("q").contains("devices"));   // a player is not told
    CHECK(host.projectState("q")["participants"]["p"].dump().find(key) == std::string::npos);

    auto send = [&](const std::string& to, const nlohmann::json& sealedBox) {
        const auto out = host.localOp("dm", OrderedJson{{"kind", "dm.send_prep"}, {"to", to}, {"sealed", OrderedJson::parse(sealedBox.dump())}});
        nlohmann::json result;
        std::vector<nlohmann::json> toP;
        for (const auto& f : out) {
            const auto j = nlohmann::json::parse(f.frame);
            if (j.value("type", "") == "result") result = j["result"];
            if (f.conn == "c-p" && j.value("type", "") == "prep") toP.push_back(j);
        }
        return std::make_pair(result, toP);
    };
    auto [sent, delivered] = send("p", "box-secret-123");
    CHECK(sent["status"] == "applied");
    REQUIRE(delivered.size() == 1);
    CHECK(delivered[0] == nlohmann::json{{"type", "prep"}, {"format", 1}, {"from", "dm"}, {"sealed", "box-secret-123"}});
    CHECK(host.state().dump().find("box-secret-123") == std::string::npos);   // nothing kept
    CHECK(host.toPersisted().dump().find("box-secret-123") == std::string::npos);

    CHECK(send("q", "x").first["reason"] == "prep-not-read");   // q did not say it reads prep
    CHECK(send("nobody", "x").first["reason"] == "unknown-participant");
    CHECK(send("p", 7).first["reason"] == "malformed");
    CHECK(send("p", std::string(3000001, 'A')).first["reason"] == "malformed");
    CHECK(send("p", std::string(3000000, 'A')).first["status"] == "applied");   // the largest box a sealed connection still carries
    host.closed("c-p");
    CHECK(send("p", "x").first["reason"] == "not-connected");

    // a player cannot send one
    hello("c-p2", "p2", true, nlohmann::json::object());
    nlohmann::json last;
    for (const auto& f : host.receive(
             "c-p2", nlohmann::json{{"type", "op"}, {"op", {{"opId", "p2:1"}, {"seq", 1}, {"body", {{"kind", "dm.send_prep"}, {"to", "p"}, {"sealed", "x"}}}}}}
                         .dump())) {
        const auto j = nlohmann::json::parse(f.frame);
        if (j.value("type", "") == "result") last = j["result"];
    }
    CHECK(last["status"] == "forbidden");
}

TEST_CASE("a hello with a device id or key of the wrong kind is not a hello", "[session][prep][decision3]") {
    SessionHost::Options o;
    o.sessionId = "s";
    SessionHost host(std::move(o));
    auto errorFor = [&](const nlohmann::json& extra) {
        nlohmann::json m = {
            {"type", "hello"},  {"participantId", "p"}, {"token", nullptr}, {"nickname", "p"}, {"requestedCapabilities", nlohmann::json::array({"player"})},
            {"lastRevision", 0}};
        for (auto it = extra.begin(); it != extra.end(); ++it) m[it.key()] = it.value();
        for (const auto& f : host.receive("c", m.dump())) {
            const auto j = nlohmann::json::parse(f.frame);
            if (j.value("type", "") == "error") return j.value("message", std::string());
        }
        return std::string();
    };
    CHECK(errorFor({{"devicePublicKey", "not a key"}}) == "malformed hello");
    CHECK(errorFor({{"deviceId", 5}}) == "malformed hello");
    CHECK(errorFor({{"deviceId", std::string(201, 'x')}}) == "malformed hello");
}

// Decision 2 of 2026-11-25, D7 Task 1: a room linked to a campaign knows its DM's device. A device id is claimed, not proven (it is in every
// session prep it sends), so a hello that claims it is not seated: it is marked as asking for dm, and the host allows it (security review
// of 2026-11-26; a seat on proof of the device's key is backlog).
TEST_CASE("the campaign's DM device asks for dm when it joins, and the host still seats it", "[session][decision2]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    SessionHost host(std::move(o));
    host.registerLocalHost("host", "Table", {});
    host.setCampaignDmDevice("dev-dm");
    auto hello = [&](const std::string& conn, const std::string& who, const std::string& device, const nlohmann::json& asks) {
        nlohmann::json m = {{"type", "hello"},   {"participantId", who}, {"token", nullptr}, {"nickname", who}, {"requestedCapabilities", asks},
                            {"lastRevision", 0}, {"deviceId", device}};
        return host.receive(conn, m.dump());
    };
    hello("c-a", "alex", "dev-other", nlohmann::json::array({"player"}));
    CHECK_FALSE(host.state()["participants"]["alex"].contains("requestedDm"));
    hello("c-m", "morgan", "dev-dm", nlohmann::json::array({"player"}));
    const OrderedJson& morgan = host.state()["participants"]["morgan"];
    CHECK(morgan["capabilities"].dump().find("\"dm\"") == std::string::npos);   // a claim seats no one
    CHECK(morgan["requestedDm"] == true);   // it asks, for the host to allow
    CHECK(host.deviceIdOf("morgan") == std::optional<std::string>("dev-dm"));
    CHECK(host.state()["participants"]["morgan"].dump().find("dev-dm") == std::string::npos);   // the device id is never shown
}

TEST_CASE("a room with no campaign DM device seats no one by device", "[session][decision2]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    SessionHost host(std::move(o));
    nlohmann::json m = {
        {"type", "hello"},   {"participantId", "p"}, {"token", nullptr}, {"nickname", "p"}, {"requestedCapabilities", nlohmann::json::array({"player"})},
        {"lastRevision", 0}, {"deviceId", "dev-dm"}};
    host.receive("c", m.dump());
    CHECK(host.state()["participants"]["p"]["capabilities"].dump().find("\"dm\"") == std::string::npos);
}

// Audit of 2026-12-07, finding 18: a room kept every log line, every device that ever said hello and every suggestion, and sent them all in each
// welcome, snapshot and save. The limits are the phone room's (hostLimits.ts, state.ts), so the two rooms and their co-hosts stay alike.
namespace {

struct LimitRoom {
    SessionHost host;
    std::map<std::string, int> sent;   // each participant numbers its own actions
    LimitRoom() : host(options()) { host.registerLocalHost("dm", "DM", {"dm"}); }
    static SessionHost::Options options() {
        SessionHost::Options o;
        o.sessionId = "s";
        return o;
    }
    std::string hello(const std::string& who) {
        std::string error;
        for (const auto& out : host.receive("c-" + who, nlohmann::json{{"type", "hello"},
                                                                       {"participantId", who},
                                                                       {"token", nullptr},
                                                                       {"nickname", who},
                                                                       {"requestedCapabilities", nlohmann::json::array({"player"})},
                                                                       {"lastRevision", 0}}
                                                            .dump())) {
            if (out.close) continue;
            const auto j = nlohmann::json::parse(out.frame);
            if (j.value("type", "") == "error") error = j.value("message", "");
        }
        return error;
    }
    nlohmann::json op(const std::string& who, nlohmann::json body) {
        const int seq = ++sent[who];
        nlohmann::json last;
        for (const auto& out : host.receive(
                 "c-" + who, nlohmann::json{{"type", "op"}, {"op", {{"opId", who + ":" + std::to_string(seq)}, {"seq", seq}, {"body", body}}}}.dump())) {
            if (out.close) continue;
            const auto j = nlohmann::json::parse(out.frame);
            if (j.value("type", "") == "result") last = j["result"];
        }
        return last;
    }
};

}   // namespace

TEST_CASE("a room keeps its last 500 log lines", "[session][live][limits]") {
    LimitRoom room;
    for (int i = 0; i < 520; ++i)
        room.host.localOp(
            "dm", OrderedJson{
                      {"kind", "dm.add_session_log"}, {"entryId", "l" + std::to_string(i)}, {"logKind", "custom_note"}, {"text", "line " + std::to_string(i)}});
    const auto& audit = room.host.state()["audit"];
    CHECK(audit.size() == 500);
    CHECK(audit.back()["text"].get<std::string>().find("line 519") != std::string::npos);   // the newest stay
}

TEST_CASE("a room remembers 32 devices: one that only said hello and left makes room, one that played does not", "[session][live][limits]") {
    LimitRoom room;
    // the DM's own seat is one; 31 more say hello and leave without doing anything
    for (int i = 0; i < 31; ++i) {
        const std::string who = "idle" + std::to_string(i);
        REQUIRE(room.hello(who).empty());
        room.host.closed("c-" + who);
    }
    REQUIRE(room.host.state()["participants"].size() == 32);
    CHECK(room.hello("newcomer").empty());   // in, in the place of the earliest idle one
    CHECK(room.host.state()["participants"].size() == 32);
    CHECK_FALSE(room.host.state()["participants"].contains("idle0"));
    CHECK(room.host.state()["participants"].contains("newcomer"));

    // every remembered device has played (reported a character): a new one is turned away, a known one still comes back
    LimitRoom full;
    for (int i = 0; i < 31; ++i) {
        const std::string who = "p" + std::to_string(i);
        REQUIRE(full.hello(who).empty());
        REQUIRE(full.op(who, {{"kind", "player.report_character"},
                              {"characterId", "ch-" + who},
                              {"revision", 1},
                              {"summary", {{"name", who}, {"hp", 10}, {"maxHp", 10}, {"ac", 12}}}})["status"] == "applied");
        full.host.closed("c-" + who);
    }
    const std::string refused = full.hello("stranger");
    CHECK(refused.find("as many devices as it can hold") != std::string::npos);
    CHECK_FALSE(full.host.state()["participants"].contains("stranger"));
}

TEST_CASE("a player has at most 20 rule suggestions waiting for the DM", "[session][live][limits]") {
    LimitRoom room;
    REQUIRE(room.hello("p").empty());
    auto suggest = [&](int i) {
        return room.op(
            "p", {{"kind", "player.suggest_rule"}, {"suggestionId", "s" + std::to_string(i)}, {"rule", "Flanking"}, {"proposedValue", "on"}, {"note", ""}});
    };
    for (int i = 0; i < 20; ++i) REQUIRE(suggest(i)["status"] == "applied");
    const nlohmann::json more = suggest(20);
    CHECK(more["status"] == "rejected");
    CHECK(more["reason"] == "too-many-suggestions");
    room.host.localOp("dm", OrderedJson{{"kind", "dm.resolve_rule_suggestion"}, {"suggestionId", "s0"}, {"decision", "reject"}});
    CHECK(suggest(21)["status"] == "applied");   // one answered: room for one more
    // a suggestion's words are held to the room's text limits
    CHECK(room.op(
              "p",
              {{"kind", "player.suggest_rule"}, {"suggestionId", "big"}, {"rule", std::string(3000, 'x')}, {"proposedValue", "on"}, {"note", ""}})["reason"] ==
          "malformed");
}
