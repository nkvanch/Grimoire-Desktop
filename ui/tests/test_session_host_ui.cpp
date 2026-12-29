// What a stranger who connects to the room can and cannot do: the room's own listener (ui/SessionService), on a port of its own. No login is needed to
// connect, so the listener bounds what one connection can make the program hold: a frame that never ends is dropped, and the table has a limit, held by the
// people who have joined and not by whoever happens to be connected.
#include "ui/tests/AppHarness.h"
#include "ui/tests/EnvFor.h"
#include "ui/tests/TestRoom.h"

#include "ui/AppContext.h"
#include "ui/DeviceIdentity.h"
#include "ui/CampaignViewModel.h"
#include "ui/EncounterViewModel.h"
#include "ui/LiveSession.h"
#include "ui/RulesetService.h"
#include "ui/SessionClientService.h"
#include "ui/SessionService.h"
#include "core/ruleset/dnd5e/live/Encounter.h"
#include "core/ruleset/dnd5e/live/SessionHost.h"
#include "core/ruleset/dnd5e/live/SessionPeerClient.h"

#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QSettings>
#include <QTemporaryDir>
#include <QTcpSocket>

#include <climits>
#include <memory>
#include <vector>

using namespace apptest;
using namespace grimoire;

namespace {

std::unique_ptr<QTcpSocket> connectedTo(int port) {
    auto socket = std::make_unique<QTcpSocket>();
    socket->connectToHost(QHostAddress::LocalHost, static_cast<quint16>(port));
    REQUIRE(waitFor([&] { return socket->state() == QAbstractSocket::ConnectedState; }));
    return socket;
}

// a connection the room accepts and at once closes: seen by its close, since it may be gone before it could be seen open
bool turnedAway(int port) {
    auto closed = std::make_shared<bool>(false);
    auto socket = std::make_unique<QTcpSocket>();
    QObject::connect(socket.get(), &QTcpSocket::disconnected, [closed] { *closed = true; });
    socket->connectToHost(QHostAddress::LocalHost, static_cast<quint16>(port));
    return waitFor([&] { return *closed; }, 5000);
}

struct OpenRoom {
    SessionService& service = SessionService::instance();
    // `perAddress`: how many connections one address may hold (a test opens many from this one machine, so it is lifted unless that is what is tested)
    // `roomFile`: where the room is kept (":memory:", the default, keeps it nowhere)
    // `hostRole`: "host+dm" (this computer is also the DM) or "host" (it only relays; the DM is on another device)
    bool ownAddress = false;
    EnvFor roomFileEnv;
    explicit OpenRoom(const char* perAddress = "1000", const char* roomFile = ":memory:", const char* hostRole = "host+dm")
        : roomFileEnv("GRIMOIRE_ROOM_FILE", roomFile) {
        SessionService::instance().setPerAddressForTests(QByteArray(perAddress).toInt());
        SessionService::instance().setPortForTests(0);   // any free port: the real one belongs to a real room
        // a network of its own unless the case names one: the room must open whether or not this computer is on a network just now, or the cases
        // below would pass by being skipped on a machine with its Wi-Fi off (connections come in over loopback, which is always taken)
        ownAddress = SessionService::instance().addressesForTests().isEmpty();
        if (ownAddress) SessionService::instance().setAddressesForTests(QStringLiteral("Test network=192.168.77.1"));
        service.start(QStringLiteral("Test room"), 0, true, QString::fromLatin1(hostRole));
        // A new room on this port. The system hands a port out again within one run, and the joining app remembers a room's key by address and port: a key
        // kept from an earlier case's room would make it refuse this one as "a room whose key has changed" (seen once in about ten full runs).
        QSettings().remove(QStringLiteral("session/roomKey/127.0.0.1:%1").arg(service.port()));
    }
    ~OpenRoom() {
        service.stop();
        SessionService::instance().setPerAddressForTests(-1);
        SessionService::instance().setPortForTests(-1);
        if (ownAddress) SessionService::instance().setAddressesForTests(QString());
    }
};

// a joining app driven by the test itself over a real connection (the window's own joining app is a single one, and is the co-host here)
struct RawPeer {
    std::unique_ptr<SessionPeerClient> client;
    std::unique_ptr<QTcpSocket> socket;
    QByteArray buffer;
    explicit RawPeer(const std::string& id) : client(std::make_unique<SessionPeerClient>(SessionPeerClient::Config{id, id, {"player"}, std::nullopt})) {}
    void send(const std::string& frame, bool throughWire) {
        const std::string out = throughWire ? client->wire(frame) : frame;
        if (!out.empty() && socket) socket->write(QByteArray::fromStdString(out) + '\n');
    }
    void connectTo(const QString& host, int port) {
        socket = std::make_unique<QTcpSocket>();
        buffer.clear();
        QObject::connect(socket.get(), &QTcpSocket::connected, [this] {
            client->connecting();
            send(client->openingFrame(), false);
        });
        QObject::connect(socket.get(), &QTcpSocket::readyRead, [this] {
            buffer += socket->readAll();
            for (int nl; (nl = buffer.indexOf('\n')) >= 0;) {
                const QByteArray line = buffer.left(nl).trimmed();
                buffer.remove(0, nl + 1);
                if (line.isEmpty()) continue;
                for (const auto& reply : client->onFrame(line.toStdString())) send(reply, true);
            }
        });
        QObject::connect(socket.get(), &QTcpSocket::disconnected, [this] { client->closed(); });
        socket->connectToHost(host, static_cast<quint16>(port));
    }
    bool connected() const { return client->status() == SessionPeerClient::Status::Connected; }
};

const QByteArray kPeek = QByteArrayLiteral("{\"type\":\"peek\"}\n");

QByteArray helloOf(int number) {
    return QByteArrayLiteral("{\"type\":\"hello\",\"participantId\":\"p") + QByteArray::number(number) +
           QByteArrayLiteral("\",\"token\":null,\"nickname\":\"n\",\"requestedCapabilities\":[\"player\"]}\n");
}

}   // namespace

// found 2026-11-16: the room listened on every network and turned away, at accept, a connection from one not chosen; the port was still found by
// a scan there. Now only the chosen network's address and this computer's own are listened on. Needs a real network: skipped without one.
TEST_CASE("the room is not reachable on a network of this computer that was not chosen", "[app][session][security]") {
    QStringList own;
    for (const QHostAddress& a : QNetworkInterface::allAddresses())
        if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback()) own << a.toString();
    if (own.isEmpty()) SKIP("this computer is on no network just now");
    SessionService::instance().setPortForTests(0);
    EnvFor roomFile("GRIMOIRE_ROOM_FILE", ":memory:");
    SessionService& service = SessionService::instance();
    service.start(QStringLiteral("Test room"), 0, true, QStringLiteral("host+dm"));
    REQUIRE(service.running());
    const QString chosen = service.address();
    const auto reaches = [&](const QString& address) {
        QTcpSocket socket;
        socket.connectToHost(QHostAddress(address), static_cast<quint16>(service.port()));
        const bool ok = socket.waitForConnected(1500);
        socket.abort();
        return ok;
    };
    CHECK(reaches(QStringLiteral("127.0.0.1")));
    CHECK(reaches(chosen));
    for (const QString& other : own) {
        if (other == chosen) continue;
        INFO("reached on " << other.toStdString() << " (chosen: " << chosen.toStdString() << ")");
        CHECK_FALSE(reaches(other));
    }
    service.stop();
    SessionService::instance().setPortForTests(-1);
}

#ifndef GRIMOIRE_DEBUG_HOOKS
TEST_CASE("the program as built for people opens no room because of a switch in the environment", "[app][session][security]") {
    EnvFor debugRoom("GRIMOIRE_DEBUG_ROOM", "1");
    SessionService::instance().setAddressesForTests(QStringLiteral("Test network=192.168.77.1"));   // so that it would open, were the switch read
    SessionService::instance().setPortForTests(0);
    EnvFor roomFile("GRIMOIRE_ROOM_FILE", ":memory:");
    SessionService* service = SessionService::create(nullptr, nullptr);
    pump(200);
    CHECK_FALSE(service->running());
    CHECK(debugEnv("GRIMOIRE_DEBUG_IMPORT").isEmpty());
    service->stop();
    SessionService::instance().setAddressesForTests(QString());
    SessionService::instance().setPortForTests(-1);
}
#endif

