// asiMode in the real window: a level that offers an ability score improvement and a feat is two decisions at a table that says "both",
// and the dialog offers only the path each one allows. The character is leveled with the rule on, written to a file, and opened by the
// program as a person would open it; the choice is then taken by clicking its "Choose..." button on the sheet.
#include "ui/tests/UiSupport.h"
#include "ui/tests/AppHarness.h"
#include "ui/tests/BrowserStandIn.h"

#include "ui/CharacterViewModel.h"

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QUrl>

using namespace grimoire;
using namespace apptest;

namespace {

std::string readText(const QString& path) {
    QFile f(path);
    REQUIRE(f.open(QIODevice::ReadOnly));
    return f.readAll().toStdString();
}

// a fighter taken to level 4 (the first improvement level) under the given asiMode, written to a file the window can open
QUrl fighterAtFour(const std::string& asiMode, QTemporaryDir& dir, bool featsEnabled = true) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        catalog.addPack(OrderedJson::parse(readText(QCoreApplication::applicationDirPath() + "/packs/" + pack)));
    }
    auto parsed = CharacterDocument::parse(readText(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/choices-5e-fighter-L1.json")));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    LevelRules rules;
    rules.asiMode = asiMode;
    rules.featsEnabled = featsEnabled;
    for (int level = 2; level <= 4; ++level) REQUIRE(levelUpClass(doc, apptest::ids(), "fighter", catalog, rules, std::nullopt).done);

    const QString path = dir.path() + "/fighter-" + QString::fromStdString(asiMode) + (featsEnabled ? "" : "-nofeats") + ".json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(doc.serialize()));
    out.close();
    return QUrl::fromLocalFile(path);
}

// the label showing, if any, whose text starts with this
QQuickItem* labelStartingWith(const App& app, const QString& start) {
    std::function<QQuickItem*(QQuickItem*)> walk = [&](QQuickItem* item) -> QQuickItem* {
        if (item->isVisible() && item->width() > 0 && item->property("text").isValid() && item->property("text").toString().startsWith(start)) return item;
        for (QQuickItem* child : item->childItems()) {
            if (QQuickItem* hit = walk(child)) return hit;
        }
        return nullptr;
    };
    return walk(app.window->contentItem());
}

// the "Choose..." button of the sheet's waiting row whose prompt starts with this
QQuickItem* chooseButtonFor(App& app, const QString& promptStart) {
    QQuickItem* label = nullptr;
    const auto walk = [&](QQuickItem*) { return labelStartingWith(app, promptStart); };
    waitFor([&] { return (label = walk(app.window->contentItem())) != nullptr; });
    INFO("looking for the waiting row " << promptStart.toStdString());
    REQUIRE(label != nullptr);
    for (QQuickItem* p = label->parentItem(); p; p = p->parentItem()) {
        if (QQuickItem* button = app.findText(QString::fromUtf8("Choose\xE2\x80\xA6"), p)) return button;
    }
    return nullptr;
}

const QString kTwo = QStringLiteral("+2 to one ability");
const QString kSplit = QStringLiteral("+1 to two abilities");
const QString kFeat = QStringLiteral("Take a feat");

} // namespace

TEST_CASE("the choice dialog offers only the paths the table's asiMode allows", "[app][effectiverules][asi]") {
    QTemporaryDir dir;

    SECTION("the default: an improvement or a feat, both offered") {
        App app(fighterAtFour("asi_or_feat", dir));
        app.click(chooseButtonFor(app, QStringLiteral("Choose an Ability Score Increase")));
        REQUIRE(app.findText(kTwo) != nullptr);
        CHECK(app.findText(kSplit) != nullptr);
        CHECK(app.findText(kFeat) != nullptr);
    }

    SECTION("both: the improvement's own choice offers no feat, and the feat's choice offers no improvement") {
        App app(fighterAtFour("both", dir));

        app.click(chooseButtonFor(app, QStringLiteral("Choose an Ability Score Increase")));
        REQUIRE(app.findText(kTwo) != nullptr);
        CHECK(app.findText(kSplit) != nullptr);
        CHECK(app.findText(kFeat) == nullptr);
        app.clickText(QStringLiteral("Cancel"));   // close it as a person would: the panel is in its row, not a window
        pump(200);
        REQUIRE(app.findText(kTwo) == nullptr);

        app.click(chooseButtonFor(app, QStringLiteral("Choose a Feat")));
        REQUIRE(app.findText(kFeat) != nullptr);
        CHECK(app.findText(kTwo) == nullptr);
        CHECK(app.findText(kSplit) == nullptr);
    }
}

