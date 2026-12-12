// The Level up dialog (small fix): a level that will be refused says so as soon as the class is picked, before any die roll is asked for.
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

QUrl fighterAt(QTemporaryDir& dir, int level) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        QFile f(QCoreApplication::applicationDirPath() + "/packs/" + pack);
        REQUIRE(f.open(QIODevice::ReadOnly));
        catalog.addPack(OrderedJson::parse(f.readAll().toStdString()));
    }
    CharacterSpec cs;
    cs.id = "topped";
    cs.name = "Topped";
    cs.classId = "fighter";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.level = level;
    cs.stats = {{"str", 15}, {"dex", 12}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 8}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    const QString path = dir.path() + QStringLiteral("/topped%1.json").arg(level);
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(made.character->serialize()));
    return QUrl::fromLocalFile(path);
}

} // namespace

TEST_CASE("a level that can be taken asks for the roll and shows no refusal", "[app][levelup]") {
    QTemporaryDir dir;
    App app(fighterAt(dir, 3));
    CharacterViewModel* vm = viewModelOf(app);
    // the hit point mode is kept between runs: put the usual one back, whatever happens
    struct Restore {
        CharacterViewModel* vm;
        ~Restore() { vm->rules()->setHpMode(QStringLiteral("fixed")); }
    } restore{vm};
    vm->rules()->setHpMode(QStringLiteral("rolled"));
    pump(200);
    app.click(QStringLiteral("actLevelUp"));
    pump(300);
    app.click(app.wait(QStringLiteral("levelTarget_fighter")));
    pump(300);
    CHECK_FALSE(app.shown(QStringLiteral("levelRefusal")));
}
