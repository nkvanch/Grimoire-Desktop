// Step 6B, acceptance criterion 12: a category the program has no code for is defined, filled in, saved, reopened, exported and imported
// ENTIRELY through the real window. The window is the one the person gets (Main.qml, its rail, its Homebrew page, its dialogs); the
// test clicks what is drawn and types into what has focus. The only step it does not perform with the mouse is the operating system's
// file picker: the file name it would hand over is passed to the same call the page makes with it.
#include "ui/tests/AppHarness.h"
#include "ui/ContentService.h"
#include "ui/HomebrewViewModel.h"

#include "core/storage/HomebrewLibrary.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest/QtTest>

#include <functional>

using namespace grimoire;
using namespace apptest;

namespace {

// writes the package a record set exports to, through the page's own export call
QByteArray readFile(const QString& path) {
    QFile f(path);
    REQUIRE(f.open(QIODevice::ReadOnly));
    return f.readAll();
}

const char* const kCredit =
    R"({"id":"coc.credit","part":true,"fields":[{"id":"min","kind":"number","constraints":{"integer":true,"min":0,"max":99}},{"id":"max","kind":"number","constraints":{"integer":true,"min":0,"max":99}}]})";
const char* const kSkill =
    R"({"id":"coc.skill","part":true,"fields":[{"id":"skill","kind":"text"},{"id":"points","kind":"number","constraints":{"integer":true,"min":0,"max":100,"optional":true}}]})";
const char* const kOccupation =
    R"({"id":"coc.occupation","label":"Occupation","rulesetId":"coc7e","fields":[)"
    R"({"id":"name","kind":"text","label":"Name"},)"
    R"({"id":"era","kind":"enum","constraints":{"options":["1920s","modern"]}},)"
    R"({"id":"credit","kind":"object","constraints":{"schema":"coc.credit"}},)"
    R"({"id":"skills","kind":"list","constraints":{"itemSchema":"coc.skill","uniqueBy":"skill","minItems":1,"entryLabel":"Skill"}},)"
    R"({"id":"income","kind":"fixed_or_choice","constraints":{"valueKind":"number","valueConstraints":{"integer":true,"min":0},"optional":true}},)"
    R"({"id":"restricted","kind":"boolean","constraints":{"optional":true}},)"
    R"({"id":"notes","kind":"opaque","constraints":{"optional":true}},)"
    R"({"id":"choices","kind":"list","constraints":{"itemSchema":"std.choice","uniqueBy":"id","optional":true,"entryLabel":"Choice"}}]})";

void defineViaDialog(App& app, const char* schemaJson) {
    app.click("defineCategory");
    app.wait("categoryJson");
    app.type("categoryJson", QString::fromUtf8(schemaJson));
    app.click("categoryDefine");
    REQUIRE(waitFor([&] { return !app.shown("categoryJson"); }));   // the dialog closed: it was accepted
}

} // namespace