TEST_CASE("the room drops a connection that sends a frame that never ends", "[app][session][security]") {
    OpenRoom room;
    REQUIRE(room.service.running());
    auto stranger = connectedTo(room.service.port());
    const QByteArray chunk(1024 * 1024, 'x');   // no newline anywhere
    for (size_t sent = 0; sent <= kMaxFrameBytes + chunk.size() && stranger->state() == QAbstractSocket::ConnectedState; sent += chunk.size()) {
        stranger->write(chunk);
        stranger->waitForBytesWritten(1000);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    CHECK(waitFor([&] { return stranger->state() == QAbstractSocket::UnconnectedState; }, 5000));
}

TEST_CASE("idle strangers cannot hold every slot: a newcomer takes the place of the oldest one that has not joined", "[app][session][security]") {
    OpenRoom room;
    REQUIRE(room.service.running());
    std::vector<std::unique_ptr<QTcpSocket>> held;
    for (int i = 0; i < kMaxConnections; ++i) {
        held.push_back(connectedTo(room.service.port()));
        held.back()->write(kPeek);   // answered, so it is known to have been taken in; it never says hello
        REQUIRE(waitFor([&] { return held.back()->bytesAvailable() > 0; }));
    }
    auto newcomer = connectedTo(room.service.port());
    newcomer->write(kPeek);
    CHECK(waitFor([&] { return newcomer->bytesAvailable() > 0; }));   // taken in
    CHECK(waitFor([&] { return held.front()->state() == QAbstractSocket::UnconnectedState; }, 5000));   // at the cost of the oldest idle one
    CHECK(held.back()->state() == QAbstractSocket::ConnectedState);   // and no one else
}

// A room remembers kMaxKnownParticipants devices (audit finding 18), fewer than the connections it serves, so a table of people who have joined is full at
// that many: the next device is told so and closed, and the room's connections that are left go on serving the others.
TEST_CASE("a table full of people who have joined turns the next device away and keeps serving them", "[app][session][security]") {
    OpenRoom room;
    REQUIRE(room.service.running());
    std::vector<std::unique_ptr<QTcpSocket>> held;
    for (int i = 0; i < kMaxKnownParticipants - 1; ++i) {   // the host's own seat is the first
        held.push_back(connectedTo(room.service.port()));
        held.back()->write(helloOf(i));
        REQUIRE(waitFor([&] { return held.back()->bytesAvailable() > 0; }));   // the welcome: it has joined
    }
    auto late = connectedTo(room.service.port());
    late->write(helloOf(kMaxKnownParticipants));
    QByteArray told;
    CHECK(waitFor([&] {
        told += late->readAll();
        return told.contains("as many devices") && late->state() == QAbstractSocket::UnconnectedState;
    }));
    held.front()->readAll();
    held.front()->write(kPeek);   // one that was already in still gets its answer
    CHECK(waitFor([&] { return held.front()->bytesAvailable() > 0; }));
}

TEST_CASE("one address cannot take more than its share of the table by joining again and again", "[app][session][security]") {
    OpenRoom room("8");
    REQUIRE(room.service.running());
    std::vector<std::unique_ptr<QTcpSocket>> flood;
    for (int i = 0; i < 8; ++i) {   // each a bare hello, and so a joined participant
        flood.push_back(connectedTo(room.service.port()));
        flood.back()->write(helloOf(i));
        REQUIRE(waitFor([&] { return flood.back()->bytesAvailable() > 0; }));   // taken in
    }
    for (int i = 0; i < 4; ++i) CHECK(turnedAway(room.service.port()));   // the later ones are turned away: its share is used
    int stillHere = 0;
    for (const auto& s : flood) stillHere += s->state() == QAbstractSocket::ConnectedState ? 1 : 0;
    CHECK(stillHere == 8);   // and the ones that had joined stay joined: they are not pushed out by more of the same

    // another address is not touched by any of it: it is taken in, and the eight stay
    QTcpSocket other;
    if (other.bind(QHostAddress(QStringLiteral("127.0.0.2")))) {
        other.connectToHost(QHostAddress::LocalHost, static_cast<quint16>(room.service.port()));
        REQUIRE(waitFor([&] { return other.state() == QAbstractSocket::ConnectedState; }));
        other.write(helloOf(100));
        CHECK(waitFor([&] { return other.bytesAvailable() > 0; }));
        stillHere = 0;
        for (const auto& s : flood) stillHere += s->state() == QAbstractSocket::ConnectedState ? 1 : 0;
        CHECK(stillHere == 8);
    }
}

TEST_CASE("an address's idle connections make way for its next one, and its joined ones are never pushed out", "[app][session][security]") {
    OpenRoom room("3");
    REQUIRE(room.service.running());
    // a bystander at another address, the oldest of all and idle: what happens at this address is not its concern
    QTcpSocket bystander;
    const bool haveOtherAddress = bystander.bind(QHostAddress(QStringLiteral("127.0.0.2")));
    if (haveOtherAddress) {
        bystander.connectToHost(QHostAddress::LocalHost, static_cast<quint16>(room.service.port()));
        REQUIRE(waitFor([&] { return bystander.state() == QAbstractSocket::ConnectedState; }));
        bystander.write(kPeek);
        REQUIRE(waitFor([&] { return bystander.bytesAvailable() > 0; }));
    }
    std::vector<std::unique_ptr<QTcpSocket>> held;
    held.push_back(connectedTo(room.service.port()));   // one that joined
    held.back()->write(helloOf(0));
    REQUIRE(waitFor([&] { return held.back()->bytesAvailable() > 0; }));
    for (int i = 0; i < 2; ++i) {   // two that only looked
        held.push_back(connectedTo(room.service.port()));
        held.back()->write(kPeek);
        REQUIRE(waitFor([&] { return held.back()->bytesAvailable() > 0; }));
    }
    auto next = connectedTo(room.service.port());
    next->write(kPeek);
    CHECK(waitFor([&] { return next->bytesAvailable() > 0; }));   // taken in
    CHECK(waitFor([&] { return held[1]->state() == QAbstractSocket::UnconnectedState; }, 5000));   // in place of the oldest that had only looked
    CHECK(held[0]->state() == QAbstractSocket::ConnectedState);   // the one that joined is still here
    CHECK(held[2]->state() == QAbstractSocket::ConnectedState);
    if (haveOtherAddress) CHECK(bystander.state() == QAbstractSocket::ConnectedState);   // and the bystander at the other address was left alone
}

TEST_CASE("the room is kept in a file that holds the room whole, and a room started from it has the players back", "[app][session]") {
    QTemporaryDir dir;
    const QString file = dir.path() + QStringLiteral("/room.json");
    OpenRoom room("1000", file.toUtf8().constData());
    REQUIRE(room.service.running());
    auto player = connectedTo(room.service.port());
    player->write(helloOf(7));
    REQUIRE(waitFor([&] { return player->bytesAvailable() > 0; }));   // the welcome: the room has changed, and is kept

    QJsonParseError problem;
    QByteArray kept;
    REQUIRE(waitFor([&] {
        QFile in(file);
        if (!in.open(QIODevice::ReadOnly)) return false;
        kept = in.readAll();
        return kept.contains("p7");
    }));
    QJsonDocument::fromJson(kept, &problem);
    CHECK(problem.error == QJsonParseError::NoError);   // whole, not cut off
    CHECK(QDir(dir.path()).entryList(QDir::Files).size() == 1);   // and nothing left beside it

    // the room opened again from that file has the player in it
    player.reset();
    room.service.stop();
    room.service.start(QStringLiteral("Test room"), 0, false, QStringLiteral("host+dm"));
    REQUIRE(room.service.running());
    bool back = false;
    for (const QVariant& p : room.service.participants()) back = back || p.toMap().value("id").toString() == QStringLiteral("p7");
    CHECK(back);
}

// Audit of 2026-12-24, 8 and 9: a room file that could not be read was written over at once, and one that could not be written was passed over.
TEST_CASE("a saved room that cannot be read is put aside and said, and so is a room that cannot be kept", "[app][session][failures]") {
    QTemporaryDir dir;
    const QString file = dir.path() + QStringLiteral("/room.json");
    OpenRoom room("1000", file.toUtf8().constData());
    REQUIRE(room.service.running());
    CHECK(room.service.error().isEmpty());
    room.service.stop();
    {
        QFile out(file);
        REQUIRE(out.open(QIODevice::WriteOnly));
        out.write("{\"the only copy");
    }
    room.service.start(QStringLiteral("Test room"), 0, false, QStringLiteral("host+dm"));
    REQUIRE(room.service.running());
    CHECK(room.service.error().contains(QStringLiteral("put aside")));
    QFile aside(file + QStringLiteral(".damaged"));
    REQUIRE(aside.open(QIODevice::ReadOnly));
    CHECK(aside.readAll().contains("the only copy"));
    room.service.stop();

    const EnvFor nowhere("GRIMOIRE_ROOM_FILE", (dir.path() + QStringLiteral("/no-such-folder/room.json")).toUtf8());
    room.service.start(QStringLiteral("Test room"), 0, true, QStringLiteral("host+dm"));
    REQUIRE(room.service.running());
    CHECK(room.service.error().contains(QStringLiteral("could not be saved")));
}

TEST_CASE("live play says it is for networks you trust, before a room is opened, when joining, and while one is open",
          "[app][session][live-trust][req-LIVE-TRUST-001]") {
    App app(QUrl(), QStringLiteral("live"));
    QQuickItem* notice = app.wait(QStringLiteral("trustNotice"));   // before anything is opened
    const QString text = notice->property("text").toString();
    CHECK(text.contains(QStringLiteral("networks you trust")));
    CHECK(text.contains(QStringLiteral("anyone on the same network")));   // what is open to the network: finding the room, who is in it, joining
    CHECK(text.contains(QStringLiteral("not encrypted")));   // and what is not protected

    app.clickText(QStringLiteral("Join a room"));
    pump(300);
    CHECK(app.shown(QStringLiteral("trustNotice")));   // joining someone else's room is the same trust
    app.clickText(QStringLiteral("Run a fight here"));
    pump(300);

    OpenRoom room;
    REQUIRE(room.service.running());
    pump(400);   // stays: what follows must still be so after a while, so the wait is the point
    CHECK(app.shown(QStringLiteral("trustNotice")));   // and it stays while the room is open
}

// ── MIG-027: the room the window hosts sends players what the linked campaign allows of a monster ───────────────────────────

namespace {

// the fight a table is shown, as the player's connection reads it after asking for the whole picture. What the room already has in flight to the player is
// read first so it cannot be taken for the answer, and the last whole picture is the answer once the room has gone quiet.
QJsonObject liveFightSeenBy(QTcpSocket& player) {
    pump(150);
    player.readAll();
    player.write(QByteArrayLiteral("{\"type\":\"resync\"}\n"));
    QByteArray lines;
    const auto lastFight = [&] {
        QJsonObject fight;
        for (const QByteArray& line : lines.split('\n')) {
            const QJsonObject live = QJsonDocument::fromJson(line)
                                         .object()
                                         .value(QStringLiteral("view"))
                                         .toObject()
                                         .value(QStringLiteral("encounters"))
                                         .toObject()
                                         .value(QStringLiteral("live"))
                                         .toObject();
            if (!live.isEmpty()) fight = live;
        }
        return fight;
    };
    waitFor(
        [&] {
            lines += player.readAll();
            return !lastFight().isEmpty();
        },
        5000);
    pump(150);
    lines += player.readAll();
    return lastFight();
}

}   // namespace

TEST_CASE("a campaign linked to the window's room decides what the players are sent about a monster", "[app][session][visibility][mig027]") {
    OpenRoom room;
    REQUIRE(room.service.running());
    auto player = connectedTo(room.service.port());
    player->write(helloOf(1));
    REQUIRE(waitFor([&] { return player->bytesAvailable() > 0; }));

    Encounter fight;
    Combatant ogre;
    ogre.name = "Ogre";
    ogre.kind = "monster";
    ogre.hp = 20;
    ogre.maxHp = 59;
    ogre.ac = 11;
    ogre.hideHp = true;
    fight.add(ogre);
    room.service.syncEncounter(QString::fromStdString(fight.toJson().dump()));

    auto ogreSeen = [&] {
        const QJsonObject live = liveFightSeenBy(*player);
        const QJsonArray combatants = live.value(QStringLiteral("combatants")).toArray();
        return combatants.isEmpty() ? QJsonObject() : combatants.first().toObject();
    };
    QJsonObject seen = ogreSeen();
    REQUIRE_FALSE(seen.isEmpty());
    CHECK(seen.contains(QStringLiteral("hpState")));   // before any campaign: how hurt it is
    CHECK(seen.contains(QStringLiteral("ac")));

    // the DM links a campaign that shows nothing of a monster's hit points and never its armor class
    const QString why = room.service.dmOp(QStringLiteral("dm.select_campaign"), QVariantMap{{"campaignRevision", 1},
                                                                                            {"policy", QVariantMap{{"campaignId", "c1"},
                                                                                                                   {"name", "Ash Road"},
                                                                                                                   {"bannedPackIds", QVariantList()},
                                                                                                                   {"bannedSubclassIds", QVariantList()},
                                                                                                                   {"requiredPacks", QVariantList()},
                                                                                                                   {"monsterHpDisplay", "off"},
                                                                                                                   {"revealMonsterAc", "never"}}}});
    CHECK(why.isEmpty());
    seen = ogreSeen();
    CHECK_FALSE(seen.contains(QStringLiteral("hpState")));
    CHECK_FALSE(seen.contains(QStringLiteral("ac")));   // the fight was already open: linking the campaign brought it in line at once

    // and unlinking it puts back what the table always saw
    CHECK(room.service.dmOp(QStringLiteral("dm.unlink_campaign"), QVariantMap()).isEmpty());
    seen = ogreSeen();
    CHECK(seen.contains(QStringLiteral("hpState")));
    CHECK(seen.contains(QStringLiteral("ac")));
}

TEST_CASE("the DM is told when a player's character plays another rules version than the linked campaign", "[app][session][campaign][lock]") {
    OpenRoom room;
    REQUIRE(room.service.running());
    CHECK(room.service
              .dmOp(QStringLiteral("dm.select_campaign"), QVariantMap{{"campaignRevision", 1},
                                                                      {"policy", QVariantMap{{"campaignId", "c1"},
                                                                                             {"name", "Ash Road"},
                                                                                             {"rulesetId", "dnd5e-2014"},
                                                                                             {"bannedPackIds", QVariantList()},
                                                                                             {"bannedSubclassIds", QVariantList()},
                                                                                             {"requiredPacks", QVariantList()}}}})
              .isEmpty());
    auto player = connectedTo(room.service.port());
    player->write(helloOf(1));
    REQUIRE(waitFor([&] { return player->bytesAvailable() > 0; }));
    auto noticeOfP1 = [&] {
        for (const QVariant& row : room.service.participants())
            if (row.toMap().value("id").toString() == QLatin1String("p1")) return row.toMap().value("rulesetNotice").toString();
        return QStringLiteral("(not listed)");
    };
    auto report = [&](int seq, const char* rulesetId) {
        const QJsonObject summary{{"name", "Aster"}, {"hp", 9}, {"maxHp", 9}, {"ac", 12}};
        const QJsonObject body{{"kind", "player.report_character"}, {"characterId", "ch1"}, {"revision", seq}, {"summary", summary}, {"rulesetId", rulesetId}};
        const QJsonObject op{{"opId", QStringLiteral("p1:%1").arg(seq)}, {"seq", seq}, {"body", body}};
        player->write(QJsonDocument(QJsonObject{{"type", "op"}, {"op", op}}).toJson(QJsonDocument::Compact) + '\n');
    };
    const QString expected =
        QStringLiteral("Another rules version: the campaign plays %1, this character %2.")
            .arg(RulesetService::instance().labelOf(QStringLiteral("dnd5e-2014")), RulesetService::instance().labelOf(QStringLiteral("dnd5e-2024")));
    report(1, "dnd5e-2024");
    CHECK(waitFor([&] { return noticeOfP1() == expected; }));
    CHECK(room.service.needsAttention() == 1);
    report(2, "dnd5e-2014");   // the same version as the campaign: nothing to say
    CHECK(waitFor([&] { return noticeOfP1().isEmpty(); }));
    CHECK(room.service.needsAttention() == 0);
}

// Audit of 2026-12-28, 10 and 14
TEST_CASE("an area and a set number are asked of a player in the room, and a second room hears its first report", "[app][session][audit]") {
    SessionClientService::instance().disconnectFromRoom();
    OpenRoom room;
    REQUIRE(room.service.running());
    EncounterViewModel fight;
    fight.clearEncounter();
    Encounter seed;
    Combatant player;
    player.kind = "player";
    player.refId = "ch1";
    player.name = "Aster";
    player.hp = player.maxHp = 30;
    seed.add(player);
    Combatant ogre;
    ogre.kind = "monster";
    ogre.name = "Ogre";
    ogre.hp = ogre.maxHp = 59;
    seed.add(ogre);
    emit LiveSession::instance().encounterReplaced(QString::fromStdString(seed.toJson().dump()));
    auto row = [&](const char* name) {
        for (const QVariant& c : fight.combatants())
            if (c.toMap().value("name").toString() == QLatin1String(name)) return c.toMap();
        return QVariantMap();
    };
    REQUIRE(row("Aster").value("hp").toInt() == 30);

    // the hello names the character, as the app's own does
    const QByteArray hello = helloOf(1).replace("\"nickname\"", "\"characterId\":\"ch1\",\"nickname\"");
    auto socket = connectedTo(room.service.port());
    socket->write(hello);
    REQUIRE(waitFor([&] { return socket->bytesAvailable() > 0; }));
    auto report = [&](int hp, int revision = 1, int tempHp = 0) {
        const QJsonObject summary{{"name", "Aster"}, {"hp", hp}, {"maxHp", 30}, {"ac", 12}};
        const QJsonObject vitals{{"tempHp", tempHp},
                                 {"speed", 30},
                                 {"exhaustion", 0},
                                 {"conditions", QJsonArray()},
                                 {"concentration", QJsonValue()},
                                 {"deathSaves", QJsonObject{{"successes", 0}, {"failures", 0}, {"stable", false}}},
                                 {"resources", QJsonArray()},
                                 {"spellSlots", QJsonValue()}};
        const QJsonObject body{{"kind", "player.report_character"}, {"characterId", "ch1"}, {"revision", revision}, {"summary", summary}, {"vitals", vitals}};
        const QJsonObject op{{"opId", QStringLiteral("p1:%1").arg(revision)}, {"seq", revision}, {"body", body}};
        socket->write(QJsonDocument(QJsonObject{{"type", "op"}, {"op", op}}).toJson(QJsonDocument::Compact) + '\n');
    };
    report(29);
    REQUIRE(waitFor([&] { return row("Aster").value("hp").toInt() == 29; }));

    const auto target = [&](const char* name, bool saved) { return QVariantMap{{"id", row(name).value("id")}, {"saved", saved}}; };
    fight.applyArea(20, true, {target("Aster", true), target("Ogre", false)}, QStringLiteral("fire"), QStringLiteral("Fireball"));
    CHECK(row("Ogre").value("hp").toInt() == 39);
    CHECK(row("Aster").value("hp").toInt() == 29);   // their app answers and reports: changing it here would be undone by the next report
    REQUIRE(room.service.requests().size() == 1);
    CHECK(fight.message().contains(QStringLiteral("Asked Aster to take 10 damage")));

    fight.setHp(row("Aster").value("id").toString(), 5);
    CHECK(row("Aster").value("hp").toInt() == 29);
    CHECK(room.service.requests().size() == 2);
    CHECK(fight.message().contains(QStringLiteral("Asked Aster to take 24 damage")));

    // temporary hit points take damage first, so setting a lower number asks for them too, and setting a higher one does not
    report(20, 2, 6);
    REQUIRE(waitFor([&] { return row("Aster").value("hp").toInt() == 20; }));
    fight.setHp(row("Aster").value("id").toString(), 5);
    CHECK(fight.message().contains(QStringLiteral("Asked Aster to take 21 damage")));
    fight.setHp(row("Aster").value("id").toString(), 25);
    CHECK(fight.message().contains(QStringLiteral("Asked Aster to heal 5")));
    // the number comes from the player's device: an absurd one stays inside what a hit can carry, one below 0 counts as none
    report(21, 3, INT_MAX);
    REQUIRE(waitFor([&] { return row("Aster").value("hp").toInt() == 21; }));
    fight.setHp(row("Aster").value("id").toString(), 5);
    CHECK(fight.message().contains(QStringLiteral("Asked Aster to take 2147483647 damage")));
    report(22, 4, -30);
    REQUIRE(waitFor([&] { return row("Aster").value("hp").toInt() == 22; }));
    fight.setHp(row("Aster").value("id").toString(), 5);
    CHECK(fight.message().contains(QStringLiteral("Asked Aster to take 17 damage")));

    // the next room of the evening: its first report has the number the last room's had
    socket.reset();
    room.service.stop();
    room.service.start(QStringLiteral("Second room"), 0, true, QStringLiteral("host+dm"));
    REQUIRE(room.service.running());
    socket = connectedTo(room.service.port());
    socket->write(hello);
    REQUIRE(waitFor([&] { return socket->bytesAvailable() > 0; }));
    report(12);
    CHECK(waitFor([&] { return row("Aster").value("hp").toInt() == 12; }));
    fight.clearEncounter();
}

// Audit of 2026-12-29: only an accepted request told the room before, so the DM read the hit points the character joined with
TEST_CASE("a joined character's own sheet tells the room when its hit points change", "[app][session][audit]") {
    SessionClientService::instance().disconnectFromRoom();
    const QTemporaryDir folder;
    const EnvFor oneStore("GRIMOIRE_CHARACTER_DB", folder.filePath(QStringLiteral("characters.db")).toUtf8());   // the sheet and the room page read one store
    CharacterViewModel sheet;   // the character open on its own sheet, as the player plays it
    REQUIRE(sheet.creation()
                ->createNew({{"name", "Rowan"},
                             {"rulesetId", "dnd5e-2014"},
                             {"classId", "druid"},
                             {"raceId", "human"},
                             {"backgroundId", "acolyte"},
                             {"level", 4},
                             {"stats", QVariantMap{{"str", 10}, {"dex", 14}, {"con", 14}, {"int", 10}, {"wis", 15}, {"cha", 8}}}})
                .isEmpty());
    const int whole = sheet.hp();
    REQUIRE(whole > 10);

    OpenRoom room;
    REQUIRE(room.service.running());
    std::vector<std::pair<int, int>> reports;   // what the DM's side heard: hit points and their maximum
    QObject listener;
    QObject::connect(&room.service, &SessionService::characterReported, &listener,
                     [&](const QString&, int hp, int maxHp, int) { reports.emplace_back(hp, maxHp); });

    App app(QUrl(), QStringLiteral("live"));
    app.clickText(QStringLiteral("Join a room"));
    app.clickText(QStringLiteral("Rowan"));
    app.type(QStringLiteral("joinHost"), QStringLiteral("127.0.0.1"));
    app.type(QStringLiteral("joinPort"), QString::number(room.service.port()));
    app.clickText(QStringLiteral("Join"));
    REQUIRE(waitFor([&] { return !reports.empty(); }));
    CHECK(reports.back() == std::pair(whole, whole));

    reports.clear();
    sheet.play()->damage(4, QString());
    CHECK(waitFor([&] { return !reports.empty() && reports.back() == std::pair(whole - 4, whole); }));

    // in a beast form a hit reaches the form, so its hit points are the ones the DM reads
    for (const QVariant& card : sheet.play()->actionCards())
        if (card.toMap().value("featureId").toString() == QStringLiteral("wild_shape"))
            sheet.play()->useCard(QStringLiteral("wild_shape"), QString(), card.toMap().value("options").toList().first().toMap().value("id").toString(),
                                  QString(), QString(), QString(), QStringList(), false);
    REQUIRE(sheet.play()->wildShape().value("active").toBool());
    REQUIRE(sheet.shownHp() != sheet.hp());
    CHECK(waitFor([&] { return !reports.empty() && reports.back().first == sheet.shownHp() && reports.back().second == sheet.shownHp(); }));

    SessionClientService::instance().disconnectFromRoom();
    REQUIRE(waitFor([&] { return !SessionClientService::instance().connected(); }));
}

TEST_CASE("the DM is told what a player's character holds that the linked campaign does not allow", "[app][session][campaign][packages]") {
    OpenRoom room;
    REQUIRE(room.service.running());
    auto player = connectedTo(room.service.port());
    player->write(helloOf(1));
    REQUIRE(waitFor([&] { return player->bytesAvailable() > 0; }));
    auto rowOfP1 = [&] {
        for (const QVariant& row : room.service.participants())
            if (row.toMap().value("id").toString() == QLatin1String("p1")) return row.toMap();
        return QVariantMap();
    };
    auto report = [&](int seq, const QJsonArray& notAllowed) {
        const QJsonObject summary{{"name", "Aster"}, {"hp", 9}, {"maxHp", 9}, {"ac", 12}};
        const QJsonObject body{
            {"kind", "player.report_character"}, {"characterId", "ch1"}, {"revision", seq}, {"summary", summary}, {"notAllowed", notAllowed}};
        const QJsonObject op{{"opId", QStringLiteral("p1:%1").arg(seq)}, {"seq", seq}, {"body", body}};
        player->write(QJsonDocument(QJsonObject{{"type", "op"}, {"op", op}}).toJson(QJsonDocument::Compact) + '\n');
    };
    report(1, QJsonArray{QJsonObject{{"type", "item"}, {"id", "hb_blade"}, {"name", "Pack Blade"}},
                         QJsonObject{{"type", "spell"}, {"id", "hb_bolt"}, {"name", "Odd Bolt"}}});
    CHECK(waitFor([&] { return rowOfP1().value("notAllowed").toString() == QStringLiteral("Not allowed in this campaign: Pack Blade, Odd Bolt"); }));
    CHECK(room.service.needsAttention() == 1);
    report(2, QJsonArray());   // nothing left that it does not allow
    CHECK(waitFor([&] { return rowOfP1().value("notAllowed").toString().isEmpty(); }));
    CHECK(room.service.needsAttention() == 0);
}

// Decision 3 of 2026-11-25: the DM on this computer sends a campaign's session prep to a device in the room, sealed to that device; the
// device keeps it, and a blocked one is shown only as locked.
TEST_CASE("the DM sends a campaign's session prep to a device in the room, and it arrives sealed and locked", "[app][session][prep][decision3]") {
    QTemporaryDir dir;
    const EnvFor campaignsFile("GRIMOIRE_CAMPAIGNS_FILE", (dir.path() + QStringLiteral("/campaigns.json")).toUtf8());
    const EnvFor prepsFile("GRIMOIRE_RECEIVED_PREPS_FILE", (dir.path() + QStringLiteral("/preps.json")).toUtf8());
    OpenRoom room;
    REQUIRE(room.service.running());
    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), room.service.port(), QStringLiteral("Pat"));
    REQUIRE(waitFor([&] { return client.connected(); }));
    QString pat;
    for (const QVariant& p : room.service.participants())
        if (p.toMap().value("nickname").toString() == QStringLiteral("Pat")) pat = p.toMap().value("id").toString();
    REQUIRE_FALSE(pat.isEmpty());

    CampaignViewModel campaigns;
    const QString id = campaigns.createCampaign(QStringLiteral("Ash Road"));
    campaigns.setNotes(id, QStringLiteral("The bridge is out."));
    CHECK(room.service.sendPrep(pat, campaigns.prepEnvelope(id, QStringLiteral("blocked"), QStringLiteral("Morgan"))).isEmpty());
    REQUIRE(waitFor([&] { return !client.receivedPreps().isEmpty(); }));
    const QVariantMap row = client.receivedPreps().first().toMap();
    CHECK(row.value("campaignName").toString() == QStringLiteral("Ash Road"));
    CHECK(row.value("from").toString() == QStringLiteral("Morgan"));
    CHECK(row.value("locked").toBool());
    CHECK(room.service.sendPrep(QStringLiteral("nobody"), campaigns.prepEnvelope(id, QStringLiteral("full"))) ==
          QStringLiteral("That device cannot receive a session prep."));
    campaigns.deleteCampaign(id);
    client.disconnectFromRoom();
    REQUIRE(waitFor([&] { return !client.connected(); }));
}

