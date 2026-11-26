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