TEST_CASE("a category with no code behind it is defined, filled in, saved, reopened, exported and imported through the window",
          "[app][acceptance][req-STEP6B][acceptance-12]") {
    auto& store = library();
    for (const auto& r : store.list()) store.remove(r.type, r.id);
    ContentService::instance().reloadHomebrew();
    ContentService::instance().announce();

    App app;
    // ── Home → Homebrew by the rail ──
    app.clickText("Homebrew");
    app.wait("homebrewHub");
    CHECK_FALSE(app.shown("newCategory:coc.occupation"));

    // ── define the category by typing its schema into the window's dialog (shapes first, then what uses them) ──
    app.click("defineCategory");
    app.wait("categoryJson");
    app.type("categoryJson", QStringLiteral("{ not json"));
    app.click("categoryDefine");
    REQUIRE(app.wait("categoryError") != nullptr);                    // refused, with a reason, and nothing kept
    CHECK(library().list().empty());
    app.click("categoryCancel");
    app.click(app.wait("askGo"));   // what was typed is given up
    REQUIRE(waitFor([&] { return !app.shown("categoryJson"); }));

    defineViaDialog(app, kCredit);
    defineViaDialog(app, kSkill);
    app.click("defineCategory");
    app.wait("categoryJson");
    app.type("categoryJson", QStringLiteral(R"({"id":"dnd5e.mine","fields":[]})"));
    app.click("categoryDefine");
    REQUIRE(app.wait("categoryError") != nullptr);                    // a reserved name is refused in the window too
    app.click("categoryCancel");
    app.click(app.wait("askGo"));   // what was typed is given up
    REQUIRE(waitFor([&] { return !app.shown("categoryJson"); }));
    defineViaDialog(app, kOccupation);
    REQUIRE(app.wait("newCategory:coc.occupation") != nullptr);       // its own card appeared
    CHECK_FALSE(app.shown("newCategory:coc.credit"));                  // a shape used inside others is not offered as a category
    CHECK(app.text("homebrewNotice").contains("coc.occupation"));

    // ── a new record: the form is drawn from the schema ──
    app.click("newCategory:coc.occupation");
    app.wait("genericEditor");
    CHECK(app.text("genericTitle") == QStringLiteral("New occupation"));
    CHECK(app.shown("input:name"));
    CHECK(app.shown("enum:era"));
    CHECK(app.shown("input:credit.min"));
    CHECK(app.shown("input:credit.max"));
    CHECK(app.shown("append:skills"));
    CHECK(app.shown("addField:income"));                               // optional members are offered, not forced
    CHECK(app.shown("addField:restricted"));
    CHECK(app.shown("addField:notes"));
    QQuickItem* save = app.wait("genericSave");
    CHECK_FALSE(save->isEnabled());                                    // no identifier, no skills yet

    app.type("genericId", QStringLiteral("antiquarian"));
    app.type("input:name", QStringLiteral("Antiquarian"));
    CHECK_FALSE(save->isEnabled());                                    // still no skill: minItems 1, said beside the field
    CHECK(app.shown("issue:skills"));
    app.click("append:skills");
    app.type("input:skills[0].skill", QStringLiteral("Library Use"));
    app.click("append:skills");
    app.type("input:skills[1].skill", QStringLiteral("Library Use"));
    CHECK(app.shown("issue:skills[1].skill"));                         // uniqueBy: the same skill twice
    app.type("input:skills[1].skill", QStringLiteral("History"));
    CHECK_FALSE(app.shown("issue:skills[1].skill"));

    // numbers: text that is not a number is not stored and says so; a value past the limit is an error beside the field
    app.type("input:credit.min", QStringLiteral("thirty"));
    CHECK(app.shown("refused:credit.min"));
    CHECK_FALSE(save->isEnabled());
    app.type("input:credit.min", QStringLiteral("30"));
    CHECK_FALSE(app.shown("refused:credit.min"));
    app.type("input:credit.max", QStringLiteral("170"));
    CHECK(app.shown("issue:credit.max"));
    CHECK_FALSE(save->isEnabled());
    app.type("input:credit.max", QStringLiteral("70"));
    CHECK_FALSE(app.shown("issue:credit.max"));

    // an enum is picked from its options; an optional member is added, edited and may be removed; fixed-or-choice has both sides
    app.clickIn("enum:era", "modern");
    app.clickIn("enum:era", "1920s");
    app.click("addField:restricted");
    app.click("toggle:restricted");
    app.click("addField:income");
    CHECK(app.shown("mode:income"));
    app.type("input:income.fixed", QStringLiteral("40"));
    app.click("addField:notes");
    app.type("json:notes", QStringLiteral(R"({"free":["form",1]})"));
    pump(700);                                                         // the JSON box applies once typing pauses

    // the player-choice side points at a choice of the record itself; with none it is an error, with one that fits it is accepted
    app.clickIn("mode:income", "Player chooses");
    CHECK(app.shown("issue:income.choiceId"));
    CHECK_FALSE(save->isEnabled());
    app.click("addField:choices");                                     // an optional list starts absent
    app.click("append:choices");
    app.type("input:choices[0].id", QStringLiteral("pay"));
    app.type("input:choices[0].output.kind", QStringLiteral("number"));
    pump(100);
    app.click("addField:choices[0].output.constraints");
    app.type("json:choices[0].output.constraints", QStringLiteral(R"({"integer":true,"min":0,"max":9})"));
    pump(700);
    app.clickIn("choice:income", "pay");
    CHECK_FALSE(app.shown("issue:income.choiceId"));
    app.clickIn("mode:income", "Fixed value");
    app.type("input:income.fixed", QStringLiteral("40"));
    app.click("removeField:choices");                                  // an optional list can be taken away whole
    CHECK_FALSE(app.shown("append:choices"));

    REQUIRE(app.shown("genericAllClear"));                             // nothing left to fix
    CHECK(save->isEnabled());
    app.click("genericSave");
    app.wait("homebrewHub");
    CHECK(app.text("homebrewNotice").contains("Saved occupation antiquarian"));
    REQUIRE(app.wait("record:coc.occupation:antiquarian") != nullptr);  // and it is in the list

    // ── what is kept ──
    auto stored = library().load("coc.occupation", "antiquarian");
    REQUIRE(stored.has_value());
    CHECK(stored->json.at("name") == "Antiquarian");
    CHECK(stored->json.at("era") == "1920s");
    CHECK(stored->json.at("credit") == OrderedJson::parse(R"({"min":30,"max":70})"));
    CHECK(stored->json.at("skills").size() == 2);
    CHECK(stored->json.at("skills")[1].at("skill") == "History");
    CHECK(stored->json.at("income") == OrderedJson::parse(R"({"fixed":40})"));
    CHECK(stored->json.at("restricted") == true);
    CHECK(stored->json.at("notes") == OrderedJson::parse(R"({"free":["form",1]})"));
    CHECK_FALSE(stored->json.contains("choices"));

    // a record that carries a member the schema does not list (from a newer version, say) keeps it through an edit
    OrderedJson withExtra = stored->json;
    withExtra["unlisted"] = OrderedJson::parse(R"({"keep":["me",1.50,{"deep":null}]})");
    withExtra["credit"]["house"] = "stays";
    library().save("coc.occupation", withExtra);
    ContentService::instance().reloadHomebrew();
    ContentService::instance().announce();
    pump(200);

    // ── reopen it and edit ──
    app.click("edit:coc.occupation:antiquarian");
    app.wait("genericEditor");
    CHECK(app.text("genericTitle") == QStringLiteral("Edit occupation"));
    CHECK(app.text("input:name") == QStringLiteral("Antiquarian"));
    CHECK(app.text("input:credit.max") == QStringLiteral("70"));
    CHECK(app.text("input:skills[1].skill") == QStringLiteral("History"));
    CHECK(app.text("input:income.fixed") == QStringLiteral("40"));
    CHECK(app.text("genericId") == QStringLiteral("antiquarian"));
    CHECK(app.find("genericId")->property("readOnly").toBool());       // the identifier cannot change once the record exists
    app.type("input:credit.max", QStringLiteral("80"));
    app.click("remove:skills[0]");                                     // a list entry is removed
    CHECK_FALSE(app.shown("input:skills[1].skill"));
    app.click("genericSave");
    app.wait("homebrewHub");

    stored = library().load("coc.occupation", "antiquarian");
    REQUIRE(stored.has_value());
    CHECK(stored->json.at("credit").at("max") == 80);
    CHECK(stored->json.at("skills").size() == 1);
    CHECK(stored->json.at("skills")[0].at("skill") == "History");
    CHECK(stored->json.at("unlisted").dump() == OrderedJson::parse(R"({"keep":["me",1.50,{"deep":null}]})").dump());   // untouched
    CHECK(stored->json.at("credit").at("house") == "stays");
    CHECK(stored->json.at("notes") == OrderedJson::parse(R"({"free":["form",1]})"));
    const std::string finalJson = stored->json.dump();
    const std::vector<HomebrewVersion> history = library().historyFor("coc.occupation", "antiquarian");
    CHECK(history.size() >= 2);                                        // every save is kept, as for any record

    // ── export through the window's export dialog ──
    app.click("exportPacks");
    app.clickText("Continue…");                                        // the export dialog lists the records, all selected
    QTemporaryDir dir;
    const QString packPath = dir.filePath("occupations.grimoire-pack");
    QQuickItem* builder = nullptr;
    {
        QObject* popup = app.engine.rootObjects().first()->findChild<QObject*>("packageBuilder");
        REQUIRE(popup != nullptr);
        REQUIRE(QMetaObject::invokeMethod(popup, "doExport", Q_ARG(QVariant, QVariant::fromValue(QUrl::fromLocalFile(packPath)))));
        (void)builder;
    }
    REQUIRE(waitFor([&] { return QFile::exists(packPath); }));
    const nlohmann::json pack = nlohmann::json::parse(readFile(packPath).toStdString());
    REQUIRE(pack.contains("genericDefinitions"));
    int schemas = 0, records = 0;
    for (const auto& entry : pack["genericDefinitions"]) {
        if (entry["type"] == "schema") ++schemas;
        if (entry["type"] == "coc.occupation") ++records;
    }
    CHECK(schemas == 3);   // the category and the two shapes it uses travel with the record
    CHECK(records == 1);
    CHECK_FALSE(pack["homebrew"].contains("coc.occupation"));          // and none of it inside `homebrew`, which the phone app would refuse

    // ── import it into a library that has never heard of the category ──
    for (const auto& r : library().list()) library().remove(r.type, r.id);
    ContentService::instance().reloadHomebrew();
    ContentService::instance().announce();
    pump(300);
    CHECK_FALSE(app.shown("newCategory:coc.occupation"));
    CHECK_FALSE(app.shown("record:coc.occupation:antiquarian"));

    QObject* homebrew = app.engine.rootObjects().first()->findChild<QObject*>("homebrew");
    REQUIRE(homebrew != nullptr);
    REQUIRE(QMetaObject::invokeMethod(homebrew, "reviewPackage", Q_ARG(QUrl, QUrl::fromLocalFile(packPath))));
    app.wait("importReview");
    pump(200);
    CHECK(library().list().empty());                                   // looking writes nothing
    app.click("importConfirm");
    REQUIRE(waitFor([&] { return !app.shown("importReview"); }));
    REQUIRE(app.wait("newCategory:coc.occupation") != nullptr);        // the category exists again, with its form
    REQUIRE(app.wait("record:coc.occupation:antiquarian") != nullptr);

    // the same record, byte for byte, unknown members included
    const auto imported = library().load("coc.occupation", "antiquarian");
    REQUIRE(imported.has_value());
    CHECK(imported->json.dump() == finalJson);

    // and the destination opens it with the same form
    app.click("edit:coc.occupation:antiquarian");
    app.wait("genericEditor");
    CHECK(app.text("input:name") == QStringLiteral("Antiquarian"));
    CHECK(app.text("input:credit.max") == QStringLiteral("80"));
    CHECK(app.shown("genericAllClear"));
    app.click("genericCancel");
    app.wait("homebrewHub");

    // a new category's records can be made in the destination too
    app.click("newCategory:coc.occupation");
    app.wait("genericEditor");
    app.click("genericCancel");
    app.wait("homebrewHub");
}

