// Joining a room over a real loopback socket (G21): SessionClientService driven against a small test-local host
// harness, not ui/SessionService itself -- that always binds the one fixed production port (7743), so reusing it
// here would risk a real conflict with an actual running room. The protocol state machine itself is already
// covered without any sockets at all in tests/test_session_peer.cpp; this is the one check that the Qt networking
// wrapper (socket open/read/write/reconnect) actually talks real TCP correctly end to end.
#include "ui/CharacterViewModel.h"
#include "ui/SessionClientService.h"
#include "ui/tests/TestRoom.h"
#include "core/ruleset/dnd5e/live/SessionHost.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHash>
#include <QHostAddress>
#include <QJSEngine>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QVariantMap>

#include <functional>
#include <memory>

using namespace grimoire;

namespace {

QVariantMap stats(int value = 12) {
    QVariantMap s;
    for (const char* a : {"str", "dex", "con", "int", "wis", "cha"}) s.insert(QString::fromLatin1(a), value);
    return s;
}

// a minimal spec for createNew(), duplicated from test_character_vm.cpp's own helper of the same shape -- this
// test's only need for a character is something real to apply a request's changes to
QVariantMap characterSpec() {
    QVariantMap v;
    v.insert("name", "Test Fighter");
    v.insert("rulesetId", "dnd5e-2014");
    v.insert("classId", "fighter");
    v.insert("raceId", "human");
    v.insert("backgroundId", "acolyte");
    v.insert("level", 1);
    v.insert("stats", stats());
    return v;
}

bool waitUntil(const std::function<bool()>& condition, int timeoutMs = 3000) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > timeoutMs) return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return true;
}

} // namespace

