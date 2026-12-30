// A phone app and this app at one table (LIVE-INTEROP-001, LIVE-068). The phone app's own session client (src/session/peer.ts, its reducers and framing, unchanged and only
// read) runs in Node against a room this app holds, over a real socket. SESSION-001 shows the two hosts answer a script the same way; this shows the two clients and hosts
// work together: the phone follows this room's events with its own reducers and ends up holding what this room holds for it, the room refuses what a player may not do,
// and what is hidden from the table never reaches the phone.
//
// It needs the phone app's checkout (GRIMOIRE_PHONE_REPO, default: Grimoire two folders above this repository) with its node_modules, and Node. Without them the cases are skipped, and say so.
#include "ui/CharacterViewModel.h"
#include "ui/SessionClientService.h"
#include "ui/tests/TestRoom.h"

#include <QSettings>
#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QStandardPaths>
#include <QTcpServer>

#include <functional>
#include <memory>
#include <vector>

using namespace grimoire;

namespace {

bool pump(const std::function<bool()>& ready, int ms = 20000) {
    QElapsedTimer timer;
    timer.start();
    while (!ready()) {
        if (timer.elapsed() > ms) return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return true;
}

const std::string kMarker = "Vexmoor-the-Pale-0xA1";

struct PhoneApp {
    QString repo;
    QString node;
    QString cli;
    QString script;
    // empty when the phone app can be run here; otherwise why not
    std::string unavailable;

    PhoneApp() {
        const QByteArray fromEnv = qgetenv("GRIMOIRE_PHONE_REPO");
        const QString here = QFileInfo(QString::fromUtf8(__FILE__)).absolutePath();   // ui/tests
        repo = fromEnv.isEmpty() ? QDir::cleanPath(here + QStringLiteral("/../../../../Grimoire")) : QString::fromLocal8Bit(fromEnv);
        node = QStandardPaths::findExecutable(QStringLiteral("node"));
        cli = QDir(repo).filePath(QStringLiteral("node_modules/tsx/dist/cli.mjs"));
        script = QDir::cleanPath(here + QStringLiteral("/../../tools/interop/phone_peers.ts"));
        if (node.isEmpty()) unavailable = "Node is not installed";
        else if (!QFileInfo::exists(cli))
            unavailable = "the phone app's checkout (or its node_modules) is not at " + repo.toStdString() + "; set GRIMOIRE_PHONE_REPO";
        else if (!QFileInfo::exists(script)) unavailable = "tools/interop/phone_peers.ts is missing";
    }
};

// one run of the phone's client, with its lines read as they come
struct PhoneRun {
    QProcess process;
    QByteArray buffer;
    std::vector<nlohmann::json> events;
    std::string stderrText;

    bool start(const PhoneApp& app, const nlohmann::json& config, const char* scriptName = "phone_peers.ts") {
        QObject::connect(&process, &QProcess::readyReadStandardOutput, [this] {
            buffer += process.readAllStandardOutput();
            int newline;
            while ((newline = buffer.indexOf('\n')) >= 0) {
                const QByteArray line = buffer.left(newline).trimmed();
                buffer.remove(0, newline + 1);
                const auto parsed = nlohmann::json::parse(line.toStdString(), nullptr, false);
                if (parsed.is_object()) events.push_back(parsed);
            }
        });
        QObject::connect(&process, &QProcess::readyReadStandardError, [this] { stderrText += process.readAllStandardError().toStdString(); });
        process.setWorkingDirectory(app.repo);
        process.start(app.node, {app.cli, QFileInfo(app.script).absolutePath() + "/" + QString::fromLatin1(scriptName), QString::fromStdString(config.dump())});
        return process.waitForStarted(10000);
    }
    // the first event of this name not yet taken
    bool waitFor(const std::string& name, nlohmann::json& into, int ms = 30000) {
        size_t from = taken_;
        const bool found = pump(
            [&] {
                for (size_t i = from; i < events.size(); ++i) {
                    if (events[i].value("event", "") == name || events[i].value("event", "") == "error") {
                        from = i;
                        return true;
                    }
                }
                return false;
            },
            ms);
        if (!found) return false;
        into = events[from];
        taken_ = from + 1;
        return into.value("event", "") == name;
    }
    // tells the phone it may leave, and waits until it has and the room has seen its sockets close: a room torn down with a connection still open would be called back by it
    void finish() {
        go("done");
        pump([this] { return process.state() == QProcess::NotRunning; }, 10000);
        for (int i = 0; i < 40; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    void go(const std::string& what) { process.write(QByteArray::fromStdString(nlohmann::json{{"go", what}}.dump() + "\n")); }
    ~PhoneRun() {
        if (process.state() != QProcess::NotRunning) {
            process.kill();
            process.waitForFinished(3000);
        }
    }

private:
    size_t taken_ = 0;
};

nlohmann::json plain(const OrderedJson& j) { return nlohmann::json::parse(j.dump()); }   // key order does not matter to the comparison

std::string allFrames(const nlohmann::json& received) {
    std::string out;
    for (const auto& f : received) out += f.get<std::string>() + "\n";
    return out;
}

SessionHost::Options roomOptions(const std::string& policy) {
    SessionHost::Options o;
    o.sessionId = "interop";
    o.dmPolicy = SessionHost::dmPolicyNamed(policy).value();
    o.newToken = [n = std::make_shared<int>(0)]() { return "tok" + std::to_string(++*n); };
    return o;
}

const nlohmann::json kHidden = {{"name", false}, {"hpState", false}, {"exactHp", false}, {"ac", false}, {"conditions", false}};

nlohmann::json config(const PhoneApp& app, int port, const char* scenario) {
    return {{"repo", app.repo.toStdString()}, {"host", "127.0.0.1"}, {"port", port}, {"scenario", scenario}, {"marker", kMarker}};
}

// a phone player in a room this app hosts and its own DM runs; `reconnect`: the phone's reply is made while its connection is down
void aPhonePlayerAtANativeTable(bool reconnect) {
    PhoneApp app;
    if (!app.unavailable.empty()) SKIP("the phone app cannot be run here: " << app.unavailable);
    TestRoom room(roomOptions("manual"));
    room.host().registerLocalHost("dm", "DM", {"dm"});
    PhoneRun phone;
    REQUIRE(phone.start(app, config(app, room.port(), reconnect ? "reconnect" : "player")));
    nlohmann::json e;
    REQUIRE(phone.waitFor("joined", e));
    CHECK(e["capabilities"] == nlohmann::json::array({"player"}));   // asked for the player seat and was given it, and nothing more

    auto dm = [&](const nlohmann::json& body) { room.runDmOp(OrderedJson::parse(body.dump())); };
    dm({{"kind", "dm.activate_encounter"},
        {"encounter",
         {{"id", "e"},
          {"name", "The vault"},
          {"combatants", nlohmann::json::array({{{"id", "c1"},
                                                 {"name", "Goblin"},
                                                 {"hpState", "healthy"},
                                                 {"ac", 12},
                                                 {"visibility", {{"name", true}, {"hpState", true}, {"exactHp", false}, {"ac", false}, {"conditions", true}}}},
                                                {{"id", "c2"}, {"name", kMarker}, {"hpState", "healthy"}, {"ac", 17}, {"visibility", kHidden}}})}}}});
    dm({{"kind", "dm.set_combatant_exact_hp"}, {"encounterId", "e"}, {"combatantId", "c2"}, {"current", 47213}, {"max", 99999}});
    dm({{"kind", "dm.set_turn_order"}, {"encounterId", "e"}, {"order", nlohmann::json::array({"c1", "c2", "ph-alice"})}});
    dm({{"kind", "dm.apply_effect"},
        {"targets", nlohmann::json::array({"ph-alice"})},
        {"effect",
         {{"id", "fx1"},
          {"name", nullptr},
          {"description", nullptr},
          {"source", nullptr},
          {"visibility", "secret"},
          {"components", nlohmann::json::array({{{"stat", "ac"}, {"operation", "add"}, {"value", -2}}})},
          {"duration", {{"unit", "manual"}}}}}});
    dm({{"kind", "dm.request_change"},
        {"requestId", "rq1"},
        {"targetId", "ph-alice"},
        {"baseRevision", 1},
        {"label", "Poison"},
        {"changes", nlohmann::json::array({{{"kind", "hp"}, {"delta", -3}}})}});
    phone.go("dm has acted");

    REQUIRE(phone.waitFor("asked", e));
    CHECK(e["label"] == "Poison");
    CHECK(e["changes"][0]["delta"] == -3);
    REQUIRE(phone.waitFor("refused", e));
    // the room refuses what a player may not do, in the words the phone app's own host uses
    CHECK(e["dm"]["status"] == "forbidden");
    CHECK(e["dm"]["reason"] == "requires-capability:dm");
    CHECK(e["host"]["status"] == "forbidden");
    CHECK(e["host"]["reason"] == "requires-capability:host");

    dm({{"kind", "dm.set_combatant_hp"}, {"encounterId", "e"}, {"combatantId", "c2"}, {"hpState", "bloodied"}});
    dm({{"kind", "dm.set_combatant_hp"}, {"encounterId", "e"}, {"combatantId", "c1"}, {"hpState", "bloodied"}});
    dm({{"kind", "dm.next_turn"}, {"encounterId", "e"}});
    phone.go("more");
    REQUIRE(phone.waitFor("final", e));
    INFO("phone stderr: " << phone.stderrText);
    const nlohmann::json alice = e["alice"];

    CHECK(alice["status"] == "connected");
    CHECK(alice["pending"] == 0);
    CHECK(alice["hp"] == 17);   // the change the DM asked for was made, once
    CHECK(alice["applied"] == nlohmann::json::array({"rq1"}));
    int applied = 0;
    for (const auto& r : alice["results"])
        if (r.value("status", "") == "applied") ++applied;
    CHECK(applied >= 2);   // the reply and the suggestion
    // the room holds what the phone app says happened
    const nlohmann::json host = plain(room.host().projectState("dm"));
    CHECK(host.at("requests").at("rq1").at("status") == "ACCEPTED");
    CHECK(host.at("ruleSuggestions").size() == 1);
    // what is hidden from the table never reached the phone, on the wire or in what it holds
    CHECK(allFrames(alice["received"]).find(kMarker) == std::string::npos);
    CHECK(allFrames(alice["received"]).find("47213") == std::string::npos);
    CHECK(allFrames(alice["received"]).find("Unknown Creature") != std::string::npos);
    CHECK(alice["view"].dump().find(kMarker) == std::string::npos);
    // and after the phone's own reducers have followed every event, it holds what the room holds for it
    const nlohmann::json mine = plain(room.host().projectState("ph-alice"));
    INFO("differences: " << nlohmann::json::diff(mine, alice["view"]).dump(1).substr(0, 4000));
    CHECK(alice["view"] == mine);
    CHECK(alice["revision"] == mine["revision"]);
    phone.finish();
}

}   // namespace

TEST_CASE("a phone app's player at a table this app hosts follows it, is refused what players may not do, and is told nothing hidden",
          "[ui][session][interop][req-LIVE-INTEROP-001]") {
    aPhonePlayerAtANativeTable(false);
}

TEST_CASE("a phone app's player whose connection goes while it answers is applied once and ends holding what the room holds",
          "[ui][session][interop][req-LIVE-INTEROP-001]") {
    aPhonePlayerAtANativeTable(true);
}

TEST_CASE("a phone app's DM runs a table this app hosts, and a phone app's player at it is told only what the room allows",
          "[ui][session][interop][req-LIVE-INTEROP-001]") {
    PhoneApp app;
    if (!app.unavailable.empty()) SKIP("the phone app cannot be run here: " << app.unavailable);
    TestRoom room(roomOptions("auto-first"));
    room.host().registerLocalHost("host", "Table", {});   // this computer only hosts
    PhoneRun phone;
    REQUIRE(phone.start(app, config(app, room.port(), "dm-and-player")));
    nlohmann::json e;
    REQUIRE(phone.waitFor("final", e, 60000));
    INFO("phone stderr: " << phone.stderrText);
    const nlohmann::json dm = e["dm"];
    const nlohmann::json bob = e["bob"];

    CHECK(dm["capabilities"].dump().find("dm") != std::string::npos);
    CHECK(bob["capabilities"] == nlohmann::json::array({"player"}));
    CHECK(dm["pending"] == 0);
    // the room took the phone DM's actions
    const nlohmann::json held = plain(room.host().projectState("ph-dm"));
    REQUIRE(held["encounters"].contains("e"));
    CHECK(held["encounters"]["e"]["combatants"].size() == 2);
    CHECK(held["requests"].size() == 1);
    CHECK(held["requests"].begin().value()["status"] == "ACCEPTED");
    CHECK(bob["hp"] == 17);
    // the player at that table is told nothing of the hidden monster, on the wire or in what it holds
    CHECK(allFrames(bob["received"]).find(kMarker) == std::string::npos);
    CHECK(allFrames(bob["received"]).find("47213") == std::string::npos);
    CHECK(allFrames(bob["received"]).find("Unknown Creature") != std::string::npos);
    // while the DM sees it
    CHECK(allFrames(dm["received"]).find(kMarker) != std::string::npos);
    // each phone ends up holding what the room holds for it
    for (const char* who : {"dm", "bob"}) {
        const std::string pid = std::string(who) == "dm" ? "ph-dm" : "ph-bob";
        const nlohmann::json mine = plain(room.host().projectState(pid));
        INFO(who << " differences: " << nlohmann::json::diff(mine, e[who]["view"]).dump(1).substr(0, 4000));
        CHECK(e[who]["view"] == mine);
    }
    phone.finish();
}

// the other way: this app's client joins a table the phone app's own host runs, with the phone's DM at it
TEST_CASE("this app's player joins a table the phone app hosts, follows it, answers its DM, and is told nothing hidden",
          "[ui][session][interop][req-LIVE-INTEROP-001]") {
    PhoneApp app;
    if (!app.unavailable.empty()) SKIP("the phone app cannot be run here: " << app.unavailable);
    int port = 0;
    {
        QTcpServer probe;   // a free port for the phone's host to take
        REQUIRE(probe.listen(QHostAddress::LocalHost, 0));
        port = probe.serverPort();
    }
    // a key this app remembers from an earlier case's sealed room on the same port would make it refuse the phone's plain room as "used to be
    // protected and is not now" (the cause of this case failing in the full suite and passing alone, found 2026-11-20); as TestRoom does
    QSettings().remove(QStringLiteral("session/roomKey/127.0.0.1:%1").arg(port));
    PhoneRun phone;
    REQUIRE(phone.start(app, config(app, port, "phone-host"), "phone_host.ts"));
    nlohmann::json e;
    REQUIRE(phone.waitFor("listening", e));

    auto& client = SessionClientService::instance();
    struct Leave {   // however this case ends: the client leaves before the room it joined is gone
        ~Leave() { SessionClientService::instance().disconnectFromRoom(); }
    } leave;
    client.connectToRoom(QStringLiteral("127.0.0.1"), port, QStringLiteral("Pat"), QStringLiteral("char1"));
    const bool joined = pump([&] { return client.connected(); });
    // backlog "the phone-hosted room interop case fails in the full suite": what the client saw, when it did not get in
    INFO("status: " << client.status().toStdString() << " | error: " << client.error().toStdString());
    REQUIRE(joined);
    CharacterViewModel character;
    character.openFile(QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/room-report.json")));
    REQUIRE(character.loaded());
    client.reportCharacter(character.play()->roomReport());
    REQUIRE(phone.waitFor("joined", e));

    // act as a player would, as things arrive, until the phone's DM has seen it all
    bool suggested = false, personaSet = false;
    const bool done = pump(
        [&] {
            for (const auto& r : client.pendingRequests()) client.respond(r.toMap().value("id").toString(), QStringLiteral("accept"), true);
            for (const auto& r : client.pendingRewards()) client.respondReward(r.toMap().value("id").toString(), QStringLiteral("accept"));
            if (!suggested) {
                client.suggestRule(QStringLiteral("Flanking"), QStringLiteral("on"), QStringLiteral("from the native app"));
                suggested = true;
            }
            if (!personaSet) {
                client.setPersona(true, QStringLiteral("Cover Identity"), 99, 99, 20);
                personaSet = true;
            }
            for (const auto& ev : phone.events)
                if (ev.value("event", "") == "final" || ev.value("event", "") == "error") return true;
            return false;
        },
        60000);
    REQUIRE(done);
    REQUIRE(phone.waitFor("final", e));
    INFO("phone stderr: " << phone.stderrText);
    const nlohmann::json held = e["state"];

    // the phone's host holds what this app did, in its own terms
    CHECK(held["requests"][e["requestId"].get<std::string>()]["status"] == "ACCEPTED");
    CHECK(held["rewards"][e["rewardId"].get<std::string>()]["status"] == "ACCEPTED");
    CHECK(held["ruleSuggestions"][e["suggestionId"].get<std::string>()]["status"] == "ACCEPTED");
    CHECK(held["ruleSuggestions"].begin().value()["note"] == "from the native app");
    bool persona = false;
    for (const auto& c : held["characters"]) persona = persona || c.value("persona", nlohmann::json::object()).value("enabled", false);
    CHECK(persona);
    CHECK(held["characters"].begin().value()["vitals"]["passives"]["perception"].is_number());   // the phone's DM can run a hidden check on this player
    CHECK(held["characters"].begin().value()["vitals"]["defenses"]["vulnerabilities"] == nlohmann::json::array({"thunder"}));
    CHECK(held["participants"].size() == 2);
    // and this app follows the phone's host with its own reducers
    REQUIRE(pump([&] { return !client.activeEncounter().isEmpty() && !client.sessionLog().isEmpty(); }));
    const auto combatants = client.activeEncounter().value("combatants").toList();
    REQUIRE(combatants.size() == 2);
    CHECK(combatants[0].toMap().value("name").toString() == QStringLiteral("Goblin"));
    CHECK(combatants[1].toMap().value("name").toString() == QStringLiteral("Unknown Creature"));   // the table is not told what the DM hid
    CHECK(QJsonDocument::fromVariant(client.activeEncounter()).toJson().contains(QByteArray::fromStdString(kMarker)) == false);
    CHECK(QJsonDocument::fromVariant(client.sessionLog()).toJson().contains("the vault is quiet"));
    CHECK(client.resolvedRequests().size() == 1);
    CHECK(client.resolvedRequests()[0].toMap().value("status").toString() == QStringLiteral("ACCEPTED"));
    CHECK(pump([&] { return client.pendingActions() == 0; }));   // the room's acknowledgements arrive a moment after its state

    client.disconnectFromRoom();
    REQUIRE(pump([&] { return !client.connected(); }));
    phone.finish();
}
