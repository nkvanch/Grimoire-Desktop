// The species and subrace trait lists stay quick with many traits (found 2026-11-19: the species trait editor was sluggish). Every row used to build a
// whole trait editor, open or not, and every committed edit rebuilt them all; now only the open trait has one. Measured here by counting the editors
// built, which is what made it slow, with the time of one committed edit written out for information.
#include "ui/tests/AppHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <QElapsedTimer>
#include <QMetaObject>

#include <functional>

using namespace apptest;

namespace {

int editorsBuilt(App& app) {
    int n = 0;
    std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
        if (item->objectName() == QStringLiteral("traitEditor")) ++n;
        for (QQuickItem* child : item->childItems()) walk(child);
    };
    walk(app.window->contentItem());
    return n;
}

QVariantList traits(int count) {
    QVariantList out;
    for (int i = 0; i < count; ++i)
        out << QVariantMap{{"localId", QStringLiteral("t%1").arg(i)}, {"name", QStringLiteral("Trait %1").arg(i)}, {"description", ""}, {"effectKind", "none"}};
    return out;
}

void goTo(QQuickItem* page, const QString& label) {
    const QVariantList steps = page->property("steps").toList();
    for (int i = 0; i < steps.size(); ++i) {
        if (steps[i].toMap().value("label").toString() == label) {
            REQUIRE(QMetaObject::invokeMethod(page, "goStep", Q_ARG(QVariant, i)));
            pump(300);
            return;
        }
    }
    FAIL("no step " << label.toStdString());
}

} // namespace

TEST_CASE("a species' trait list builds an editor only for the trait that is open", "[app][homebrew][traits][speed]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    QQuickItem* page = app.wait(QStringLiteral("homebrewPage"));
    REQUIRE(QMetaObject::invokeMethod(page, "startNew", Q_ARG(QVariant, QStringLiteral("race"))));
    pump(300);
    const int base = editorsBuilt(app);   // the page's own, for the builders of single traits (a feat, a feature): there with or without a species' traits
    REQUIRE(QMetaObject::invokeMethod(page, "setField", Q_ARG(QVariant, QStringLiteral("traits")), Q_ARG(QVariant, traits(12))));
    pump(300);
    goTo(page, QStringLiteral("Traits"));
    CHECK(editorsBuilt(app) - base == 0);

    app.click(app.wait(QStringLiteral("traitEdit_0")));
    pump(300);
    CHECK(editorsBuilt(app) - base == 1);

    // one committed edit: what the page does after typing pauses
    QElapsedTimer timer;
    timer.start();
    QVariantList next = traits(12);
    QVariantMap first = next[0].toMap();
    first["name"] = QStringLiteral("Renamed");
    next[0] = first;
    REQUIRE(QMetaObject::invokeMethod(page, "setField", Q_ARG(QVariant, QStringLiteral("traits")), Q_ARG(QVariant, next)));
    pump(0);
    WARN("one committed edit with 12 traits took " << timer.elapsed() << " ms");
    CHECK(editorsBuilt(app) - base == 1);
}

TEST_CASE("a subrace's traits inside the species builder build an editor only for the open trait, and search spells like the species' own",
          "[app][homebrew][traits][speed]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    QQuickItem* page = app.wait(QStringLiteral("homebrewPage"));
    REQUIRE(QMetaObject::invokeMethod(page, "startNew", Q_ARG(QVariant, QStringLiteral("race"))));
    pump(300);
    const int base = editorsBuilt(app);
    QVariantList subraces;
    for (int i = 0; i < 3; ++i)
        subraces << QVariantMap{
            {"localId", QStringLiteral("sr%1").arg(i)}, {"name", QStringLiteral("Sub %1").arg(i)}, {"abiBonuses", QVariantMap()}, {"traits", traits(4)}};
    REQUIRE(QMetaObject::invokeMethod(page, "setField", Q_ARG(QVariant, QStringLiteral("subraces")), Q_ARG(QVariant, subraces)));
    pump(300);
    goTo(page, QStringLiteral("Subraces"));
    CHECK(editorsBuilt(app) - base == 0);
    app.click(app.wait(QStringLiteral("traitEdit_0")));
    pump(300);
    CHECK(editorsBuilt(app) - base == 1);
    // the open trait's editor can search spells, as a species' own trait's can (a spell-granting trait names its spells)
    QQuickItem* lists = app.wait(QStringLiteral("subraceTraits_0"));
    QVariant found;
    REQUIRE(QMetaObject::invokeMethod(lists, "spellsFor", Q_RETURN_ARG(QVariant, found), Q_ARG(QVariant, QStringLiteral("fire")),
                                      Q_ARG(QVariant, QStringLiteral("leveled"))));
    CHECK_FALSE(found.toList().isEmpty());
}
