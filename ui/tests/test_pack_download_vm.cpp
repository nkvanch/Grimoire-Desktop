// A pack from a link or a catalog, and an installed pack updated (phone features, Task 7): the view model against a server on this computer (plain http to
// 127.0.0.1 is the one plain address that is allowed). The decisions themselves are in tests/test_pack_catalog.cpp.
#include "ui/ContentService.h"
#include "ui/tests/UiSupport.h"
#include "ui/HomebrewViewModel.h"
#include "ui/PackDownloader.h"

#include "core/storage/HomebrewLibrary.h"
#include "core/io/Sha256.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHash>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>

#include <fstream>
#include <functional>
#include <nlohmann/json.hpp>
#include <sstream>

using apptest::library;

using namespace grimoire;

namespace {

struct Reply {
    int status = 200;
    QByteArray body;
    qint64 declaredLength = -1;   // when set, the Content-Length said instead of the body's size
    bool hang = false;            // send the headers and the body so far, then say nothing more
    QByteArray location;          // a redirect's Location
};

// a tiny web server for the test: answers GET <path> with what was set for it, 404 for anything else
class FakeServer : public QObject {
public:
    FakeServer() {
        REQUIRE(server_.listen(QHostAddress::LocalHost, 0));
        connect(&server_, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* socket = server_.nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] { answer(socket); });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }
    QString url(const QString& path) const { return QStringLiteral("http://127.0.0.1:%1%2").arg(server_.serverPort()).arg(path); }
    void set(const QString& path, Reply reply) { routes_[path] = std::move(reply); }
    int requests = 0;

private:
    void answer(QTcpSocket* socket) {
        const QByteArray request = socket->readAll();
        const QList<QByteArray> parts = request.split(' ');
        if (parts.size() < 2 || parts[0] != "GET") return;
        ++requests;
        const QString path = QString::fromLatin1(parts[1]);
        Reply r = routes_.value(path, Reply{404, "not found"});
        socket->write("HTTP/1.1 " + QByteArray::number(r.status) + " X\r\n" + (r.location.isEmpty() ? QByteArray() : "Location: " + r.location + "\r\n") +
                      "Content-Type: application/json\r\nContent-Length: " + QByteArray::number(r.declaredLength >= 0 ? r.declaredLength : r.body.size()) +
                      "\r\nConnection: close\r\n\r\n");
        socket->write(r.body);
        if (!r.hang) socket->disconnectFromHost();
    }
    QTcpServer server_;
    QHash<QString, Reply> routes_;
};

bool waitFor(const std::function<bool()>& done, int ms = 8000) {
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(5);
    }
    return done();
}

nlohmann::json freshPack() {
    std::ifstream in(std::string(GRIMOIRE_FIXTURES_DIR) + "/parity/cases.json", std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    const nlohmann::json all = nlohmann::json::parse(text.str());
    for (const auto& c : all["cases"]) {
        if (c["id"].get<std::string>() == "package-import/fresh") return c["input"]["pack"];
    }
    FAIL("no fresh pack scenario");
    return {};
}

void clearLibrary() {
    auto& store = library();
    for (const auto& r : store.list()) store.remove(r.type, r.id);
    for (const auto& p : store.listInstalledPackages()) store.removeInstalledPackage(p.id);
}

QByteArray text(const nlohmann::json& j) { return QByteArray::fromStdString(j.dump()); }

} // namespace

TEST_CASE("a link that is not https is refused before any request is made", "[ui][pack-download]") {
    HomebrewViewModel vm;
    vm.downloadPack(QStringLiteral("http://example.org/pack.json"));
    CHECK(vm.downloadState() == QStringLiteral("idle"));
    CHECK(vm.downloadMessage().contains(QStringLiteral("https")));
    CHECK_FALSE(vm.importReview().value("open").toBool());
    vm.downloadPack(QStringLiteral("not a link"));
    CHECK(vm.downloadMessage().contains(QStringLiteral("not a web address")));
}

