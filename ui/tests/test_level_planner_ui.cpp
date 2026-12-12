// The level-up preview in the real window: Preview in the Level up dialog shows what the level gives before it is taken, and Confirm there takes it.
#include "ui/tests/UiSupport.h"
#include "ui/tests/AppHarness.h"

#include "ui/CharacterViewModel.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QFile>
#include <QMetaObject>
#include <QTemporaryDir>

using namespace apptest;
using namespace grimoire;

namespace {

// a fighter with Strength 10 and Dexterity 13 (the fighter itself is satisfied) and Charisma 12: a sorcerer asks for Charisma 13, so one level in it is short
QUrl madeFighter(QTemporaryDir& dir) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        catalog.addPack(OrderedJson::parse(readAll(QCoreApplication::applicationDirPath() + "/packs/" + pack).toStdString()));
    }
    CharacterSpec cs;
    cs.id = "planner";
    cs.name = "Planner";
    cs.classId = "fighter";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.level = 3;
    cs.stats = {{"str", 9}, {"dex", 12}, {"con", 14}, {"int", 13}, {"wis", 15}, {"cha", 11}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    const QString path = dir.path() + "/planner.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(made.character->serialize()));
    return QUrl::fromLocalFile(path);
}

} // namespace

TEST_CASE("Preview in the Level up dialog shows the next level, changes nothing, and Confirm takes it", "[app][levelup][preview]") {
    QTemporaryDir dir;
    App app(madeFighter(dir));
    CharacterViewModel* vm = viewModelOf(app);
    const QString before = vm->subtitle();

    app.click(QStringLiteral("actLevelUp"));
    pump(300);
    app.click(app.wait(QStringLiteral("levelTarget_fighter")));
    pump(200);
    app.click(app.wait(QStringLiteral("levelPreview")));
    pump(300);
    const QString rows = app.wait(QStringLiteral("previewRows"))->property("summary").toString();
    CHECK(rows.contains(QStringLiteral("Character level:3>4")));
    CHECK(rows.contains(QStringLiteral("Fighter level:3>4")));
    CHECK(rows.contains(QStringLiteral("Choices to make")));   // level 4: an ability score improvement
    // feature names and pool names come from packs and from what people type: shown as plain text, never as markup
    for (const char* name : {"previewTitle", "previewRowLabel", "previewRowBefore", "previewRowAfter"}) {
        INFO(name);
        CHECK(app.wait(QString::fromLatin1(name))->property("textFormat").toInt() == Qt::PlainText);
    }
    CHECK(vm->subtitle() == before);                           // only a look

    app.click(app.wait(QStringLiteral("previewConfirm")));
    waitFor([&] { return vm->subtitle().contains(QStringLiteral("Fighter 4")); });
    CHECK(vm->subtitle().contains(QStringLiteral("Fighter 4")));
}

TEST_CASE("Preview of a class whose requirement is not met says why and cannot be confirmed", "[app][levelup][preview]") {
    QTemporaryDir dir;
    App app(madeFighter(dir));
    CharacterViewModel* vm = viewModelOf(app);
    app.click(QStringLiteral("actLevelUp"));
    pump(300);
    app.click(app.wait(QStringLiteral("addClass_sorcerer")));
    pump(200);
    app.click(app.wait(QStringLiteral("levelPreview")));
    pump(300);
    CHECK_FALSE(app.text(QStringLiteral("previewRefusal")).isEmpty());
    CHECK(app.find(QStringLiteral("previewRefusal"))->property("textFormat").toInt() == Qt::PlainText);
    CHECK_FALSE(app.findAny(QStringLiteral("previewConfirm"))->property("enabled").toBool());
    CHECK(vm->progression()->levelTargets().size() == 1);
}

TEST_CASE("the planner projects a single class to a chosen level and changes nothing", "[app][projection]") {
    QTemporaryDir dir;
    App app(madeFighter(dir));   // a fighter at level 3
    CharacterViewModel* vm = viewModelOf(app);
    const QString before = vm->subtitle();

    app.click(QStringLiteral("actMore"));
    app.click(app.wait(QStringLiteral("menuPlanLevels")));
    pump(300);
    QQuickItem* target = app.wait(QStringLiteral("plannerTargetLevel"));
    CHECK(target->property("value").toInt() == 4);   // the next level, to start with
    target->setProperty("value", 5);
    pump(300);
    const QString steps = app.wait(QStringLiteral("plannerSteps"))->property("summary").toString();
    CHECK(steps.contains(QStringLiteral("4 Fighter 4")));
    CHECK(steps.contains(QStringLiteral("5 Fighter 5")));
    CHECK(steps.contains(QStringLiteral("Extra Attack")));
    CHECK(app.text(QStringLiteral("plannerNote")).isEmpty());

    app.click(app.wait(QStringLiteral("plannerClose")));
    pump(200);
    CHECK(vm->subtitle() == before);
}

