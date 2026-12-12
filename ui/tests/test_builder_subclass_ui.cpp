// CRE-08 in the real window: a subclass is a step of its own, right after the class, whenever the starting level unlocks one.
#include "ui/tests/AppHarness.h"

#include "ui/CharacterViewModel.h"

#include <catch2/catch_test_macros.hpp>

#include <QMetaObject>

using namespace apptest;

namespace {

QStringList stepIds(QObject* flow) {
    QStringList out;
    for (const QVariant& s : flow->property("steps").toList()) out << s.toMap().value("id").toString();
    return out;
}

void pickClass(QObject* flow, const QString& id) {
    REQUIRE(QMetaObject::invokeMethod(flow, "pickClass", Q_ARG(QVariant, id)));
    pump(150);
}

void goTo(QObject* flow, const QString& step) {
    flow->setProperty("stepId", step);
    pump(250);
}

} // namespace

TEST_CASE("the subclass is a step of its own after the class, only when the starting level unlocks one", "[app][builder][cre-08]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);

    // a fighter takes its subclass at the third level: not at the first, so no step
    pickClass(flow, QStringLiteral("fighter"));
    flow->setProperty("level", 1);
    pump(150);
    CHECK_FALSE(stepIds(flow).contains(QStringLiteral("subclass")));
    flow->setProperty("level", 2);
    pump(150);
    CHECK_FALSE(stepIds(flow).contains(QStringLiteral("subclass")));
    // at the third it is offered, and it comes right after the class and before the background
    flow->setProperty("level", 3);
    pump(150);
    QStringList ids = stepIds(flow);
    const int at = ids.indexOf(QStringLiteral("subclass"));
    REQUIRE(at >= 0);
    CHECK(at == ids.indexOf(QStringLiteral("class")) + 1);
    // (a character above the first level has its levels told next, and then the background)
    CHECK(at + 1 == ids.indexOf(QStringLiteral("levels")));
    CHECK(at + 2 == ids.indexOf(QStringLiteral("background")));

    // a cleric has one from the first level
    pickClass(flow, QStringLiteral("cleric"));
    flow->setProperty("level", 1);
    pump(150);
    CHECK(stepIds(flow).contains(QStringLiteral("subclass")));

    // a class with no subclass in the installed content never has the step, whatever the level
    flow->setProperty("classId", "");
    pump(150);
    CHECK_FALSE(stepIds(flow).contains(QStringLiteral("subclass")));
}

TEST_CASE("the class step no longer holds the subclass; its own step lists them and picks one", "[app][builder][cre-08]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    pickClass(flow, QStringLiteral("cleric"));
    flow->setProperty("level", 1);
    goTo(flow, QStringLiteral("class"));
    CHECK_FALSE(app.shown(QStringLiteral("subclassCards")));   // not on the class step any more

    goTo(flow, QStringLiteral("subclass"));
    QQuickItem* cards = app.wait(QStringLiteral("subclassCards"));
    CHECK(cards->isVisible());
    // a subclass of the class is there to choose, and choosing it settles the step
    const QVariantList subclasses = flow->property("subclasses").toList();
    REQUIRE_FALSE(subclasses.isEmpty());
    const QString first = subclasses.first().toMap().value("id").toString();
    CHECK(flow->property("subclassId").toString().isEmpty());
    {
        QVariant complete;
        QMetaObject::invokeMethod(flow, "completeOf", Q_RETURN_ARG(QVariant, complete), Q_ARG(QVariant, QStringLiteral("subclass")));
        CHECK_FALSE(complete.toBool());
    }
    app.click(QStringLiteral("subclassCard_") + first);
    CHECK(flow->property("subclassId").toString() == first);
    {
        QVariant complete, summary;
        QMetaObject::invokeMethod(flow, "completeOf", Q_RETURN_ARG(QVariant, complete), Q_ARG(QVariant, QStringLiteral("subclass")));
        QMetaObject::invokeMethod(flow, "summaryOf", Q_RETURN_ARG(QVariant, summary), Q_ARG(QVariant, QStringLiteral("subclass")));
        CHECK(complete.toBool());
        CHECK(summary.toString() == subclasses.first().toMap().value("name").toString());
    }

    // "choose later" is still there: the choice then waits among the class features
    app.click(QStringLiteral("subclassCard_later"));
    CHECK(flow->property("subclassId").toString().isEmpty());
    QVariant summary;
    QMetaObject::invokeMethod(flow, "summaryOf", Q_RETURN_ARG(QVariant, summary), Q_ARG(QVariant, QStringLiteral("subclass")));
    CHECK(summary.toString() == QStringLiteral("Choose later"));
}

TEST_CASE("a subclass chosen in its step is the one the character is made with", "[app][builder][cre-08]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    auto* vm = qobject_cast<CharacterViewModel*>(flow->property("character").value<QObject*>());
    REQUIRE(vm != nullptr);
    pickClass(flow, QStringLiteral("cleric"));
    flow->setProperty("level", 1);
    REQUIRE_FALSE(flow->property("subclasses").toList().isEmpty());
    const QString chosen = flow->property("subclasses").toList().first().toMap().value("id").toString();
    goTo(flow, QStringLiteral("subclass"));
    app.click(QStringLiteral("subclassCard_") + chosen);
    CHECK(flow->property("subclassId").toString() == chosen);
    // the page's own key for "what goes into the character" includes it, so the draft is made again if it is changed
    CHECK(flow->property("specKey").toString().contains(chosen));
}
