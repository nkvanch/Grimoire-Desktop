// Changing a spell or weapon in the real window (engine gaps, Task 6): the trait editor offers the kind, the properties a spell or weapon can
// have changed, and says what is wrong with a change as it is written.
#include "ui/tests/AppHarness.h"

#include <catch2/catch_test_macros.hpp>

using namespace apptest;

namespace {

void featWithTrait(App& app, const QVariantMap& trait) {
    QQuickItem* page = app.wait(QStringLiteral("homebrewPage"));
    REQUIRE(QMetaObject::invokeMethod(page, "startNew", Q_ARG(QVariant, QStringLiteral("feat"))));
    pump(300);
    REQUIRE(QMetaObject::invokeMethod(page, "setTrait", Q_ARG(QVariant, trait)));
    pump(300);
    const QVariantList steps = page->property("steps").toList();
    int effect = -1;
    for (int i = 0; i < steps.size(); ++i) {
        if (steps[i].toMap().value("label").toString().contains(QStringLiteral("ffect"))) effect = i;
    }
    REQUIRE(effect >= 0);
    REQUIRE(QMetaObject::invokeMethod(page, "goStep", Q_ARG(QVariant, effect)));
    pump(300);
}

QVariantMap changer(const QString& property, const QString& op, const QString& value) {
    return QVariantMap{{"name", "Quiet Blessing"},
                       {"effectKind", "modify_record"},
                       {"recordType", "spell"},
                       {"recordMatch", QVariantMap{{"id", "Bless"}}},
                       {"recordChanges", QVariantList{QVariantMap{{"property", property}, {"op", op}, {"value", value}}}}};
}

} // namespace

TEST_CASE("the trait editor changes a spell and says what is wrong with a change", "[app][overlay]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    featWithTrait(app, changer(QStringLiteral("components"), QStringLiteral("remove"), QStringLiteral("Q")));
    REQUIRE(app.shown(QStringLiteral("recordChangeSection")));
    QQuickItem* problem = app.wait(QStringLiteral("recordChangeProblem"));
    CHECK(problem->property("text").toString().contains(QStringLiteral("V, S or M")));
    CHECK(app.wait(QStringLiteral("recordMatchValue"))->isVisible());

    featWithTrait(app, changer(QStringLiteral("components"), QStringLiteral("remove"), QStringLiteral("V")));
    CHECK_FALSE(app.shown(QStringLiteral("recordChangeProblem")));
}
