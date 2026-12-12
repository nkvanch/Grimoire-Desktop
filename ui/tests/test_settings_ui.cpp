// The Settings page (phone-parity wave 3, D4; the phone's app/settings.tsx): game rules, data, live play protection, the welcome, about.
#include "ui/tests/AppHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <QSettings>
#include <QTemporaryDir>

using namespace apptest;

TEST_CASE("Settings has game rules, data, live play, welcome and about", "[app][settings]") {
    App app;
    app.click(QStringLiteral("navSettings"));
    pump(300);
    REQUIRE(app.shown(QStringLiteral("settingsPage")));
    REQUIRE(app.shown(QStringLiteral("settingsData")));

    // the live play options are the services' own, as on the Live play page
    QObject* client = app.engine.singletonInstance<QObject*>("Grimoire", "RoomClientService");
    QObject* room = app.engine.singletonInstance<QObject*>("Grimoire", "RoomService");
    REQUIRE(client != nullptr);
    REQUIRE(room != nullptr);
    const bool onlyProtected = client->property("onlyProtected").toBool();
    CHECK(app.find(QStringLiteral("settingsOnlyProtected"))->property("checked").toBool() == onlyProtected);
    app.click(QStringLiteral("settingsOnlyProtected"));
    CHECK(client->property("onlyProtected").toBool() == !onlyProtected);
    app.click(QStringLiteral("settingsOnlyProtected"));
    CHECK(client->property("onlyProtected").toBool() == onlyProtected);
    const bool requireProtection = room->property("requireProtection").toBool();
    app.click(QStringLiteral("settingsRequireProtection"));
    CHECK(room->property("requireProtection").toBool() == !requireProtection);
    // kept for the next time Grimoire opens (found 2026-11-16: it was not); the tests' settings are a file of their own (app_tests_main.cpp)
    CHECK(QSettings().value(QStringLiteral("session/requireProtection")).toBool() == !requireProtection);
    app.click(QStringLiteral("settingsRequireProtection"));
    CHECK(room->property("requireProtection").toBool() == requireProtection);

    app.click(QStringLiteral("settingsRules"));
    pump(300);
    CHECK(app.shown(QStringLiteral("ruleProfilesList")));
    QTest::keyClick(app.window, Qt::Key_Escape);
    pump(200);

    app.click(QStringLiteral("settingsShowWelcome"));
    pump(300);
    CHECK(app.shown(QStringLiteral("welcomeTitle")));
    app.click(QStringLiteral("welcomeSkip"));
    pump(200);

    app.click(QStringLiteral("settingsAbout"));
    pump(300);
    CHECK(app.shown(QStringLiteral("aboutPage")));
    QSettings().setValue(QStringLiteral("onboarding/done"), true);
}

TEST_CASE("the title bar names Settings and About when they are open", "[app][settings][title]") {
    App app;
    QQuickItem* titleText = app.find(QStringLiteral("sectionTitle"));
    REQUIRE(titleText != nullptr);
    const auto title = [&] { return titleText->property("text").toString(); };
    app.click(QStringLiteral("navHome"));
    pump(200);
    CHECK(title() == QStringLiteral("Home"));
    app.click(QStringLiteral("navSettings"));
    pump(300);
    CHECK(title() == QStringLiteral("Settings"));
    app.click(QStringLiteral("settingsAbout"));
    pump(300);
    REQUIRE(app.shown(QStringLiteral("aboutPage")));
    CHECK(title() == QStringLiteral("About"));
}

TEST_CASE("Settings backs up to a file and reviews a restore before it writes", "[app][settings][backup]") {
    QTemporaryDir dir;
    const QUrl file = QUrl::fromLocalFile(dir.filePath(QStringLiteral("all.grimoire-pack")));
    App app;
    QQuickItem* sheet = app.findAny(QStringLiteral("characterSheet"));
    REQUIRE(sheet != nullptr);
    QObject* vm = sheet->property("viewModel").value<QObject*>();
    QString why;
    REQUIRE(QMetaObject::invokeMethod(vm->property("creation").value<QObject*>(), "createSampleCharacter", Q_RETURN_ARG(QString, why)));
    REQUIRE(why.isEmpty());

    app.click(QStringLiteral("navSettings"));
    pump(300);
    QQuickItem* page = app.wait(QStringLiteral("settingsPage"));
    REQUIRE(QMetaObject::invokeMethod(page, "backupTo", Q_ARG(QVariant, QVariant(file))));   // what the save dialog calls
    pump(200);
    CHECK(app.text(QStringLiteral("settingsMessage")).contains(QStringLiteral("Backed up 1 character")));

    REQUIRE(QMetaObject::invokeMethod(page, "reviewRestore", Q_ARG(QVariant, QVariant(file))));   // what the open dialog calls
    pump(300);
    REQUIRE(app.shown(QStringLiteral("restoreReview")));
    CHECK(app.find(QStringLiteral("restoreCharacters"))->property("summary").toString().contains(QStringLiteral("Aria Stonewall")));
    CHECK(app.find(QStringLiteral("restoreConfirm"))->property("enabled").toBool());
    app.click(QStringLiteral("restoreCancel"));
    pump(200);
    CHECK_FALSE(app.shown(QStringLiteral("restoreReview")));
}

// Decision 7 of 2026-11-25: a character already here is replaced or added as a copy, the person picks for each; what the restore added can be
// deleted again from the page.
TEST_CASE("a restore asks, for a character already here, Replace or Add a copy, and can delete what it added", "[app][settings][backup][decision7]") {
    QTemporaryDir dir;
    const QUrl file = QUrl::fromLocalFile(dir.filePath(QStringLiteral("again.grimoire-pack")));
    App app;
    QQuickItem* sheet = app.findAny(QStringLiteral("characterSheet"));
    REQUIRE(sheet != nullptr);
    QObject* vm = sheet->property("viewModel").value<QObject*>();
    QString why;
    REQUIRE(QMetaObject::invokeMethod(vm->property("creation").value<QObject*>(), "createSampleCharacter", Q_RETURN_ARG(QString, why)));
    QObject* kept = vm->property("kept").value<QObject*>();
    REQUIRE(kept != nullptr);
    auto storedCount = [&] {
        QVariantList stored;
        REQUIRE(QMetaObject::invokeMethod(kept, "storedCharacters", Q_RETURN_ARG(QVariantList, stored)));
        return stored.size();
    };
    const int before = storedCount();

    app.click(QStringLiteral("navSettings"));
    pump(300);
    QQuickItem* page = app.wait(QStringLiteral("settingsPage"));
    REQUIRE(QMetaObject::invokeMethod(page, "backupTo", Q_ARG(QVariant, QVariant(file))));
    pump(200);
    REQUIRE(QMetaObject::invokeMethod(page, "reviewRestore", Q_ARG(QVariant, QVariant(file))));
    pump(300);
    REQUIRE(app.shown(QStringLiteral("restoreReview")));
    app.clickIn(QStringLiteral("restoreCharacters"), QStringLiteral("Add a copy"));   // the character is already here: offered both
    pump(200);
    app.click(QStringLiteral("restoreConfirm"));
    pump(300);
    CHECK(storedCount() == before + 1);   // a second character beside the first
    QQuickItem* undo = app.wait(QStringLiteral("deleteRestoredAdditions"));
    CHECK(undo->property("text").toString() == QStringLiteral("Delete what this restore added (1)"));
    app.click(undo);
    pump(300);
    CHECK(storedCount() == before);
    CHECK_FALSE(app.shown(QStringLiteral("deleteRestoredAdditions")));
}
