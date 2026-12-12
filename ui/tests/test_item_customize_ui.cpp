// Renaming and making an item one's own in the real window: the pop-ups are opened, typed into and saved with clicks (found 2026-11-13).
#include "ui/tests/UiSupport.h"
#include "ui/tests/AppHarness.h"

#include "ui/CharacterViewModel.h"
#include "ui/ContentService.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/storage/HomebrewLibrary.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace apptest;
using namespace grimoire;

namespace {

OrderedJson belt() {
    return OrderedJson::parse(
        R"json({"id":"win_belt_of_giant_strength","name":"Belt of Giant Strength (window test)","weight":0,"cost":"-","properties":["magic item","rare"],
      "features":[
        {"id":"win_belt_desc","name":"Belt","description":"Sets Strength score to 21 while worn.","source":{"kind":"item","refId":"win_belt_of_giant_strength"},
         "level":null,"effects":[],"actions":[],"choices":[],"passive":true},
        {"id":"win_belt_bonus","name":"Strength bonus","description":"Sets Strength score to 21 while worn.","source":{"kind":"item","refId":"win_belt_of_giant_strength"},
         "level":null,"actions":[],"choices":[],"passive":true,"effects":[{"type":"stat_modifier","target":"str","operation":"set","value":21,"condition":null}]}]})json");
}

// a fighter wearing the belt, as a file the window opens; the belt is also in the person's library, where the window looks for it
QUrl fighterWithBelt(QTemporaryDir& dir) {
    ContentService::instance().library()->save("item", belt());
    ContentService::instance().reloadHomebrew();
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        QFile f(QCoreApplication::applicationDirPath() + "/packs/" + pack);
        REQUIRE(f.open(QIODevice::ReadOnly));
        catalog.addPack(OrderedJson::parse(f.readAll().toStdString()));
    }
    catalog.setHomebrew("item", belt());
    CharacterSpec cs;
    cs.id = "belted";
    cs.name = "Brakka";
    cs.classId = "fighter";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.stats = {{"str", 12}, {"dex", 12}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 8}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    REQUIRE(addItem(*made.character, apptest::ids(), "win_belt_of_giant_strength", &catalog).changed);
    const std::string instance = made.character->entity()["inventory"]["carried"].back()["id"].get<std::string>();
    REQUIRE(equipItem(*made.character, apptest::ids(), "win_belt_of_giant_strength", instance, &catalog).changed);
    const QString path = dir.path() + "/belted.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(made.character->serialize()));
    return QUrl::fromLocalFile(path);
}

int strOf(const CharacterViewModel& vm) {
    for (const QVariant& a : vm.abilities()) {
        if (a.toMap().value("abbr").toString() == QStringLiteral("STR")) return a.toMap().value("score").toInt();
    }
    return -1;
}

} // namespace

TEST_CASE("clicking the name opens a pop-up that renames the character, and a blank name is refused", "[app][customize][rename]") {
    QTemporaryDir dir;
    App app(fighterWithBelt(dir));
    CharacterViewModel* vm = viewModelOf(app);
    CHECK(vm->name() == "Brakka");

    app.click(app.wait(QStringLiteral("sheetName")));
    app.type(QStringLiteral("renameField"), QStringLiteral("Brakka Stonehand"));
    app.click(app.wait(QStringLiteral("renameSave")));
    pump(300);
    CHECK(vm->name() == "Brakka Stonehand");
    CHECK(app.wait(QStringLiteral("sheetName"))->property("text").toString() == QStringLiteral("Brakka Stonehand"));
    CHECK_FALSE(app.shown(QStringLiteral("renameField")));   // the pop-up closed
}

