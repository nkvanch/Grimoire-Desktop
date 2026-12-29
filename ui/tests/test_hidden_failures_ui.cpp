// Backlog 2/04 (found 2026-11-16): failures the view model reported and the page dropped. Restoring a homebrew version that cannot be had, a DM's
// accepted change that could not be applied to the joined character, and a homebrew problem filed under the wrong step ("name: required string" under
// the stat block, because "string" holds "str").
#include "ui/tests/AppHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <QMetaObject>

using namespace apptest;

TEST_CASE("restoring a homebrew version that cannot be had says so in the history", "[app][homebrew][history][failures]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    QQuickItem* page = app.wait(QStringLiteral("homebrewPage"));
    QObject* dialog = page->findChild<QObject*>(QStringLiteral("versionHistoryDialog"));   // a popup: not an item of the window
    REQUIRE(dialog != nullptr);
    REQUIRE(QMetaObject::invokeMethod(dialog, "openFor", Q_ARG(QVariant, QStringLiteral("feat")), Q_ARG(QVariant, QStringLiteral("hb_not_there")),
                                      Q_ARG(QVariant, QStringLiteral("Not there"))));
    pump(200);
    CHECK_FALSE(app.shown(QStringLiteral("historyError")));
    REQUIRE(QMetaObject::invokeMethod(dialog, "restore", Q_ARG(QVariant, 3)));
    pump(200);
    REQUIRE(app.shown(QStringLiteral("historyError")));
    CHECK(app.wait(QStringLiteral("historyError"))->property("text").toString().contains(QStringLiteral("no longer available")));
}

TEST_CASE("a DM's accepted change that cannot be applied is said on the Live play page", "[app][live][failures]") {
    App app(QUrl(), QStringLiteral("live"));
    QQuickItem* page = app.wait(QStringLiteral("livePlayPage"));
    CHECK_FALSE(app.shown(QStringLiteral("acceptedChangeError")));
    // no character is attached on this page, so the change has nothing to land on
    const QVariantList accepted{QVariantMap{{"requestId", "r1"}, {"changes", QVariantList{QVariantMap{{"kind", "hp"}, {"amount", -3}}}}}};
    REQUIRE(QMetaObject::invokeMethod(page, "applyAccepted", Q_ARG(QVariant, accepted)));
    pump(200);
    REQUIRE(app.shown(QStringLiteral("acceptedChangeError")));
    CHECK(app.wait(QStringLiteral("acceptedChangeError"))->property("text").toString().contains(QStringLiteral("No character is open")));
}

TEST_CASE("an accepted hit on someone who concentrates says which save it leaves", "[app][live][concentration][audit]") {
    App app(QUrl(), QStringLiteral("live"));
    QQuickItem* page = app.wait(QStringLiteral("livePlayPage"));
    auto* joined = page->findChild<CharacterViewModel*>();
    REQUIRE(joined != nullptr);
    joined->openFile(QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/cards-concentration.json")));
    REQUIRE(joined->loaded());
    const QVariantList accepted{QVariantMap{{"requestId", "r1"}, {"changes", QVariantList{QVariantMap{{"kind", "hp"}, {"delta", -1}}}}}};
    REQUIRE(QMetaObject::invokeMethod(page, "applyAccepted", Q_ARG(QVariant, accepted)));
    pump(200);
    REQUIRE(app.shown(QStringLiteral("acceptedChangeError")));
    CHECK(app.wait(QStringLiteral("acceptedChangeError"))->property("text").toString() == QStringLiteral("Concentration: Constitution save, DC 10"));
}

TEST_CASE("a homebrew problem is filed under the step its field is on, not a word inside the sentence", "[app][homebrew][failures]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    QQuickItem* page = app.wait(QStringLiteral("homebrewPage"));
    REQUIRE(QMetaObject::invokeMethod(page, "startNew", Q_ARG(QVariant, QStringLiteral("monster"))));
    pump(300);
    auto placeOf = [&](const char* message) {
        QVariant item;
        REQUIRE(QMetaObject::invokeMethod(page, "errorItem", Q_RETURN_ARG(QVariant, item), Q_ARG(QVariant, QString::fromLatin1(message))));
        QObject* o = item.value<QObject*>();
        REQUIRE(o != nullptr);
        const QString label = o->property("label").toString();
        return label.isEmpty() ? o->property("text").toString() : label;
    };
    CHECK(placeOf("name: required string") == QStringLiteral("Name *"));   // the basics, not the stat block
    CHECK(placeOf("type: required string") == QStringLiteral("Stat block"));
    CHECK(placeOf("stats: required object") == QStringLiteral("Stat block"));
    CHECK(placeOf("cr: must be a number, 0 or higher") == QStringLiteral("Stat block"));
    CHECK(placeOf("hp.average: must be a positive number") == QStringLiteral("Hit points, armor and speed"));
}
