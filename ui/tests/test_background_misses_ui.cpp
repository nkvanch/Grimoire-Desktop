// A character made before the app gave what their background gives is offered it on the sheet: added on the person's word, or left out for good.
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

// a fighter with the acolyte background; `before`: as they were saved when the background's two languages were not asked for
QUrl acolyte(QTemporaryDir& dir, bool before) {
    ItemCatalog catalog;
    catalog.addPack(OrderedJson::parse(readAll(QCoreApplication::applicationDirPath() + "/packs/grimoire.srd.5.1.json").toStdString()));
    CharacterSpec cs;
    cs.id = "acolyte";
    cs.name = "Tamsin";
    cs.classId = "fighter";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.level = 1;
    cs.stats = {{"str", 15}, {"dex", 14}, {"con", 14}, {"int", 12}, {"wis", 10}, {"cha", 8}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    if (before) {
        OrderedJson kept = OrderedJson::array();
        for (const auto& c : made.character->entity()["choices"]) {
            if (c["definition"]["id"] != "background_choice_acolyte_languages") kept.push_back(c);
        }
        REQUIRE(kept.size() + 1 == made.character->entity()["choices"].size());
        made.character->entity()["choices"] = kept;
    }
    const QString path = dir.path() + "/acolyte.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(made.character->serialize()));
    out.close();
    return QUrl::fromLocalFile(path);
}

bool asksForLanguages(CharacterViewModel* vm) {
    for (const QVariant& c : vm->progression()->pendingChoices()) {
        if (c.toMap().value("id").toString().contains("acolyte_languages")) return true;
    }
    return false;
}

} // namespace

TEST_CASE("a character is offered what their background gives now", "[app][background]") {
    QTemporaryDir dir;
    App app(acolyte(dir, true));
    CharacterViewModel* vm = viewModelOf(app);
    REQUIRE_FALSE(asksForLanguages(vm));
    app.wait(QStringLiteral("backgroundMisses"));
    CHECK(app.text(QStringLiteral("backgroundMisses")).contains("Choose two languages."));

    app.click(QStringLiteral("takeBackgroundMisses"));
    pump(300);
    CHECK(asksForLanguages(vm));
    CHECK_FALSE(app.shown(QStringLiteral("backgroundMisses")));

    // a step like any other
    vm->undo();
    pump(300);
    CHECK_FALSE(asksForLanguages(vm));
    app.click(QStringLiteral("declineBackgroundMisses"));
    pump(300);
    CHECK_FALSE(asksForLanguages(vm));
    CHECK_FALSE(app.shown(QStringLiteral("backgroundMisses")));
}

TEST_CASE("a character who has it all is offered nothing", "[app][background]") {
    QTemporaryDir dir;
    App app(acolyte(dir, false));
    CHECK(asksForLanguages(viewModelOf(app)));
    CHECK_FALSE(app.shown(QStringLiteral("backgroundMisses")));
}

TEST_CASE("the languages of a subrace and a background are told before they are chosen", "[app][background]") {
    QTemporaryDir dir;
    App app(acolyte(dir, false));
    const auto factOf = [&](const QString& kind, const QString& id, const QString& label) {
        for (const QVariant& f : viewModelOf(app)->creation()->creationDetail(kind, id).value("facts").toList()) {
            if (f.toMap().value("label").toString() == label) return f.toMap().value("value").toString();
        }
        return QString();
    };
    CHECK(factOf("background", "acolyte", "Languages") == "Choose two languages.");
}