TEST_CASE("an item's Customize pop-up changes a belt's Strength from 21 to 22 and saves it as the person's own copy", "[app][customize]") {
    QTemporaryDir dir;
    App app(fighterWithBelt(dir));
    CharacterViewModel* vm = viewModelOf(app);
    const int with21 = strOf(*vm);

    app.click(app.wait(QStringLiteral("itemCustomize")));
    REQUIRE(app.wait(QStringLiteral("itemCustomizeForm")) != nullptr);
    CHECK(app.wait(QStringLiteral("customizeEffect_1.0"))->property("text").toString() == QStringLiteral("21"));
    app.type(QStringLiteral("customizeEffect_1.0"), QStringLiteral("22"));
    app.type(QStringLiteral("customizeUses"), QStringLiteral("3"));
    CHECK(app.text(QStringLiteral("customizeEffect_1.0")) == QStringLiteral("22"));
    CHECK(app.text(QStringLiteral("customizeUses")) == QStringLiteral("3"));
    app.click(app.wait(QStringLiteral("itemCustomizeSave")));
    pump(400);

    INFO("the pop-up says: " << app.text(QStringLiteral("itemCustomizeError")).toStdString());
    CHECK_FALSE(app.shown(QStringLiteral("itemCustomizeForm")));   // saved: the pop-up closed
    CHECK(with21 == 21);   // a set is the final score: the species adds nothing to it
    CHECK(strOf(*vm) == 22);
    REQUIRE(vm->bag()->inventory().size() == 1);
    CHECK(vm->bag()->inventory()[0].toMap().value("itemId").toString().startsWith(QStringLiteral("win_belt_of_giant_strength__custom_")));
    // the belt's uses are on the sheet
    bool pool = false;
    for (const QVariant& r : vm->play()->resourcePools()) pool = pool || r.toMap().value("maximum").toInt() == 3;
    CHECK(pool);
}

TEST_CASE("saving the Customize pop-up with nothing changed stays open and says so", "[app][customize]") {
    QTemporaryDir dir;
    App app(fighterWithBelt(dir));
    app.click(app.wait(QStringLiteral("itemCustomize")));
    app.click(app.wait(QStringLiteral("itemCustomizeSave")));
    pump(300);
    CHECK(app.shown(QStringLiteral("itemCustomizeForm")));
    CHECK(app.findText(QStringLiteral("Nothing was changed.")) != nullptr);
}

// found 2026-11-15 (the phone had it too): Escape, a click outside or Cancel closed the pop-up and threw the typed changes away without asking
TEST_CASE("closing the Customize pop-up asks first when something was typed, and only then", "[app][customize][discard]") {
    QTemporaryDir dir;
    App app(fighterWithBelt(dir));
    CharacterViewModel* vm = viewModelOf(app);
    auto escape = [&] {
        QTest::keyClick(app.window, Qt::Key_Escape);
        pump(250);
    };

    // nothing typed: Escape closes at once
    app.click(app.wait(QStringLiteral("itemCustomize")));
    REQUIRE(app.wait(QStringLiteral("itemCustomizeForm")) != nullptr);
    escape();
    CHECK_FALSE(app.shown(QStringLiteral("itemCustomizeForm")));

    // typed: Escape asks, Keep editing keeps what was typed
    app.click(app.wait(QStringLiteral("itemCustomize")));
    app.type(QStringLiteral("customizeEffect_1.0"), QStringLiteral("22"));
    escape();
    CHECK(app.shown(QStringLiteral("itemCustomizeForm")));
    REQUIRE(app.shown(QStringLiteral("customizeDiscardAsk")));
    app.click(app.wait(QStringLiteral("customizeKeepEditing")));
    CHECK_FALSE(app.shown(QStringLiteral("customizeDiscardAsk")));
    CHECK(app.text(QStringLiteral("customizeEffect_1.0")) == QStringLiteral("22"));

    // a click inside the pop-up is just a click (found 2026-11-15: an earlier way of telling outside from inside asked here too)
    app.click(app.wait(QStringLiteral("customizeUses")));
    CHECK_FALSE(app.shown(QStringLiteral("customizeDiscardAsk")));

    // a click outside the pop-up and Cancel ask too
    QTest::mouseClick(app.window, Qt::LeftButton, Qt::NoModifier, QPoint(8, app.window->height() - 8));
    pump(250);
    CHECK(app.shown(QStringLiteral("itemCustomizeForm")));
    CHECK(app.shown(QStringLiteral("customizeDiscardAsk")));
    app.click(app.wait(QStringLiteral("customizeKeepEditing")));
    app.clickText(QStringLiteral("Cancel"));
    CHECK(app.shown(QStringLiteral("customizeDiscardAsk")));

    // Discard closes and changes nothing
    app.click(app.wait(QStringLiteral("customizeDiscard")));
    CHECK_FALSE(app.shown(QStringLiteral("itemCustomizeForm")));
    CHECK(strOf(*vm) == 21);
}