TEST_CASE("a pack from a link goes to the review, and nothing is installed until it is confirmed", "[ui][pack-download]") {
    clearLibrary();
    FakeServer server;
    server.set(QStringLiteral("/ash.grimoire-pack"), Reply{200, text(freshPack())});
    HomebrewViewModel vm;
    vm.downloadPack(server.url(QStringLiteral("/ash.grimoire-pack")));
    CHECK(vm.downloadState() == QStringLiteral("working"));
    REQUIRE(waitFor([&] { return vm.importReview().value("open").toBool(); }));
    CHECK(vm.importReview().value("name").toString() == QStringLiteral("Ash Kit"));
    CHECK(vm.importReview().value("fileName").toString() == QStringLiteral("ash.grimoire-pack"));
    CHECK(vm.downloadState() == QStringLiteral("idle"));
    CHECK(library().list().empty());   // only looked at
    vm.cancelImport();
    CHECK(library().list().empty());
}

TEST_CASE("a server that does not have it, or is not a pack, says so and installs nothing", "[ui][pack-download]") {
    clearLibrary();
    FakeServer server;
    server.set(QStringLiteral("/junk"), Reply{200, "this is not a pack"});
    HomebrewViewModel vm;
    vm.downloadPack(server.url(QStringLiteral("/missing.json")));
    REQUIRE(waitFor([&] { return vm.downloadState() == QStringLiteral("idle") && !vm.downloadMessage().isEmpty(); }));
    CHECK(vm.downloadMessage().contains(QStringLiteral("404")));
    CHECK_FALSE(vm.importReview().value("open").toBool());

    vm.downloadPack(server.url(QStringLiteral("/junk")));
    REQUIRE(waitFor([&] { return vm.importReview().value("open").toBool(); }));
    CHECK_FALSE(vm.importReview().value("blocking").toStringList().isEmpty());   // opened as a file that cannot be imported, like one picked from the computer
    CHECK(library().list().empty());
    vm.cancelImport();
}

TEST_CASE("a file that says it is over 40 MB is stopped", "[ui][pack-download]") {
    FakeServer server;
    server.set(QStringLiteral("/huge"), Reply{200, "start", 50LL * 1024 * 1024, true});
    HomebrewViewModel vm;
    vm.downloadPack(server.url(QStringLiteral("/huge")));
    REQUIRE(waitFor([&] { return vm.downloadState() == QStringLiteral("idle"); }));
    CHECK(vm.downloadMessage().contains(QStringLiteral("40 MB")));
    CHECK_FALSE(vm.importReview().value("open").toBool());
}

TEST_CASE("a catalog lists what is new, and a pack with the checksum it lists reaches the review while another is refused", "[ui][pack-download]") {
    clearLibrary();
    FakeServer server;
    const QByteArray pack = text(freshPack());
    const std::string good = sha256Hex(std::string_view(pack.constData(), static_cast<size_t>(pack.size())));
    nlohmann::json catalog = {
        {"format", "grimoire-pack-catalog"},
        {"version", 1},
        {"packs",
         nlohmann::json::array({{{"id", "pkg_fixture"},
                                 {"name", "Ash Kit"},
                                 {"version", "1.2.0"},
                                 {"ruleset", "dnd5e-2014"},
                                 {"url", "ash.json"},
                                 {"sha256", good},
                                 {"size", pack.size()}},
                                {{"id", "tampered"}, {"name", "Tampered"}, {"version", "1.0.0"}, {"url", "ash.json"}, {"sha256", std::string(64, 'b')}}})}};
    server.set(QStringLiteral("/packs/catalog.json"), Reply{200, text(catalog)});
    server.set(QStringLiteral("/packs/ash.json"), Reply{200, pack});
    HomebrewViewModel vm;
    vm.loadCatalog(server.url(QStringLiteral("/packs/catalog.json")));
    REQUIRE(waitFor([&] { return vm.catalogEntries().size() == 2; }));
    CHECK(vm.catalogEntries().at(0).toMap().value("status").toString() == QStringLiteral("new"));
    CHECK(vm.catalogEntries().at(0).toMap().value("url").toString() ==
          server.url(QStringLiteral("/packs/ash.json")));   // resolved against the catalog's address
    CHECK(vm.catalogUrl() == server.url(QStringLiteral("/packs/catalog.json")));   // remembered

    vm.downloadCatalogPack(QStringLiteral("tampered"));
    REQUIRE(waitFor([&] { return vm.downloadState() == QStringLiteral("idle") && !vm.downloadMessage().isEmpty(); }));
    CHECK(vm.downloadMessage().contains(QStringLiteral("checksum")));
    CHECK_FALSE(vm.importReview().value("open").toBool());

    vm.downloadCatalogPack(QStringLiteral("pkg_fixture"));
    REQUIRE(waitFor([&] { return vm.importReview().value("open").toBool(); }));
    CHECK(vm.importReview().value("fileName").toString() == QStringLiteral("Ash Kit"));
    CHECK(library().list().empty());
    vm.cancelImport();
}