// Decision 2 of 2026-11-25, D7 Task 1: a campaign remembers its DM's device (this one, when made here, as on the phone); a room linked to it
// seats that device as DM when it joins.
TEST_CASE("a room linked to a campaign marks the campaign's DM device as asking for DM, and the host seats it", "[app][session][decision2]") {
    QTemporaryDir dir;
    const EnvFor campaignsFile("GRIMOIRE_CAMPAIGNS_FILE", (dir.path() + QStringLiteral("/campaigns.json")).toUtf8());
    OpenRoom room("1000", ":memory:", "host");   // this computer only hosts: the DM is another device (here, the joining app)
    REQUIRE(room.service.running());
    CampaignViewModel campaigns;
    const QString id = campaigns.createCampaign(QStringLiteral("Ash Road"));
    CHECK(campaigns.dmDeviceOf(id) == deviceidentity::deviceId());   // made here: this device is its DM
    // the room is linked to the campaign and told its DM's device
    room.service.setCampaignDmDevice(campaigns.dmDeviceOf(id));
    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), room.service.port(), QStringLiteral("Morgan"));
    REQUIRE(waitFor([&] { return client.connected(); }));
    QVariantMap morgan;
    for (const QVariant& p : room.service.participants())
        if (p.toMap().value("nickname").toString() == QStringLiteral("Morgan")) morgan = p.toMap();
    CHECK_FALSE(morgan.value("dm").toBool());   // a claimed device is not seated by itself
    CHECK(morgan.value("requestedDm").toBool());   // it asks, so the host's page offers "Allow DM"
    room.service.setDm(morgan.value("id").toString(), true);
    REQUIRE(waitFor([&] {
        for (const QVariant& p : room.service.participants())
            if (p.toMap().value("nickname").toString() == QStringLiteral("Morgan")) return p.toMap().value("dm").toBool();
        return false;
    }));
    // what the host's Allow keeps with the campaign: the device and its key, for the proof next time
    CHECK(room.service.deviceKeyOf(morgan.value("id").toString()) == deviceidentity::publicKeyText());
    campaigns.deleteCampaign(id);
    client.disconnectFromRoom();
    REQUIRE(waitFor([&] { return !client.connected(); }));
}

