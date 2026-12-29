// The Library page in the real window: conditions have a category of their own (phone-parity plan, Task 2).
#include "ui/tests/AppHarness.h"
#include "ui/tests/BrowserStandIn.h"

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

// The document packs of 2026-12-27: "They should have links going on their full description pages".
TEST_CASE("the page a homebrew record comes from opens from the library and from the builder", "[app][library][builder][homebrew]") {
    const QString page = QStringLiteral("https://example.org/a/very/long/address/that/does/not/fit/the/panel/of/the/library/on/one/line/Linked_Calling");
    library().save("class", grimoire::OrderedJson{{"id", "hb_linked_class"},
                                                  {"name", "Linked Calling"},
                                                  {"hitDie", 8},
                                                  {"description", "Told in a line."},
                                                  {"origin", {{"name", "A wiki"}, {"link", page.toStdString()}}}});
    ContentService::instance().reloadHomebrew();
    BrowserStandIn browser;
    {
        App app(QUrl(), QStringLiteral("library"));
        app.clickText(QStringLiteral("Classes"));
        pump(200);
        app.clickText(QStringLiteral("Linked Calling"));
        pump(200);
        CHECK(app.findText(QStringLiteral("Told in a line.")) != nullptr);
        QQuickItem* link = app.wait(QStringLiteral("sourceLink"));
        CHECK(link->mapToScene(QPointF(link->width(), 0)).x() <= app.window->width());
        app.click(link);
        CHECK(browser.opened == QList<QUrl>{QUrl(page)});
    }
    {
        App app(QUrl(), QStringLiteral("builder"));
        QObject* dialog = app.engine.rootObjects().first()->findChild<QObject*>(QStringLiteral("creationDetailDialog"));
        REQUIRE(dialog != nullptr);
        REQUIRE(QMetaObject::invokeMethod(dialog, "openFor", Q_ARG(QVariant, QStringLiteral("class")), Q_ARG(QVariant, QStringLiteral("hb_linked_class")),
                                          Q_ARG(QVariant, QStringLiteral("red")), Q_ARG(QVariant, false)));
        pump(300);
        CHECK(app.findText(QStringLiteral("Told in a line.")) != nullptr);
        app.click(app.wait(QStringLiteral("sourceLink")));
        CHECK(browser.opened.size() == 2);
    }
    library().remove("class", "hb_linked_class");
    ContentService::instance().reloadHomebrew();
}

TEST_CASE("the library's columns line up whatever word a row's badge holds", "[app][library][homebrew]") {
    // sorted right after the book's own Awakened Shrub, the first monster of the list
    library().save("monster", grimoire::OrderedJson{{"id", "hb_badge_shrub"}, {"name", "Awakened Shrub Kin"}, {"cr", 0}, {"size", "small"}, {"type", "plant"}});
    ContentService::instance().reloadHomebrew();
    {
        App app(QUrl(), QStringLiteral("library"));
        app.clickIn(QStringLiteral("libraryCategories"), QStringLiteral("Monsters"));
        const auto badgeLeft = [&](const QString& word) {
            QQuickItem* text = nullptr;
            REQUIRE(waitFor([&] { return (text = app.findText(word, app.find(QStringLiteral("libraryList")))) != nullptr; }));
            return text->parentItem()->mapToScene(QPointF(0, 0)).x();
        };
        CHECK(badgeLeft(QStringLiteral("SRD 5.1")) == badgeLeft(QStringLiteral("Homebrew")));
    }
    library().remove("monster", "hb_badge_shrub");
    ContentService::instance().reloadHomebrew();
}
