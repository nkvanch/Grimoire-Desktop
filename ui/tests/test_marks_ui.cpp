// Marks on targets in the real window (engine gaps, Task 3): the sheet lists them, names the target, adds up damage, and ends one with a click.
#include "ui/tests/UiSupport.h"
#include "ui/tests/AppHarness.h"

#include "ui/CharacterViewModel.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QAccessible>
#include <QFile>
#include <QtTest/QTest>
#include <QTemporaryDir>

using namespace apptest;
using namespace grimoire;

namespace {

QUrl fighterWithMarks(QTemporaryDir& dir) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        QFile f(QCoreApplication::applicationDirPath() + "/packs/" + pack);
        REQUIRE(f.open(QIODevice::ReadOnly));
        catalog.addPack(OrderedJson::parse(f.readAll().toStdString()));
    }
    CharacterSpec cs;
    cs.id = "marker";
    cs.name = "Marker";
    cs.classId = "fighter";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.stats = {{"str", 15}, {"dex", 12}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 8}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    made.character->entity()["trackedEffects"] =
        OrderedJson::array({OrderedJson{{"id", "te_1"},
                                        {"name", "Marked"},
                                        {"targetName", ""},
                                        {"visibility", "party"},
                                        {"endsOn", "long_rest"},
                                        {"records", true},
                                        {"recordedDamage", 0}},
                            OrderedJson{{"id", "te_2"}, {"name", "Cursed"}, {"targetName", "Goblin"}, {"visibility", "party"}}});
    const QString path = dir.path() + "/marker.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(made.character->serialize()));
    return QUrl::fromLocalFile(path);
}

} // namespace

TEST_CASE("the sheet lists the marks and ends one with a click", "[app][marks]") {
    QTemporaryDir dir;
    App app(fighterWithMarks(dir));
    CharacterViewModel* vm = viewModelOf(app);
    REQUIRE(app.shown(QStringLiteral("marksStrip")));
    CHECK(vm->play()->marks().size() == 2);
    CHECK(app.shown(QStringLiteral("mark_te_1")));
    CHECK(app.shown(QStringLiteral("mark_te_2")));

    app.click(app.wait(QStringLiteral("endMark_te_2")));
    waitFor([&] { return vm->play()->marks().size() == 1; });
    CHECK(vm->play()->marks().size() == 1);
    CHECK_FALSE(app.shown(QStringLiteral("mark_te_2")));
    CHECK(app.shown(QStringLiteral("mark_te_1")));

    // the end is one undoable step
    REQUIRE(vm->canUndo());
    vm->undo();
    pump(300);
    CHECK(vm->play()->marks().size() == 2);
}

TEST_CASE("naming the target and adding damage show on the sheet", "[app][marks]") {
    QTemporaryDir dir;
    App app(fighterWithMarks(dir));
    CharacterViewModel* vm = viewModelOf(app);
    vm->play()->setMarkTarget(QStringLiteral("te_1"), QStringLiteral("Orc chief"));
    vm->play()->addMarkDamage(QStringLiteral("te_1"), 6);
    pump(400);
    QQuickItem* damage = app.wait(QStringLiteral("markDamage_te_1"));
    CHECK(damage->property("text").toString() == QStringLiteral("Damage taken: 6"));
    CHECK(vm->play()->marks().at(0).toMap().value("targetName").toString() == QStringLiteral("Orc chief"));
    // a mark that does not add up damage has no total
    CHECK_FALSE(app.shown(QStringLiteral("markDamage_te_2")));
}

TEST_CASE("a character with no marks has no strip", "[app][marks]") {
    QTemporaryDir dir;
    App app(fighterWithMarks(dir));
    CharacterViewModel* vm = viewModelOf(app);
    vm->play()->endMark(QStringLiteral("te_1"));
    vm->play()->endMark(QStringLiteral("te_2"));
    pump(400);
    CHECK_FALSE(app.shown(QStringLiteral("marksStrip")));
}

TEST_CASE("typing a target name keeps the field and makes one step when it is left", "[app][marks][review]") {
    QTemporaryDir dir;
    App app(fighterWithMarks(dir));
    CharacterViewModel* vm = viewModelOf(app);
    app.type(QStringLiteral("markTarget_te_1"), QStringLiteral("Young Dragon"));
    // still being typed: the field holds all of it and nothing is committed yet
    CHECK(app.wait(QStringLiteral("markTarget_te_1"))->property("text").toString() == QStringLiteral("Young Dragon"));
    CHECK(vm->play()->marks().at(0).toMap().value("targetName").toString().isEmpty());
    QTest::keyClick(app.window, Qt::Key_Return);
    waitFor([&] { return vm->play()->marks().at(0).toMap().value("targetName").toString() == QStringLiteral("Young Dragon"); });
    CHECK(vm->play()->marks().at(0).toMap().value("targetName").toString() == QStringLiteral("Young Dragon"));
    // one step: a single undo takes the name away
    vm->undo();
    pump(300);
    CHECK(vm->play()->marks().at(0).toMap().value("targetName").toString().isEmpty());
}

TEST_CASE("each End button says which mark it ends", "[app][marks][review]") {
    QTemporaryDir dir;
    App app(fighterWithMarks(dir));
    // the accessible name is read through the accessibility interface, not a property: the audit in test_accessibility_ui reads it
    QAccessibleInterface* one = QAccessible::queryAccessibleInterface(app.wait(QStringLiteral("endMark_te_1")));
    QAccessibleInterface* two = QAccessible::queryAccessibleInterface(app.wait(QStringLiteral("endMark_te_2")));
    REQUIRE(one);
    REQUIRE(two);
    CHECK(one->text(QAccessible::Name) == QStringLiteral("End Marked"));
    CHECK(two->text(QAccessible::Name) == QStringLiteral("End Cursed on Goblin"));
}
