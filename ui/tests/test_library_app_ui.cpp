// The Library page in the real window: conditions have a category of their own (phone-parity plan, Task 2).
#include "ui/tests/AppHarness.h"

#include <catch2/catch_test_macros.hpp>

using namespace apptest;

TEST_CASE("the Library offers a Conditions category, and a condition is listed there and not under Rules", "[app][library]") {
    App app(QUrl(), QStringLiteral("library"));
    app.clickText(QStringLiteral("Conditions"));
    pump(300);
    CHECK(app.findText(QStringLiteral("Blinded")) != nullptr);
    // the 2014 rules have nothing under Rules, so the category is left out; the 2024 rules have their weapon masteries there, and no condition
    CHECK(app.findText(QStringLiteral("Rules")) == nullptr);
    app.clickText(QStringLiteral("D&D 5e (2024)"));
    pump(300);
    app.clickText(QStringLiteral("Rules"));
    pump(300);
    CHECK(app.findText(QStringLiteral("Blinded")) == nullptr);
}

TEST_CASE("the command palette can narrow a search to conditions, which no longer come under Rules", "[app][library]") {
    App app(QUrl(), QStringLiteral("library"));
    QObject* palette = app.engine.rootObjects().first()->findChild<QObject*>(QStringLiteral("commandPalette"));
    REQUIRE(palette != nullptr);
    QStringList scopes;
    for (const auto& s : palette->property("scopes").toList()) scopes << s.toMap().value("id").toString();
    CHECK(scopes.contains(QStringLiteral("conditions")));
}