TEST_CASE("a real join over a loopback socket sees the room, the active encounter, and a live update", "[ui][session][req-G21]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    auto tokens = std::make_shared<int>(0);
    o.newToken = [tokens] { return "tok" + std::to_string(++*tokens); };
    TestRoom room(std::move(o));
    room.host().registerLocalHost("dm", "DM", {"dm"});
    room.runDmOp(
        OrderedJson{{"kind", "dm.activate_encounter"},
                    {"encounter", OrderedJson{{"id", "e1"},
                                              {"name", "Ambush"},
                                              {"combatants", OrderedJson::array({OrderedJson{{"id", "c1"}, {"name", "Goblin"}, {"hpState", "healthy"}}})}}}});

    auto& client = SessionClientService::instance();
    // disconnect the client before `room` (its socket's peer) is torn down, however this test case ends --
    // declared after `room` so it destructs first (reverse declaration order)
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), room.port(), QStringLiteral("Pat"));
    REQUIRE(waitUntil([&] { return client.connected(); }));

    CHECK(client.participants().size() == 2);   // "dm" and this client itself
    const QVariantMap enc = client.activeEncounter();
    CHECK(enc.value("name").toString() == QStringLiteral("Ambush"));
    REQUIRE(enc.value("combatants").toList().size() == 1);
    CHECK(enc.value("combatants").toList()[0].toMap().value("name").toString() == QStringLiteral("Goblin"));

    room.runDmOp(OrderedJson{{"kind", "dm.set_combatant_hp"}, {"encounterId", "e1"}, {"combatantId", "c1"}, {"hpState", "bloodied"}});
    REQUIRE(waitUntil([&] {
        const auto combatants = client.activeEncounter().value("combatants").toList();
        return !combatants.isEmpty() && combatants[0].toMap().value("hpState").toString() == QStringLiteral("bloodied");
    }));

    client.disconnectFromRoom();
    REQUIRE(waitUntil([&] { return !client.connected(); }));
    // let every deleteLater()'d socket on both ends actually get destroyed while `room` is still alive, rather than
    // racing that cleanup against TestRoom's own destruction below
    for (int i = 0; i < 20; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

TEST_CASE("attaching a character and accepting a DM's change request actually updates that character's sheet", "[ui][session][req-G21]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    auto tokens = std::make_shared<int>(0);
    o.newToken = [tokens] { return "tok" + std::to_string(++*tokens); };
    TestRoom room(std::move(o));
    room.host().registerLocalHost("dm", "DM", {"dm"});

    CharacterViewModel character;
    REQUIRE(character.creation()->createNew(characterSpec()).isEmpty());
    const int hpBefore = character.hp();
    REQUIRE(hpBefore > 5);   // so a -5 request is a real, visible change, not clamped away

    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), room.port(), QStringLiteral("Pat"), QStringLiteral("char1"));
    REQUIRE(waitUntil([&] { return client.connected(); }));

    QString myId;
    for (const auto& p : client.participants()) {
        if (p.toMap().value("self").toBool()) myId = p.toMap().value("id").toString();
    }
    REQUIRE_FALSE(myId.isEmpty());

    room.runDmOp(OrderedJson{{"kind", "dm.request_change"},
                             {"requestId", "req1"},
                             {"targetId", myId.toStdString()},
                             {"baseRevision", 0},
                             {"label", "Take damage"},
                             {"changes", OrderedJson::array({OrderedJson{{"kind", "hp"}, {"delta", -5}}})}});
    REQUIRE(waitUntil([&] { return client.pendingRequests().size() == 1; }));
    CHECK(client.pendingRequests()[0].toMap().value("label").toString() == QStringLiteral("Take damage"));

    client.respond(QStringLiteral("req1"), QStringLiteral("accept"));
    QVariantList accepted;
    REQUIRE(waitUntil([&] {
        const auto taken = client.takeAcceptedRequests();
        if (taken.isEmpty()) return false;
        accepted = taken;
        return true;
    }));
    REQUIRE(accepted.size() == 1);
    CHECK(accepted[0].toMap().value("requestId").toString() == QStringLiteral("req1"));
    CHECK(client.pendingRequests().isEmpty());   // resolved, no longer pending

    // a repeated drain hands out nothing more -- it was already taken once
    CHECK(client.takeAcceptedRequests().isEmpty());

    const QVariantMap applied = character.play()->applyRequestedChanges(accepted[0].toMap().value("changes").toList());
    CHECK(applied.value("ok").toBool());
    CHECK(character.hp() == hpBefore - 5);

    // same teardown-ordering fix as the test above: disconnect and let deleteLater()'d sockets on both ends
    // actually get destroyed while `room` is still alive, rather than racing that cleanup against its destruction
    client.disconnectFromRoom();
    REQUIRE(waitUntil([&] { return !client.connected(); }));
    for (int i = 0; i < 20; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

TEST_CASE("persona, Modify, rewards and rule suggestions all round-trip over a real loopback socket (G21 part 2b)", "[ui][session][req-G21]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    auto tokens = std::make_shared<int>(0);
    o.newToken = [tokens] { return "tok" + std::to_string(++*tokens); };
    TestRoom room(std::move(o));
    room.host().registerLocalHost("dm", "DM", {"dm"});

    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), room.port(), QStringLiteral("Pat"), QStringLiteral("char1"));
    REQUIRE(waitUntil([&] { return client.connected(); }));

    QString myId;
    for (const auto& p : client.participants()) {
        if (p.toMap().value("self").toBool()) myId = p.toMap().value("id").toString();
    }
    REQUIRE_FALSE(myId.isEmpty());

    // persona requires a character already reported at least once
    client.reportCharacter(QVariantMap{{"name", "Pat"}, {"hp", 10}, {"maxHp", 10}, {"ac", 15}});
    REQUIRE(waitUntil([&] { return room.host().state()["characters"].contains(myId.toStdString()); }));

    client.setPersona(true, QStringLiteral("Cover Identity"), 99, 99, 20);
    REQUIRE(waitUntil([&] { return client.persona().value("enabled").toBool(); }));
    CHECK(client.persona().value("name").toString() == QStringLiteral("Cover Identity"));
    CHECK(client.persona().value("hp").toInt() == 99);

    client.setPersona(false, QStringLiteral("Cover Identity"), 99, 99, 20);
    REQUIRE(waitUntil([&] { return !client.persona().value("enabled").toBool(); }));

    client.suggestRule(QStringLiteral("Flanking"), QStringLiteral("Grant advantage"), QStringLiteral("seems fun"));
    REQUIRE(waitUntil([&] { return client.mySuggestions().size() == 1; }));
    CHECK(client.mySuggestions()[0].toMap().value("rule").toString() == QStringLiteral("Flanking"));
    CHECK(client.mySuggestions()[0].toMap().value("status").toString() == QStringLiteral("PENDING"));
    const QString suggestionId = client.mySuggestions()[0].toMap().value("id").toString();
    room.runDmOp(OrderedJson{{"kind", "dm.resolve_rule_suggestion"}, {"suggestionId", suggestionId.toStdString()}, {"decision", "accept"}});
    REQUIRE(waitUntil([&] { return client.mySuggestions()[0].toMap().value("status").toString() == QStringLiteral("ACCEPTED"); }));

    room.runDmOp(OrderedJson{
        {"kind", "dm.grant_reward"}, {"rewardId", "rwd1"}, {"targetId", myId.toStdString()}, {"rewardKind", "campaign_boon"}, {"label", "A Favor"}});
    REQUIRE(waitUntil([&] { return client.pendingRewards().size() == 1; }));
    CHECK(client.pendingRewards()[0].toMap().value("label").toString() == QStringLiteral("A Favor"));
    client.respondReward(QStringLiteral("rwd1"), QStringLiteral("accept"));
    REQUIRE(waitUntil([&] { return client.pendingRewards().isEmpty() && client.resolvedRewards().size() == 1; }));
    CHECK(client.resolvedRewards()[0].toMap().value("status").toString() == QStringLiteral("ACCEPTED"));

    room.runDmOp(OrderedJson{{"kind", "dm.request_change"},
                             {"requestId", "req1"},
                             {"targetId", myId.toStdString()},
                             {"baseRevision", 0},
                             {"label", "Take damage"},
                             {"changes", OrderedJson::array({OrderedJson{{"kind", "hp"}, {"delta", -5}}})}});
    REQUIRE(waitUntil([&] { return client.pendingRequests().size() == 1; }));
    QVariantList modified;
    modified << QVariantMap{{"kind", "hp"}, {"delta", -2}};
    // acknowledgeStale: the earlier reportCharacter() call (for the persona precondition above) already bumped
    // this client's own tracked revision past this request's baseRevision=0 -- staleness itself is covered by
    // the dedicated core-level test, not re-tested here
    client.respondModify(QStringLiteral("req1"), modified, true);
    REQUIRE(waitUntil([&] { return client.pendingRequests().isEmpty() && client.resolvedRequests().size() == 1; }));
    CHECK(client.resolvedRequests()[0].toMap().value("status").toString() == QStringLiteral("MODIFIED"));
    const auto finalApplied = client.resolvedRequests()[0].toMap().value("finalApplied").toList();
    REQUIRE(finalApplied.size() == 1);
    CHECK(finalApplied[0].toMap().value("delta").toInt() == -2);

    client.disconnectFromRoom();
    REQUIRE(waitUntil([&] { return !client.connected(); }));
    for (int i = 0; i < 20; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

// ── what a stranger who connects can and cannot do: a room that sends too much ──────────────────────────────────────────────

TEST_CASE("a client leaves a room that sends a frame that never ends", "[ui][session][security]") {
    QTcpServer hostile;
    REQUIRE(hostile.listen(QHostAddress::LocalHost, 0));
    QObject::connect(&hostile, &QTcpServer::newConnection, [&] {
        QTcpSocket* socket = hostile.nextPendingConnection();
        const QByteArray chunk(1024 * 1024, 'x');
        for (size_t sent = 0; sent <= kMaxFrameBytes + chunk.size() && socket->state() == QAbstractSocket::ConnectedState; sent += chunk.size()) {
            socket->write(chunk);
            socket->waitForBytesWritten(1000);
        }
    });
    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), hostile.serverPort(), QStringLiteral("Pat"));
    CHECK(waitUntil([&] { return client.error().contains(QStringLiteral("more data")); }, 8000));
}

