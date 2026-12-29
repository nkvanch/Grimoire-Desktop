// Closing the window with a half-made homebrew asks first (found 2026-11-15: the draft was lost without a word; the phone app's builders had the same gap).
#include "ui/tests/AppHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <QGuiApplication>
#include <QMetaObject>
#include <QTest>

#include <functional>

using namespace apptest;

namespace {

QQuickItem* newItemDraft(App& app) {
    QQuickItem* page = app.wait(QStringLiteral("homebrewPage"));
    REQUIRE(QMetaObject::invokeMethod(page, "startNew", Q_ARG(QVariant, QStringLiteral("item"))));
    pump(300);
    return page;
}

} // namespace

TEST_CASE("closing the window with a changed homebrew draft asks, and closes only when told to", "[app][homebrew][discard]") {
    QGuiApplication::setQuitOnLastWindowClosed(false);   // the test keeps running after the window is gone
    App app(QUrl(), QStringLiteral("homebrew"));
    QQuickItem* page = newItemDraft(app);
    CHECK_FALSE(page->property("unsaved").toBool());   // a blank draft has nothing to lose

    REQUIRE(QMetaObject::invokeMethod(page, "setField", Q_ARG(QVariant, QStringLiteral("name")), Q_ARG(QVariant, QStringLiteral("Sword of Tests"))));
    pump(300);
    CHECK(page->property("unsaved").toBool());

    app.window->close();
    pump(250);
    CHECK(app.window->isVisible());
    REQUIRE(app.shown(QStringLiteral("unsavedCloseAsk")));
    app.click(app.wait(QStringLiteral("unsavedKeepEditing")));
    CHECK(app.window->isVisible());
    CHECK_FALSE(app.shown(QStringLiteral("unsavedCloseAsk")));

    app.window->close();
    pump(250);
    app.click(app.wait(QStringLiteral("unsavedCloseAnyway")));
    pump(250);
    CHECK_FALSE(app.window->isVisible());
}

TEST_CASE("closing the window with no homebrew open, or one unchanged, does not ask", "[app][homebrew][discard]") {
    QGuiApplication::setQuitOnLastWindowClosed(false);
    App app(QUrl(), QStringLiteral("homebrew"));
    newItemDraft(app);
    app.window->close();
    pump(250);
    CHECK_FALSE(app.window->isVisible());
}

// Audit of 2026-12-07, finding 15: opening another record put it in the place of a changed draft, unasked.
TEST_CASE("opening another homebrew record over a changed draft asks first", "[app][homebrew][discard]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    QQuickItem* page = newItemDraft(app);
    REQUIRE(QMetaObject::invokeMethod(page, "setField", Q_ARG(QVariant, QStringLiteral("name")), Q_ARG(QVariant, QStringLiteral("Sword of Tests"))));
    pump(300);
    REQUIRE(page->property("unsaved").toBool());
    auto draftName = [&] { return page->property("draft").toMap().value("name").toString(); };

    REQUIRE(QMetaObject::invokeMethod(page, "startNew", Q_ARG(QVariant, QStringLiteral("feat"))));
    pump(250);
    REQUIRE(app.shown(QStringLiteral("askQuestion")));
    app.click(app.wait(QStringLiteral("askKeep")));
    pump(250);
    CHECK(draftName() == QStringLiteral("Sword of Tests"));   // kept
    CHECK(page->property("editType").toString() == QStringLiteral("item"));

    REQUIRE(QMetaObject::invokeMethod(page, "startNew", Q_ARG(QVariant, QStringLiteral("feat"))));
    pump(250);
    app.click(app.wait(QStringLiteral("askGo")));
    pump(300);
    CHECK(page->property("editType").toString() == QStringLiteral("feat"));
    CHECK_FALSE(page->property("unsaved").toBool());

    REQUIRE(QMetaObject::invokeMethod(page, "startNew", Q_ARG(QVariant, QStringLiteral("item"))));   // an unchanged draft: no question
    pump(250);
    CHECK_FALSE(app.shown(QStringLiteral("askQuestion")));
    CHECK(page->property("editType").toString() == QStringLiteral("item"));
}

