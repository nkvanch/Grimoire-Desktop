// The Exploration view in the real window (phone-parity wave 3, D2): a Combat / Exploration switch on the sheet swaps the middle column.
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

QUrl madeFighter(QTemporaryDir& dir) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        QFile f(QCoreApplication::applicationDirPath() + "/packs/" + pack);
        REQUIRE(f.open(QIODevice::ReadOnly));
        catalog.addPack(OrderedJson::parse(f.readAll().toStdString()));
    }
    CharacterSpec cs;
    cs.id = "explorer";
    cs.name = "Explorer";
    cs.classId = "fighter";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.stats = {{"str", 15}, {"dex", 12}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 8}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    const QString path = dir.path() + "/explorer.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(made.character->serialize()));
    return QUrl::fromLocalFile(path);
}

} // namespace

TEST_CASE("the sheet switches to Exploration and back, and edits senses and notes there", "[app][exploration]") {
    QTemporaryDir dir;
    App app(madeFighter(dir));
    CharacterViewModel* vm = viewModelOf(app);
    REQUIRE(app.shown(QStringLiteral("sheetBag")));
    CHECK_FALSE(app.shown(QStringLiteral("sheetExploration")));

    app.clickIn(QStringLiteral("sheetMode"), QStringLiteral("Exploration"));
    pump(300);
    REQUIRE(app.shown(QStringLiteral("sheetExploration")));
    CHECK_FALSE(app.shown(QStringLiteral("sheetBag")));
    CHECK(app.wait(QStringLiteral("explorationSpeeds"))->property("summary").toString().contains(QStringLiteral("walk 30")));
    CHECK(app.wait(QStringLiteral("speedPill"))->property("textFormat").toInt() == Qt::PlainText);   // a movement type can come from a file

    app.click(QStringLiteral("editSenses"));
    app.click(app.wait(QStringLiteral("addSense")));
    app.type(QStringLiteral("senseRange"), QStringLiteral("60"));
    app.click(QStringLiteral("sensesSave"));
    pump(300);
    bool dark = false;
    for (const auto& s : vm->exploration().value("senses").toList())
        dark = dark || (s.toMap().value("type").toString() == QStringLiteral("darkvision") && s.toMap().value("range").toInt() == 60);
    CHECK(dark);

    app.type(QStringLiteral("clueInput"), QStringLiteral("blood on the stairs"));
    app.click(QStringLiteral("clueAdd"));
    pump(300);
    CHECK(vm->exploration().value("notes").toMap().value("clues").toStringList().contains(QStringLiteral("blood on the stairs")));

    app.click(app.wait(QStringLiteral("explorationStar")));
    pump(300);
    bool starred = false;
    for (const auto& f : vm->exploration().value("features").toList()) starred = starred || f.toMap().value("starred").toBool();
    CHECK(starred);

    app.clickIn(QStringLiteral("sheetMode"), QStringLiteral("Combat"));
    pump(300);
    CHECK(app.shown(QStringLiteral("sheetBag")));
    CHECK_FALSE(app.shown(QStringLiteral("sheetExploration")));
}