TEST_CASE("a page that is not a catalog says so", "[ui][pack-download]") {
    FakeServer server;
    server.set(QStringLiteral("/c"), Reply{200, "{\"format\":\"other\"}"});
    HomebrewViewModel vm;
    vm.loadCatalog(server.url(QStringLiteral("/c")));
    REQUIRE(waitFor([&] { return vm.downloadState() == QStringLiteral("idle") && !vm.downloadMessage().isEmpty(); }));
    CHECK(vm.downloadMessage().contains(QStringLiteral("not a Grimoire pack catalog")));
    CHECK(vm.catalogEntries().isEmpty());
}

TEST_CASE("a pack that is installed arrives as an update: its own records are replaced, or kept alongside as copies",
          "[ui][pack-download][update][req-PACK-MGMT-001]") {
    clearLibrary();
    HomebrewViewModel vm;
    const nlohmann::json first = freshPack();
    vm.reviewPackageText(QString::fromUtf8(text(first)), QStringLiteral("v1"));
    REQUIRE(vm.importReview().value("open").toBool());
    CHECK_FALSE(vm.importReview().value("update").toMap().value("available").toBool());   // not installed yet: no update step
    REQUIRE(vm.confirmImport().value("ok").toBool());
    const size_t installed = library().list().size();
    REQUIRE(installed > 0);
    const int ownedBefore = vm.installedPackages().at(0).toMap().value("itemCount").toInt();
    REQUIRE(ownedBefore > 0);

    // a newer version of the same package: one record renamed
    nlohmann::json next = first;
    next["packageVersion"] = "1.3.0";
    std::string renamed;
    for (auto& [key, list] : next["homebrew"].items()) {
        if (!list.is_array() || list.empty() || !list[0].contains("name") || !renamed.empty()) continue;
        list[0]["name"] = "Renamed in 1.3";
        renamed = key + ":" + list[0]["id"].get<std::string>();
    }
    REQUIRE_FALSE(renamed.empty());
    vm.reviewPackageText(QString::fromUtf8(text(next)), QStringLiteral("v2"));
    REQUIRE(vm.importReview().value("open").toBool());
    const QVariantMap update = vm.importReview().value("update").toMap();
    REQUIRE(update.value("available").toBool());
    CHECK(update.value("installedVersion").toString() == QStringLiteral("1.2.0"));
    CHECK(update.value("incomingVersion").toString() == QStringLiteral("1.3.0"));
    CHECK(update.value("newer").toBool());

    // Keep both: the conflicting record comes in as a copy; the library grows
    vm.chooseUpdate(QStringLiteral("copy"));
    bool copy = false;
    for (const QVariant& c : vm.importReview().value("conflicts").toList()) copy = copy || c.toMap().value("choice").toString() == QStringLiteral("copy");
    CHECK(copy);

    // Update: the same record is replaced where it is, no copy is made
    vm.chooseUpdate(QStringLiteral("update"));
    bool replace = false, anyCopy = false;
    for (const QVariant& c : vm.importReview().value("conflicts").toList()) {
        replace = replace || c.toMap().value("choice").toString() == QStringLiteral("replace");
        anyCopy = anyCopy || c.toMap().value("choice").toString() == QStringLiteral("copy");
    }
    CHECK(replace);
    CHECK_FALSE(anyCopy);
    vm.acknowledgeImportInUse(true);
    const QVariantMap done = vm.confirmImport();
    CHECK(done.value("ok").toBool());
    CHECK(library().list().size() == installed);   // nothing added: replaced in place
    bool foundRenamed = false;
    for (const auto& r : library().list()) foundRenamed = foundRenamed || r.name == "Renamed in 1.3";
    CHECK(foundRenamed);
    CHECK(vm.installedPackages().size() == 1);
    CHECK(vm.installedPackages().at(0).toMap().value("itemCount").toInt() ==
          ownedBefore);   // the pack still owns everything it owned: an update does not shrink its list
    CHECK(vm.installedPackages().at(0).toMap().value("version").toString() == QStringLiteral("1.3.0"));
}