// ── MIG-026 (ADR-008): Basic, Advanced and Expert views of the same form ────────────────────────────────────────────────────

namespace {

const char* const kReactor = R"({"id":"star.reactor","label":"Reactor","rulesetId":"starfall","fields":[)"
                             R"({"id":"name","kind":"text","label":"Name"},)"
                             R"({"id":"output","kind":"number","constraints":{"integer":true,"min":0,"max":100}},)"
                             R"({"id":"coolant","kind":"enum","constraints":{"options":["water","helium"],"level":"advanced"}},)"
                             R"({"id":"ceiling","kind":"number","constraints":{"integer":true,"min":1,"max":500,"level":"expert"}}]})";

} // namespace

TEST_CASE("the form is drawn in the person's view, hides without forgetting, and says what it hides", "[app][views][mig026]") {
    auto& store = library();
    for (const auto& r : store.list()) store.remove(r.type, r.id);
    ContentService::instance().reloadHomebrew();
    ContentService::instance().announce();

    App app;
    app.clickText("Homebrew");
    app.wait("homebrewHub");
    defineViaDialog(app, kReactor);
    app.click("newCategory:star.reactor");
    app.wait("genericEditor");
    QObject* form = app.findAny(QStringLiteral("genericEditor"))->property("form").value<QObject*>();
    REQUIRE(form != nullptr);
    auto valueOf = [&](const char* path) {
        QString out;
        QMetaObject::invokeMethod(form, "textAt", Q_RETURN_ARG(QString, out), Q_ARG(QString, QString::fromLatin1(path)));
        return out;
    };

    // Basic is where it starts: only what a newcomer needs, and nothing said to be hidden while nothing hidden is in use
    CHECK(app.shown("input:name"));
    CHECK(app.shown("input:output"));
    CHECK_FALSE(app.shown("enum:coolant"));
    CHECK_FALSE(app.shown("input:ceiling"));
    CHECK_FALSE(app.shown("hiddenSettingsNotice"));

    // Advanced adds its fields; a value is set there
    app.click("view_advanced");
    CHECK(app.shown("enum:coolant"));
    CHECK_FALSE(app.shown("input:ceiling"));
    app.clickIn("enum:coolant", "helium");
    CHECK(valueOf("coolant") == QStringLiteral("helium"));

    // back to Basic: the field goes, the value stays, and the form says a setting in use is out of sight
    app.click("view_basic");
    CHECK_FALSE(app.shown("enum:coolant"));
    CHECK(valueOf("coolant") == QStringLiteral("helium"));
    REQUIRE(app.shown("hiddenSettingsNotice"));
    CHECK(app.text("hiddenSettingsNotice").contains(QStringLiteral("coolant")));

    // Expert shows all; a value past its limit is a problem, and Basic still says there is one that it does not show
    app.click("view_expert");
    CHECK(app.shown("input:ceiling"));
    CHECK(app.shown("enum:coolant"));
    app.type("input:ceiling", QStringLiteral("9999"));
    CHECK(app.shown("issue:ceiling"));
    app.click("view_basic");
    CHECK_FALSE(app.shown("input:ceiling"));
    CHECK(app.text("hiddenSettingsNotice").contains(QStringLiteral("to fix")));
    QQuickItem* save = app.wait("genericSave");
    app.type("genericId", QStringLiteral("mk1"));
    app.type("input:name", QStringLiteral("Mark One"));
    CHECK_FALSE(save->isEnabled());   // the same validation in every view: a hidden problem still stops the save

    // and the values are as they were when the person comes back
    app.click("view_advanced");
    CHECK(valueOf("coolant") == QStringLiteral("helium"));
    app.click("view_expert");
    CHECK(valueOf("ceiling") == QStringLiteral("9999"));
}
