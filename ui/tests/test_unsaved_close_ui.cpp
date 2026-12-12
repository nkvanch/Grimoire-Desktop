// Closing the window with a half-made homebrew asks first (found 2026-11-15: the draft was lost without a word; the phone app's builders had the same gap).
#include "ui/tests/AppHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <QGuiApplication>
#include <QMetaObject>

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
