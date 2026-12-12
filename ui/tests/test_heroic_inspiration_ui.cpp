// Heroic Inspiration in the real window (phone features, Task 1): Gain, Spend and the overflow note on the sheet.
#include "ui/tests/UiSupport.h"
#include "ui/tests/AppHarness.h"

#include "ui/CharacterViewModel.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>

using namespace apptest;
using namespace grimoire;

namespace {

QUrl modernFighter(QTemporaryDir& dir) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        QFile f(QCoreApplication::applicationDirPath() + "/packs/" + pack);
        REQUIRE(f.open(QIODevice::ReadOnly));
        catalog.addPack(OrderedJson::parse(f.readAll().toStdString()));
    }
    CharacterSpec cs;
    cs.id = "inspired";
    cs.name = "Inspired";
    cs.classId = "fighter";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.stats = {{"str", 15}, {"dex", 12}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 8}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    made.character->entity()["rulesetId"] = "dnd5e-2024";
    made.character->entity()["heroicInspiration"] = false;
    const QString path = dir.path() + "/inspired.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(made.character->serialize()));
    return QUrl::fromLocalFile(path);
}

} // namespace

TEST_CASE("Heroic Inspiration is gained, refused a second time with the rule's note, and spent", "[app][heroic]") {
    QTemporaryDir dir;
    App app(modernFighter(dir));
    CharacterViewModel* vm = viewModelOf(app);
    REQUIRE(app.shown(QStringLiteral("heroicInspiration")));
    app.click(app.wait(QStringLiteral("heroicGain")));
    pump(300);
    CHECK(vm->play()->heroicInspiration().value("has").toBool());
    app.click(app.wait(QStringLiteral("heroicGainAgain")));
    pump(300);
    CHECK(app.wait(QStringLiteral("heroicNote"))->property("text").toString().contains(QStringLiteral("already have")));
    app.click(app.wait(QStringLiteral("heroicSpend")));
    pump(300);
    CHECK_FALSE(vm->play()->heroicInspiration().value("has").toBool());
    CHECK(app.shown(QStringLiteral("heroicGain")));
}