TEST_CASE("the planner mixes classes step by step and says when a class cannot be taken", "[app][projection]") {
    QTemporaryDir dir;
    App app(madeFighter(dir));   // Charisma 11: a sorcerer asks for 13
    CharacterViewModel* vm = viewModelOf(app);
    app.click(QStringLiteral("actMore"));
    app.click(app.wait(QStringLiteral("menuPlanLevels")));
    pump(300);
    app.clickIn(QStringLiteral("plannerMode"), QStringLiteral("Mix classes"));
    app.clickIn(QStringLiteral("plannerAddStep"), QStringLiteral("Fighter"));
    app.clickIn(QStringLiteral("plannerAddStep"), QStringLiteral("Sorcerer"));
    pump(300);
    CHECK(app.text(QStringLiteral("plannerNote")).contains(QStringLiteral("Charisma 13")));
    const QString steps = app.find(QStringLiteral("plannerSteps"))->property("summary").toString();
    CHECK(steps.contains(QStringLiteral("4 Fighter 4")));
    CHECK_FALSE(steps.contains(QStringLiteral("Sorcerer")));

    app.click(QStringLiteral("plannerRemoveStep"));   // the last level planned goes
    pump(300);
    CHECK(app.text(QStringLiteral("plannerNote")).isEmpty());
    CHECK(vm->progression()->levelTargets().size() == 1);   // only a plan
}

TEST_CASE("a feature is added by hand from the sheet and removed from it", "[app][custom-feature]") {
    QTemporaryDir dir;
    App app(madeFighter(dir));
    CharacterViewModel* vm = viewModelOf(app);
    CHECK_FALSE(app.shown(QStringLiteral("customFeaturesCard")));   // nothing added by hand yet

    app.click(QStringLiteral("actMore"));
    app.click(app.wait(QStringLiteral("menuAddFeature")));
    pump(300);
    app.type(QStringLiteral("customFeatureName"), QStringLiteral("Lucky Charm"));
    app.click(QStringLiteral("customFeatureSave"));
    waitFor([&] { return vm->edits()->customFeatures().size() == 1; });
    REQUIRE(vm->edits()->customFeatures().size() == 1);
    QQuickItem* card = app.wait(QStringLiteral("customFeaturesCard"));
    CHECK(card->property("names").toString().contains(QStringLiteral("Lucky Charm")));

    app.click(app.wait(QStringLiteral("removeCustomFeature")));
    waitFor([&] { return vm->edits()->customFeatures().isEmpty(); });
    CHECK(vm->edits()->customFeatures().isEmpty());
    CHECK_FALSE(app.shown(QStringLiteral("customFeaturesCard")));
}

TEST_CASE("a feature added by hand is given modes in its form, and the sheet switches between them", "[app][custom-feature][modes]") {
    QTemporaryDir dir;
    App app(madeFighter(dir));
    CharacterViewModel* vm = viewModelOf(app);
    const auto strength = [&] {
        for (const QVariant& a : vm->abilities())
            if (a.toMap().value("abbr").toString() == QStringLiteral("STR")) return a.toMap().value("score").toInt();
        return -1;
    };
    REQUIRE(strength() == 10);

    app.click(QStringLiteral("actMore"));
    app.click(app.wait(QStringLiteral("menuAddFeature")));
    pump(300);
    app.type(QStringLiteral("customFeatureName"), QStringLiteral("Battle Stance"));
    app.click(app.wait(QStringLiteral("addFeatureAddMode")));
    app.type(QStringLiteral("addFeatureModeValue_0_0"), QStringLiteral("19"));   // the first mode: Strength set to 19
    app.click(app.wait(QStringLiteral("addFeatureAddMode")));
    app.type(QStringLiteral("addFeatureModeName_1"), QStringLiteral("Loose"));
    app.type(QStringLiteral("addFeatureModeValue_1_0"), QStringLiteral("15"));   // the second: set to 15
    app.click(QStringLiteral("customFeatureSave"));
    pump(400);

    REQUIRE(vm->edits()->customFeatures().size() == 1);
    const QVariantList switches = vm->edits()->customFeatures()[0].toMap().value("modes").toList();
    REQUIRE(switches.size() == 1);
    QStringList labels;
    for (const QVariant& o : switches[0].toMap().value("options").toList()) labels << o.toMap().value("label").toString();
    CHECK(labels == QStringList({QStringLiteral("Mode 1"), QStringLiteral("Loose")}));
    CHECK(strength() == 19);   // the first mode is in force

    const QString key = switches[0].toMap().value("key").toString();
    app.clickIn(QStringLiteral("modeSwitch_") + key, QStringLiteral("Loose"));
    pump(300);
    CHECK(strength() == 15);

    // the next feature starts with no modes left over from this one
    app.click(QStringLiteral("actMore"));
    app.click(app.wait(QStringLiteral("menuAddFeature")));
    pump(300);
    CHECK(app.find(QStringLiteral("addFeatureModeValue_0_0")) == nullptr);
}

TEST_CASE("the add-a-feature dialog finds spells for a feature that grants one", "[app][custom-feature][cleanup]") {
    QTemporaryDir dir;
    App app(madeFighter(dir));
    viewModelOf(app);
    app.click(QStringLiteral("actMore"));
    app.click(app.wait(QStringLiteral("menuAddFeature")));
    pump(300);
    QQuickItem* form = app.wait(QStringLiteral("addFeatureForm"));
    QVariant leveled, cantrips;
    REQUIRE(QMetaObject::invokeMethod(form, "spellsFor", Q_RETURN_ARG(QVariant, leveled), Q_ARG(QVariant, QStringLiteral("fire")),
                                      Q_ARG(QVariant, QStringLiteral("leveled"))));
    REQUIRE(QMetaObject::invokeMethod(form, "spellsFor", Q_RETURN_ARG(QVariant, cantrips), Q_ARG(QVariant, QStringLiteral("fire")),
                                      Q_ARG(QVariant, QStringLiteral("cantrip"))));
    CHECK_FALSE(leveled.toList().isEmpty());    // Fireball
    CHECK_FALSE(cantrips.toList().isEmpty());   // Fire Bolt
}