// ── LIVE-HOTSPOT-001: what a player types to join is the room code, as on the phone app ──────────────────────────────────────────

TEST_CASE("a player joins with the room code, with an address and port, and a mistyped code is refused without a connection",
          "[ui][session][req-LIVE-HOTSPOT-001]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    auto tokens = std::make_shared<int>(0);
    o.newToken = [tokens] { return "tok" + std::to_string(++*tokens); };
    TestRoom room(std::move(o));
    room.host().registerLocalHost("dm", "DM", {"dm"});

    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    const auto leave = [&] {
        client.disconnectFromRoom();
        REQUIRE(waitUntil([&] { return !client.connected(); }));
        for (int i = 0; i < 20; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    };

    // the code of the host's address, spoken in two halves with a lower-case letter, is all that is typed
    std::string spoken = encodeRoomCode("127.0.0.1");
    spoken.insert(3, " ");
    spoken[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(spoken[0])));
    client.connectToRoom(QString::fromStdString(spoken), room.port(), QStringLiteral("Pat"));
    REQUIRE(waitUntil([&] { return client.connected(); }));
    CHECK(client.error().isEmpty());
    CHECK(client.roomReads(QStringLiteral("peek_result"), 2));   // the room said which packet formats it reads (LIVE-SEC-001)
    leave();

    // an address with its own port after the colon wins over the port field
    client.connectToRoom(QStringLiteral("127.0.0.1:%1").arg(room.port()), 1, QStringLiteral("Pat"));
    REQUIRE(waitUntil([&] { return client.connected(); }));
    leave();

    // a code with a letter that never occurs in one: said so, and no socket was opened
    client.connectToRoom(QStringLiteral("ABCDE0I"), room.port(), QStringLiteral("Pat"));
    CHECK_FALSE(client.connected());
    CHECK(client.error().contains(QStringLiteral("room code")));
    client.connectToRoom(QString(), room.port(), QStringLiteral("Pat"));
    CHECK_FALSE(client.error().isEmpty());
    CHECK_FALSE(client.connected());
}