// The document packs of 2026-12-27: the list gave a feat's name and what it requires, and nothing of what it does.
TEST_CASE("a feat that is picked says what it does and links to its page", "[app][feats][homebrew]") {
    library().save("feat", OrderedJson{{"id", "hb_linked_feat"},
                                       {"name", "Linked Feat"},
                                       {"description", "Told in a line."},
                                       {"origin", {{"name", "A wiki"}, {"link", "https://example.org/feat"}}}});
    ContentService::instance().reloadHomebrew();
    {
        BrowserStandIn browser;
        QTemporaryDir dir;
        App app(fighterAtFour("asi_or_feat", dir));
        app.click(chooseButtonFor(app, QStringLiteral("Choose an Ability Score Increase")));
        app.clickText(kFeat);
        app.type(QStringLiteral("choiceSearch"), QStringLiteral("Linked"));
        CHECK(app.findText(QStringLiteral("Told in a line.")) == nullptr);
        app.clickText(QStringLiteral("Linked Feat"));
        CHECK(app.findText(QStringLiteral("Told in a line.")) != nullptr);
        app.click(app.wait(QStringLiteral("sourceLink")));
        CHECK(browser.opened == QList<QUrl>{QUrl(QStringLiteral("https://example.org/feat"))});
        CHECK(app.findText(QStringLiteral("Told in a line.")) != nullptr);   // still picked: a click on the link is not one on the row
    }
    library().remove("feat", "hb_linked_feat");
    ContentService::instance().reloadHomebrew();
}

TEST_CASE("the choice dialog offers no feat at a table that does not use feats", "[app][effectiverules][feats]") {
    QTemporaryDir dir;
    // even asiMode "both", which would open a feat choice beside the improvement, opens only the improvement here
    App app(fighterAtFour("both", dir, false));
    app.click(chooseButtonFor(app, QStringLiteral("Choose an Ability Score Increase")));
    REQUIRE(app.findText(kTwo) != nullptr);
    CHECK(app.findText(kSplit) != nullptr);
    CHECK(app.findText(kFeat) == nullptr);
    app.clickText(QStringLiteral("Cancel"));
    pump(200);
    // and the sheet lists no choice for a feat beside it (the improvement's own row is the only one that is about abilities)
    CHECK(labelStartingWith(app, QStringLiteral("Choose a Feat")) == nullptr);
    CHECK(labelStartingWith(app, QStringLiteral("Choose an Ability Score Increase")) != nullptr);
}

namespace {

// an acolyte fighter (insight and religion trained by the background) whose class skill choice is a list of three with two picks to make,
// so the background leaves it one short; written to a file the window can open
QUrl skillShortfall(QTemporaryDir& dir) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        catalog.addPack(OrderedJson::parse(readText(QCoreApplication::applicationDirPath() + "/packs/" + pack)));
    }
    CharacterSpec cs;
    cs.id = "skill-shortfall";
    cs.name = "Overlap";
    cs.classId = "fighter";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.stats = {{"str", 15}, {"dex", 14}, {"con", 13}, {"int", 12}, {"wis", 10}, {"cha", 8}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    for (auto& c : made.character->entity()["choices"]) {
        if (c["definition"].value("kind", std::string()) != "skill") continue;
        OrderedJson pool = OrderedJson::array();
        for (const char* skill : {"insight", "religion", "history"}) pool.push_back(OrderedJson{{"id", skill}, {"label", skill}, {"value", skill}});
        c["definition"]["pool"] = pool;
        c["definition"]["count"] = 2;
        c["definition"]["prompt"] = "Pick your class skills";
    }
    const QString path = dir.path() + "/skill-shortfall.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(made.character->serialize()));
    out.close();
    return QUrl::fromLocalFile(path);
}

CharacterViewModel* builderViewModelOf(App& app) {
    QQuickItem* page = app.findAny("builderPage");
    REQUIRE(page != nullptr);
    auto* vm = qobject_cast<CharacterViewModel*>(page->property("character").value<QObject*>());
    REQUIRE(vm != nullptr);
    return vm;
}

bool skillWaiting(CharacterViewModel* vm) {
    for (const QVariant& c : vm->progression()->pendingChoices()) {
        if (c.toMap().value("kind").toString() == QStringLiteral("skill")) return true;
    }
    return false;
}

} // namespace

