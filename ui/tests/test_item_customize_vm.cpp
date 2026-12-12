// An owned item made the person's own, and a character renamed after it is made, as the window drives them (found 2026-11-13).
#include "ui/CharacterViewModel.h"
#include "ui/ContentService.h"

#include "core/storage/HomebrewLibrary.h"

#include <catch2/catch_test_macros.hpp>

#include <QVariantMap>

using namespace grimoire;

namespace {

QVariantMap newSpec() {
    QVariantMap stats;
    for (const char* a : {"str", "dex", "con", "int", "wis", "cha"}) stats.insert(QString::fromLatin1(a), 12);
    QVariantMap v;
    v.insert("name", "Brakka");
    v.insert("rulesetId", "dnd5e-2014");
    v.insert("classId", "fighter");
    v.insert("raceId", "human");
    v.insert("backgroundId", "acolyte");
    v.insert("level", 1);
    v.insert("stats", stats);
    return v;
}

OrderedJson belt() {
    return OrderedJson::parse(
        R"json({"id":"ui_belt_of_giant_strength","name":"Belt of Giant Strength (test)","weight":0,"cost":"-","properties":["magic item","rare"],
      "features":[
        {"id":"ui_belt_desc","name":"Belt","description":"Sets Strength score to 21 while worn.","source":{"kind":"item","refId":"ui_belt_of_giant_strength"},
         "level":null,"effects":[],"actions":[],"choices":[],"passive":true},
        {"id":"ui_belt_bonus","name":"Strength bonus","description":"Sets Strength score to 21 while worn.","source":{"kind":"item","refId":"ui_belt_of_giant_strength"},
         "level":null,"actions":[],"choices":[],"passive":true,"effects":[{"type":"stat_modifier","target":"str","operation":"set","value":21,"condition":null}]}]})json");
}

int strOf(const CharacterViewModel& vm) {
    for (const QVariant& a : vm.abilities()) {
        if (a.toMap().value("abbr").toString() == QStringLiteral("STR")) return a.toMap().value("score").toInt();
    }
    return -1;
}

QVariantMap rowOf(const CharacterViewModel& vm, const QString& instanceId) {
    for (const QVariant& r : vm.bag()->inventory()) {
        if (r.toMap().value("instanceId").toString() == instanceId) return r.toMap();
    }
    return {};
}

// a kept fighter wearing the belt; returns the owned copy's id
QString wearingBelt(CharacterViewModel& vm) {
    REQUIRE(vm.creation()->createNew(newSpec()).isEmpty());
    ContentService::instance().library()->save("item", belt());
    ContentService::instance().reloadHomebrew();
    vm.bag()->addItem(QStringLiteral("ui_belt_of_giant_strength"));
    QString instance;
    for (const QVariant& r : vm.bag()->inventory()) {
        if (r.toMap().value("itemId").toString() == QStringLiteral("ui_belt_of_giant_strength")) instance = r.toMap().value("instanceId").toString();
    }
    REQUIRE_FALSE(instance.isEmpty());
    vm.bag()->equip(QStringLiteral("ui_belt_of_giant_strength"), instance);
    REQUIRE(rowOf(vm, instance).value("worn").toBool());
    return instance;
}

} // namespace

TEST_CASE("a character is renamed after it is made, and Undo gives the old name back", "[ui][customize][rename]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(newSpec()).isEmpty());
    CHECK(vm.name() == "Brakka");

    CHECK(vm.renameCharacter("  Brakka Stonehand ").isEmpty());
    CHECK(vm.name() == "Brakka Stonehand");
    bool listed = false;
    for (const QVariant& r : vm.kept()->storedCharacters()) listed = listed || r.toMap().value("name").toString() == QStringLiteral("Brakka Stonehand");
    CHECK(listed);

    CHECK_FALSE(vm.renameCharacter("   ").isEmpty());   // a blank name is refused and says why
    CHECK(vm.name() == "Brakka Stonehand");

    vm.undo();
    CHECK(vm.name() == "Brakka");
}