// ── LIVE-SEC-003: a join over a real socket is sealed, the room's key is remembered with nothing asked, and a different key stops the join until the person trusts it ──

TEST_CASE("a join over a real socket is sealed and the room's key is remembered, and a room whose key is not the remembered one is refused until trusted",
          "[ui][session][sealed][req-LIVE-SEC-003]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    auto tokens = std::make_shared<int>(0);
    o.newToken = [tokens] { return "tok" + std::to_string(++*tokens); };
    TestRoom room(std::move(o));
    room.host().registerLocalHost("dm", "DM", {"dm"});

    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    const QString address = QStringLiteral("127.0.0.1");
    const QString keyName = QStringLiteral("session/roomKey/%1:%2").arg(address).arg(room.port());
    QSettings().remove(keyName);

    // the first join: sealed, nothing asked, and the room's key kept
    client.connectToRoom(address, room.port(), QStringLiteral("Quillfeather the Patient"));
    REQUIRE(waitUntil([&] { return client.connected(); }));
    CHECK(client.protectedConnection());
    CHECK(client.error().isEmpty());
    CHECK(QSettings().value(keyName).toString().toStdString() == room.host().roomPublicKey());
    client.disconnectFromRoom();
    REQUIRE(waitUntil([&] { return !client.connected(); }));
    for (int i = 0; i < 20; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);

    // the next join is the same room: the remembered key matches and it goes through
    client.connectToRoom(address, room.port(), QStringLiteral("Quillfeather the Patient"));
    REQUIRE(waitUntil([&] { return client.connected(); }));
    client.disconnectFromRoom();
    REQUIRE(waitUntil([&] { return !client.connected(); }));
    for (int i = 0; i < 20; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);

    // a remembered key that is not this room's: refused, with the reason, and not retried behind the person's back
    QSettings().setValue(keyName, QStringLiteral("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA="));
    client.connectToRoom(address, room.port(), QStringLiteral("Quillfeather the Patient"));
    REQUIRE(waitUntil([&] { return client.roomKeyChanged(); }));
    CHECK_FALSE(client.connected());
    CHECK(client.status().contains(QStringLiteral("key has changed")));
    const QString said = client.error();
    for (int i = 0; i < 30; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);   // longer than the first retry delay
    CHECK_FALSE(client.connected());
    CHECK(client.error() == said);

    // the person decides to trust the new key: the join goes through and the new key is the one remembered
    client.trustNewRoomKey();
    REQUIRE(waitUntil([&] { return client.connected(); }));
    CHECK(client.protectedConnection());
    CHECK_FALSE(client.roomKeyChanged());
    CHECK(QSettings().value(keyName).toString().toStdString() == room.host().roomPublicKey());

    client.disconnectFromRoom();
    REQUIRE(waitUntil([&] { return !client.connected(); }));
    for (int i = 0; i < 20; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    QSettings().remove(keyName);
}

TEST_CASE("a room that needs a packet this app cannot read says which, in the window's status, and the app does not keep trying",
          "[ui][session][packets][req-LIVE-SEC-001]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.minPacketFormats = {{"event", 9}};   // a format this app does not read
    TestRoom room(std::move(o));
    room.host().registerLocalHost("dm", "DM", {"dm"});
    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), room.port(), QStringLiteral("Quillfeather"));
    const bool refused = waitUntil([&] { return client.status().contains(QStringLiteral("\"event\" packets")); });
    INFO("status: " << client.status().toStdString() << " | error: " << client.error().toStdString());
    REQUIRE(refused);
    CHECK(client.status().contains(QStringLiteral("Update the app")));
    CHECK_FALSE(client.connected());
    // past the first two retries (1 s, 2 s): the refusal is still what it says, not the closed socket, and it never joined again (backlog 2/01)
    QElapsedTimer waited;
    waited.start();
    while (waited.elapsed() < 3500) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    INFO("later status: " << client.status().toStdString());
    CHECK(client.status().contains(QStringLiteral("\"event\" packets")));
    CHECK(room.connectionsMade() == 1);
    // stop the retries and let every socket on both ends be destroyed while the room is still alive, as the other tests do
    client.disconnectFromRoom();
    for (int i = 0; i < 40; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

TEST_CASE("the DM is told the character's whole state, not only its hit points and AC", "[ui][session][audit]") {
    SessionHost::Options o;
    o.sessionId = "s";
    TestRoom room(std::move(o));
    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), room.port(), QStringLiteral("Pat"), QStringLiteral("char1"));
    REQUIRE(waitUntil([&] { return client.connected(); }));

    CharacterViewModel vm;
    vm.openFile(QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/room-report.json")));
    REQUIRE(vm.loaded());
    QJSEngine page;   // the report goes through the page's JavaScript on its way
    client.reportCharacter(page.fromScriptValue<QVariantMap>(page.toScriptValue(vm.play()->roomReport())));
    REQUIRE(waitUntil([&] { return !room.host().state()["characters"].empty(); }));

    const OrderedJson told = room.host().state()["characters"].begin().value();
    CHECK(told["summary"]["name"] == vm.name().toStdString());
    CHECK(told["vitals"]["conditions"] == OrderedJson::array({"poisoned"}));
    CHECK(told["vitals"]["concentration"] == "bless");
    CHECK(told["vitals"]["tempHp"] == 4);
    CHECK(told["vitals"]["spellSlots"]["1"]["used"] == 2);
    CHECK(told["vitals"]["defenses"]["resistances"] == OrderedJson::array({"fire", "slashing"}));
    CHECK(told["vitals"]["passives"]["perception"].is_number());
}

