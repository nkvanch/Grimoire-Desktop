// A character made before the app asked for a dragonborn's dragon or a half-elf's two abilities is asked on the sheet: once, with the Builder's own picks.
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

QUrl made(QTemporaryDir& dir, const char* species) {
    ItemCatalog catalog;
    catalog.addPack(OrderedJson::parse(readAll(QCoreApplication::applicationDirPath() + "/packs/grimoire.srd.5.1.json").toStdString()));
    CharacterSpec cs;
    cs.id = "asked";
    cs.name = "Tamsin";
    cs.classId = "fighter";
    cs.raceId = species;
    cs.backgroundId = "acolyte";
    cs.level = 1;
    cs.stats = {{"str", 15}, {"dex", 14}, {"con", 13}, {"int", 12}, {"wis", 10}, {"cha", 8}};
    CreationResult result = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(result.character.has_value());
    const QString path = dir.path() + "/asked.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(result.character->serialize()));
    out.close();
    return QUrl::fromLocalFile(path);
}

} // namespace

TEST_CASE("a dragonborn made before the app asked for the dragon chooses it on the sheet", "[app][species-picks]") {
    QTemporaryDir dir;
    App app(made(dir, "dragonborn"));
    CharacterViewModel* vm = viewModelOf(app);
    app.wait(QStringLiteral("speciesMisses"));
    CHECK(app.text(QStringLiteral("speciesMisses")).contains("Choose a type of dragon."));

    app.click(QStringLiteral("takeSpeciesMisses"));
    app.wait(QStringLiteral("addSpeciesPicks"));
    CHECK_FALSE(app.find(QStringLiteral("addSpeciesPicks"))->isEnabled());   // nothing picked yet
    app.clickIn(QStringLiteral("ancestryChips"), QStringLiteral("Black"));
    pump(100);
    app.click(QStringLiteral("addSpeciesPicks"));
    pump(300);
    CHECK_FALSE(app.shown(QStringLiteral("speciesMisses")));
    CHECK(vm->progression()->speciesMisses().isEmpty());

    // a step like any other
    vm->undo();
    pump(300);
    CHECK(app.shown(QStringLiteral("speciesMisses")));
    app.click(QStringLiteral("declineSpeciesMisses"));
    pump(300);
    CHECK_FALSE(app.shown(QStringLiteral("speciesMisses")));
}

TEST_CASE("a half-elf made before the app asked for the two abilities raises them on the sheet", "[app][species-picks]") {
    QTemporaryDir dir;
    App app(made(dir, "half_elf"));
    app.click(app.wait(QStringLiteral("takeSpeciesMisses")));
    app.wait(QStringLiteral("addSpeciesPicks"));
    app.clickIn(QStringLiteral("abilityPicks"), QStringLiteral("CON"));
    pump(100);
    CHECK_FALSE(app.find(QStringLiteral("addSpeciesPicks"))->isEnabled());   // one of two
    app.clickIn(QStringLiteral("abilityPicks"), QStringLiteral("STR"));
    pump(100);
    app.click(QStringLiteral("addSpeciesPicks"));
    pump(300);
    CHECK_FALSE(app.shown(QStringLiteral("speciesMisses")));
}
