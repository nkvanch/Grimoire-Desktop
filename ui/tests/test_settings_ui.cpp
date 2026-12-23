// The Settings page (phone-parity wave 3, D4; the phone's app/settings.tsx): game rules, data, live play protection, the welcome, about.
#include "ui/tests/AppHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <QQmlContext>
#include <QQmlExpression>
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

TEST_CASE("the theme picked in Settings paints the app at once, is kept, and every label colour is readable on it", "[app][settings][theme]") {
    App app;
    QObject* theme = app.engine.singletonInstance<QObject*>("Grimoire", "Theme");
    REQUIRE(theme != nullptr);
    const auto background = [&] { return theme->property("bg").value<QColor>().name(); };
    // the colours Theme hands out by name, and one from C++ code, that are below 4.5:1 on some background; and the picked chip's ink on its tile
    const auto unreadable = [&] {
        QQmlExpression js(qmlContext(app.window), app.window, QStringLiteral(R"js((() => {
            const lum = c => { const f = x => x <= 0.03928 ? x / 12.92 : Math.pow((x + 0.055) / 1.055, 2.4); return 0.2126 * f(c.r) + 0.7152 * f(c.g) + 0.0722 * f(c.b) }
            const ratio = (a, b) => (Math.max(lum(a), lum(b)) + 0.05) / (Math.min(lum(a), lum(b)) + 0.05)
            const T = Theme, all = [T.spells, T.items, T.monsters, T.feats, T.rules, T.lore, T.homebrew, T.onPage("#d6a64f"), T.nameColor("x"), T.classColor("my own")]
            for (const c of ["barbarian", "bard", "cleric", "druid", "fighter", "monk", "paladin", "ranger", "rogue", "sorcerer", "warlock", "wizard"]) all.push(T.classColor(c))
            for (const s of ["human", "elf", "dwarf", "halfling", "dragonborn", "gnome", "half_elf", "half_orc", "tiefling", "aasimar", "goliath", "orc"]) all.push(T.speciesColor(s))
            for (const s of ["abjuration", "conjuration", "divination", "enchantment", "evocation", "illusion", "necromancy", "transmutation"]) all.push(T.schoolColor(s))
            for (const r of ["common", "uncommon", "rare", "very rare", "legendary", "artifact"]) all.push(T.rarityColor(r))
            for (const a of ["str", "dex", "con", "int", "wis", "cha"]) all.push(T.abilityColor(a))
            for (const n of [0, 4, 10, 16, 30]) all.push(T.crColor(n), T.hitDieColor(n))
            const low = all.filter(c => [T.bg, T.chrome, T.rail, T.surface, T.surfaceHigh].some(b => ratio(c, b) < 4.5)).map(String)
            return all.length < 60 ? "too few colours" : low.join(" ")
        })())js"));
        const QString found = js.evaluate().toString();
        return js.hasError() ? js.error().toString() : found;
    };

    app.click(QStringLiteral("navSettings"));
    pump(300);
    QQuickItem* choice = app.find(QStringLiteral("settingsTheme"));
    REQUIRE(choice != nullptr);
    CHECK(choice->property("value").toString() == QStringLiteral("system"));   // the computer's own until one is picked
    for (const auto& [id, colour] : {std::pair("light", "#e9e6dd"), std::pair("dark", "#131210")}) {
        QMetaObject::invokeMethod(choice, "picked", Q_ARG(QVariant, QVariant(QString::fromLatin1(id))));
        CHECK(background().toStdString() == colour);
        CHECK(choice->property("value").toString().toStdString() == id);
        CHECK(QSettings().value(QStringLiteral("theme")).toString().toStdString() == id);
        CHECK(unreadable().toStdString() == "");
    }
    QSettings().remove(QStringLiteral("theme"));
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