// decision 2, D7 Task 2: a joined app that can take the room over says so; the host's page shows the co-host, and the host may keep that choice
TEST_CASE("the host's page shows the co-host: a joined app ready to take over, and none once it is not", "[app][session][cohost][decision2]") {
    OpenRoom room;   // this computer hosts and is the DM: the co-host is the earliest joined app that is ready
    REQUIRE(room.service.running());
    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), room.service.port(), QStringLiteral("Morgan"));
    REQUIRE(waitFor([&] { return client.connected(); }));
    const auto morgan = [&] {
        for (const QVariant& p : room.service.participants())
            if (p.toMap().value("nickname").toString() == QStringLiteral("Morgan")) return p.toMap();
        return QVariantMap();
    };
    // a desktop that has joined can take the room over: it says so by itself (Task 4)
    REQUIRE(waitFor([&] { return morgan().value("cohost").toBool(); }));
    CHECK(room.service.cohostName() == QStringLiteral("Morgan"));
    // the host's own choice stands through a change of role
    room.service.setCohost(morgan().value("id").toString());
    room.service.setDm(morgan().value("id").toString(), true);
    REQUIRE(waitFor([&] { return morgan().value("dm").toBool(); }));
    CHECK(morgan().value("cohost").toBool());
    client.setReadyToTakeOver(false);
    REQUIRE(waitFor([&] { return !morgan().value("cohost").toBool(); }));
    CHECK(room.service.cohostName().isEmpty());
}