// Audit of 2026-12-28, 7: these windows threw typed work away on Escape, a click outside or Cancel
namespace {

struct WorkWindow {
    QObject* dialog;
    App& app;
    WorkWindow(App& a, const char* name) : dialog(a.window->findChild<QObject*>(QString::fromLatin1(name))), app(a) { REQUIRE(dialog != nullptr); }
    bool open() const { return dialog->property("opened").toBool(); }
    void call(const char* method) {
        REQUIRE(QMetaObject::invokeMethod(dialog, method));
        pump(250);
    }
    void escape() {
        QTest::keyClick(app.window, Qt::Key_Escape);
        pump(300);
    }
    // `start` opens it empty; `type` puts something in it
    void asksOnlyWhenTyped(const std::function<void()>& start, const std::function<void()>& type) {
        start();
        REQUIRE(open());
        escape();
        CHECK_FALSE(open());   // nothing typed: closed at once
        start();
        type();
        pump(150);
        const QString typed = dialog->property("typed").toString();
        escape();
        CHECK(open());
        REQUIRE(app.shown(QStringLiteral("askQuestion")));
        app.click(app.wait(QStringLiteral("askKeep")));
        pump(250);
        CHECK(open());
        CHECK(dialog->property("typed").toString() == typed);
        escape();
        app.click(app.wait(QStringLiteral("askGo")));
        pump(300);
        CHECK_FALSE(open());
    }
};

}   // namespace

TEST_CASE("a feature or a set of house rules being typed on the sheet is not thrown away unasked", "[app][discard][audit]") {
    App app(QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/choices-5e-fighter-L1.json")));
    WorkWindow feature(app, "addFeatureDialog");
    feature.asksOnlyWhenTyped([&] { feature.call("openDialog"); },
                              [&] { QMetaObject::invokeMethod(feature.dialog, "setField", Q_ARG(QVariant, "name"), Q_ARG(QVariant, "Odd Gift")); });
    WorkWindow rules(app, "ruleProfileDialog");
    const auto start = [&] {
        rules.call("openDialog");
        REQUIRE(QMetaObject::invokeMethod(rules.dialog, "openNew", Q_ARG(QVariant, QVariant())));
        pump(150);
    };
    rules.asksOnlyWhenTyped(start, [&] { rules.dialog->setProperty("draftName", "Our table"); });

    // Cancel goes back to the list, asking too; a wrong number is said and nothing is saved
    start();
    rules.dialog->setProperty("draftName", "Our table");
    rules.dialog->setProperty("draftMaxAbilityScore", "abc");
    rules.call("save");
    CHECK(rules.dialog->property("editing").toBool());
    CHECK(rules.dialog->property("error").toString().contains(QStringLiteral("whole number")));
    rules.call("cancelEditing");
    REQUIRE(app.shown(QStringLiteral("askQuestion")));
    app.click(app.wait(QStringLiteral("askGo")));
    pump(250);
    CHECK_FALSE(rules.dialog->property("editing").toBool());
    CHECK(rules.open());
}

TEST_CASE("a prepared fight, a pack being chosen and a custom item are not thrown away unasked", "[app][discard][audit]") {
    {
        App app(QUrl(), QStringLiteral("campaigns"));
        WorkWindow fight(app, "prepareFightDialog");
        fight.asksOnlyWhenTyped(
            [&] {
                QMetaObject::invokeMethod(fight.dialog, "openNew", Q_ARG(QVariant, "c1"));
                pump(250);
            },
            [&] { QMetaObject::invokeMethod(fight.dialog, "add", Q_ARG(QVariant, (QVariantMap{{"id", "ogre"}, {"name", "Ogre"}}))); });
    }
    {
        App app(QUrl(), QStringLiteral("homebrew"));
        WorkWindow pack(app, "packageBuilder");
        pack.asksOnlyWhenTyped([&] { pack.call("openDialog"); }, [&] { pack.dialog->setProperty("name", "My pack"); });
        WorkWindow category(app, "categoryDialog");
        category.asksOnlyWhenTyped([&] { category.call("openNew"); }, [&] { category.dialog->setProperty("text", "{ \"id\": \"my.occupation\" }"); });
    }
    App app(QUrl(), QStringLiteral("builder"));
    WorkWindow item(app, "customItemDialog");
    item.asksOnlyWhenTyped([&] { item.call("openEmpty"); }, [&] { item.dialog->setProperty("itemName", "Lucky coin"); });
}