TEST_CASE("a background that covers the class's skills opens replacements, and the pick is taken in the dialog", "[app][effectiverules][skills]") {
    QTemporaryDir dir;
    App app(skillShortfall(dir));
    CharacterViewModel* vm = builderViewModelOf(app);
    REQUIRE(skillWaiting(vm));

    app.click(chooseButtonFor(app, QStringLiteral("Pick your class skills")));
    const QString note = app.text("skillOverlapNote");
    CHECK(note.contains(QStringLiteral("replacements")));
    CHECK(note.contains(QStringLiteral("lose no pick")));
    CHECK(app.findText(QStringLiteral("Already trained")) != nullptr);   // insight and religion, from the background

    // a skill held already cannot be chosen; one class skill and one replacement can
    app.clickIn("choiceOptions", QStringLiteral("history"));
    app.clickIn("choiceOptions", QStringLiteral("Acrobatics"));
    app.click("choiceConfirm");
    pump(200);
    CHECK_FALSE(skillWaiting(vm));
}

TEST_CASE("a table set to warn shows the loss, and accepts the smaller pick", "[app][effectiverules][skills]") {
    QTemporaryDir dir;
    App app(skillShortfall(dir));
    CharacterViewModel* vm = builderViewModelOf(app);
    QVariantMap rules;
    rules.insert("skillOverlapMode", QStringLiteral("warn"));
    QVariantMap draft;
    draft.insert("name", "Warn");
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("customRules", rules);
    const QVariantMap saved = vm->rules()->saveRuleProfile(QString(), draft);
    REQUIRE(saved.value("ok").toBool());
    vm->rules()->selectRuleProfile(saved.value("id").toString());
    REQUIRE(skillWaiting(vm));

    app.click(chooseButtonFor(app, QStringLiteral("Pick your class skills")));
    const QString note = app.text("skillOverlapNote");
    CHECK(note.contains(QStringLiteral("pick 1 instead of 2")));
    CHECK(note.contains(QStringLiteral("losing 1")));
    CHECK(app.findText(QStringLiteral("Acrobatics"), app.find("choiceOptions")) == nullptr);   // no replacements on this table
    CHECK(app.findText(QStringLiteral("Confirm (losing 1 pick)")) != nullptr);

    app.clickIn("choiceOptions", QStringLiteral("history"));
    app.click("choiceConfirm");
    pump(200);
    CHECK_FALSE(skillWaiting(vm));
}

TEST_CASE("the sheet's rest buttons carry the length of this table's rests", "[app][effectiverules][rest]") {
    QTemporaryDir dir;
    App app(fighterAtFour("asi_or_feat", dir));
    CharacterViewModel* vm = builderViewModelOf(app);
    pump(200);
    CHECK(app.findText(QStringLiteral("Short rest (1 hour)")) != nullptr);
    CHECK(app.findText(QStringLiteral("Long rest (8 hours)")) != nullptr);

    QVariantMap rules;
    rules.insert("shortRestMinutes", QStringLiteral("10"));
    rules.insert("longRestHours", QStringLiteral("24"));
    QVariantMap draft;
    draft.insert("name", "Slow");
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("customRules", rules);
    const QVariantMap saved = vm->rules()->saveRuleProfile(QString(), draft);
    REQUIRE(saved.value("ok").toBool());
    vm->rules()->selectRuleProfile(saved.value("id").toString());
    pump(200);
    CHECK(app.findText(QStringLiteral("Short rest (10 min)")) != nullptr);
    CHECK(app.findText(QStringLiteral("Long rest (24 hours)")) != nullptr);
}

TEST_CASE("the sheet's Free Edit button follows the table's lock", "[app][effectiverules][override]") {
    QTemporaryDir dir;
    App app(fighterAtFour("asi_or_feat", dir));
    CharacterViewModel* vm = builderViewModelOf(app);
    pump(200);
    QQuickItem* button = app.findText(QString::fromUtf8("Free Edit\xE2\x80\xA6"));
    REQUIRE(button != nullptr);
    CHECK(button->isEnabled());

    QVariantMap rules;
    rules.insert("lockPlayerFreeEdit", true);
    QVariantMap draft;
    draft.insert("name", "Locked");
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("customRules", rules);
    const QVariantMap saved = vm->rules()->saveRuleProfile(QString(), draft);
    REQUIRE(saved.value("ok").toBool());
    vm->rules()->selectRuleProfile(saved.value("id").toString());
    pump(200);
    button = app.findText(QString::fromUtf8("Free Edit\xE2\x80\xA6"));
    REQUIRE(button != nullptr);
    CHECK_FALSE(button->isEnabled());

    // and clicking it opens nothing
    app.click(button);
    pump(200);
    CHECK(app.findText(QStringLiteral("Apply")) == nullptr);

    vm->rules()->selectRuleProfile(QString());
    pump(200);
    button = app.findText(QString::fromUtf8("Free Edit\xE2\x80\xA6"));
    REQUIRE(button != nullptr);
    CHECK(button->isEnabled());
}