TEST_CASE("a redirect is followed to an address that is allowed and refused to one that is not", "[ui][pack-download]") {
    clearLibrary();
    FakeServer server;
    server.set(QStringLiteral("/final"), Reply{200, text(freshPack())});
    server.set(QStringLiteral("/hop"), Reply{302, "", -1, false, "/final"});
    server.set(QStringLiteral("/away"), Reply{302, "", -1, false, "http://example.org/pack.json"});
    server.set(QStringLiteral("/loop"), Reply{302, "", -1, false, "/loop"});
    HomebrewViewModel vm;
    vm.downloadPack(server.url(QStringLiteral("/hop")));
    REQUIRE(waitFor([&] { return vm.importReview().value("open").toBool(); }));
    vm.cancelImport();

    vm.downloadPack(server.url(QStringLiteral("/away")));
    REQUIRE(waitFor([&] { return vm.downloadState() == QStringLiteral("idle") && !vm.downloadMessage().isEmpty(); }));
    CHECK(vm.downloadMessage().contains(QStringLiteral("not allowed")));
    CHECK_FALSE(vm.importReview().value("open").toBool());

    vm.downloadPack(server.url(QStringLiteral("/loop")));
    REQUIRE(waitFor([&] { return vm.downloadState() == QStringLiteral("idle") && !vm.downloadMessage().isEmpty(); }));
    CHECK(vm.downloadMessage().contains(QStringLiteral("too many times")));
}

// Audit of 2026-12-07, finding 19: a file by another author that claims an installed pack's id is offered as its update only with a warning, and kept
// as a pack of its own; that author's next version is then an update of its own pack.
TEST_CASE("a file that claims an installed pack's id under another author is kept apart, and its next version updates it",
          "[ui][pack-download][update][req-PACK-MGMT-001]") {
    clearLibrary();
    HomebrewViewModel vm;
    nlohmann::json alice = freshPack();
    alice["author"] = "Alice";
    vm.reviewPackageText(QString::fromUtf8(text(alice)), QStringLiteral("alice"));
    REQUIRE(vm.confirmImport().value("ok").toBool());

    nlohmann::json mallory = alice;
    mallory["author"] = "Mallory";
    mallory["packageVersion"] = "9.0";
    for (auto& [key, list] : mallory["homebrew"].items()) {   // one record changed, so there is something to bring
        if (list.is_array() && !list.empty() && list[0].contains("name")) {
            list[0]["name"] = "Mallory's version";
            break;
        }
    }
    vm.reviewPackageText(QString::fromUtf8(text(mallory)), QStringLiteral("mallory"));
    QVariantMap update = vm.importReview().value("update").toMap();
    REQUIRE(update.value("available").toBool());
    CHECK_FALSE(update.value("sameAuthor").toBool());
    vm.chooseUpdate(QStringLiteral("copy"));
    REQUIRE(vm.confirmImport().value("ok").toBool());
    CHECK(vm.installedPackages().size() == 2);

    mallory["packageVersion"] = "9.1";
    vm.reviewPackageText(QString::fromUtf8(text(mallory)), QStringLiteral("mallory 2"));
    update = vm.importReview().value("update").toMap();
    REQUIRE(update.value("available").toBool());
    CHECK(update.value("sameAuthor").toBool());
    CHECK(update.value("installedVersion").toString() == QStringLiteral("9.0"));
    vm.cancelImport();
}

