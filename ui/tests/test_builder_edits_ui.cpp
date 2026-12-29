// A record from a pack, opened in its builder: what it has can be seen there, and the form does not call it empty (found 2026-12-27).
#include "core/storage/HomebrewLibrary.h"
#include "ui/ContentService.h"
#include "ui/tests/AppHarness.h"

#include <catch2/catch_test_macros.hpp>

using namespace apptest;
using grimoire::OrderedJson;

TEST_CASE("an item or a feat from a pack: the form shows its other properties and what it keeps", "[app][homebrew][edits]") {
    auto& service = ContentService::instance();
    auto* library = service.library();
    REQUIRE(library != nullptr);
    library->save("feat", *service.catalog().findBrowsable("feat", "dnd5e-2014", "grappler"));
    library->save("item",
                  OrderedJson::parse(R"({"id":"reef_blade","name":"Reef Blade","properties":["magic item","rare","requires attunement","martial","melee"],
        "features":[{"id":"reef_blade_desc","name":"Reef Blade","description":"It hums near water.","source":{"kind":"item","refId":"reef_blade"},"level":null,
        "effects":[{"type":"grant_resistance","target":"cold","operation":"resistance","value":null,"condition":null}],"actions":[],"choices":[],"passive":true}]})"));
    service.reloadHomebrew();
    App app(QUrl(), QStringLiteral("homebrew"));
    QQuickItem* page = app.wait(QStringLiteral("homebrewPage"));
    const auto open = [&](const QString& type, const QString& id, int step) {
        REQUIRE(QMetaObject::invokeMethod(page, "open", Q_ARG(QVariant, type), Q_ARG(QVariant, id)));
        pump(200);
        page->setProperty("activeStep", step);
        pump(200);
    };
    const QString onlyWords = QStringLiteral("Only words: it changes no numbers on the sheet.");

    open(QStringLiteral("item"), QStringLiteral("reef_blade"), 0);   // Basics, whatever kind of item it is
    CHECK(app.findText(QStringLiteral("Other properties (comma separated)")) != nullptr);
    CHECK(app.findText(QStringLiteral("requires attunement")) != nullptr);
    open(QStringLiteral("item"), QStringLiteral("reef_blade"), 3);   // Effect
    CHECK(app.findText(QStringLiteral("Mechanics kept: Resist cold")) != nullptr);
    CHECK(app.findText(onlyWords) == nullptr);
    open(QStringLiteral("feat"), QStringLiteral("grappler"), 1);   // Effect
    CHECK(app.findText(QStringLiteral("This feat's mechanics came from a saved record and are kept unless you change the effect.")) != nullptr);
    CHECK(app.findText(onlyWords) == nullptr);

    library->remove("feat", "grappler");
    library->remove("item", "reef_blade");
    service.reloadHomebrew();
}
