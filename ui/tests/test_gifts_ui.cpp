// Gifts in the real window (engine gaps, Task 5): a giftable pool has Give, and what others gave shows under Given to you with Use and Give back.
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

QUrl bardWithGift(QTemporaryDir& dir) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        QFile f(QCoreApplication::applicationDirPath() + "/packs/" + pack);
        REQUIRE(f.open(QIODevice::ReadOnly));
        catalog.addPack(OrderedJson::parse(f.readAll().toStdString()));
    }
    CharacterSpec cs;
    cs.id = "giver";
    cs.name = "Giver";
    cs.classId = "fighter";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.stats = {{"str", 15}, {"dex", 12}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 8}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    OrderedJson& e = made.character->entity();
    e["resources"]["custom"].push_back(OrderedJson{{"id", "inspiration"},
                                                   {"name", "Inspiration"},
                                                   {"current", 2},
                                                   {"maximum", 2},
                                                   {"giftable", OrderedJson{{"label", "Inspiration die"}, {"endsOn", "long_rest"}}}});
    e["receivedGifts"] = OrderedJson::array({OrderedJson{{"id", "gift_1"},
                                                         {"label", "Blessing"},
                                                         {"fromId", "someone"},
                                                         {"fromName", "Someone"},
                                                         {"resourceId", "bless"},
                                                         {"uses", 2},
                                                         {"endsOn", "long_rest"}}});
    const QString path = dir.path() + "/giver.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(made.character->serialize()));
    return QUrl::fromLocalFile(path);
}

} // namespace

TEST_CASE("a giftable pool offers Give and a received gift can be used from the sheet", "[app][gifts]") {
    QTemporaryDir dir;
    App app(bardWithGift(dir));
    CharacterViewModel* vm = viewModelOf(app);
    CHECK(app.findAny(QStringLiteral("give_inspiration")) != nullptr);
    REQUIRE(app.shown(QStringLiteral("giftsStrip")));
    app.click(app.wait(QStringLiteral("useGift_gift_1")));
    pump(300);
    CHECK(vm->play()->receivedGifts().at(0).toMap().value("uses").toInt() == 1);
    app.click(app.wait(QStringLiteral("useGift_gift_1")));
    pump(300);
    CHECK(vm->play()->receivedGifts().isEmpty());
    CHECK_FALSE(app.shown(QStringLiteral("giftsStrip")));
}