// Security review of 2026-12-27: a package lists what it shares with another one too, so its update replaced those records unasked, also when the other
// package, which brought them, is somebody else's.
TEST_CASE("an update leaves alone what the package only shares with another author's", "[ui][pack-download][update][req-PACK-MGMT-001]") {
    clearLibrary();
    HomebrewViewModel vm;
    const auto pack = [](const char* id, const char* author, const char* spell) {
        nlohmann::json p = freshPack();
        p["packageId"] = id;
        p["author"] = author;
        p["homebrew"]["spells"][0]["name"] = spell;
        return QString::fromUtf8(text(p));
    };
    const auto install = [&](const QString& file) {
        vm.reviewPackageText(file, QStringLiteral("pack"));
        REQUIRE(vm.confirmImport().value("ok").toBool());
    };
    const auto chosen = [&](const QString& file) {   // what "Update it" does with the one record that differs
        vm.reviewPackageText(file, QStringLiteral("pack"));
        vm.chooseUpdate(QStringLiteral("update"));
        const QVariantList conflicts = vm.importReview().value("conflicts").toList();
        vm.cancelImport();
        return conflicts.size() == 1 ? conflicts.at(0).toMap().value("choice").toString() : QStringLiteral("not one conflict");
    };
    install(pack("alice.ash", "Alice", "Ember"));
    install(pack("alice.all", "Alice", "Ember"));   // the same records, one author
    CHECK(chosen(pack("alice.all", "Alice", "Ember II")) == QStringLiteral("replace"));

    install(pack("bob.ash", "Bob", "Ember"));   // and in somebody else's package
    CHECK(chosen(pack("bob.ash", "Bob", "Ember II")) == QStringLiteral("keep_local"));
    install(pack("alice.ash", "Alice", "Ember"));   // coming again unchanged, it is still the one that brought them
    CHECK(chosen(pack("alice.ash", "Alice", "Ember II")) == QStringLiteral("replace"));
}

// Audit of 2026-12-07, finding 19: the review shows a record with an official content's id as a conflict, and keeps the official one unless chosen
TEST_CASE("a pack's record with the id of an official one is shown as a conflict with the official content", "[ui][pack-download][import]") {
    clearLibrary();
    HomebrewViewModel vm;
    nlohmann::json pack = freshPack();
    pack["homebrew"]["spells"][0]["id"] = "fireball";
    for (const char* id : {"goblin", "aboleth_2024"})   // either edition's
        pack["homebrew"]["monsters"].push_back({{"id", id},
                                                {"name", "Mine"},
                                                {"cr", 1},
                                                {"size", "small"},
                                                {"type", "beast"},
                                                {"alignment", "unaligned"},
                                                {"stats", {{"str", 9}, {"dex", 9}, {"con", 9}, {"int", 9}, {"wis", 9}, {"cha", 9}}},
                                                {"hp", {{"dice", "2d6"}, {"average", 7}}},
                                                {"ac", {{"value", 12}, {"source", ""}}},
                                                {"speed", 30},
                                                {"features", nlohmann::json::array()}});
    vm.reviewPackageText(QString::fromUtf8(text(pack)), QStringLiteral("official id"));
    REQUIRE(vm.importReview().value("open").toBool());
    for (const char* key : {"spell:fireball", "monster:goblin", "monster:aboleth_2024"}) {
        INFO(key);
        bool shown = false;
        for (const QVariant& c : vm.importReview().value("conflicts").toList()) {
            const QVariantMap row = c.toMap();
            if (row.value("key").toString() == QLatin1String(key))
                shown = row.value("official").toBool() && row.value("choice").toString() == QStringLiteral("keep_local");
        }
        CHECK(shown);
    }
    vm.cancelImport();
}
