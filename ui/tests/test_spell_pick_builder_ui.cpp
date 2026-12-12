// The builder's spell pick in the real window (found 2026-11-13: the choice editor had no spell pick, so a High Elf's "one wizard cantrip"
// or a Mystic-Arcanum-like "one 6th-level warlock spell" could not be authored).
#include "ui/tests/AppHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <QMetaObject>

using namespace apptest;

namespace {

void openPlayerChoices(App&, QQuickItem* page, const char* type) {
    REQUIRE(QMetaObject::invokeMethod(page, "startNew", Q_ARG(QVariant, QString::fromLatin1(type))));
    pump(300);
    const QVariantList steps = page->property("steps").toList();
    int at = -1;
    for (int i = 0; i < steps.size(); ++i)
        if (steps[i].toMap().value("label").toString() == QStringLiteral("Player choices")) at = i;
    REQUIRE(at >= 0);
    REQUIRE(QMetaObject::invokeMethod(page, "goStep", Q_ARG(QVariant, at)));
    pump(300);
}

QVariantMap firstChoice(QQuickItem* page) {
    const QVariantList choices = page->property("draft").toMap().value("levelChoices").toList();
    REQUIRE(choices.size() == 1);
    return choices[0].toMap();
}

} // namespace

// a species, background or feat cannot hold one: a character who casts no spells could never make the pick (found by review)
TEST_CASE("a species offers no spell pick", "[app][homebrew][spellpick]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    QQuickItem* page = app.wait(QStringLiteral("homebrewPage"));
    openPlayerChoices(app, page, "race");
    CHECK(app.findText(QStringLiteral("Add: Feature pool")) != nullptr);
    CHECK(app.findText(QStringLiteral("Add: Spell pick")) == nullptr);
}

TEST_CASE("a class can ask for one 6th-level warlock spell: a spell pick with its lists and levels", "[app][homebrew][spellpick]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    QQuickItem* page = app.wait(QStringLiteral("homebrewPage"));
    openPlayerChoices(app, page, "class");

    app.clickText(QStringLiteral("Add: Spell pick"));
    pump(300);
    CHECK(firstChoice(page).value("kind").toString() == QStringLiteral("spell"));
    CHECK(app.shown(QStringLiteral("spellLists")));
    CHECK(app.shown(QStringLiteral("spellLevels")));
    CHECK_FALSE(app.shown(QStringLiteral("pickFrom")));   // the skill/tool/language pool settings are not a spell pick's

    app.clickIn(QStringLiteral("spellLists"), QStringLiteral("Warlock"));
    pump(400);
    // two levels clicked quickly, inside the editor's wait before it saves: both stay (found by review: the first was lost)
    app.clickIn(QStringLiteral("spellLevels"), QStringLiteral("6th"));
    pump(30);
    app.clickIn(QStringLiteral("spellLevels"), QStringLiteral("7th"));
    // the list waits 200 ms before passing the edit up and the page 200 ms more before saving it: a fixed 400 ms read the draft between the two
    // when a frame ran late (6th saved, 7th on its way; failed 2 runs in 4, 2026-12-05). A lost pick still fails here, when the wait runs out.
    waitFor([&] { return page->property("draft").toMap().value("levelChoices").toList().value(0).toMap().value("spellLevels").toList().size() == 2; });
    const QVariantMap choice = firstChoice(page);
    CHECK(choice.value("spellLists").toList() == QVariantList{QStringLiteral("warlock")});
    const QVariantList levels = choice.value("spellLevels").toList();
    REQUIRE(levels.size() == 2);
    CHECK(levels[0].toInt() == 6);
    CHECK(levels[1].toInt() == 7);

    // the builder finds nothing wrong with it
    QStringList errors;
    QObject* homebrew = page->findChild<QObject*>(QStringLiteral("homebrew"));
    REQUIRE(homebrew != nullptr);
    REQUIRE(QMetaObject::invokeMethod(homebrew, "choiceErrors", Q_RETURN_ARG(QStringList, errors), Q_ARG(QVariantMap, choice)));
    CHECK(errors.isEmpty());
}

// backlog "two quick spell-level clicks lose one under load" (found 2026-11-19): the choice list sends its edit up after a short wait and the page takes
// it in after a wait of its own; a click between the two read the page's old list and dropped the first pick. Made certain here: the list's wait is
// ended by hand between the clicks, before the page has taken the first one in.
TEST_CASE("a second spell-level click right after the first was sent up keeps both", "[app][homebrew][spellpick]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    QQuickItem* page = app.wait(QStringLiteral("homebrewPage"));
    openPlayerChoices(app, page, "class");
    app.clickText(QStringLiteral("Add: Spell pick"));
    pump(300);
    QQuickItem* levels = app.wait(QStringLiteral("spellLevels"));
    QQuickItem* list = levels;   // the ChoiceList the chips are in
    while (list && list->metaObject()->indexOfMethod("flushPendingChange()") < 0) list = list->parentItem();
    REQUIRE(list != nullptr);
    app.clickIn(QStringLiteral("spellLevels"), QStringLiteral("6th"));
    REQUIRE(QMetaObject::invokeMethod(list, "flushPendingChange"));   // the list's wait is over; the page's is not
    app.clickIn(QStringLiteral("spellLevels"), QStringLiteral("7th"));
    pump(600);
    CHECK(firstChoice(page).value("spellLevels").toList().size() == 2);
}