// decision 2, D7 Task 4: the host's computer goes; the co-host's app takes the room over on the address it announced, and a player follows it
TEST_CASE("when the host's computer goes, the co-host takes over and the others follow", "[app][session][cohost][takeover][decision2]") {
    OpenRoom room("1000", ":memory:", "host");   // this computer only hosts
    REQUIRE(room.service.running());
    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), room.service.port(), QStringLiteral("Morgan"));
    REQUIRE(waitFor([&] { return room.service.cohostName() == QStringLiteral("Morgan"); }));
    RawPeer pat("pat");
    pat.connectTo(QStringLiteral("127.0.0.1"), room.service.port());
    REQUIRE(waitFor([&] { return pat.connected() && pat.client->cohostAnnouncement().has_value(); }));
    const std::string patToken = *pat.client->token();
    const int oldPort = room.service.port();
    // the co-host's copy follows the room at most once a second: one that joined in the last second would come back to the new room as new
    QElapsedTimer tick;
    tick.start();
    waitFor([&] { return tick.elapsed() > 1500; }, 3000);

    room.service.stop();   // the host's computer is gone
    REQUIRE(waitFor([&] { return room.service.running() && room.service.tookOver(); }, 15000));   // the grace period, then the co-host's app hosts
    CHECK(room.service.port() != oldPort);
    CHECK_FALSE(client.connected());   // it is the host now, not a guest
    // the player goes where it was told, with the token it holds
    REQUIRE(waitFor([&] { return !pat.connected(); }));
    const auto where = pat.client->followCohost();
    REQUIRE(where.has_value());
    CHECK(where->second == room.service.port());
    pat.connectTo(QString::fromStdString(where->first), where->second);
    REQUIRE(waitFor([&] { return pat.connected(); }, 6000));
    CHECK(*pat.client->token() == patToken);
    bool patHere = false;
    for (const QVariant& p : room.service.participants())
        if (p.toMap().value("nickname").toString() == QStringLiteral("pat")) patHere = p.toMap().value("connected").toBool();
    CHECK(patHere);
    // an action from the player is taken once by the new room
    pat.send(pat.client->buildOp(
                 OrderedJson{{"kind", "player.suggest_rule"}, {"suggestionId", "after"}, {"rule", "flanking"}, {"proposedValue", "on"}, {"note", "n"}}),
             true);
    REQUIRE(waitFor([&] { return pat.client->pendingOps() == 0; }));
    for (const auto& [opId, outcome] : pat.client->outcomes()) CHECK(outcome.status == "applied");
}

// The old host and its co-host (decision 2): the old host is a second room service made for the test, as on the old host's computer; the window's joining
// app is its co-host, and the app's own room service becomes the room taken over through it, as on the co-host's computer.
struct OldHostAndCohost {
    EnvFor roomFile{"GRIMOIRE_ROOM_FILE", ":memory:"};
    SessionService& newRoom = SessionService::instance();
    SessionClientService& client = SessionClientService::instance();
    const QString addressesBefore = newRoom.addressesForTests();
    QObject owner;
    SessionService* old = SessionService::createForTests(&owner);
    QElapsedTimer dropped;   // since the old host's computer dropped off the network
    QTemporaryDir files;   // each room keeps itself in a file of its own, as on two computers

    OldHostAndCohost() {
        newRoom.setPortForTests(0);
        newRoom.setPerAddressForTests(1000);
        if (addressesBefore.isEmpty()) newRoom.setAddressesForTests(QStringLiteral("Test network=192.168.77.1"));
        old->setPortForTests(0);
        old->setPerAddressForTests(1000);
        old->setAddressesForTests(QStringLiteral("Test network=192.168.77.1"));
        old->setRoomFileForTests(files.filePath(QStringLiteral("old-room.json")));
        newRoom.setRoomFileForTests(files.filePath(QStringLiteral("new-room.json")));
        old->start(QStringLiteral("Old table"), 0, true, QStringLiteral("host+dm"));   // this computer hosts and is the DM
        REQUIRE(old->running());
        QSettings().remove(QStringLiteral("session/roomKey/127.0.0.1:%1").arg(old->port()));
        client.connectToRoom(QStringLiteral("127.0.0.1"), old->port(), QStringLiteral("Morgan"));
        REQUIRE(waitFor([&] { return old->cohostName() == QStringLiteral("Morgan"); }));
    }
    ~OldHostAndCohost() {
        client.disconnectFromRoom();
        newRoom.stop();
        newRoom.setAddressesForTests(addressesBefore);
        newRoom.setPerAddressForTests(-1);
        newRoom.setPortForTests(-1);
        newRoom.setRoomFileForTests(QString());
    }
    // the old host's computer drops off the network, its room still open on it; the co-host takes the room over after the grace period
    void dropOldHost() {
        QElapsedTimer tick;   // the co-host's copy follows the room at most once a second
        tick.start();
        waitFor([&] { return tick.elapsed() > 1500; }, 3000);
        dropped.start();
        old->dropNetworkForTests();
        REQUIRE(waitFor([&] { return newRoom.running() && newRoom.tookOver(); }, 15000));
    }
};

// The old host comes back after its co-host took the room over (backlog: this had no window test). Its guests gone for 15 seconds and the
// co-host it announced answering there as this very room (the same session id, not ended), its page says so and offers to join the new room;
// joining goes in as the participant it was, and as the DM it was it brings back what it hid. Here the co-host is alone there: a co-host that
// steps down comes back by itself within seconds, so the old host looks once more 25 seconds later before it offers (CONTRACTS.md "The takeover",
// point 6); this one cannot come back, the old host being off the network, and is offered then.
TEST_CASE("the old host finds its room taken over, waits for a co-host alone there to come back, then offers and rejoins it as the DM it was",
          "[app][session][cohost][takeover][decision2]") {
    OldHostAndCohost table;
    REQUIRE(table.old
                ->dmOp(QStringLiteral("dm.add_session_log"), QVariantMap{{"entryId", "l1"}, {"logKind", "custom_note"}, {"text", "The key is under the altar"}})
                .isEmpty());   // only the DM sees the session log: the co-host's copy of the room does not hold it
    table.dropOldHost();
    CHECK(table.old->takenOverBy().isEmpty());
    // alone for 15 seconds, it asks where its co-host said it would be, and that is its own room with the co-host alone in it: not offered yet
    CHECK_FALSE(waitFor([&] { return !table.old->takenOverBy().isEmpty(); }, static_cast<int>(25000 - table.dropped.elapsed())));
    REQUIRE(waitFor([&] { return !table.old->takenOverBy().isEmpty(); }, 30000));
    CHECK(table.old->takenOverBy() == QStringLiteral("Morgan"));

    CHECK(table.old->hasSavedRoom());
    table.old->joinTakenOverRoom();
    CHECK_FALSE(table.old->running());
    CHECK_FALSE(table.old->hasSavedRoom());   // the room goes on over there: not offered to be opened here again (as on the phone)
    auto restored = [&] {
        for (const QVariant& e : table.client.sessionLog())   // what the DM sees there: the co-host that hosts it sees none of it
            if (e.toMap().value("text").toString() == QStringLiteral("The key is under the altar")) return true;
        return false;
    };
    REQUIRE(waitFor([&] { return table.client.connected() && restored(); }, 10000));
    bool dmBack = false;
    for (const QVariant& p : table.client.participants())
        if (p.toMap().value("self").toBool()) dmBack = p.toMap().value("dm").toBool();
    CHECK(dmBack);
}