TEST_CASE("a worn belt is made the person's own: Strength one higher, the original untouched, Undo takes it back", "[ui][customize]") {
    CharacterViewModel vm;
    const QString instance = wearingBelt(vm);
    const int with21 = strOf(vm);

    const QVariantMap form = vm.bag()->itemForCustomizing(QStringLiteral("ui_belt_of_giant_strength"));
    REQUIRE(form.value("found").toBool());
    const QVariantList effects = form.value("effects").toList();
    REQUIRE(effects.size() == 1);
    CHECK(effects[0].toMap().value("label").toString() == QStringLiteral("Strength"));
    CHECK(effects[0].toMap().value("value").toInt() == 21);

    // nothing changed: refused, and nothing is left in the library
    const int libraryBefore = static_cast<int>(ContentService::instance().library()->list("item").size());
    CHECK(vm.bag()->customizeItem(instance, QVariantMap{{"name", form.value("name")}}) == QStringLiteral("Nothing was changed."));
    CHECK(static_cast<int>(ContentService::instance().library()->list("item").size()) == libraryBefore);

    const QString key = effects[0].toMap().value("key").toString();
    QVariantMap values{
        {"name", "Gorrak's Belt"}, {"description", "Won from a giant."}, {"effects", QVariantMap{{key, 22}}}, {"usesMaximum", 2}, {"usesRecharge", "dawn"}};
    REQUIRE(vm.bag()->customizeItem(instance, values).isEmpty());

    CHECK(with21 == 21);   // a set is the final score: the species adds nothing to it
    CHECK(strOf(vm) == 22);
    const QVariantMap row = rowOf(vm, instance);   // the same owned copy, now the copy
    CHECK(row.value("name").toString() == QStringLiteral("Gorrak's Belt"));
    CHECK(row.value("itemId").toString().startsWith(QStringLiteral("ui_belt_of_giant_strength__custom_")));
    CHECK(row.value("worn").toBool());
    CHECK(static_cast<int>(ContentService::instance().library()->list("item").size()) == libraryBefore + 1);

    // the item it was made from is as it was
    const QVariantMap original = vm.bag()->itemForCustomizing(QStringLiteral("ui_belt_of_giant_strength"));
    CHECK(original.value("effects").toList()[0].toMap().value("value").toInt() == 21);
    CHECK(original.value("description").toString() == QStringLiteral("Sets Strength score to 21 while worn."));

    // opening the copy again starts from what was made
    const QVariantMap again = vm.bag()->itemForCustomizing(row.value("itemId").toString());
    CHECK(again.value("description").toString() == QStringLiteral("Won from a giant."));
    CHECK(again.value("usesMaximum").toInt() == 2);
    CHECK(again.value("usesRecharge").toString() == QStringLiteral("dawn"));

    vm.undo();
    CHECK(strOf(vm) == with21);
    CHECK(rowOf(vm, instance).value("itemId").toString() == QStringLiteral("ui_belt_of_giant_strength"));
}

TEST_CASE("customizing an item that is not on the character is refused", "[ui][customize]") {
    CharacterViewModel vm;
    wearingBelt(vm);
    CHECK_FALSE(vm.bag()->customizeItem(QStringLiteral("no-such-copy"), QVariantMap{{"name", "x"}}).isEmpty());
}

// ── what the review found (2026-11-13) ───────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a table that locks Free Edit does not let an item be changed by hand either", "[ui][customize]") {
    CharacterViewModel vm;
    const QString instance = wearingBelt(vm);
    QVariantMap draft;
    draft.insert("name", "Locked");
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("customRules", QVariantMap{{"lockPlayerFreeEdit", true}});
    const QVariantMap saved = vm.rules()->saveRuleProfile(QString(), draft);
    REQUIRE(saved.value("ok").toBool());
    vm.rules()->selectRuleProfile(saved.value("id").toString());
    REQUIRE(vm.rules()->freeEditLocked());

    const int libraryBefore = static_cast<int>(ContentService::instance().library()->list("item").size());
    const QString key =
        vm.bag()->itemForCustomizing(QStringLiteral("ui_belt_of_giant_strength")).value("effects").toList()[0].toMap().value("key").toString();
    const QString why = vm.bag()->customizeItem(instance, QVariantMap{{"effects", QVariantMap{{key, 30}}}});
    CHECK(why.contains(QStringLiteral("do not let players change their sheets by hand")));
    CHECK(static_cast<int>(ContentService::instance().library()->list("item").size()) == libraryBefore);
    CHECK(rowOf(vm, instance).value("itemId").toString() == QStringLiteral("ui_belt_of_giant_strength"));
}

