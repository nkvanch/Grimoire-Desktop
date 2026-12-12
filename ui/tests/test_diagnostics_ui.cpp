// The missing-packs banner and the Diagnostics list in the real window (phone features, Task 2).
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

// a fighter that says it needs a pack that is not installed, and holds an item no pack has
QUrl needyFighter(QTemporaryDir& dir) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        QFile f(QCoreApplication::applicationDirPath() + "/packs/" + pack);
        REQUIRE(f.open(QIODevice::ReadOnly));
        catalog.addPack(OrderedJson::parse(f.readAll().toStdString()));
    }
    CharacterSpec cs;
    cs.id = "needy";
    cs.name = "Needy";
    cs.classId = "fighter";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.stats = {{"str", 15}, {"dex", 12}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 8}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    OrderedJson& e = made.character->entity();
    e["requiredPacks"] = OrderedJson::array({OrderedJson{{"id", "lost.pack"}, {"minVersion", "2.0.0"}}});
    e["inventory"]["carried"].push_back(OrderedJson{{"id", "inst_x"}, {"itemId", "nowhere_item"}, {"quantity", 1}});
    const QString path = dir.path() + "/needy.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(made.character->serialize()));
    return QUrl::fromLocalFile(path);
}

} // namespace

TEST_CASE("the sheet names the pack a character needs, and lists what is wrong", "[app][diagnostics]") {
    QTemporaryDir dir;
    App app(needyFighter(dir));
    CharacterViewModel* vm = viewModelOf(app);
    REQUIRE(vm->versions()->packShortfalls().size() == 1);
    CHECK(vm->versions()->packShortfalls().at(0).toMap().value("text").toString() == QStringLiteral("lost.pack 2.0.0+ is not installed"));
    CHECK(app.shown(QStringLiteral("missingPacksBanner")));
    bool item = false;
    for (const QVariant& i : vm->versions()->issues()) item = item || i.toMap().value("code").toString() == QStringLiteral("missing_item");
    CHECK(item);
}
