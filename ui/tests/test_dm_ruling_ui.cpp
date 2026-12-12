// A DM's ruling in the real window (phone features, Task 4): from a character's sheet, and from the tracker to the players in the fight.
#include "ui/tests/UiSupport.h"
#include "ui/tests/AppHarness.h"
#include "ui/tests/EnvFor.h"

#include "ui/CharacterViewModel.h"
#include "ui/EncounterViewModel.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/storage/CharacterStore.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>

using namespace apptest;
using namespace grimoire;

namespace {

CharacterDocument fighterDocument(const std::string& id, const std::string& name) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        QFile f(QCoreApplication::applicationDirPath() + "/packs/" + pack);
        REQUIRE(f.open(QIODevice::ReadOnly));
        catalog.addPack(OrderedJson::parse(f.readAll().toStdString()));
    }
    CharacterSpec cs;
    cs.id = id;
    cs.name = name;
    cs.classId = "fighter";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.stats = {{"str", 15}, {"dex", 12}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 8}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    return std::move(*made.character);
}

QUrl fighterFile(QTemporaryDir& dir) {
    const QString path = dir.path() + "/ruled.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(fighterDocument("ruled", "Ruled").serialize()));
    return QUrl::fromLocalFile(path);
}

QVariantMap dexDraft(const QVariantMap& base, const QString& name) {
    QVariantMap d = base;
    d["name"] = name;
    d["effectKind"] = QStringLiteral("ability_score");
    d["abilityTarget"] = QStringLiteral("dex");
    d["abilityAmount"] = QStringLiteral("2");
    return d;
}

int conditionRounds(const QVariantList& conditions, const QString& name) {
    for (const QVariant& c : conditions) {
        if (c.toMap().value("name").toString() == name) return c.toMap().value("rounds").toInt();
    }
    return -1;
}

} // namespace

TEST_CASE("a DM ruling for rounds is put on from the sheet, shown as the DM's, and ends with the turns", "[app][dm-ruling]") {
    QTemporaryDir dir;
    App app(fighterFile(dir));
    CharacterViewModel* vm = viewModelOf(app);
    app.click(QStringLiteral("actMore"));
    app.click(app.wait(QStringLiteral("menuDmRuling")));
    pump(300);
    app.type(QStringLiteral("customFeatureName"), QStringLiteral("Slippery floor"));
    app.clickIn(QStringLiteral("rulingDuration"), QStringLiteral("Rounds"));
    pump(200);
    app.type(QStringLiteral("rulingRounds"), QStringLiteral("2"));
    app.click(QStringLiteral("customFeatureSave"));
    waitFor([&] { return conditionRounds(vm->play()->conditions(), QStringLiteral("Slippery floor")) == 2; });
    CHECK(conditionRounds(vm->play()->conditions(), QStringLiteral("Slippery floor")) == 2);
    bool marked = false;
    for (const QVariant& c : vm->play()->conditions())
        marked = marked || (c.toMap().value("name").toString() == QStringLiteral("Slippery floor") && c.toMap().value("dm").toBool());
    CHECK(marked);
    vm->play()->endTurn();
    vm->play()->endTurn();
    CHECK(conditionRounds(vm->play()->conditions(), QStringLiteral("Slippery floor")) == -1);
}

TEST_CASE("a permanent DM ruling is listed with the hand-added features as the DM's", "[app][dm-ruling]") {
    QTemporaryDir dir;
    App app(fighterFile(dir));
    CharacterViewModel* vm = viewModelOf(app);
    app.click(QStringLiteral("actMore"));
    app.click(app.wait(QStringLiteral("menuDmRuling")));
    pump(300);
    app.type(QStringLiteral("customFeatureName"), QStringLiteral("Blessed altar"));
    app.click(QStringLiteral("customFeatureSave"));
    waitFor([&] { return vm->edits()->customFeatures().size() == 1; });
    REQUIRE(vm->edits()->customFeatures().size() == 1);
    CHECK(vm->edits()->customFeatures().at(0).toMap().value("dm").toBool());
}

TEST_CASE("the preview names what a ruling would change before it is applied", "[app][dm-ruling]") {
    QTemporaryDir dir;
    App app(fighterFile(dir));
    CharacterViewModel* vm = viewModelOf(app);
    const QVariantMap draft = dexDraft(vm->edits()->newCustomTrait(), QStringLiteral("Quickness"));
    const QVariantList rows = vm->edits()->previewRuling(draft, QStringLiteral("permanent"), 0);
    bool dex = false;
    for (const QVariant& r : rows) dex = dex || r.toMap().value("label").toString().contains(QStringLiteral("DEX"));
    CHECK(dex);
    CHECK(vm->edits()->customFeatures().isEmpty());   // only a preview
}