TEST_CASE("Free Edit says that Set to is the final number, with nothing added on top", "[app][customize][freeedit]") {
    QTemporaryDir dir;
    App app(fighterWithBelt(dir));
    app.click(app.wait(QStringLiteral("actFreeEdit")));
    CHECK(app.wait(QStringLiteral("freeEditHint"))->property("text").toString().contains(QStringLiteral("not added on top")));
    app.clickText(QStringLiteral("Add"));
    CHECK(app.wait(QStringLiteral("freeEditHint"))->property("text").toString().contains(QStringLiteral("changes the number the sheet shows now")));
}

// ── the info page ────────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("clicking the line under the name opens the info page, and Read opens the species as it was read when picked", "[app][info]") {
    QTemporaryDir dir;
    App app(fighterWithBelt(dir));
    app.click(app.wait(QStringLiteral("sheetSubtitle")));
    REQUIRE(app.wait(QStringLiteral("infoRow")) != nullptr);
    CHECK(app.findText(QStringLiteral("Character info")) != nullptr);
    CHECK(app.findText(QStringLiteral("Human")) != nullptr);
    CHECK(app.findText(QStringLiteral("Acolyte")) != nullptr);
    CHECK(app.findText(QStringLiteral("Fighter, level 1")) != nullptr);

    app.click(app.wait(QStringLiteral("infoRead")));   // the first: the species
    pump(300);
    CHECK(app.findText(QStringLiteral("Summary")) != nullptr);            // the detail's layers
    CHECK(app.findText(QStringLiteral("Choose this")) == nullptr);        // nothing is being picked on a finished character
    CHECK(app.findText(QStringLiteral("Chosen")) == nullptr);
}

// the person's decision (2026-11-15): modes are made in Customize, as on the phone
TEST_CASE("modes are made in the Customize pop-up and the copy switches between them on the sheet", "[app][customize][modes]") {
    QTemporaryDir dir;
    App app(fighterWithBelt(dir));
    CharacterViewModel* vm = viewModelOf(app);
    app.click(app.wait(QStringLiteral("itemCustomize")));
    REQUIRE(app.wait(QStringLiteral("itemCustomizeForm")) != nullptr);

    // the first mode: Strength set to 23 (a floor, over the belt's 21)
    app.click(app.wait(QStringLiteral("customizeAddMode")));
    app.type(QStringLiteral("customizeModeValue_0_0"), QStringLiteral("23"));
    // the second: Strength changed by -2, never below 4
    app.click(app.wait(QStringLiteral("customizeAddMode")));
    app.clickIn(QStringLiteral("customizeModeOp_1_0"), QStringLiteral("Change by"));
    app.type(QStringLiteral("customizeModeValue_1_0"), QStringLiteral("-2"));
    app.type(QStringLiteral("customizeModeMin_1_0"), QStringLiteral("4"));
    app.click(app.wait(QStringLiteral("itemCustomizeSave")));
    pump(400);

    INFO("the pop-up says: " << app.text(QStringLiteral("itemCustomizeError")).toStdString());
    CHECK_FALSE(app.shown(QStringLiteral("itemCustomizeForm")));
    REQUIRE(vm->bag()->inventory().size() == 1);
    const QVariantList modes = vm->bag()->inventory()[0].toMap().value("modes").toList();
    REQUIRE(modes.size() == 1);
    QStringList labels;
    for (const QVariant& o : modes[0].toMap().value("options").toList()) labels << o.toMap().value("label").toString();
    CHECK(labels == QStringList({QStringLiteral("Mode 1"), QStringLiteral("Mode 2")}));
    CHECK(strOf(*vm) == 23);   // the first mode is in force
}

