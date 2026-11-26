// CRE-08 in the real window: a subclass is a step of its own, right after the class, whenever the starting level unlocks one.
#include "ui/tests/AppHarness.h"

#include "ui/CharacterViewModel.h"

#include <catch2/catch_test_macros.hpp>

#include <QMetaObject>

using namespace apptest;

namespace {

QStringList stepIds(QQuickItem* builder) {
    QStringList out;
    for (const QVariant& s : builder->property("steps").toList()) out << s.toMap().value("id").toString();
    return out;
}

void pickClass(QQuickItem* builder, const QString& id) {
    REQUIRE(QMetaObject::invokeMethod(builder, "pickClass", Q_ARG(QVariant, id)));
    pump(150);
}

void goTo(QQuickItem* builder, const QString& step) {
    builder->setProperty("stepId", step);
    pump(250);
}

} // namespace

TEST_CASE("the subclass is a step of its own after the class, only when the starting level unlocks one", "[app][builder][cre-08]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* builder = app.wait("builderPage");

    // a fighter takes its subclass at the third level: not at the first, so no step
    pickClass(builder, QStringLiteral("fighter"));
    builder->setProperty("level", 1);
    pump(150);
    CHECK_FALSE(stepIds(builder).contains(QStringLiteral("subclass")));
    builder->setProperty("level", 2);
    pump(150);
    CHECK_FALSE(stepIds(builder).contains(QStringLiteral("subclass")));
    // at the third it is offered, and it comes right after the class and before the background
    builder->setProperty("level", 3);
    pump(150);
    QStringList ids = stepIds(builder);
    const int at = ids.indexOf(QStringLiteral("subclass"));
    REQUIRE(at >= 0);
    CHECK(at == ids.indexOf(QStringLiteral("class")) + 1);
    // (a character above the first level has its levels told next, and then the background)
    CHECK(at + 1 == ids.indexOf(QStringLiteral("levels")));
    CHECK(at + 2 == ids.indexOf(QStringLiteral("background")));

    // a cleric has one from the first level
    pickClass(builder, QStringLiteral("cleric"));
    builder->setProperty("level", 1);
    pump(150);
    CHECK(stepIds(builder).contains(QStringLiteral("subclass")));

    // a class with no subclass in the installed content never has the step, whatever the level
    builder->setProperty("classId", "");
    pump(150);
    CHECK_FALSE(stepIds(builder).contains(QStringLiteral("subclass")));
}

TEST_CASE("the class step no longer holds the subclass; its own step lists them and picks one", "[app][builder][cre-08]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* builder = app.wait("builderPage");
    pickClass(builder, QStringLiteral("cleric"));
    builder->setProperty("level", 1);
    goTo(builder, QStringLiteral("class"));
    CHECK_FALSE(app.shown(QStringLiteral("subclassCards")));   // not on the class step any more

    goTo(builder, QStringLiteral("subclass"));
    QQuickItem* cards = app.wait(QStringLiteral("subclassCards"));
    CHECK(cards->isVisible());
    // a subclass of the class is there to choose, and choosing it settles the step
    const QVariantList subclasses = builder->property("subclasses").toList();
    REQUIRE_FALSE(subclasses.isEmpty());
    const QString first = subclasses.first().toMap().value("id").toString();
    CHECK(builder->property("subclassId").toString().isEmpty());
    {
        QVariant complete;
        QMetaObject::invokeMethod(builder, "completeOf", Q_RETURN_ARG(QVariant, complete), Q_ARG(QVariant, QStringLiteral("subclass")));
        CHECK_FALSE(complete.toBool());
    }
    app.click(QStringLiteral("subclassCard_") + first);
    CHECK(builder->property("subclassId").toString() == first);
    {
        QVariant complete, summary;
        QMetaObject::invokeMethod(builder, "completeOf", Q_RETURN_ARG(QVariant, complete), Q_ARG(QVariant, QStringLiteral("subclass")));
        QMetaObject::invokeMethod(builder, "summaryOf", Q_RETURN_ARG(QVariant, summary), Q_ARG(QVariant, QStringLiteral("subclass")));
        CHECK(complete.toBool());
        CHECK(summary.toString() == subclasses.first().toMap().value("name").toString());
    }

    // "choose later" is still there: the choice then waits among the class features
    app.click(QStringLiteral("subclassCard_later"));
    CHECK(builder->property("subclassId").toString().isEmpty());
    QVariant summary;
    QMetaObject::invokeMethod(builder, "summaryOf", Q_RETURN_ARG(QVariant, summary), Q_ARG(QVariant, QStringLiteral("subclass")));
    CHECK(summary.toString() == QStringLiteral("Choose later"));
}

TEST_CASE("a subclass chosen in its step is the one the character is made with", "[app][builder][cre-08]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* builder = app.wait("builderPage");
    auto* vm = qobject_cast<CharacterViewModel*>(builder->property("character").value<QObject*>());
    REQUIRE(vm != nullptr);
    pickClass(builder, QStringLiteral("cleric"));
    builder->setProperty("level", 1);
    REQUIRE_FALSE(builder->property("subclasses").toList().isEmpty());
    const QString chosen = builder->property("subclasses").toList().first().toMap().value("id").toString();
    goTo(builder, QStringLiteral("subclass"));
    app.click(QStringLiteral("subclassCard_") + chosen);
    CHECK(builder->property("subclassId").toString() == chosen);
    // the page's own key for "what goes into the character" includes it, so the draft is made again if it is changed
    CHECK(builder->property("specKey").toString().contains(chosen));
}
