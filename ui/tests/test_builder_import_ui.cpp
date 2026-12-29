// A pack brought in from a step of the character builder: the import of the Homebrew page opens, and the step is there again afterwards with nothing
// that was chosen lost (backlog of 2026-12-28).
#include "ui/tests/AppHarness.h"

#include "core/storage/HomebrewLibrary.h"

#include <QTemporaryDir>
#include <fstream>

using namespace apptest;
using namespace grimoire;

namespace {

void clearLibrary() {
    for (const auto& r : library().list()) library().remove(r.type, r.id);
    for (const auto& p : library().listInstalledPackages()) library().removeInstalledPackage(p.id);
    ContentService::instance().reloadHomebrew();
}

// the shared "fresh" pack (a species and a class among eleven records), as a file
QUrl packFile(QTemporaryDir& dir) {
    std::ifstream in(GRIMOIRE_FIXTURES_DIR "/parity/cases.json", std::ios::binary);
    QUrl url;
    const OrderedJson all = OrderedJson::parse(in);
    for (const auto& c : all["cases"]) {
        if (c["id"] != "package-import/fresh") continue;
        QFile file(dir.filePath(QStringLiteral("shared.grimoire-pack")));
        REQUIRE(file.open(QIODevice::WriteOnly));
        OrderedJson pack = c["input"]["pack"];
        pack["homebrew"]["races"][0]["rulesetId"] = "dnd5e-2014";   // the edition the builder starts on
        file.write(QByteArray::fromStdString(pack.dump()));
        url = QUrl::fromLocalFile(file.fileName());
    }
    return url;
}

// the file dialog that "Import a pack…" of a step opened
QObject* openedDialog(App& app) {
    app.click(QStringLiteral("importPackHere"));
    pump(200);
    CHECK_FALSE(app.shown(QStringLiteral("builderPage")));
    auto* dialog = app.window->findChild<QObject*>(QStringLiteral("importPackDialog"));
    REQUIRE(dialog != nullptr);
    CHECK(dialog->property("visible").toBool());
    return dialog;
}

// picks the file in the dialog Qt draws itself where the system has none (as here), and accepts it
void chooseFile(App& app, const QUrl& file) {
    openedDialog(app);
    QObject* drawn = nullptr;
    for (QObject* o : app.window->findChildren<QObject*>())
        if (QByteArray(o->metaObject()->className()).startsWith("FileDialog_QMLTYPE")) drawn = o;
    REQUIRE(drawn != nullptr);
    REQUIRE(drawn->setProperty("selectedFile", file));
    QMetaObject::invokeMethod(drawn, "accept");
    app.wait(QStringLiteral("importConfirm"));
}

}   // namespace

TEST_CASE("a pack is imported from the species step, and its species and class can be picked there", "[app][builder][import]") {
    clearLibrary();
    QTemporaryDir dir;
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    flow->setProperty("charName", QStringLiteral("Mira"));
    QMetaObject::invokeMethod(flow, "pickRace", Q_ARG(QVariant, QStringLiteral("elf")));
    flow->setProperty("subraceId", QStringLiteral("high_elf"));
    QMetaObject::invokeMethod(flow, "pickClass", Q_ARG(QVariant, QStringLiteral("wizard")));
    flow->setProperty("backgroundId", QStringLiteral("acolyte"));
    flow->setProperty("stepId", QStringLiteral("species"));
    pump(250);
    const auto asBefore = [&] {
        REQUIRE(app.shown(QStringLiteral("builderPage")));
        CHECK(flow->property("stepId").toString() == QStringLiteral("species"));
        CHECK(flow->property("charName").toString() == QStringLiteral("Mira"));
        CHECK(flow->property("raceId").toString() == QStringLiteral("elf"));
        CHECK(flow->property("subraceId").toString() == QStringLiteral("high_elf"));
        CHECK(flow->property("classId").toString() == QStringLiteral("wizard"));
        CHECK(flow->property("backgroundId").toString() == QStringLiteral("acolyte"));
    };
    const auto offers = [&](const char* list, const char* id) {
        for (const QVariant& o : flow->property("options").toMap().value(QString::fromLatin1(list)).toList())
            if (o.toMap().value("id").toString() == QString::fromLatin1(id)) return true;
        return false;
    };

    // given up in the file dialog, and given up in the review: the same step, and nothing came in
    QMetaObject::invokeMethod(openedDialog(app), "reject");
    pump(200);
    asBefore();
    chooseFile(app, packFile(dir));
    app.click(QStringLiteral("importCancel"));
    pump(200);
    asBefore();
    CHECK(library().list().empty());
    CHECK_FALSE(offers("species", "pandafolk"));

    // imported: the same step, with the new ones to pick
    chooseFile(app, packFile(dir));
    app.click(QStringLiteral("importConfirm"));
    pump(300);
    asBefore();
    CHECK(offers("species", "pandafolk"));
    CHECK(offers("classes", "glyphwright"));
    QMetaObject::invokeMethod(flow, "pickRace", Q_ARG(QVariant, QStringLiteral("pandafolk")));
    QMetaObject::invokeMethod(flow, "pickClass", Q_ARG(QVariant, QStringLiteral("glyphwright")));
    CHECK(flow->property("raceId").toString() == QStringLiteral("pandafolk"));
    CHECK_FALSE(flow->property("subraces").toList().isEmpty());
    CHECK(flow->property("classId").toString() == QStringLiteral("glyphwright"));

    // an import begun on the Homebrew page itself stays there
    QObject* homebrew = app.window->findChild<QObject*>(QStringLiteral("homebrewPage"));
    REQUIRE(homebrew != nullptr);
    CHECK_FALSE(homebrew->property("importReturns").toBool());
    clearLibrary();
}

TEST_CASE("every step that lists homebrew offers the import", "[app][builder][import]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    QMetaObject::invokeMethod(flow, "pickClass", Q_ARG(QVariant, QStringLiteral("cleric")));
    for (const char* step : {"species", "class", "subclass", "background"}) {
        INFO(step);
        flow->setProperty("stepId", QString::fromLatin1(step));
        pump(250);
        const auto offers = flow->parent()->findChildren<QQuickItem*>(QStringLiteral("importPackHere"));
        CHECK(std::count_if(offers.begin(), offers.end(), [](QQuickItem* i) { return i->isVisible(); }) == 1);
    }
}