TEST_CASE("the old host offers at once to join the room taken over when someone went on there with the co-host",
          "[app][session][cohost][takeover][decision2]") {
    OldHostAndCohost table;
    RawPeer pat("pat");
    pat.connectTo(QStringLiteral("127.0.0.1"), table.old->port());
    REQUIRE(waitFor([&] { return pat.connected() && pat.client->cohostAnnouncement().has_value(); }));
    table.dropOldHost();
    REQUIRE(waitFor([&] { return !pat.connected(); }));
    const auto where = pat.client->followCohost();
    REQUIRE(where.has_value());
    pat.connectTo(QString::fromStdString(where->first), where->second);
    REQUIRE(waitFor([&] { return pat.connected(); }, 6000));
    // alone for 15 seconds, it asks there and finds someone gone on with the co-host: offered then, not after a wait for the co-host to come back
    REQUIRE(waitFor([&] { return !table.old->takenOverBy().isEmpty(); }, 25000));
    CHECK(table.dropped.elapsed() < 25000);
    CHECK(table.newRoom.running());   // the co-host has guests: it stays
}

// The phone's step-down (CONTRACTS.md "The takeover", point 7): a co-host alone in the room it took over looks every 10 seconds whether the old host
// answers again where it joined, over a sealed connection that must show the room key it kept for that address. Another device answering there with
// the same session id (which every participant sees) does not move it; the old host itself does: the co-host closes its room and goes back as the
// participant it was, and the old host, with its guest back, offers nothing.
TEST_CASE("a co-host left alone in the room it took over steps back down when the old host is back, and not for another room in its place",
          "[app][session][cohost][takeover][decision2]") {
    OldHostAndCohost table;
    const int oldPort = table.old->port();
    std::string sessionId;
    {
        auto look = connectedTo(oldPort);
        look->write(kPeek);
        REQUIRE(waitFor([&] { return look->canReadLine(); }));
        sessionId = OrderedJson::parse(look->readLine().toStdString())["sessionId"].get<std::string>();
    }
    table.dropOldHost();

    SessionHost::Options o;   // another room on the old host's address, with the same session id and a key of its own
    o.sessionId = sessionId;
    o.sealed = SessionHost::Sealing::Optional;
    TestRoom impostor(std::move(o));
    impostor.close();
    REQUIRE(impostor.listenAgain(oldPort));
    CHECK_FALSE(waitFor([&] { return !table.newRoom.running(); }, 12000));   // one look at least, and the room taken over stays
    CHECK_FALSE(table.client.connected());
    CHECK(table.newRoom.hasSavedRoom());   // the room taken over keeps itself, as any room does
    impostor.close();

    REQUIRE(table.old->listenAgainForTests());   // the old host's computer is back on the network, its room as it was
    REQUIRE(waitFor([&] { return !table.newRoom.running() && table.client.connected(); }, 15000));
    CHECK(table.client.roomName() == QStringLiteral("Old table"));
    CHECK_FALSE(table.newRoom.hasSavedRoom());   // the room it gave back is not offered to be opened again (as on the phone)
    REQUIRE(waitFor([&] { return table.old->connected() == 1; }));
    int morgans = 0;
    for (const QVariant& p : table.old->participants())
        if (p.toMap().value("nickname").toString() == QStringLiteral("Morgan")) ++morgans;
    CHECK(morgans == 1);   // back as the participant it was, not a new one
    CHECK(table.old->takenOverBy().isEmpty());
}

// The campaign's DM device seated on proof of its key (CONTRACTS.md "The campaign's DM device", decision of 2026-11-29): a campaign made here keeps
// this device's key; a room linked to it challenges the joining device, which answers with its secret and is the DM at once, with no click.
TEST_CASE("a campaign's DM device that proves its key is seated as DM the moment it joins", "[app][session][decision2][dmproof]") {
    QTemporaryDir dir;
    const EnvFor campaignsFile("GRIMOIRE_CAMPAIGNS_FILE", (dir.path() + QStringLiteral("/campaigns.json")).toUtf8());
    OpenRoom room("1000", ":memory:", "host");   // this computer only hosts: the DM is the joining app (the same device, in the test)
    REQUIRE(room.service.running());
    CampaignViewModel campaigns;
    const QString id = campaigns.createCampaign(QStringLiteral("Ash Road"));
    CHECK(campaigns.dmDeviceKeyOf(id) == deviceidentity::publicKeyText());   // made here: this device's key too
    room.service.setCampaignDmDevice(campaigns.dmDeviceOf(id), campaigns.dmDeviceKeyOf(id));
    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), room.service.port(), QStringLiteral("Morgan"));
    QVariantMap morgan;
    REQUIRE(waitFor([&] {
        for (const QVariant& p : room.service.participants())
            if (p.toMap().value("nickname").toString() == QStringLiteral("Morgan")) morgan = p.toMap();
        return morgan.value("dm").toBool();
    }));
    CHECK_FALSE(morgan.value("requestedDm").toBool());   // nothing left for the host to allow
    campaigns.deleteCampaign(id);
}

// ── LIVE-HOTSPOT-001: a room opens on the network the players are on, a router's or a hotspot, with no internet and whoever hosts ──

TEST_CASE("a room opens on the network its host picks, and its code is that network's address", "[app][session][req-LIVE-HOTSPOT-001]") {
    SessionService& service = SessionService::instance();
    struct Reset {
        ~Reset() {
            SessionService::instance().setAddressesForTests(QString());
            SessionService::instance().chooseAddress(QString());
        }
    } reset;
    SessionService::instance().setPortForTests(0);
    EnvFor roomFile("GRIMOIRE_ROOM_FILE", ":memory:");
    const auto open = [&](const QString& roomName) {
        service.start(roomName, 0, true, QStringLiteral("host+dm"));
        REQUIRE(service.running());
    };

    // this computer is on a router and also makes a hotspot, and has a virtual switch that no player is on
    SessionService::instance().setAddressesForTests(
        QStringLiteral("Wi-Fi=192.168.1.20,Local Area Connection* 10=192.168.137.1,vEthernet (Default Switch)=172.28.80.1"));
    const QVariantList rows = service.addresses();
    REQUIRE(rows.size() == 3);
    CHECK(rows[0].toMap().value("address").toString() == QStringLiteral("192.168.1.20"));
    CHECK(rows[1].toMap().value("hotspot").toBool());
    CHECK(rows[2].toMap().value("address").toString() == QStringLiteral("172.28.80.1"));   // the virtual one last
    CHECK(service.chosenAddress() == QStringLiteral("192.168.1.20"));   // the best, when nobody chose

    service.chooseAddress(QStringLiteral("192.168.137.1"));   // the players are on the hotspot
    open(QStringLiteral("Hotspot table"));
    CHECK(service.address() == QStringLiteral("192.168.137.1"));
    CHECK(service.roomCode().toStdString() == encodeRoomCode("192.168.137.1"));
    service.stop();

    service.chooseAddress(QStringLiteral("10.9.9.9"));   // not a network this computer is on: the best is used
    open(QStringLiteral("Router table"));
    CHECK(service.address() == QStringLiteral("192.168.1.20"));
    service.stop();

    // on a phone's hotspot and nothing else: no router, no internet, and it is enough
    SessionService::instance().setAddressesForTests(QStringLiteral("Wi-Fi=192.168.43.2"));
    service.chooseAddress(QString());
    open(QStringLiteral("Phone hotspot table"));
    CHECK(service.address() == QStringLiteral("192.168.43.2"));
    CHECK(service.roomCode().toStdString() == encodeRoomCode("192.168.43.2"));
    service.stop();

    // on no network at all: said, with what to do, and no room is half-opened
    SessionService::instance().setAddressesForTests(QStringLiteral("lo=127.0.0.1"));
    service.start(QStringLiteral("Nowhere"), 0, true, QStringLiteral("host+dm"));
    CHECK_FALSE(service.running());
    CHECK(service.error().contains(QStringLiteral("hotspot")));
    SessionService::instance().setPortForTests(-1);
}

// ── LIVE-AUTH-001, LIVE-AUTH-004: a computer that only hosts is given no DM authority and none of the DM's secrets ────────────────

namespace {

QByteArray helloAs(const char* id, const char* capabilities) {
    return QByteArrayLiteral("{\"type\":\"hello\",\"participantId\":\"") + id + QByteArrayLiteral("\",\"token\":null,\"nickname\":\"") + id +
           QByteArrayLiteral("\",\"requestedCapabilities\":[") + capabilities + QByteArrayLiteral("]}\n");
}

QByteArray opFrame(int seq, const QByteArray& body) {
    return QByteArrayLiteral("{\"type\":\"op\",\"op\":{\"opId\":\"o") + QByteArray::number(seq) + QByteArrayLiteral("\",\"seq\":") + QByteArray::number(seq) +
           QByteArrayLiteral(",\"body\":") + body + QByteArrayLiteral("}}\n");
}

// the DM, on another device, sets up what only the DM may know: a hidden monster with its exact hit points, and a reward for a player
void dmKeepsSecrets(SessionService& service, QTcpSocket& dm, QTcpSocket& player) {
    player.write(helloAs("p2", "\"player\""));
    REQUIRE(waitFor([&] { return player.bytesAvailable() > 0; }));
    dm.write(helloAs("dm1", "\"dm\",\"player\""));
    REQUIRE(waitFor([&] { return dm.bytesAvailable() > 0; }));
    REQUIRE(service.dmOp(QStringLiteral("host.assign_capabilities"), QVariantMap{{"participantId", "dm1"}, {"capabilities", QVariantList{"player", "dm"}}})
                .isEmpty());
    dm.readAll();
    dm.write(opFrame(
        1, QByteArrayLiteral(
               "{\"kind\":\"dm.activate_encounter\",\"encounter\":{\"id\":\"e\",\"name\":\"Vault\",\"combatants\":[{\"id\":\"boss\",\"name\":\"The Lich of "
               "Harrow\","
               "\"hpState\":\"healthy\",\"ac\":21,\"visibility\":{\"name\":false,\"hpState\":false,\"exactHp\":false,\"ac\":false,\"conditions\":false}}]}}")));
    dm.write(opFrame(
        2, QByteArrayLiteral(
               "{\"kind\":\"dm.grant_reward\",\"rewardId\":\"r1\",\"targetId\":\"p2\",\"rewardKind\":\"campaign_boon\",\"label\":\"Ring of the Ash Queen\"}")));
    dm.write(opFrame(
        3, QByteArrayLiteral("{\"kind\":\"dm.add_session_log\",\"entryId\":\"l1\",\"logKind\":\"custom_note\",\"text\":\"The key is under the altar\"}")));
    QByteArray answers;
    REQUIRE(waitFor([&] {
        answers += dm.readAll();
        return answers.count("\"status\":\"applied\"") >= 3;
    }));
    pump(200);
}

}   // namespace

