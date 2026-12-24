// Session prep in the window (decision 3 of 2026-11-25; CONTRACTS.md, "Session prep and device identity"): the DM builds a campaign's prep,
// exports it or sends it sealed to a device in the room; the joining app keeps what it receives, one per campaign and sending device, and
// shows a blocked one only as locked.
#include "ui/CampaignViewModel.h"
#include "ui/DeviceIdentity.h"
#include "ui/SessionClientService.h"
#include "ui/tests/EnvFor.h"
#include "ui/tests/TestRoom.h"
#include "core/ruleset/dnd5e/live/SessionPrep.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QUrl>

#include <functional>

using namespace grimoire;

namespace {
bool waitUntil(const std::function<bool()>& condition, int timeoutMs = 3000) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > timeoutMs) return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return true;
}
OrderedJson envelopeOf(const QString& text) { return OrderedJson::parse(text.toStdString()); }
} // namespace

TEST_CASE("a campaign's session prep is its declared parts, each newer than the last, and an export can be updated", "[ui][prep][decision3]") {
    QTemporaryDir dir;
    const EnvFor campaignsFile("GRIMOIRE_CAMPAIGNS_FILE", (dir.path() + QStringLiteral("/campaigns.json")).toUtf8());
    CampaignViewModel campaigns;
    const QString id = campaigns.createCampaign(QStringLiteral("Ash Road"));
    campaigns.setNotes(id, QStringLiteral("The bridge is out."));
    campaigns.addQuest(id, QStringLiteral("Find the bell"));

    const OrderedJson first = envelopeOf(campaigns.prepEnvelope(id, QStringLiteral("blocked")));
    CHECK(first["format"] == "grimoire-session-prep");
    CHECK(first["campaignId"] == id.toStdString());
    CHECK(first["campaignName"] == "Ash Road");
    CHECK(first["rulesetId"] == "dnd5e-2014");   // a campaign that names none plays the default edition
    CHECK(first["view"] == "blocked");
    CHECK(first["from"]["deviceId"] == deviceidentity::deviceId().toStdString());
    CHECK(first["payload"]["notes"] == "The bridge is out.");
    CHECK(first["payload"]["quests"].size() == 1);
    const OrderedJson second = envelopeOf(campaigns.prepEnvelope(id, QStringLiteral("full")));
    CHECK(second["revision"].get<int>() == first["revision"].get<int>() + 1);

    const QUrl file = QUrl::fromLocalFile(dir.filePath(QStringLiteral("ash.grimoire-prep")));
    CHECK(campaigns.exportPrep(id, QStringLiteral("blocked"), file).isEmpty());
    QFile written(file.toLocalFile());
    REQUIRE(written.open(QIODevice::ReadOnly));
    const OrderedJson exported = OrderedJson::parse(written.readAll().toStdString());
    written.close();
    CHECK(exported["view"] == "blocked");
    CHECK(campaigns.updateExportedPrep(id).isEmpty());   // the same file, written again one revision on
    REQUIRE(written.open(QIODevice::ReadOnly));
    const OrderedJson updated = OrderedJson::parse(written.readAll().toStdString());
    CHECK(updated["revision"].get<int>() == exported["revision"].get<int>() + 1);
    CHECK(updated["view"] == "blocked");
    campaigns.deleteCampaign(id);
}

