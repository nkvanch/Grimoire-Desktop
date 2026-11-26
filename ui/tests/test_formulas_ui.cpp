// Formulas in the real window (engine gaps, Task 1): the trait editor says what is wrong with a formula as it is written.
#include "ui/tests/AppHarness.h"
#include "ui/FormulaCheck.h"

#include <catch2/catch_test_macros.hpp>

using namespace apptest;

namespace {

QQuickItem* featWithTrait(App& app, const QVariantMap& trait) {
    QQuickItem* page = app.wait(QStringLiteral("homebrewPage"));
    REQUIRE(QMetaObject::invokeMethod(page, "startNew", Q_ARG(QVariant, QStringLiteral("feat"))));
    pump(300);
    REQUIRE(QMetaObject::invokeMethod(page, "setTrait", Q_ARG(QVariant, trait)));
    pump(300);
    // the feat's effect step: the one after the basics
    QVariantList steps = page->property("steps").toList();
    int effect = -1;
    for (int i = 0; i < steps.size(); ++i) {
        if (steps[i].toMap().value("label").toString().contains(QStringLiteral("ffect"))) effect = i;
    }
    INFO("steps: " << steps.size());
    REQUIRE(effect >= 0);
    REQUIRE(QMetaObject::invokeMethod(page, "goStep", Q_ARG(QVariant, effect)));
    pump(300);
    return page;
}

QVariantMap poolTrait(const QString& formula) {
    return QVariantMap{{"name", "Surge"}, {"effectKind", "resource_ability"}, {"uses", "1"}, {"usesScaling", "formula"}, {"usesFormula", formula}};
}

} // namespace

TEST_CASE("the trait editor says why a uses formula is wrong, and says nothing for a good one", "[app][formulas]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    featWithTrait(app, poolTrait(QStringLiteral("level +")));
    QQuickItem* problem = app.wait(QStringLiteral("usesFormulaProblem"));
    REQUIRE(problem);
    CHECK(problem->property("text").toString().contains(QStringLiteral("position")));

    featWithTrait(app, poolTrait(QStringLiteral("2 + cha_modifier")));
    CHECK_FALSE(app.shown(QStringLiteral("usesFormulaProblem")));

    featWithTrait(app, poolTrait(QStringLiteral("level + mana")));
    problem = app.wait(QStringLiteral("usesFormulaProblem"));
    REQUIRE(problem);
    CHECK(problem->property("text").toString().contains(QStringLiteral("mana")));
}

TEST_CASE("the formula field is only there when a formula is chosen", "[app][formulas]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    QVariantMap fixed = poolTrait(QStringLiteral("level + 1"));
    fixed["usesScaling"] = "none";
    featWithTrait(app, fixed);
    CHECK_FALSE(app.shown(QStringLiteral("usesFormula")));
    featWithTrait(app, poolTrait(QStringLiteral("level + 1")));
    CHECK(app.shown(QStringLiteral("usesFormula")));
}

TEST_CASE("the check behind the field reads a formula the way the core does", "[app][formulas]") {
    FormulaCheck check;
    CHECK(check.problem(QStringLiteral("level +"), false).contains(QStringLiteral("position")));
    CHECK(check.problem(QStringLiteral("level + mana"), false).contains(QStringLiteral("mana")));
    CHECK(check.problem(QStringLiteral("2 + cha_modifier"), false).isEmpty());
    CHECK(check.problem(QStringLiteral(""), false).isEmpty());
}