TEST_CASE("a room this computer only hosts shows it none of the DM's secrets, and one it also DMs shows them",
          "[app][session][req-LIVE-AUTH-004][req-LIVE-AUTH-001]") {
    SECTION("host only") {
        OpenRoom room("1000", ":memory:", "host");
        REQUIRE(room.service.running());
        REQUIRE_FALSE(room.service.localIsDm());   // hosting alone gave no DM authority
        CHECK_FALSE(room.service.dmOp(QStringLiteral("dm.next_turn"), QVariantMap()).isEmpty());   // and the host's own DM operations are refused
        auto dm = connectedTo(room.service.port());
        auto player = connectedTo(room.service.port());
        dmKeepsSecrets(room.service, *dm, *player);
        CHECK(room.service.rewards().isEmpty());   // a reward the DM gave a player
        CHECK(room.service.sessionLog().isEmpty());   // the DM's recap
        CHECK(room.service.effects().isEmpty());
        CHECK(room.service.requests().isEmpty());
        CHECK(room.service.suggestions().isEmpty());
        CHECK(room.service.vitalsFor(QStringLiteral("anything")).value("known").toBool() == false);
        for (const QVariant& p : room.service.participants()) CHECK(p.toMap().value("character").toString().isEmpty());
        CHECK(room.service.participants().size() == 2);   // who is in the room is the host's to know
    }
    SECTION("host and DM") {
        OpenRoom room;
        REQUIRE(room.service.running());
        REQUIRE(room.service.localIsDm());
        auto dm = connectedTo(room.service.port());
        auto player = connectedTo(room.service.port());
        dmKeepsSecrets(room.service, *dm, *player);
        CHECK(room.service.rewards().size() == 1);   // the same room, seen by its DM
        CHECK(room.service.sessionLog().size() >= 1);
    }
}

// ── LIVE-SEC-003: the host's page says how much of the room is protected, and the host can require protection ─────────────────────

TEST_CASE("the host's page says how many connected devices are not protected, and a room that requires protection turns a plain device away",
          "[app][session][sealed][req-LIVE-SEC-003]") {
    SECTION("optional: a plain device is counted, a protected one is not") {
        App app(QUrl(), QStringLiteral("live"));
        app.wait(QStringLiteral("trustNotice"));
        OpenRoom room;
        REQUIRE(room.service.running());
        auto phone = connectedTo(room.service.port());   // an older app: a plain hello
        phone->write(helloOf(1));
        REQUIRE(waitFor([&] { return phone->bytesAvailable() > 0; }));
        REQUIRE(waitFor([&] { return room.service.unprotected() == 1; }));
        QQuickItem* label = app.wait(QStringLiteral("roomProtection"));
        CHECK(label->property("text").toString().contains(QStringLiteral("1 connected device is not protected")));

        // a copy of this app joins: it seals itself, nothing typed, and the count does not change
        auto& joiner = SessionClientService::instance();
        joiner.connectToRoom(QStringLiteral("127.0.0.1"), room.service.port(), QStringLiteral("Quillfeather the Patient"));
        REQUIRE(waitFor([&] { return joiner.connected(); }));
        CHECK(joiner.protectedConnection());
        CHECK(room.service.unprotected() == 1);
        joiner.disconnectFromRoom();
        pump(200);

        // the plain device leaves: the page says that everything connected is protected (nothing is connected at all, so it says nothing about it)
        phone->disconnectFromHost();
        REQUIRE(waitFor([&] { return room.service.unprotected() == 0; }));
        // and the same joiner back in: every device connected is protected
        joiner.connectToRoom(QStringLiteral("127.0.0.1"), room.service.port(), QStringLiteral("Quillfeather the Patient"));
        REQUIRE(waitFor([&] { return joiner.connected(); }));
        REQUIRE(waitFor([&] {
            return app.wait(QStringLiteral("roomProtection"))->property("text").toString().contains(QStringLiteral("Every connected device is protected"));
        }));
        joiner.disconnectFromRoom();
        pump(200);
    }
    SECTION("required: a plain device is turned away, naming the sealed packet, and a protected one joins") {
        SessionService::instance().setRequireProtection(true);
        struct Reset {
            ~Reset() { SessionService::instance().setRequireProtection(false); }
        } reset;
        OpenRoom room;
        REQUIRE(room.service.running());
        auto phone = connectedTo(room.service.port());
        phone->write(helloOf(1));
        QByteArray heard;
        REQUIRE(waitFor([&] {
            heard += phone->readAll();
            return heard.contains("sealed");
        }));
        CHECK(heard.contains("\"unsupported-packet\""));
        CHECK(heard.contains("Update the app"));
        CHECK(room.service.participants().isEmpty());   // nobody was let in by it

        auto& joiner = SessionClientService::instance();
        joiner.connectToRoom(QStringLiteral("127.0.0.1"), room.service.port(), QStringLiteral("Quillfeather the Patient"));
        REQUIRE(waitFor([&] { return joiner.connected(); }));
        CHECK(joiner.protectedConnection());
        joiner.disconnectFromRoom();
        pump(200);
    }
}

// ── the room panel on the live play page keeps every line inside itself ──────────────────────────────────────────────────────

namespace {

// every showing item under the panel that reaches past the panel's right edge (a wide child of a layout holds all its siblings at its own width, and the page's text
// then runs off the window)
std::vector<std::string> pokingOutOf(QQuickItem* panel) {
    std::vector<std::string> out;
    std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
        if (!item->isVisible() || item->width() <= 0) return;
        const QPointF at = item->mapToItem(panel, QPointF(0, 0));
        if (at.x() + item->width() > panel->width() + 1) {
            out.push_back(std::string(item->metaObject()->className()) + " " + item->property("text").toString().left(30).toStdString() + " reaches " +
                          std::to_string(static_cast<int>(at.x() + item->width() - panel->width())) + " px past the panel");
        }
        for (QQuickItem* child : item->childItems()) walk(child);
    };
    for (QQuickItem* child : panel->childItems()) walk(child);
    return out;
}

}   // namespace

TEST_CASE("the room panel keeps every line inside itself, whatever the window size and whichever part of it is showing", "[app][session][layout]") {
    // a computer with a virtual network beside its own: the panel then offers the networks by name, and these names are longer than a narrow panel
    struct Networks {
        Networks() { SessionService::instance().setAddressesForTests(QStringLiteral("Ethernet=10.1.0.4,vEthernet (Default Switch)=172.28.112.1")); }
        ~Networks() { SessionService::instance().setAddressesForTests(QString()); }
    } networks;
    for (const QSize size : {QSize(1500, 1000), QSize(1100, 800), QSize(900, 700)}) {
        INFO("window " << size.width() << " x " << size.height());
        App app(QUrl(), QStringLiteral("live"));
        app.window->resize(size);
        app.wait(QStringLiteral("trustNotice"));
        pump(400);
        QQuickItem* roomLabel = app.findText(QStringLiteral("Room"));
        REQUIRE(roomLabel != nullptr);
        QQuickItem* panel = roomLabel->parentItem()->parentItem()->parentItem();   // Label -> row -> column -> the panel's frame
        REQUIRE(panel->width() > 100);

        REQUIRE(app.shown(QStringLiteral("roomNetwork")));
        const auto stray = pokingOutOf(panel);
        for (const auto& s : stray) WARN("hosting, before a room is open: " << s);
        CHECK(stray.empty());

        app.clickText(QStringLiteral("Join a room"));
        pump(300);
        const auto strayJoining = pokingOutOf(panel);
        for (const auto& s : strayJoining) WARN("joining: " << s);
        CHECK(strayJoining.empty());
        {   // a join that stops with a whole sentence of a reason (here: the room's key is not the one remembered)
            OpenRoom other;
            REQUIRE(other.service.running());
            const QString keyName = QStringLiteral("session/roomKey/127.0.0.1:%1").arg(other.service.port());
            QSettings().setValue(keyName, QStringLiteral("a key this room does not have"));
            auto& joiner = SessionClientService::instance();
            joiner.connectToRoom(QStringLiteral("127.0.0.1"), other.service.port(), QStringLiteral("Quillfeather the Patient"));
            REQUIRE(waitFor([&] { return joiner.roomKeyChanged(); }));
            pump(200);
            const auto strayStopped = pokingOutOf(panel);
            for (const auto& s : strayStopped) WARN("a join that stopped: " << s);
            CHECK(strayStopped.empty());
            joiner.disconnectFromRoom();
            QSettings().remove(keyName);
        }
        app.clickText(QStringLiteral("Run a fight here"));
        pump(300);

        OpenRoom room;
        REQUIRE(room.service.running());
        auto phone = connectedTo(room.service.port());
        phone->write(helloOf(1));
        REQUIRE(waitFor([&] { return phone->bytesAvailable() > 0; }));
        pump(400);
        const auto strayOpen = pokingOutOf(panel);
        for (const auto& s : strayOpen) WARN("room open: " << s);
        CHECK(strayOpen.empty());
    }
}

