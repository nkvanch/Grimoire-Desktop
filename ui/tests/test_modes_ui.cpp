// An item's modes switched in the real window: the bag row shows them, a click changes the one in force and the numbers, and Undo takes it back
// (the phone app's mode switch since 1172904; found 2026-11-15: the desktop showed and applied no modes).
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

using namespace apptest;
using namespace grimoire;

namespace {

OrderedJson twistedBelt() {
    return OrderedJson::parse(
        R"json({"id":"win_twisted_belt","name":"Belt of the Twisted Giant (window test)","weight":1,"cost":"-","properties":["wondrous item"],
      "features":[{"id":"win_tb_f","name":"Twisted belt","description":"","source":{"kind":"item","refId":"win_twisted_belt"},"level":null,
        "effects":[],"actions":[],"choices":[],"passive":true,
        "modes":[{"id":"worn","name":"Worn","effects":[{"type":"stat_modifier","target":"str","operation":"set","value":21}]},
                 {"id":"twisted","name":"Twisted","effects":[{"type":"stat_modifier","target":"str","operation":"set","value":4}]}]}]})json");
}

QUrl fighterWithBelt(QTemporaryDir& dir) {
    ContentService::instance().library()->save("item", twistedBelt());
    ContentService::instance().reloadHomebrew();
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        QFile f(QCoreApplication::applicationDirPath() + "/packs/" + pack);
        REQUIRE(f.open(QIODevice::ReadOnly));
        catalog.addPack(OrderedJson::parse(f.readAll().toStdString()));
    }
    catalog.setHomebrew("item", twistedBelt());
    CharacterSpec cs;
    cs.id = "twisted";
    cs.name = "Orc";
    cs.classId = "fighter";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.stats = {{"str", 12}, {"dex", 12}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 8}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    REQUIRE(addItem(*made.character, apptest::ids(), "win_twisted_belt", &catalog).changed);
    const std::string instance = made.character->entity()["inventory"]["carried"].back()["id"].get<std::string>();
    REQUIRE(equipItem(*made.character, apptest::ids(), "win_twisted_belt", instance, &catalog).changed);
    const QString path = dir.path() + "/twisted.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(made.character->serialize()));
    return QUrl::fromLocalFile(path);
}

int strOf(const CharacterViewModel& vm) {
    for (const QVariant& a : vm.abilities())
        if (a.toMap().value("abbr").toString() == QStringLiteral("STR")) return a.toMap().value("score").toInt();
    return -1;
}

} // namespace

TEST_CASE("an item's mode is switched from the bag, the numbers follow, and Undo takes it back", "[app][modes]") {
    QTemporaryDir dir;
    App app(fighterWithBelt(dir));
    CharacterViewModel* vm = viewModelOf(app);
    CHECK(strOf(*vm) == 21);   // the first mode
    REQUIRE(vm->bag()->inventory().size() == 1);
    const QVariantList modes = vm->bag()->inventory()[0].toMap().value("modes").toList();
    REQUIRE(modes.size() == 1);
    const QString key = modes[0].toMap().value("key").toString();
    CHECK(modes[0].toMap().value("active").toString() == QStringLiteral("worn"));

    app.clickIn(QStringLiteral("modeSwitch_") + key, QStringLiteral("Twisted"));
    pump(300);
    CHECK(strOf(*vm) == 4);
    CHECK(vm->bag()->inventory()[0].toMap().value("modes").toList()[0].toMap().value("active").toString() == QStringLiteral("twisted"));

    vm->undo();
    pump(300);
    CHECK(strOf(*vm) == 21);
}