TEST_CASE("the attacks card tells the table's flanking rule", "[app][effectiverules][flanking]") {
    QTemporaryDir dir;
    App app(fighterAtFour("asi_or_feat", dir));
    CharacterViewModel* vm = builderViewModelOf(app);
    pump(200);
    REQUIRE(app.findText(QStringLiteral("Attacks")) != nullptr);   // the fighter has attacks to put it under
    CHECK(app.findText(QStringLiteral("Flanking: advantage on melee attacks (table rule)")) == nullptr);

    QVariantMap rules;
    rules.insert("flankingMode", QStringLiteral("advantage"));
    QVariantMap draft;
    draft.insert("name", "Flank");
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("customRules", rules);
    const QVariantMap saved = vm->rules()->saveRuleProfile(QString(), draft);
    REQUIRE(saved.value("ok").toBool());
    vm->rules()->selectRuleProfile(saved.value("id").toString());
    pump(200);
    CHECK(app.findText(QStringLiteral("Flanking: advantage on melee attacks (table rule)")) != nullptr);
}

TEST_CASE("the sheet says when the character's house rules are no longer saved", "[app][ruleprofiles][mig022]") {
    QTemporaryDir dir;
    const QUrl url = fighterAtFour("asi_or_feat", dir);
    // the same fighter, naming a set of house rules that does not exist
    auto parsed = CharacterDocument::parse(readText(url.toLocalFile()));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    doc.entity()["customRuleProfileId"] = "deleted-profile";
    QFile out(dir.path() + "/naming-missing.json");
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(doc.serialize()));
    out.close();

    App app(QUrl::fromLocalFile(out.fileName()));
    pump(200);
    QQuickItem* warning = labelStartingWith(app, QStringLiteral("Rules: The house rules this character follows are no longer saved"));
    REQUIRE(warning != nullptr);   // visible on the sheet, not hidden in a dialog

    // choosing the device default clears it
    builderViewModelOf(app)->rules()->selectRuleProfile(QString());
    pump(200);
    CHECK(labelStartingWith(app, QStringLiteral("Rules: The house rules")) == nullptr);
}

TEST_CASE("the sheet shows the table's reminder rules", "[app][ruleprofiles][mig023]") {
    QTemporaryDir dir;
    App app(fighterAtFour("asi_or_feat", dir));
    CharacterViewModel* vm = builderViewModelOf(app);
    pump(200);
    CHECK(labelStartingWith(app, QStringLiteral("Table rule:")) == nullptr);

    QVariantMap rules;
    rules.insert("reminderUnlimitedRituals", true);
    QVariantMap draft;
    draft.insert("name", "Reminders");
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("customRules", rules);
    const QVariantMap saved = vm->rules()->saveRuleProfile(QString(), draft);
    REQUIRE(saved.value("ok").toBool());
    vm->rules()->selectRuleProfile(saved.value("id").toString());
    pump(200);
    CHECK(labelStartingWith(app, QStringLiteral("Table rule: rituals do not use a slot")) != nullptr);

    vm->rules()->selectRuleProfile(QString());
    pump(200);
    CHECK(labelStartingWith(app, QStringLiteral("Table rule:")) == nullptr);
}

TEST_CASE("the sheet says when the character was resolved with other versions", "[app][pinning][mig018]") {
    QTemporaryDir dir;
    const QUrl url = fighterAtFour("asi_or_feat", dir);
    auto parsed = CharacterDocument::parse(readText(url.toLocalFile()));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    doc.entity()["pins"] = OrderedJson::parse(
        R"({"ruleset": {"id": "dnd5e-2014", "revision": "1"}, "content": {"pack:grimoire.srd.5.1": "0.0.1"}, "operations": {}, "lockedAt": 1})");
    QFile out(dir.path() + "/pinned-old.json");
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(doc.serialize()));
    out.close();

    App app(QUrl::fromLocalFile(out.fileName()));
    pump(200);
    REQUIRE(labelStartingWith(app, QStringLiteral("Versions: pack:grimoire.srd.5.1")) != nullptr);
    builderViewModelOf(app)->versions()->pinToInstalled();
    pump(200);
    CHECK(labelStartingWith(app, QStringLiteral("Versions:")) == nullptr);
}

