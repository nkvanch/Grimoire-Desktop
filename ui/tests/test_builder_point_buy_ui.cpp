// Point buy in the real window: the Builder buys ability scores on the table the chosen house rules set. A saved set of house rules with a
// 32-point budget is picked on the first step; on the scores step the buy is driven by clicking the plus buttons, to the spread the
// Crucible benchmark names (15 15 14 12 11 8 is 32 points) and one step past it (33 points), which the window must refuse.
#include "ui/tests/AppHarness.h"
#include "ui/CharacterViewModel.h"

#include <catch2/catch_test_macros.hpp>

#include <QVariantMap>

#include <algorithm>

using namespace apptest;

namespace {

// the six "+" buttons of the scores step, in ability order (the tiles are laid out row by row)
std::vector<QQuickItem*> plusButtons(const App& app) {
    std::vector<QQuickItem*> found;
    std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
        if (item->isVisible() && item->width() > 0 && item->property("text").isValid() && item->property("text").toString() == QStringLiteral("+")) {
            found.push_back(item);   // the button; the label inside it says the same and is not a second button
            return;
        }
        for (QQuickItem* child : item->childItems()) walk(child);
    };
    walk(app.window->contentItem());
    std::sort(found.begin(), found.end(), [](QQuickItem* a, QQuickItem* b) {
        const QPointF pa = a->mapToScene(QPointF(0, 0)), pb = b->mapToScene(QPointF(0, 0));
        return std::abs(pa.y() - pb.y()) > 4 ? pa.y() < pb.y() : pa.x() < pb.x();
    });
    return found;
}

QVariantMap scoresOf(QQuickItem* builder) { return builder->property("scores").toMap(); }

void buy(App& app, int tile, int times) {
    for (int i = 0; i < times; ++i) app.click(plusButtons(app).at(static_cast<size_t>(tile)));
}

} // namespace

TEST_CASE("the Builder buys ability scores on the table the chosen house rules set", "[app][pointbuy]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* builder = app.wait("builderPage");
    auto* vm = qobject_cast<CharacterViewModel*>(builder->property("character").value<QObject*>());
    REQUIRE(vm != nullptr);

    // a set of house rules kept on this computer, with 32 points to spend
    QVariantMap customRules;
    customRules.insert("pointBuyPoints", 32);
    QVariantMap draft;
    draft.insert("name", "Heroic");
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("customRules", customRules);
    REQUIRE(vm->saveRuleProfile(QString(), draft).value("ok").toBool());

    // the page learns of it when its first step is shown again, as it is after a visit to another page
    builder->setProperty("stepId", "species");
    pump(100);
    builder->setProperty("stepId", "basics");
    pump(200);
    REQUIRE(app.shown("ruleProfileChips"));
    app.clickIn("ruleProfileChips", QStringLiteral("Heroic"));
    CHECK(builder->property("ruleProfileId").toString() == vm->ruleProfiles().last().toMap().value("id").toString());

    builder->setProperty("stepId", "scores");
    pump(200);
    app.clickText(QStringLiteral("Point buy"));
    REQUIRE(app.text("pointBuyBudget") == QStringLiteral("0 / 32 points"));

    // 15 15 14 12 11 8: 9 + 9 + 7 + 4 + 3 + 0
    buy(app, 0, 7);
    buy(app, 1, 7);
    buy(app, 2, 6);
    buy(app, 3, 4);
    buy(app, 4, 3);
    CHECK(app.text("pointBuyBudget") == QStringLiteral("32 / 32 points"));
    const QVariantMap spread = scoresOf(builder);
    CHECK(spread.value("str").toInt() == 15);
    CHECK(spread.value("dex").toInt() == 15);
    CHECK(spread.value("con").toInt() == 14);
    CHECK(spread.value("int").toInt() == 12);
    CHECK(spread.value("wis").toInt() == 11);
    CHECK(spread.value("cha").toInt() == 8);

    // one more point is 33: the window does not take the step
    buy(app, 5, 1);
    CHECK(scoresOf(builder).value("cha").toInt() == 8);
    CHECK(app.text("pointBuyBudget") == QStringLiteral("32 / 32 points"));
    CHECK(builder->property("scoresValid").toBool());

    // back to the book's table, where that spread costs too much: the buy starts again instead of keeping it
    builder->setProperty("stepId", "basics");
    pump(200);
    app.clickIn("ruleProfileChips", QStringLiteral("As written"));
    builder->setProperty("stepId", "scores");
    pump(200);
    CHECK(app.text("pointBuyBudget") == QStringLiteral("0 / 27 points"));
    CHECK(scoresOf(builder).value("str").toInt() == 8);
}