TEST_CASE("a number that is far too large is kept to what a sheet can hold", "[ui][customize]") {
    CharacterViewModel vm;
    const QString instance = wearingBelt(vm);
    const QString key =
        vm.bag()->itemForCustomizing(QStringLiteral("ui_belt_of_giant_strength")).value("effects").toList()[0].toMap().value("key").toString();
    REQUIRE(vm.bag()->customizeItem(instance, QVariantMap{{"effects", QVariantMap{{key, 1e15}}}}).isEmpty());
    const QString copyId = rowOf(vm, instance).value("itemId").toString();
    CHECK(vm.bag()->itemForCustomizing(copyId).value("effects").toList()[0].toMap().value("value").toInt() == 999);
}

TEST_CASE("an item whose uses grow with the proficiency bonus says its uses are not a number to type", "[ui][customize]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(newSpec()).isEmpty());
    OrderedJson scaling = belt();
    scaling["id"] = "ui_scaling_belt";
    scaling["resources"] = OrderedJson::array(
        {OrderedJson{{"resourceId", "ui_scaling_dice"}, {"name", "Dice"}, {"maximum", 2}, {"recharge", "long_rest"}, {"perProficiencyBonus", true}}});
    ContentService::instance().library()->save("item", scaling);
    ContentService::instance().reloadHomebrew();
    CHECK_FALSE(vm.bag()->itemForCustomizing(QStringLiteral("ui_scaling_belt")).value("usesEditable").toBool());
    CHECK(vm.bag()->itemForCustomizing(QStringLiteral("ui_belt_of_giant_strength")).value("usesEditable").toBool());
}

// ── the info page ────────────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {
QString infoValue(const QVariantList& sections, const QString& title, const QString& label) {
    for (const QVariant& s : sections) {
        if (s.toMap().value("title").toString() != title) continue;
        for (const QVariant& r : s.toMap().value("rows").toList()) {
            if (r.toMap().value("label").toString() == label) return r.toMap().value("value").toString();
        }
    }
    return {};
}
} // namespace

TEST_CASE("the info page names the game, the species, the background and the class the character was made with", "[ui][info]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(newSpec()).isEmpty());
    const QVariantList sections = vm.characterInfo();
    REQUIRE_FALSE(sections.isEmpty());
    CHECK(sections.front().toMap().value("title").toString() == QStringLiteral("Game"));   // the game comes first
    CHECK_FALSE(infoValue(sections, "Game", "Rules").isEmpty());
    CHECK(infoValue(sections, "Origin", "Species") == QStringLiteral("Human"));
    CHECK(infoValue(sections, "Origin", "Background") == QStringLiteral("Acolyte"));
    CHECK(infoValue(sections, "Class", "Class") == QStringLiteral("Fighter, level 1"));
}

TEST_CASE("the info page follows the choices as they are settled", "[ui][info]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(newSpec()).isEmpty());
    auto waiting = [&] {
        for (const QVariant& s : vm.characterInfo()) {
            if (s.toMap().value("title").toString() == QStringLiteral("Still to choose")) return static_cast<int>(s.toMap().value("rows").toList().size());
        }
        return 0;
    };
    const int before = waiting();
    CHECK(before > 0);   // a new fighter has its skills and its gear to choose
    vm.bag()->skipRemainingEquipmentChoices();
    CHECK(waiting() < before);
}
