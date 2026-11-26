// Choice chains in the real window (engine gaps, Task 2): the choices list offers "asked only if the player took ...".
#include "ui/tests/AppHarness.h"

#include <catch2/catch_test_macros.hpp>

using namespace apptest;

namespace {

QVariantMap pool(const QString& localId, const QStringList& names, const QString& byChoice = QString(), const QString& byOption = QString()) {
    QVariantList options;
    for (const QString& n : names) options << QVariantMap{{"trait", QVariantMap{{"name", n}}}, {"minLevel", ""}};
    QVariantMap d{{"localId", localId}, {"kind", "feature_pool"}, {"count", "1"},     {"prompt", ""},
                  {"options", options}, {"replaceTiming", ""},    {"replaceRule", ""}};
    if (!byChoice.isEmpty()) {
        d["unlockedByChoice"] = byChoice;
        d["unlockedByOption"] = byOption;
    }
    return d;
}

QQuickItem* raceChoices(App& app, const QVariantList& drafts) {
    QQuickItem* page = app.wait(QStringLiteral("homebrewPage"));
    REQUIRE(QMetaObject::invokeMethod(page, "startNew", Q_ARG(QVariant, QStringLiteral("race"))));
    pump(300);
    REQUIRE(QMetaObject::invokeMethod(page, "setField", Q_ARG(QVariant, QStringLiteral("pendingChoices")), Q_ARG(QVariant, drafts)));
    pump(300);
    QVariantList steps = page->property("steps").toList();
    int at = -1;
    for (int i = 0; i < steps.size(); ++i) {
        if (steps[i].toMap().value("label").toString() == QStringLiteral("Player choices")) at = i;
    }
    REQUIRE(at >= 0);
    REQUIRE(QMetaObject::invokeMethod(page, "goStep", Q_ARG(QVariant, at)));
    pump(300);
    return page;
}

} // namespace

TEST_CASE("a choice can be set to wait for an option of another", "[app][chains]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    raceChoices(app, QVariantList{pool("path", {"Fire", "Ice"}), pool("boon", {"Burn"}, "path", "Fire")});
    CHECK(app.shown(QStringLiteral("chainSection")));
    QQuickItem* option = app.wait(QStringLiteral("chainOption"));
    // the options offered are the earlier pool's, by name
    const QVariantList offered = option->property("options").toList();
    QStringList names;
    for (const QVariant& o : offered) names << o.toMap().value("label").toString();
    CHECK(names == QStringList({"Fire", "Ice"}));
    CHECK(option->property("value").toString() == QStringLiteral("Fire"));
}

TEST_CASE("a lone choice has nothing to wait for", "[app][chains]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    raceChoices(app, QVariantList{pool("path", {"Fire", "Ice"})});
    CHECK_FALSE(app.shown(QStringLiteral("chainSection")));
}