namespace {

bool offersStep(QQuickItem* builder, const QString& id) {
    for (const QVariant& s : builder->property("steps").toList()) {
        if (s.toMap().value("id").toString() == id) return true;
    }
    return false;
}

QString saveHouseRules(CharacterViewModel* vm, const QString& name, const QVariantMap& customRules) {
    QVariantMap draft;
    draft.insert("name", name);
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("customRules", customRules);
    const QVariantMap saved = vm->saveRuleProfile(QString(), draft);
    REQUIRE(saved.value("ok").toBool());
    return saved.value("id").toString();
}

} // namespace

TEST_CASE("the Builder offers the feats step at the first level only to a table with a free feat", "[app][effectiverules][feats]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* builder = app.wait("builderPage");
    auto* vm = qobject_cast<CharacterViewModel*>(builder->property("character").value<QObject*>());
    REQUIRE(vm != nullptr);

    QVariantMap free;
    free.insert("featAtCreation", true);
    QVariantMap freeButNoFeats;
    freeButNoFeats.insert("featAtCreation", true);
    freeButNoFeats.insert("featsEnabled", false);
    const QString freeId = saveHouseRules(vm, "Free feat", free);
    const QString noFeatsId = saveHouseRules(vm, "No feats", freeButNoFeats);

    auto choose = [&](const QString& label) {
        builder->setProperty("stepId", "species");
        pump(100);
        builder->setProperty("stepId", "basics");
        pump(200);
        app.clickIn("ruleProfileChips", label);
    };

    // as written, first level: nothing to decide about feats yet
    CHECK_FALSE(offersStep(builder, "feats"));
    // a table that gives a free feat
    choose(QStringLiteral("Free feat"));
    CHECK(builder->property("ruleProfileId").toString() == freeId);
    CHECK(offersStep(builder, "feats"));
    // the same rule on a table without feats: nothing to give
    choose(QStringLiteral("No feats"));
    CHECK(builder->property("ruleProfileId").toString() == noFeatsId);
    CHECK_FALSE(offersStep(builder, "feats"));
    // back to as written, but a character that starts higher may have improvements and feats to decide
    choose(QStringLiteral("As written"));
    CHECK_FALSE(offersStep(builder, "feats"));
    // before the draft exists, core says whether the chosen class and level open an improvement (MIG-009): not "any level above the first"
    builder->setProperty("classId", "fighter");
    builder->setProperty("level", 3);
    pump(100);
    CHECK_FALSE(offersStep(builder, "feats"));   // levels 2 and 3 give no improvement
    builder->setProperty("level", 4);
    pump(100);
    CHECK(offersStep(builder, "feats"));
    builder->setProperty("classId", "");
    pump(100);
    CHECK_FALSE(offersStep(builder, "feats"));   // no class yet, so nothing can be said about its improvements
    // a table that gives a bonus feat at every level has one at the first
    QVariantMap bonus;
    bonus.insert("bonusFeatEveryLevel", true);
    saveHouseRules(vm, "Bonus feats", bonus);
    choose(QStringLiteral("Bonus feats"));
    builder->setProperty("classId", "fighter");
    builder->setProperty("level", 1);
    pump(100);
    CHECK(offersStep(builder, "feats"));
}

// ── MIG-019: the Builder reads the ruleset's words and stages from its declaration ───────────────────────────────────────────────

TEST_CASE("the Builder calls the origin by the ruleset's own word and walks the ruleset's stages", "[app][ruleset][mig019]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* builder = app.wait("builderPage");
    pump(200);

    auto labels = [&]() {
        QStringList out;
        for (const QVariant& s : builder->property("steps").toList()) out << s.toMap().value("label").toString();
        return out;
    };
    builder->setProperty("rulesetId", "dnd5e-2014");
    pump(100);
    CHECK(builder->property("speciesWord").toString() == QStringLiteral("Race"));
    CHECK(labels().contains(QStringLiteral("Race")));
    builder->setProperty("rulesetId", "dnd5e-2024");
    pump(100);
    CHECK(builder->property("speciesWord").toString() == QStringLiteral("Species"));
    CHECK(labels().contains(QStringLiteral("Species")));
    CHECK_FALSE(labels().contains(QStringLiteral("Race")));
    // the stages come in the declared order
    CHECK(labels().mid(0, 5) == QStringList({QStringLiteral("Name and rules"), QStringLiteral("Species"), QStringLiteral("Class"), QStringLiteral("Background"),
                                             QStringLiteral("Ability scores")}));
}