// ── review findings: nothing leaves in the clear while the channel is settled, and the joiner may refuse a room that does not protect ──

TEST_CASE("actions taken while the room has not yet answered send nothing in the clear, only the secure_hello leaves",
          "[ui][session][sealed][req-LIVE-SEC-003]") {
    QTcpServer silent;   // a room that accepts and never answers
    REQUIRE(silent.listen(QHostAddress::LocalHost, 0));
    QByteArray heard;
    QTcpSocket* connection = nullptr;
    QObject::connect(&silent, &QTcpServer::newConnection, [&] {
        connection = silent.nextPendingConnection();
        QObject::connect(connection, &QTcpSocket::readyRead, [&] { heard += connection->readAll(); });
    });
    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), silent.serverPort(), QStringLiteral("Quillfeather the Patient"));
    REQUIRE(waitUntil([&] { return heard.contains('\n'); }));   // the secure_hello went out
    // the person does things now: each makes a packet, and none may leave
    client.suggestRule(QStringLiteral("a rule"), QStringLiteral("a value"), QStringLiteral("a note"));
    client.setPersona(true, QStringLiteral("Quillfeather"), 5, 10, 12);
    client.reportCharacter(QVariantMap{{"name", "Quillfeather"}});
    client.respond(QStringLiteral("request-1"), QStringLiteral("accept"));
    for (int i = 0; i < 30; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    const QList<QByteArray> lines = heard.split('\n');
    REQUIRE(lines.size() >= 2);
    CHECK(QJsonDocument::fromJson(lines.first()).object().value(QStringLiteral("type")).toString() == QStringLiteral("secure_hello"));
    CHECK_FALSE(heard.contains("Quillfeather"));   // neither the name in the hello nor in any action
    CHECK_FALSE(heard.contains("suggest_rule"));
    CHECK_FALSE(heard.contains("\"hello\""));
    CHECK(heard.count('\n') == 1);   // exactly one packet: the secure_hello
    CHECK(client.pendingActions() == 4);   // and the person's four actions are kept, to be sent once the room has welcomed the app, not lost
    client.disconnectFromRoom();
    for (int i = 0; i < 20; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

TEST_CASE("a joiner that only joins protected rooms refuses a room that does not protect, sending nothing of itself, and joins it when the choice is lifted",
          "[ui][session][sealed][req-LIVE-SEC-003]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.sealed = SessionHost::Sealing::Off;   // as the phone app's host is today
    TestRoom room(std::move(o));
    room.host().registerLocalHost("dm", "DM", {"dm"});
    auto& client = SessionClientService::instance();
    struct Restore {
        ~Restore() {
            SessionClientService::instance().setOnlyProtected(false);
            SessionClientService::instance().disconnectFromRoom();
        }
    } restore;
    const QString address = QStringLiteral("127.0.0.1");
    QSettings().remove(QStringLiteral("session/roomKey/%1:%2").arg(address).arg(room.port()));

    client.setOnlyProtected(true);
    client.connectToRoom(address, room.port(), QStringLiteral("Quillfeather the Patient"));
    REQUIRE(waitUntil([&] { return client.status().contains(QStringLiteral("only protected rooms")); }));
    CHECK_FALSE(client.connected());
    CHECK(room.host().participants().size() == 1);   // only the DM: no hello, no name and no token reached the room
    for (int i = 0; i < 30; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    CHECK_FALSE(client.connected());   // and it did not try again on its own
    client.disconnectFromRoom();
    for (int i = 0; i < 20; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);

    client.setOnlyProtected(false);
    client.connectToRoom(address, room.port(), QStringLiteral("Quillfeather the Patient"));
    REQUIRE(waitUntil([&] { return client.connected(); }));
    CHECK_FALSE(client.protectedConnection());
    client.disconnectFromRoom();
    REQUIRE(waitUntil([&] { return !client.connected(); }));
    for (int i = 0; i < 20; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

// ── LIVE-FAULT-001: the person's actions are never lost or taken for old ones, and the person is told what became of them ───────────────

TEST_CASE("after leaving a room and joining it again the person's new actions are applied, and a refusal is said in words",
          "[ui][session][faults][req-LIVE-FAULT-001]") {
    SessionHost::Options o;
    o.sessionId = "s-faults";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    TestRoom room(std::move(o));
    room.host().registerLocalHost("dm", "DM", {"dm"});
    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    const QString address = QStringLiteral("127.0.0.1");
    QSettings settings;
    const QString opsKey = QStringLiteral("session/ops/%1:%2/s-faults").arg(address).arg(room.port());
    settings.remove(opsKey);
    const auto leave = [&] {
        client.disconnectFromRoom();
        REQUIRE(waitUntil([&] { return !client.connected(); }));
        for (int i = 0; i < 20; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    };

    client.connectToRoom(address, room.port(), QStringLiteral("Quillfeather the Patient"));
    REQUIRE(waitUntil([&] { return client.connected(); }));
    client.suggestRule(QStringLiteral("first rule"), QStringLiteral("v"), QStringLiteral("n"));
    REQUIRE(waitUntil([&] { return room.host().state()["ruleSuggestions"].size() == 1 && client.pendingActions() == 0; }));
    CHECK(client.lastRefusal().isEmpty());
    // the number it had reached is kept for the next time (the app's own cohost.ready, said by itself on joining, takes a number too)
    CHECK(settings.value(opsKey).toInt() >= 1);
    leave();

    // the same person comes back, a new copy of the app in memory: the next action is the room's next, not its first again
    client.connectToRoom(address, room.port(), QStringLiteral("Quillfeather the Patient"));
    REQUIRE(waitUntil([&] { return client.connected(); }));
    client.suggestRule(QStringLiteral("second rule"), QStringLiteral("v"), QStringLiteral("n"));
    REQUIRE(waitUntil([&] { return room.host().state()["ruleSuggestions"].size() == 2 && client.pendingActions() == 0; }));
    CHECK(client.lastRefusal().isEmpty());   // not refused as the first, not taken for it

    // an action the room cannot take is told in words
    client.respond(QStringLiteral("no-such-request"), QStringLiteral("accept"));
    REQUIRE(waitUntil([&] { return !client.lastRefusal().isEmpty(); }));
    CHECK(client.lastRefusal().startsWith(QStringLiteral("The room did not take that")));
    leave();
    settings.remove(opsKey);
}

// backlog "one session test fails now and then and takes the suite down" (found 2026-11-16): a test that stopped early destroyed its room while a
// player was still connected, and the room's own sockets, destroyed after the room's maps, told the half-gone room they had closed: a crash that took
// every later case with it. A room destroyed with a player connected is now quiet.
TEST_CASE("a test room destroyed while a player is still connected does not bring the program down", "[ui][session][faults]") {
    QTcpSocket player;
    {
        SessionHost::Options o;
        o.sessionId = "s";
        TestRoom room(std::move(o));
        player.connectToHost(QHostAddress::LocalHost, static_cast<quint16>(room.port()));
        REQUIRE(player.waitForConnected(2000));
        for (int i = 0; i < 20; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);   // the room takes the connection
    }   // the room goes now, its socket still open
    for (int i = 0; i < 20; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    CHECK(waitUntil([&] { return player.state() == QAbstractSocket::UnconnectedState; }));
}

// Backlog: a DM in someone else's room trusted that room for the receiver's key. The key a device was first sealed to is kept (trust on first
// use, per participant id); when the room later names another key for that device, the send is refused with the reason, until the DM accepts
// the new key on purpose (the device was set up again). A dishonest host could otherwise put its own key there and read the prep.
TEST_CASE("a DM in another device's room does not seal a prep to a device key that changed", "[ui][session][prep][decision3]") {
    SessionHost::Options o;
    o.sessionId = "s";
    TestRoom room(std::move(o));
    room.host().registerLocalHost("dm", "Host", {});   // the room's host, who seats this app as the DM
    QSettings().remove(QStringLiteral("session/deviceKey/pat"));
    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() {
            SessionClientService::instance().disconnectFromRoom();
            QSettings().remove(QStringLiteral("session/deviceKey/pat"));
        }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), room.port(), QStringLiteral("Morgan"));
    auto holdsDm = [&] {
        for (const QVariant& p : client.participants())
            if (p.toMap().value("self").toBool() && p.toMap().value("dm").toBool()) return true;
        return false;
    };
    REQUIRE(waitUntil([&] { return client.connected(); }));
    QString me;
    for (const QVariant& p : client.participants())
        if (p.toMap().value("self").toBool()) me = p.toMap().value("id").toString();
    REQUIRE_FALSE(me.isEmpty());
    room.runDmOp(OrderedJson{{"kind", "host.assign_capabilities"}, {"participantId", me.toStdString()}, {"capabilities", {"player", "dm"}}});
    REQUIRE(waitUntil([&] { return holdsDm(); }));

    // another device, "pat", joins plainly with a device key, and later comes back with another one (its token proves it is pat)
    QByteArray token;
    auto join = [&](char keyByte) {
        auto socket = std::make_unique<QTcpSocket>();
        socket->connectToHost(QHostAddress::LocalHost, static_cast<quint16>(room.port()));
        REQUIRE(socket->waitForConnected(2000));
        const QByteArray key = QByteArray(32, keyByte).toBase64();
        const QByteArray tokenJson = token.isEmpty() ? QByteArrayLiteral("null") : QByteArrayLiteral("\"") + token + QByteArrayLiteral("\"");
        socket->write(QByteArrayLiteral("{\"type\":\"hello\",\"participantId\":\"pat\",\"token\":") + tokenJson +
                      QByteArrayLiteral(",\"nickname\":\"Pat\",\"requestedCapabilities\":[\"player\"],\"devicePublicKey\":\"") + key +
                      QByteArrayLiteral("\"}\n"));
        QByteArray heard;
        REQUIRE(waitUntil([&] {
            heard += socket->readAll();
            return heard.contains("\"welcome\"");
        }));
        const QJsonObject welcome = QJsonDocument::fromJson(heard.left(heard.indexOf('\n'))).object();
        token = welcome.value("token").toString().toUtf8();
        return socket;
    };
    const QString prep = QStringLiteral(R"({"format":"grimoire-session-prep","version":1})");
    auto first = join('a');
    REQUIRE(waitUntil([&] { return client.sendPrep(QStringLiteral("pat"), prep).isEmpty(); }));   // first use: this key is kept

    first->abort();
    auto second = join('b');
    QString refused;
    REQUIRE(waitUntil([&] {
        refused = client.sendPrep(QStringLiteral("pat"), prep);
        return !refused.isEmpty();
    }));
    CHECK(refused.contains(QStringLiteral("key")));
    // the DM says the device was set up again: the new key is kept, and the prep goes
    client.trustNewDeviceKey(QStringLiteral("pat"));
    CHECK(client.sendPrep(QStringLiteral("pat"), prep).isEmpty());
    second->abort();
}

// ── found in the phone session's cross-platform test (Grimoire log, step 190): a room that ends, a room that closes ──

TEST_CASE("a joined app says when the host ends the session, and neither rejoins nor takes over once the room closes", "[ui][session][ended]") {
    SessionHost::Options o;
    o.sessionId = "s";
    TestRoom room(std::move(o));
    room.host().registerLocalHost("dm", "DM", {"dm"});
    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), room.port(), QStringLiteral("Pat"));
    REQUIRE(waitUntil([&] { return client.connected(); }));

    room.runDmOp(OrderedJson{{"kind", "host.end_session"}});
    const QString ended = QStringLiteral("The host ended the session.");
    INFO("status: " << client.status().toStdString());
    REQUIRE(waitUntil([&] { return client.status() == ended; }));

    room.close();   // as the phone does after ending: its room goes away
    REQUIRE(waitUntil([&] { return !client.connected(); }));
    QElapsedTimer waited;
    waited.start();
    while (waited.elapsed() < 3500) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);   // past the first two retries (1 s, 2 s)
    INFO("later status: " << client.status().toStdString() << " | error: " << client.error().toStdString());
    CHECK(client.status() == ended);
    CHECK(client.error() == ended);
    CHECK(room.connectionsMade() == 1);   // it never tried the room again
    client.disconnectFromRoom();
    for (int i = 0; i < 40; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

TEST_CASE("a room that closes without ending is said in plain words, not the socket's", "[ui][session][ended]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.graceSeconds = 60;   // a joined app made co-host takes a room over 5 s after it closes (decision 2): kept out of the way here
    TestRoom room(std::move(o));
    room.host().registerLocalHost("dm", "DM", {"dm"});
    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), room.port(), QStringLiteral("Pat"));
    REQUIRE(waitUntil([&] { return client.connected(); }));

    const int port = room.port();   // the server forgets its port once closed
    room.close();
    REQUIRE(waitUntil([&] { return !client.connected() && !client.error().isEmpty(); }));
    // compared as std::string: Catch2 prints those, not a QString, so a failure shows what was said
    CHECK(client.error().toStdString() == "The room closed the connection. Trying again…");
    // the next try finds nothing listening: said plainly too, and tried again (Windows takes about 4 s to refuse a connection)
    waitUntil([&] { return client.error() != QStringLiteral("The room closed the connection. Trying again…"); }, 15000);
    CHECK(client.error().toStdString() == "Nothing answers at the room's address: it may have closed. Trying again…");
    // a first join that finds nothing says so, and promises nothing: the person may have typed another room's code
    client.disconnectFromRoom();
    for (int i = 0; i < 20; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    client.connectToRoom(QStringLiteral("127.0.0.1"), port, QStringLiteral("Pat"));
    REQUIRE(waitUntil([&] { return !client.error().isEmpty(); }, 15000));
    CHECK(client.error().toStdString() == "Nothing answers at the room's address: it may have closed.");
    client.disconnectFromRoom();
    for (int i = 0; i < 40; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

// found 2026-12-13 on the Mac build: macOS lets a connection to a closed port open for a moment, then fails it, and the app took the
// open connection for the room. A listener that takes the connection and drops it without a word is the same thing on any system.
TEST_CASE("a first join to an address that takes the connection and says nothing is not a room, and is not tried again", "[ui][session][reconnect]") {
    QTcpServer silent;
    REQUIRE(silent.listen(QHostAddress::LocalHost, 0));
    int taken = 0;
    QObject::connect(&silent, &QTcpServer::newConnection, [&] {
        while (silent.hasPendingConnections()) {
            QTcpSocket* s = silent.nextPendingConnection();
            ++taken;
            s->abort();
            s->deleteLater();
        }
    });
    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), silent.serverPort(), QStringLiteral("Pat"));
    REQUIRE(waitUntil([&] { return !client.error().isEmpty(); }, 15000));
    CHECK(client.error().toStdString() == "The room closed the connection.");
    waitUntil([] { return false; }, 2500);   // a retry would come after 1 s
    CHECK(taken == 1);
}

// found 2026-12-06 (backlog 2/01): a try that failed was never followed by another, so a room that came back a few seconds later was never
// joined again
TEST_CASE("a joined app keeps trying while its room is gone, and is back in by itself when it returns", "[ui][session][reconnect]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.graceSeconds = 60;   // as above: the room comes back before anyone takes it over
    TestRoom room(std::move(o));
    room.host().registerLocalHost("dm", "DM", {"dm"});
    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), room.port(), QStringLiteral("Pat"));
    REQUIRE(waitUntil([&] { return client.connected(); }));

    const int port = room.port();
    room.close();
    // the first try after the close has found nothing before the room comes back
    waitUntil([&] { return client.error().startsWith(QStringLiteral("Nothing answers")); }, 15000);
    REQUIRE_THAT(client.error().toStdString(), Catch::Matchers::StartsWith("Nothing answers"));
    REQUIRE(room.listenAgain(port));
    CHECK(waitUntil([&] { return client.connected(); }, 30000));
    CHECK(room.connectionsMade() == 2);   // and no stray one: a failed try is closed, not left to Windows to keep trying
}