TEST_CASE("an open room takes connections on the network it was opened on and from this computer, and the protection switch does not move under it",
          "[app][session][security]") {
    // the room is told it is on a network this computer is not really on, so any real address of this computer is "another network"
    SessionService::instance().setAddressesForTests(QStringLiteral("Hotspot=192.168.43.2"));
    SessionService::instance().chooseAddress(QString());
    {
        OpenRoom room;
        REQUIRE(room.service.running());
        auto local = connectedTo(room.service.port());   // this computer itself: taken
        local->write("{\"type\":\"peek\"}\n");
        REQUIRE(waitFor([&] { return local->bytesAvailable() > 0; }, 5000));

        QHostAddress elsewhere;
        for (const QHostAddress& a : QNetworkInterface::allAddresses()) {
            if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback()) {
                elsewhere = a;
                break;
            }
        }
        if (!elsewhere.isNull()) {   // a computer on no network has no other way in to try
            auto closed = std::make_shared<bool>(false);
            QTcpSocket other;
            QObject::connect(&other, &QTcpSocket::disconnected, [closed] { *closed = true; });
            other.connectToHost(elsewhere, static_cast<quint16>(room.service.port()));
            CHECK(waitFor([&] { return *closed || other.state() == QAbstractSocket::UnconnectedState; }, 5000));
            CHECK(other.bytesAvailable() == 0);
        }

        const bool before = room.service.requireProtection();
        room.service.setRequireProtection(!before);   // while the room is open: not taken
        CHECK(room.service.requireProtection() == before);
    }
    SessionService::instance().setAddressesForTests(QString());
}

// backlog 3/09 (found 2026-11-16): the switches the tests used to open rooms worked in the program people run too, one of them lifting the limit on
// connections per address. The tests set them on the service now; the environment says nothing to it.
TEST_CASE("the environment cannot change the room's networks, port or connection limit", "[app][session][security]") {
    EnvFor addresses("GRIMOIRE_ROOM_ADDRESSES", "Planted=10.99.99.99");
    EnvFor perAddress("GRIMOIRE_SESSION_PER_ADDRESS", "100000");
    EnvFor port("GRIMOIRE_SESSION_PORT", "1");
    SessionService& service = SessionService::instance();
    bool planted = false;
    for (const QVariant& a : service.addresses()) planted = planted || a.toMap().value("address").toString() == QStringLiteral("10.99.99.99");
    CHECK_FALSE(planted);
    CHECK(service.addressesForTests().isEmpty());
}

TEST_CASE("the DM's page sends the linked campaign's session prep from a guest's row, full or blocked", "[app][session][prep][decision3]") {
    QTemporaryDir dir;
    const EnvFor prepsFile("GRIMOIRE_RECEIVED_PREPS_FILE", (dir.path() + QStringLiteral("/preps.json")).toUtf8());
    App app(QUrl(), QStringLiteral("live"));
    OpenRoom room;
    REQUIRE(room.service.running());
    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), room.service.port(), QStringLiteral("Pat"));
    REQUIRE(waitFor([&] { return client.connected(); }));
    QString pat;
    for (const QVariant& p : room.service.participants())
        if (p.toMap().value("nickname").toString() == QStringLiteral("Pat")) pat = p.toMap().value("id").toString();
    REQUIRE_FALSE(pat.isEmpty());
    QQuickItem* live = app.wait(QStringLiteral("livePlayPage"));
    QObject* campaigns = live->property("campaigns").value<QObject*>();
    REQUIRE(campaigns != nullptr);
    QString id;
    REQUIRE(QMetaObject::invokeMethod(campaigns, "createCampaign", Q_RETURN_ARG(QString, id), Q_ARG(QString, QStringLiteral("Ash Road"))));
    CHECK(room.service
              .dmOp(QStringLiteral("dm.select_campaign"), QVariantMap{{"campaignRevision", 1},
                                                                      {"policy", QVariantMap{{"campaignId", id},
                                                                                             {"name", "Ash Road"},
                                                                                             {"bannedPackIds", QVariantList()},
                                                                                             {"bannedSubclassIds", QVariantList()},
                                                                                             {"requiredPacks", QVariantList()}}}})
              .isEmpty());
    pump(300);
    app.click(app.wait(QStringLiteral("sendPrep_") + pat));
    pump(300);
    app.click(app.wait(QStringLiteral("sendPrepBlocked")));
    REQUIRE(waitFor([&] { return !client.receivedPreps().isEmpty(); }));
    CHECK(client.receivedPreps().first().toMap().value("locked").toBool());
    CHECK(app.text(QStringLiteral("hostPrepNote")).contains(QStringLiteral("Session prep sent to Pat (blocked).")));
    QMetaObject::invokeMethod(campaigns, "deleteCampaign", Q_ARG(QString, id));
    client.disconnectFromRoom();
    REQUIRE(waitFor([&] { return !client.connected(); }));
}

// found in the phone session's cross-platform test (Grimoire log, step 190): the phones listed the desktop host as "DM (disconnected)" while it ran the
// room. A phone's host joins its own room from its own app; this computer takes part without a connection, so it is marked present itself.
TEST_CASE("a joined app sees this computer's DM as connected, and the room's count and Max players are still about the players", "[app][session][present]") {
    OpenRoom room;
    REQUIRE(room.service.running());
    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), room.service.port(), QStringLiteral("Pat"));
    REQUIRE(waitFor([&] { return client.connected(); }));
    QVariantMap dm;
    for (const QVariant& p : client.participants())
        if (p.toMap().value("dm").toBool()) dm = p.toMap();
    REQUIRE_FALSE(dm.isEmpty());
    CHECK(dm.value("connected").toBool());
    CHECK(room.service.connected() == 1);   // "1 connected" on the hosting page: Pat, not this computer
    client.disconnectFromRoom();
    REQUIRE(waitFor([&] { return !client.connected(); }));

    // Max players 1: one player gets in, the next is turned away; this computer's own place is not one of them
    room.service.stop();   // start() keeps a running room as it is
    room.service.start(QStringLiteral("Test room"), 1, true, QStringLiteral("host+dm"));
    REQUIRE(room.service.running());
    auto first = connectedTo(room.service.port());
    first->write(helloOf(1));
    REQUIRE(waitFor([&] { return first->bytesAvailable() > 0; }));
    CHECK(QString::fromUtf8(first->readAll()).contains(QStringLiteral("\"welcome\"")));
    auto second = connectedTo(room.service.port());
    second->write(helloOf(2));
    REQUIRE(waitFor([&] { return second->bytesAvailable() > 0; }));
    CHECK(QString::fromUtf8(second->readAll()).contains(QStringLiteral("This room is full.")));
}

// Audit of 2026-12-07, finding 5: turned away before any welcome, the app still waited five seconds for the host and then looked for the room's
// co-host in a room it had never been shown: a read of a member that is not there, which ended the app.
TEST_CASE("an app the room turns away stays up when the wait for the host runs out", "[app][session][security]") {
    OpenRoom room;
    room.service.stop();   // start() keeps a running room as it is
    room.service.start(QStringLiteral("Test room"), 1, true, QStringLiteral("host+dm"));
    REQUIRE(room.service.running());
    QSettings().remove(QStringLiteral("session/roomKey/127.0.0.1:%1").arg(room.service.port()));   // a new room on this port, as OpenRoom says
    auto first = connectedTo(room.service.port());
    first->write(helloOf(1));
    REQUIRE(waitFor([&] { return first->bytesAvailable() > 0; }));   // the one place is taken

    auto& client = SessionClientService::instance();
    struct Disconnector {
        ~Disconnector() { SessionClientService::instance().disconnectFromRoom(); }
    } disconnector;
    client.connectToRoom(QStringLiteral("127.0.0.1"), room.service.port(), QStringLiteral("Pat"));
    const bool told = waitFor([&] { return client.error().contains(QStringLiteral("full")); });
    INFO("the app says: " << client.error().toStdString());
    REQUIRE(told);
    pump(6000);   // past the five seconds an app waits for a host that went quiet
    CHECK_FALSE(client.connected());
    CHECK(client.nowHosting().isEmpty());
    CHECK(client.error().contains(QStringLiteral("full")));   // the room's reason stays shown, not the closed socket

    // the room's no is an answer: the app does not ask again every second on its own, even once a place frees up; Join asks again
    first->abort();
    pump(4000);
    CHECK_FALSE(client.connected());
    CHECK(client.error().contains(QStringLiteral("Join")));
    client.connectToRoom(QStringLiteral("127.0.0.1"), room.service.port(), QStringLiteral("Pat"));
    CHECK(waitFor([&] { return client.connected(); }));
}

// Audit of 2026-12-07, finding 18: nothing checked what waited to be written to a device that does not read, so one that asked for its view in a
// loop grew the host's memory without end. It is closed once too much waits (16 MB in a room; 256 KB here, so the case is quick).
TEST_CASE("a device that stops reading is closed once too much waits for it", "[app][session][security]") {
    OpenRoom room;
    room.service.setMaxUnsentBytesForTests(256 * 1024);
    struct Reset {
        SessionService& s;
        ~Reset() { s.setMaxUnsentBytesForTests(0); }
    } reset{room.service};
    auto greedy = connectedTo(room.service.port());
    greedy->setReadBufferSize(4096);   // it stops taking what it is sent once a little waits unread
    greedy->write(helloOf(1));
    REQUIRE(waitFor([&] { return room.service.connected() == 1; }));
    QByteArray again;
    for (int i = 0; i < 20000; ++i) again += "{\"type\":\"resync\"}\n";
    greedy->write(again);
    CHECK(waitFor([&] { return room.service.connected() == 0; }, 20000));
}