TEST_CASE("the person reviews the installed versions in the window, approves them, and undoes it", "[app][pinning][mig018]") {
    QTemporaryDir dir;
    const QUrl url = fighterAtFour("asi_or_feat", dir);
    auto parsed = CharacterDocument::parse(readText(url.toLocalFile()));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    doc.entity()["pins"] = OrderedJson::parse(
        R"({"ruleset": {"id": "dnd5e-2014", "revision": "1"}, "content": {"pack:grimoire.srd.5.1": "0.0.1"}, "operations": {}, "lockedAt": 1})");
    QFile out(dir.path() + "/review.json");
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(doc.serialize()));
    out.close();

    App app(QUrl::fromLocalFile(out.fileName()));
    pump(200);
    CharacterViewModel* vm = builderViewModelOf(app);
    REQUIRE(vm->versions()->versionNotice().contains(QStringLiteral("grimoire.srd.5.1")));
    app.click(QStringLiteral("reviewVersions"));
    pump(200);
    QQuickItem* note = app.wait(QStringLiteral("previewNote"));
    CHECK(app.text(QStringLiteral("previewNote")).contains(QStringLiteral("grimoire.srd.5.1")));
    CHECK_FALSE(app.shown(QStringLiteral("previewRefusal")));
    CHECK(vm->versions()->versionNotice().contains(QStringLiteral("grimoire.srd.5.1")));   // looked at, nothing done yet
    (void)note;
    app.click(QStringLiteral("previewConfirm"));
    pump(200);
    CHECK(vm->versions()->versionNotice().isEmpty());
    REQUIRE(vm->canUndo());
    vm->undo();
    pump(200);
    CHECK(vm->versions()->versionNotice().contains(QStringLiteral("grimoire.srd.5.1")));
}

// pinned to revision 99 of apply_damage: one a newer build made. An older revision cannot be the case any more: it is moved up to the current
// one as the character is opened (decision 1 of 2026-11-25); a newer one is never moved down.
TEST_CASE("the sheet says why an automatic step cannot run for a character pinned to a version this build cannot run, and play by hand goes on",
          "[app][gate][mig018]") {
    QTemporaryDir dir;
    const QUrl url = fighterAtFour("asi_or_feat", dir);
    auto parsed = CharacterDocument::parse(readText(url.toLocalFile()));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    doc.entity()["pins"] =
        OrderedJson::parse(R"({"ruleset": {"id": "dnd5e-2014", "revision": "1"}, "content": {}, "operations": {"dnd5e.apply_damage": 99}, "lockedAt": 1})");
    QFile out(dir.path() + "/gate.json");
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(doc.serialize()));
    out.close();

    App app(QUrl::fromLocalFile(out.fileName()));
    pump(200);
    CharacterViewModel* vm = builderViewModelOf(app);
    const int hp = vm->hp();
    vm->play()->damage(3, QString());
    pump(200);
    CHECK(vm->hp() == hp);   // refused: the character is as it was
    CHECK(labelStartingWith(app, QStringLiteral("This step is automatic and cannot run")) != nullptr);

    // the sheet can still be played by hand: a temporary-hit-point step at a revision that runs
    vm->play()->addTempHp(4);
    pump(200);
    CHECK(vm->tempHp() == 4);
}

TEST_CASE("the sheet says which pinned content is unavailable, refuses only the steps that read it, and goes on with the rest", "[app][content-gate][mig018]") {
    QTemporaryDir dir;
    const QUrl url = fighterAtFour("asi_or_feat", dir);
    auto parsed = CharacterDocument::parse(readText(url.toLocalFile()));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    doc.entity()["inventory"]["equipped"].push_back(
        OrderedJson{{"id", "i1"}, {"itemId", "lost_blade"}, {"quantity", 1}, {"attuned", false}, {"features", OrderedJson::array()}});
    doc.entity()["pins"] = OrderedJson::parse(R"({"ruleset": {"id": "dnd5e-2014", "revision": "1"}, "content": {}, "operations": {},
        "definitions": {"item:lost_blade": "sha256:1111111111111111111111111111111111111111111111111111111111111111"}, "lockedAt": 1})");
    QFile out(dir.path() + "/lost-blade.json");
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(doc.serialize()));
    out.close();

    App app(QUrl::fromLocalFile(out.fileName()));
    pump(200);
    CHECK(labelStartingWith(app, QStringLiteral("Unavailable pinned content: item:lost_blade")) != nullptr);

    CharacterViewModel* vm = builderViewModelOf(app);
    const int hp = vm->hp();
    vm->play()->damage(3, QString());
    pump(200);
    CHECK(vm->hp() == hp);   // the damage step reads what is worn, and what is worn cannot be had exactly
    CHECK(labelStartingWith(app, QStringLiteral("This step is automatic and cannot run")) != nullptr);

    vm->play()->addTempHp(4);        // temporary hit points read no content
    pump(200);
    CHECK(vm->tempHp() == 4);
}
