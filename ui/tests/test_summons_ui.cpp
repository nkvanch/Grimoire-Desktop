// Summons and transformations in the real window (engine gaps, Tasks 7 and 8): the sheet offers what a feature can summon, with its room,
// and the forms a feature allows; a click summons or changes shape.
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

QUrl summoner(QTemporaryDir& dir) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        QFile f(QCoreApplication::applicationDirPath() + "/packs/" + pack);
        REQUIRE(f.open(QIODevice::ReadOnly));
        catalog.addPack(OrderedJson::parse(f.readAll().toStdString()));
    }
    CharacterSpec cs;
    cs.id = "summoner";
    cs.name = "Summoner";
    cs.classId = "fighter";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.level = 3;
    cs.stats = {{"str", 10}, {"dex", 12}, {"con", 14}, {"int", 16}, {"wis", 10}, {"cha", 8}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    OrderedJson& features = made.character->entity()["features"];
    features.push_back(
        OrderedJson::parse(R"({"id":"raise_skeleton","name":"Raise Skeleton","description":"x","source":{"kind":"custom","refId":"x"},"level":null,
        "isActive":true,"effects":[],"actions":[],"choices":[],"passive":true,
        "companionTemplate":{"name":"Skeleton","ac":13,"hp":10,"speed":30,"immunities":[],"attacks":[{"name":"Claw","damageDice":"1d6","damageType":"slashing"}],
                             "capacity":{"name":"Undead","max":1}}})"));
    features.push_back(OrderedJson::parse(R"({"id":"beast_shape","name":"Beast Shape","description":"x","source":{"kind":"custom","refId":"x"},"level":null,
        "isActive":true,"effects":[],"actions":[],"choices":[],"passive":true,
        "transformation":{"name":"Beast Shape","forms":{"ids":["Wolf"]},"durationHours":1}})"));
    const QString path = dir.path() + "/summoner.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(made.character->serialize()));
    return QUrl::fromLocalFile(path);
}

} // namespace

TEST_CASE("the sheet summons a creature and says when its room is full", "[app][summons]") {
    QTemporaryDir dir;
    App app(summoner(dir));
    CharacterViewModel* vm = viewModelOf(app);
    REQUIRE(app.shown(QStringLiteral("summonsStrip")));
    CHECK(app.wait(QStringLiteral("summonCapacity_raise_skeleton"))->property("text").toString().contains(QStringLiteral("0 of 1")));
    app.click(app.wait(QStringLiteral("summon_raise_skeleton")));
    waitFor([&] { return vm->play()->summons().size() == 1; });
    REQUIRE(vm->play()->summons().size() == 1);
    CHECK(app.wait(QStringLiteral("summonCapacity_raise_skeleton"))->property("text").toString().contains(QStringLiteral("full")));
    CHECK_FALSE(app.wait(QStringLiteral("summon_raise_skeleton"))->property("enabled").toBool());
    const QString id = vm->play()->summons().at(0).toMap().value("id").toString();
    app.click(app.wait(QStringLiteral("dismiss_") + id));
    waitFor([&] { return vm->play()->summons().isEmpty(); });
    CHECK(vm->play()->summons().isEmpty());
}

TEST_CASE("the sheet offers the forms a feature allows and takes one", "[app][transform]") {
    QTemporaryDir dir;
    App app(summoner(dir));
    CharacterViewModel* vm = viewModelOf(app);
    REQUIRE(app.shown(QStringLiteral("transformStrip")));
    app.click(app.wait(QStringLiteral("takeForm_wolf")));
    waitFor([&] { return vm->play()->wildShape().value("active").toBool(); });
    CHECK(vm->play()->wildShape().value("active").toBool());
    CHECK(vm->play()->wildShape().value("formName").toString() == QStringLiteral("Wolf"));
    CHECK_FALSE(app.shown(QStringLiteral("transformStrip")));   // a form is taken: the Wild Shape panel shows it and ends it
}
