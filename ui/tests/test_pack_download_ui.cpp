// "Get a pack" in the real window (phone features, Task 7): a link typed in, the pack downloaded from this computer, and the review opened.
#include "ui/tests/AppHarness.h"

#include "ui/HomebrewViewModel.h"

#include <catch2/catch_test_macros.hpp>

#include <QElapsedTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>

#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

using namespace apptest;

namespace {

std::string freshPackText() {
    std::ifstream in(std::string(GRIMOIRE_FIXTURES_DIR) + "/parity/cases.json", std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    const nlohmann::json all = nlohmann::json::parse(text.str());
    for (const auto& c : all["cases"]) {
        if (c["id"].get<std::string>() == "package-import/fresh") return c["input"]["pack"].dump();
    }
    FAIL("no fresh pack scenario");
    return {};
}

} // namespace

TEST_CASE("Get a pack takes a link, downloads it and opens the review", "[app][pack-download]") {
    QTcpServer server;
    REQUIRE(server.listen(QHostAddress::LocalHost, 0));
    const QByteArray body = QByteArray::fromStdString(freshPackText());
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        while (QTcpSocket* socket = server.nextPendingConnection()) {
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket, body] {
                socket->readAll();
                socket->write("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
            QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        }
    });

    App app(QUrl(), QStringLiteral("homebrew"));
    app.click(app.wait(QStringLiteral("getPack")));
    pump(300);
    CHECK(app.shown(QStringLiteral("packDownloadForm")));
    CHECK_FALSE(app.find(QStringLiteral("packDownload"))->property("enabled").toBool());   // no link yet
    app.type(QStringLiteral("packLink"), QStringLiteral("http://example.org/pack.json"));
    app.click(QStringLiteral("packDownload"));
    pump(300);
    CHECK(app.text(QStringLiteral("downloadMessage")).contains(QStringLiteral("https")));   // not a safe address: said, nothing fetched

    app.type(QStringLiteral("packLink"), QStringLiteral("http://127.0.0.1:%1/ash.grimoire-pack").arg(server.serverPort()));
    app.click(QStringLiteral("packDownload"));
    QElapsedTimer timer;
    timer.start();
    while (!app.shown(QStringLiteral("importReview")) && timer.elapsed() < 8000) pump(100);
    CHECK(app.shown(QStringLiteral("importReview")));
    CHECK_FALSE(app.shown(QStringLiteral("packDownloadForm")));   // the dialog is done: the review has it
    CHECK(app.shown(QStringLiteral("importConfirm")));
}