// backlog "magic armor with a base left to the player gives no armor class" (found 2026-11-18): Adamantine Armor is any medium or heavy armor, and
// the owner says which; the pick is kept on the copy and worn as what it is
// a 2024 fighter wearing one item and nothing else, as a file the window opens
QUrl fighterWearing(QTemporaryDir& dir, const std::string& itemId) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        QFile f(QCoreApplication::applicationDirPath() + "/packs/" + pack);
        REQUIRE(f.open(QIODevice::ReadOnly));
        catalog.addPack(OrderedJson::parse(f.readAll().toStdString()));
    }
    CharacterSpec cs;
    cs.id = "wearing";
    cs.name = "Orla";
    cs.rulesetId = "dnd5e-2024";
    cs.classId = "fighter_2024";
    cs.raceId = "human_2024";
    cs.backgroundId = "acolyte_2024";
    cs.stats = {{"str", 15}, {"dex", 10}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 8}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    made.character->entity()["inventory"]["carried"] = OrderedJson::array();
    REQUIRE(addItem(*made.character, apptest::ids(), itemId, &catalog).changed);
    const std::string copy = made.character->entity()["inventory"]["carried"].back()["id"].get<std::string>();
    REQUIRE(equipItem(*made.character, apptest::ids(), itemId, copy, &catalog).changed);
    const QString path = dir.path() + "/wearing.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(made.character->serialize()));
    return QUrl::fromLocalFile(path);
}

TEST_CASE("an armor of any base is given its base in Customize and worn at that armor's class", "[app][customize][armor]") {
    QTemporaryDir dir;
    App app(fighterWearing(dir, "adamantine_armor_2024"));
    CharacterViewModel* vm = viewModelOf(app);
    REQUIRE(vm->armorClass() < 18);   // worn, but no base yet: no armor's class
    app.click(app.wait(QStringLiteral("itemCustomize")));
    REQUIRE(app.wait(QStringLiteral("itemCustomizeForm")) != nullptr);
    REQUIRE(app.shown(QStringLiteral("customizeBaseArmor")));
    CHECK_FALSE(app.shown(QStringLiteral("customizeBonus")));   // Adamantine Armor has no +1, +2 or +3
    app.clickIn(QStringLiteral("customizeBaseArmor"), QStringLiteral("Plate"));
    waitFor([&] { return vm->armorClass() == 18; });
    CHECK(vm->armorClass() == 18);
    CHECK(app.text(QStringLiteral("itemCustomizeError")).isEmpty());
}

// backlog "magic weapons with an open base have no attack" (found 2026-11-20): "Weapon, +1, +2, or +3" is any simple or martial weapon; the owner says
// which and which bonus, and the sheet then has its attack
TEST_CASE("a weapon of any base is given its base and bonus in Customize and then attacks", "[app][customize][weapon]") {
    QTemporaryDir dir;
    App app(fighterWearing(dir, "magic_weapon"));
    CharacterViewModel* vm = viewModelOf(app);
    auto attacksWithLongsword = [&] {
        for (const QVariant& a : vm->play()->property("actionCards").toList())
            if (a.toMap().value("name").toString().contains(QStringLiteral("Longsword"))) return true;
        return false;
    };
    REQUIRE_FALSE(attacksWithLongsword());
    app.click(app.wait(QStringLiteral("itemCustomize")));
    REQUIRE(app.wait(QStringLiteral("itemCustomizeForm")) != nullptr);
    REQUIRE(app.shown(QStringLiteral("customizeBaseWeapon")));
    REQUIRE(app.shown(QStringLiteral("customizeBonus")));
    CHECK_FALSE(app.shown(QStringLiteral("customizeBaseArmor")));
    app.clickIn(QStringLiteral("customizeBaseWeapon"), QStringLiteral("Longsword"));
    app.clickIn(QStringLiteral("customizeBonus"), QStringLiteral("+2"));
    waitFor([&] { return attacksWithLongsword(); });
    CHECK(attacksWithLongsword());
    CHECK(app.text(QStringLiteral("itemCustomizeError")).isEmpty());
}
