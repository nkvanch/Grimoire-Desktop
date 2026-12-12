// CRE-01 in the real window: a character that was made when new characters began from a placeholder of ten hit points is told so on its sheet, once, and the
// ten can be taken off (and put back with Undo) or kept.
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

// a fighter made the way characters were before: from a placeholder of ten hit points; written to a file the window can open
QUrl madeWithThePlaceholder(QTemporaryDir& dir, int startingHitPoints, const char* name) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        catalog.addPack(OrderedJson::parse(readAll(QCoreApplication::applicationDirPath() + "/packs/" + pack).toStdString()));
    }
    CharacterSpec cs;
    cs.id = std::string("hp-") + name;
    cs.name = name;
    cs.classId = "fighter";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.level = 5;
    cs.stats = {{"str", 15}, {"dex", 14}, {"con", 14}, {"int", 12}, {"wis", 10}, {"cha", 8}};
    LevelRules rules;
    rules.startingHitPoints = startingHitPoints;
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, rules);
    REQUIRE(made.character.has_value());
    const QString path = dir.path() + "/" + name + ".json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(made.character->serialize()));
    out.close();
    return QUrl::fromLocalFile(path);
}

} // namespace

TEST_CASE("a character made with the placeholder is told of it on its sheet", "[app][hitpoints][cre-01]") {
    QTemporaryDir dir;
    App app(madeWithThePlaceholder(dir, 10, "Old"));
    CharacterViewModel* vm = viewModelOf(app);
    CHECK(vm->edits()->hitPointExcess() == 10);
    QQuickItem* notice = app.wait(QStringLiteral("hitPointNotice"));
    CHECK(notice->isVisible());
    app.wait(QStringLiteral("hitPointFix"));
    app.wait(QStringLiteral("hitPointKeep"));
}

TEST_CASE("a character made as new ones are made is not told anything", "[app][hitpoints][cre-01]") {
    QTemporaryDir dir;
    App app(madeWithThePlaceholder(dir, 0, "New"));
    CHECK(viewModelOf(app)->edits()->hitPointExcess() == 0);
    CHECK_FALSE(app.shown(QStringLiteral("hitPointNotice")));
}

TEST_CASE("taking the ten off lowers the maximum, can be undone, and the notice goes", "[app][hitpoints][cre-01]") {
    QTemporaryDir dir;
    App app(madeWithThePlaceholder(dir, 10, "Fix"));
    CharacterViewModel* vm = viewModelOf(app);
    const int before = vm->maxHp();
    app.click(QStringLiteral("hitPointFix"));
    pump(300);
    CHECK(vm->maxHp() == before - 10);
    CHECK(vm->hp() == before - 10);   // it was at full health
    CHECK(vm->edits()->hitPointExcess() == 0);
    CHECK_FALSE(app.shown(QStringLiteral("hitPointNotice")));

    // it is a step like any other: Undo puts it back, notice and all
    REQUIRE(vm->canUndo());
    vm->undo();
    pump(300);
    CHECK(vm->maxHp() == before);
    CHECK(vm->edits()->hitPointExcess() == 10);
    CHECK(app.shown(QStringLiteral("hitPointNotice")));
}

TEST_CASE("keeping the hit points changes nothing and is not asked again", "[app][hitpoints][cre-01]") {
    QTemporaryDir dir;
    App app(madeWithThePlaceholder(dir, 10, "Keep"));
    CharacterViewModel* vm = viewModelOf(app);
    const int before = vm->maxHp();
    app.click(QStringLiteral("hitPointKeep"));
    pump(300);
    CHECK(vm->maxHp() == before);
    CHECK(vm->edits()->hitPointExcess() == 0);
    CHECK_FALSE(app.shown(QStringLiteral("hitPointNotice")));
}

// ── asked for: the levels' hit points against the maximum (CRE-01) ───────────────────────────────────────────────────────────

TEST_CASE("a person can ask what the levels give, and set the maximum to it, for a character the notice left alone", "[app][hitpoints][cre-01][recalc]") {
    QTemporaryDir dir;
    // a level 5 fighter whose maximum was changed by hand: the notice claims only the placeholder ten, so it says nothing
    const QUrl file = madeWithThePlaceholder(dir, 0, "Asked");
    int right = 0;
    {
        App first(file);
        right = viewModelOf(first)->maxHp();
        CHECK(viewModelOf(first)->edits()->hitPointCheck().value("difference").toInt() == 0);
        CHECK_FALSE(viewModelOf(first)->edits()->hitPointCheck().value("canRecalculate").toBool());
    }
    {
        auto parsed = CharacterDocument::parse(readAll(file.toLocalFile()).toStdString());
        REQUIRE(parsed.ok());
        CharacterDocument doc = *parsed.document;
        doc.entity()["resources"]["hp"]["maximum"] = right + 7;
        doc.entity()["resources"]["hp"]["current"] = right + 7;
        QFile out(file.toLocalFile());
        REQUIRE(out.open(QIODevice::WriteOnly | QIODevice::Truncate));
        out.write(QByteArray::fromStdString(doc.serialize()));
    }
    App app(file);
    CharacterViewModel* vm = viewModelOf(app);
    pump(300);
    CHECK_FALSE(app.shown(QStringLiteral("hitPointNotice")));   // seven is not the placeholder
    const QVariantMap check = vm->edits()->hitPointCheck();
    CHECK(check.value("known").toBool());
    CHECK(check.value("difference").toInt() == 7);
    CHECK(check.value("fromLevels").toInt() == right);
    CHECK(check.value("canRecalculate").toBool());
    CHECK_FALSE(check.value("text").toString().isEmpty());

    // the More menu opens the question, and the answer is one step that Undo takes back
    app.click(QStringLiteral("actMore"));
    pump(200);
    app.click(app.wait(QStringLiteral("menuRecalculateHitPoints")));
    pump(300);
    QQuickItem* apply = app.findAny(QStringLiteral("hitPointRecalculate"));
    REQUIRE(apply != nullptr);
    app.click(apply);
    pump(300);
    CHECK(vm->maxHp() == right);
    REQUIRE(vm->canUndo());
    vm->undo();
    pump(300);
    CHECK(vm->maxHp() == right + 7);
}