TEST_CASE("from the tracker a ruling goes to each chosen player kept on this computer, one change each", "[app][dm-ruling]") {
    QTemporaryDir dir;
    const QByteArray path = (dir.path() + "/characters.db").toUtf8();
    EnvFor characterDb("GRIMOIRE_CHARACTER_DB", path);
    {
        CharacterStore seed(path.toStdString());
        for (const auto& [id, name] : {std::pair<const char*, const char*>{"p1", "Aria"}, {"p2", "Brom"}, {"p3", "Cato"}}) {
            const CharacterDocument doc = fighterDocument(id, name);
            seed.save(doc.id(), doc.name(), doc.level(), doc.serialize());
        }
        App app(QUrl(), QStringLiteral("live"));
        QQuickItem* page = app.wait(QStringLiteral("livePlayPage"));
        auto* enc = page->findChild<EncounterViewModel*>();
        REQUIRE(enc != nullptr);
        enc->clearEncounter();
        CHECK_FALSE(app.find(QStringLiteral("dmRulingButton"))->property("enabled").toBool());   // nobody to give it to yet
        for (const char* id : {"p1", "p2", "p3"}) enc->addCharacter(QString::fromLatin1(id));
        pump(300);
        REQUIRE(enc->rulingTargets().size() == 3);
        CHECK(app.find(QStringLiteral("dmRulingButton"))->property("enabled").toBool());
        // the button opens the form a sheet uses, with the encounter taking the ruling (it has the form's calls itself, not a character's `edits`)
        app.click(QStringLiteral("dmRulingButton"));
        app.wait(QStringLiteral("addFeatureForm"));

        const QVariantMap draft = dexDraft(enc->newCustomTrait(), QStringLiteral("Altar"));
        CHECK(enc->addRuling(draft, QStringLiteral("rounds"), 3, QStringList{"p1", "p3"}).isEmpty());
        CHECK(enc->addRuling(draft, QStringLiteral("rounds"), 3, QStringList()).contains(QStringLiteral("Choose who")));   // no one chosen: refused
        for (const char* id : {"p1", "p2", "p3"}) {
            auto parsed = CharacterDocument::parse(*seed.load(id));
            REQUIRE(parsed.ok());
            const bool should = std::string(id) != "p2";
            CHECK((parsed.document->entity()["conditionMonitor"]["active"].size() == (should ? 1u : 0u)));
        }
        enc->clearEncounter();
    }
}

TEST_CASE("a ruling given from the tracker reaches a sheet that has the character open, and is not written over", "[app][dm-ruling]") {
    QTemporaryDir dir;
    const QByteArray path = (dir.path() + "/characters.db").toUtf8();
    EnvFor characterDb("GRIMOIRE_CHARACTER_DB", path);
    {
        CharacterStore seed(path.toStdString());
        const CharacterDocument doc = fighterDocument("p1", "Aria");
        seed.save(doc.id(), doc.name(), doc.level(), doc.serialize());
        CharacterViewModel sheet;
        sheet.openStored(QStringLiteral("p1"));
        REQUIRE(sheet.loaded());
        App app(QUrl(), QStringLiteral("live"));
        auto* enc = app.wait(QStringLiteral("livePlayPage"))->findChild<EncounterViewModel*>();
        REQUIRE(enc != nullptr);
        enc->clearEncounter();
        enc->addCharacter(QStringLiteral("p1"));
        const QVariantMap draft = dexDraft(enc->newCustomTrait(), QStringLiteral("Altar"));
        REQUIRE(enc->addRuling(draft, QStringLiteral("rounds"), 3, QStringList{"p1"}).isEmpty());
        CHECK(conditionRounds(sheet.play()->conditions(), QStringLiteral("Altar")) == 3);   // the open sheet took it
        sheet.play()->endTurn();   // and its next save keeps it
        auto parsed = CharacterDocument::parse(*seed.load("p1"));
        REQUIRE(parsed.ok());
        CHECK(parsed.document->entity()["conditionMonitor"]["active"].size() == 1);
        // one who is not there is named as not reached, and the retry list holds only that one
        const QString why = enc->addRuling(draft, QStringLiteral("permanent"), 0, QStringList{"ghost"});
        CHECK(why.contains(QStringLiteral("Not given")));
        CHECK(enc->rulingFailedIds() == QStringList{"ghost"});
        enc->clearEncounter();
    }
}

// ── changing the ruleset (phone features, Task 6) ──────────────────────────────────────────────────────────────────────────

TEST_CASE("the sheet changes the character to another ruleset of its game after a preview, and Undo puts it back", "[app][ruleset-change]") {
    QTemporaryDir dir;
    App app(fighterFile(dir));
    CharacterViewModel* vm = viewModelOf(app);
    REQUIRE(vm->rulesetId() == QStringLiteral("dnd5e-2014"));
    bool offersOthers = false;
    for (const QVariant& c : vm->rules()->rulesetChoices()) offersOthers = offersOthers || c.toMap().value("id").toString() == QStringLiteral("dnd5e-2024");
    CHECK(offersOthers);
    for (const QVariant& c : vm->rules()->rulesetChoices()) CHECK(c.toMap().value("id").toString() != QStringLiteral("pf2e"));   // another game is not offered
    const QVariantMap preview = vm->rules()->previewRulesetChange(QStringLiteral("dnd5e-2024"));
    CHECK(preview.value("canApply").toBool());
    CHECK(vm->rules()->previewRulesetChange(QStringLiteral("pf2e")).value("blocked").toBool());
    CHECK(vm->rulesetId() == QStringLiteral("dnd5e-2014"));   // only previews so far

    app.click(QStringLiteral("actMore"));
    app.click(app.wait(QStringLiteral("menuChangeRuleset")));
    pump(300);
    CHECK(app.shown(QStringLiteral("rulesetSummary")));
    app.click(app.wait(QStringLiteral("rulesetConfirm")));
    waitFor([&] { return vm->rulesetId() == QStringLiteral("dnd5e-2024"); });
    CHECK(vm->rulesetId() == QStringLiteral("dnd5e-2024"));
    vm->undo();
    CHECK(vm->rulesetId() == QStringLiteral("dnd5e-2014"));
    CHECK_FALSE(vm->rules()->changeRuleset(QStringLiteral("pf2e")).isEmpty());   // refused: another game
    CHECK(vm->rulesetId() == QStringLiteral("dnd5e-2014"));
}
