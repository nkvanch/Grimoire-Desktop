// Point-budget choices in the real window (engine gaps, Task 4): the waiting row opens a stepper per entry, shows the points left, and
// keeps Confirm closed until the spending is allowed. The authoring list offers "Add: Point budget".
#include "ui/tests/AppHarness.h"

#include "ui/CharacterViewModel.h"

#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <QUrl>

using namespace grimoire;
using namespace apptest;

namespace {

std::string readText(const QString& path) {
    QFile f(path);
    REQUIRE(f.open(QIODevice::ReadOnly));
    return f.readAll().toStdString();
}

OrderedJson feature(const std::string& id) {
    return OrderedJson{{"id", id},
                       {"name", id},
                       {"description", "Does " + id + "."},
                       {"source", OrderedJson{{"kind", "class"}, {"refId", "fighter"}}},
                       {"level", 1},
                       {"isActive", true},
                       {"effects", OrderedJson::array()},
                       {"actions", OrderedJson::array()},
                       {"choices", OrderedJson::array()}};
}

QUrl fighterWithBudget(QTemporaryDir& dir, bool spendAll) {
    auto parsed = CharacterDocument::parse(readText(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/choices-5e-fighter-L1.json")));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    OrderedJson def = OrderedJson::object();
    def["id"] = "rank";
    def["kind"] = "allocate";
    def["prompt"] = "Spend your training";
    def["budget"] = 4;
    def["costPerStep"] = 1;
    def["spendAll"] = spendAll;
    def["pool"] = OrderedJson::array({OrderedJson{{"id", "power"}, {"label", "Power"}, {"max", 3}, {"value", feature("feat_power")}},
                                      OrderedJson{{"id", "speed"}, {"label", "Speed"}, {"max", 2}, {"value", feature("feat_speed")}}});
    def["grants"] = OrderedJson::array();
    def["required"] = true;
    def["resolved"] = false;
    queueChoice(doc.entity(), def, 1, "", nullptr);
    const QString path = dir.path() + (spendAll ? "/budget-all.json" : "/budget.json");
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(doc.serialize()));
    return QUrl::fromLocalFile(path);
}

QQuickItem* chooseButton(App& app, const QString& promptStart) {
    QQuickItem* label = nullptr;
    waitFor([&] {
        std::function<QQuickItem*(QQuickItem*)> walk = [&](QQuickItem* item) -> QQuickItem* {
            if (item->isVisible() && item->width() > 0 && item->property("text").isValid() && item->property("text").toString().startsWith(promptStart))
                return item;
            for (QQuickItem* child : item->childItems())
                if (QQuickItem* hit = walk(child)) return hit;
            return nullptr;
        };
        return (label = walk(app.window->contentItem())) != nullptr;
    });
    REQUIRE(label != nullptr);
    for (QQuickItem* p = label->parentItem(); p; p = p->parentItem()) {
        if (QQuickItem* button = app.findText(QString::fromUtf8("Choose\xE2\x80\xA6"), p)) return button;
    }
    return nullptr;
}

QString textOf(App& app, const QString& name) { return app.wait(name)->property("text").toString(); }

} // namespace

TEST_CASE("the steppers spend the points, show what is left and stop at the most", "[app][allocate]") {
    QTemporaryDir dir;
    App app(fighterWithBudget(dir, false));
    QQuickItem* choose = chooseButton(app, QStringLiteral("Spend your training"));
    REQUIRE(choose != nullptr);
    app.click(choose);
    pump(300);
    REQUIRE(app.shown(QStringLiteral("allocation")));
    CHECK(textOf(app, QStringLiteral("pointsLeft")).startsWith(QStringLiteral("4 of 4 points left")));

    for (int i = 0; i < 3; ++i) {
        app.click(app.wait(QStringLiteral("more_power")));
        pump(120);
    }
    CHECK(textOf(app, QStringLiteral("steps_power")) == QStringLiteral("3 / 3"));
    CHECK(textOf(app, QStringLiteral("pointsLeft")).startsWith(QStringLiteral("1 of 4 points left")));
    // the entry's most is reached: its plus does nothing more
    CHECK_FALSE(app.wait(QStringLiteral("more_power"))->property("enabled").toBool());
    app.click(app.wait(QStringLiteral("more_speed")));
    pump(120);
    CHECK(textOf(app, QStringLiteral("pointsLeft")).startsWith(QStringLiteral("0 of 4 points left")));
    // no points left: no entry can take another
    CHECK_FALSE(app.wait(QStringLiteral("more_speed"))->property("enabled").toBool());
    app.click(app.wait(QStringLiteral("less_power")));
    pump(120);
    CHECK(textOf(app, QStringLiteral("steps_power")) == QStringLiteral("2 / 3"));
}

TEST_CASE("confirming spends the points and grants the entries", "[app][allocate]") {
    QTemporaryDir dir;
    App app(fighterWithBudget(dir, false));
    app.click(chooseButton(app, QStringLiteral("Spend your training")));
    pump(300);
    app.click(app.wait(QStringLiteral("more_power")));
    app.click(app.wait(QStringLiteral("more_power")));
    app.click(app.wait(QStringLiteral("more_speed")));
    pump(200);
    app.click(app.wait(QStringLiteral("choiceConfirm")));
    pump(500);
    QQuickItem* sheet = app.findAny(QStringLiteral("characterSheet"));
    REQUIRE(sheet != nullptr);
    auto* vm = qobject_cast<CharacterViewModel*>(sheet->property("viewModel").value<QObject*>());
    REQUIRE(vm != nullptr);
    for (const QVariant& row : vm->progression()->pendingChoices()) CHECK(row.toMap().value("id").toString() != QStringLiteral("rank_1"));
}

TEST_CASE("a choice that must be spent in full keeps Confirm closed until it is", "[app][allocate]") {
    QTemporaryDir dir;
    App app(fighterWithBudget(dir, true));
    app.click(chooseButton(app, QStringLiteral("Spend your training")));
    pump(300);
    CHECK(textOf(app, QStringLiteral("pointsLeft")).contains(QStringLiteral("must be spent")));
    CHECK_FALSE(app.wait(QStringLiteral("choiceConfirm"))->property("enabled").toBool());
    for (int i = 0; i < 3; ++i) {
        app.click(app.wait(QStringLiteral("more_power")));
        pump(100);
    }
    CHECK_FALSE(app.wait(QStringLiteral("choiceConfirm"))->property("enabled").toBool());   // one left
    app.click(app.wait(QStringLiteral("more_speed")));
    pump(150);
    CHECK(app.wait(QStringLiteral("choiceConfirm"))->property("enabled").toBool());
}

TEST_CASE("the choices list offers a point budget and shows its settings", "[app][allocate]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    QQuickItem* page = app.wait(QStringLiteral("homebrewPage"));
    REQUIRE(QMetaObject::invokeMethod(page, "startNew", Q_ARG(QVariant, QStringLiteral("race"))));
    pump(300);
    QVariantMap budget{{"localId", "rank"}, {"kind", "point_budget"},    {"prompt", ""},        {"budget", "5"},    {"costPerStep", "1"},
                       {"spendAll", false}, {"options", QVariantList{}}, {"replaceTiming", ""}, {"replaceRule", ""}};
    REQUIRE(QMetaObject::invokeMethod(page, "setField", Q_ARG(QVariant, QStringLiteral("pendingChoices")), Q_ARG(QVariant, QVariantList{budget})));
    pump(300);
    QVariantList steps = page->property("steps").toList();
    int at = -1;
    for (int i = 0; i < steps.size(); ++i)
        if (steps[i].toMap().value("label").toString() == QStringLiteral("Player choices")) at = i;
    REQUIRE(at >= 0);
    REQUIRE(QMetaObject::invokeMethod(page, "goStep", Q_ARG(QVariant, at)));
    pump(300);
    CHECK(app.findText(QStringLiteral("Add: Point budget")) != nullptr);
    CHECK(app.wait(QStringLiteral("budgetSettings"))->isVisible());
    CHECK(app.wait(QStringLiteral("budgetPoints"))->isVisible());
}