TEST_CASE("a prep sent through the room arrives sealed to this device, is kept, and a blocked one shows only as locked", "[ui][prep][decision3]") {
    QTemporaryDir dir;
    const EnvFor prepsFile("GRIMOIRE_RECEIVED_PREPS_FILE", (dir.path() + QStringLiteral("/preps.json")).toUtf8());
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
    const std::string me = deviceidentity::deviceId().toStdString();
    const OrderedJson devices = room.host().projectState("dm")["devices"];
    REQUIRE(devices.contains(me));   // this app gave its device key
    CHECK(devices[me] == deviceidentity::publicKeyText().toStdString());

    PrepEnvelope e;
    e.campaignId = "c-ash";
    e.campaignName = "Ash Road";
    e.rulesetId = "dnd5e-2014";
    e.rulesetRevision = "1";
    e.view = "blocked";
    e.fromNickname = "Morgan";
    e.payload = OrderedJson{{"notes", "secret notes"}};
    const sealed::KeyPair dmDevice = sealed::freshKeyPair();
    const std::string box = sealPrepToDevice(e.toJson().dump(), *sealed::key32FromBase64(devices[me].get<std::string>()), dmDevice);
    room.runDmOp(OrderedJson{{"kind", "dm.send_prep"}, {"to", me}, {"sealed", box}});
    REQUIRE(waitUntil([&] { return !client.receivedPreps().isEmpty(); }));
    const QVariantMap row = client.receivedPreps().first().toMap();
    CHECK(row.value("campaignName").toString() == QStringLiteral("Ash Road"));
    CHECK(row.value("from").toString() == QStringLiteral("Morgan"));
    CHECK(row.value("view").toString() == QStringLiteral("blocked"));
    CHECK(row.value("locked").toBool());   // not this campaign's DM here
    CHECK(row.value("why").toString().isEmpty());   // a prep this app can open
    CHECK_FALSE(row.contains("payload"));   // a blocked prep's contents are not handed to the window

    client.disconnectFromRoom();
    REQUIRE(waitUntil([&] { return !client.connected(); }));
    for (int i = 0; i < 20; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

TEST_CASE("a prep file is opened and kept, and a full one can be read", "[ui][prep][decision3]") {
    QTemporaryDir dir;
    const EnvFor prepsFile("GRIMOIRE_RECEIVED_PREPS_FILE", (dir.path() + QStringLiteral("/preps.json")).toUtf8());
    PrepEnvelope e;
    e.campaignId = "c-file";
    e.campaignName = "From a file";
    e.rulesetId = "dnd5e-2014";
    e.view = "full";
    e.fromNickname = "Morgan";
    e.payload = OrderedJson{{"notes", "shared notes"}};
    const QString path = dir.filePath(QStringLiteral("shared.grimoire-prep"));
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(e.toJson().dump()));
    out.close();
    auto& client = SessionClientService::instance();
    CHECK(client.openPrepFile(QUrl::fromLocalFile(path)).isEmpty());
    QVariantMap row;
    for (const QVariant& r : client.receivedPreps())
        if (r.toMap().value("campaignId").toString() == QStringLiteral("c-file")) row = r.toMap();
    REQUIRE_FALSE(row.isEmpty());
    CHECK_FALSE(row.value("locked").toBool());
    CHECK(row.value("payload").toMap().value("notes").toString() == QStringLiteral("shared notes"));   // full: readable at once
    QFile broken(dir.filePath(QStringLiteral("broken.grimoire-prep")));
    REQUIRE(broken.open(QIODevice::WriteOnly));
    broken.write("{\"format\":\"something else\"}");
    broken.close();
    CHECK(client.openPrepFile(QUrl::fromLocalFile(broken.fileName())) == QStringLiteral("This is not a session prep this app can read."));
}

// Audit of 2026-12-24, 8 and 9: a file that could not be written or read was passed over in silence, and the next save wrote over it.
TEST_CASE("received preps that cannot be kept are said, and a file that cannot be read is put aside", "[ui][prep][failures]") {
    QTemporaryDir dir;
    const QString exported = dir.filePath(QStringLiteral("prep.json"));
    CampaignViewModel campaigns;
    const QString id = campaigns.createCampaign(QStringLiteral("The Ash Road"));
    REQUIRE(campaigns.exportPrep(id, QStringLiteral("full"), QUrl::fromLocalFile(exported)).isEmpty());
    auto& client = SessionClientService::instance();
    {
        const EnvFor env("GRIMOIRE_RECEIVED_PREPS_FILE", dir.filePath(QStringLiteral("no-such-folder/preps.json")).toUtf8());
        CHECK(client.openPrepFile(QUrl::fromLocalFile(exported)).isEmpty());   // read well: it is the keeping that failed
        CHECK(client.prepProblem().contains(QStringLiteral("could not be kept")));
    }
    const QString kept = dir.filePath(QStringLiteral("preps.json"));
    {
        QFile out(kept);
        REQUIRE(out.open(QIODevice::WriteOnly));
        out.write("[{\"campaignId\": \"The only co");
    }
    const EnvFor env("GRIMOIRE_RECEIVED_PREPS_FILE", kept.toUtf8());
    CHECK(client.prepProblem().contains(QStringLiteral("put aside")));
    QFile aside(kept + QStringLiteral(".damaged"));
    REQUIRE(aside.open(QIODevice::ReadOnly));
    CHECK(aside.readAll().contains("The only co"));
}
