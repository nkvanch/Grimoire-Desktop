// CRE-01 in the real window: when a new class asks for abilities the character does not have, the Level up dialog says what is short and offers Overrule,
// which takes the class anyway. The ordinary button waits for it.
#include "ui/tests/UiSupport.h"
#include "ui/tests/AppHarness.h"

#include "ui/CharacterViewModel.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QFile>
#include <QMetaObject>
#include <QTemporaryDir>

using namespace apptest;
using namespace grimoire;

namespace {

// a fighter with Strength 10 and Dexterity 13 (the fighter itself is satisfied) and Charisma 12: a sorcerer asks for Charisma 13, so one level in it is short
QUrl madeFighter(QTemporaryDir& dir) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        catalog.addPack(OrderedJson::parse(readAll(QCoreApplication::applicationDirPath() + "/packs/" + pack).toStdString()));
    }
    CharacterSpec cs;
    cs.id = "overrule";
    cs.name = "Overrule";
    cs.classId = "fighter";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.level = 3;
    cs.stats = {{"str", 9}, {"dex", 12}, {"con", 14}, {"int", 13}, {"wis", 15}, {"cha", 11}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    const QString path = dir.path() + "/overrule.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(made.character->serialize()));
    return QUrl::fromLocalFile(path);
}

} // namespace

TEST_CASE("the Level up dialog says what a new class asks for and offers to overrule it", "[app][multiclass][prerequisites][cre-01]") {
    QTemporaryDir dir;
    App app(madeFighter(dir));
    CharacterViewModel* vm = viewModelOf(app);
    REQUIRE(vm->progression()->levelTargets().size() == 1);

    app.click(QStringLiteral("actLevelUp"));
    pump(300);
    app.click(app.wait(QStringLiteral("addClass_sorcerer")));
    pump(200);
    QQuickItem* needs = app.wait(QStringLiteral("newClassNeeds"));
    CHECK(needs->property("text").toString().contains(QStringLiteral("Charisma 13")));
    // the ordinary button waits; Overrule is offered
    QQuickItem* take = app.findAny(QStringLiteral("levelConfirm"));
    REQUIRE(take != nullptr);
    CHECK_FALSE(take->property("enabled").toBool());
    app.click(app.wait(QStringLiteral("overruleRequirements")));
    waitFor([&] { return vm->progression()->levelTargets().size() == 2; });
    CHECK(vm->progression()->levelTargets().size() == 2);
}

TEST_CASE("a class the character meets the requirement for has no Overrule", "[app][multiclass][prerequisites][cre-01]") {
    QTemporaryDir dir;
    App app(madeFighter(dir));
    viewModelOf(app);
    app.click(QStringLiteral("actLevelUp"));
    pump(300);
    app.click(app.wait(QStringLiteral("addClass_wizard")));   // Intelligence 14: enough
    pump(200);
    CHECK_FALSE(app.shown(QStringLiteral("overruleRequirements")));
    CHECK(app.findAny(QStringLiteral("levelConfirm"))->property("enabled").toBool());
}

TEST_CASE("the class builder asks which abilities a character needs for the class, and keeps the choice in the draft",
          "[app][homebrew][multiclass][prerequisites][cre-01]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    QQuickItem* page = app.wait(QStringLiteral("homebrewPage"));
    REQUIRE(QMetaObject::invokeMethod(page, "startNew", Q_ARG(QVariant, QStringLiteral("class"))));
    pump(300);
    // the step "As a second class" holds it
    int index = -1;
    const QVariantList steps = page->property("steps").toList();
    for (int i = 0; i < steps.size(); ++i)
        if (steps[i].toMap().value("label").toString() == QStringLiteral("As a second class")) index = i;
    REQUIRE(index >= 0);
    REQUIRE(QMetaObject::invokeMethod(page, "goStep", Q_ARG(QVariant, index)));
    pump(300);
    QQuickItem* chips = app.wait(QStringLiteral("multiclassNeedsChips"));
    CHECK_FALSE(app.shown(QStringLiteral("multiclassNeedsAny")));   // one ability is not a choice of "any"
    app.clickIn(QStringLiteral("multiclassNeedsChips"), QStringLiteral("Intelligence"));
    pump(400);

    CHECK(page->property("draft").toMap().value("multiclassNeeds").toStringList() == QStringList({QStringLiteral("int")}));
    app.clickIn(QStringLiteral("multiclassNeedsChips"), QStringLiteral("Wisdom"));
    waitFor(
        [&] { return page->property("draft").toMap().value("multiclassNeeds").toStringList() == QStringList({QStringLiteral("int"), QStringLiteral("wis")}); });
    CHECK(page->property("draft").toMap().value("multiclassNeeds").toStringList() == QStringList({QStringLiteral("int"), QStringLiteral("wis")}));
    CHECK(app.shown(QStringLiteral("multiclassNeedsAny")));   // with two there is a choice between all and any
    Q_UNUSED(chips);
}

// ── the same decision for any rule that stops something (CRE / MIG-015) ─────────────────────────────────────────────────────

namespace {

// a fighter with three items attuned and a fourth carried, written to a file the window can open; the fourth's id comes back
QUrl madeWithThreeAttuned(QTemporaryDir& dir, QString* fourth) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        catalog.addPack(OrderedJson::parse(readAll(QCoreApplication::applicationDirPath() + "/packs/" + pack).toStdString()));
    }
    CharacterSpec cs;
    cs.id = "attuned";
    cs.name = "Attuned";
    cs.classId = "fighter";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.level = 3;
    cs.stats = {{"str", 14}, {"dex", 12}, {"con", 14}, {"int", 13}, {"wis", 15}, {"cha", 11}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    CharacterDocument doc = *made.character;
    for (int i = 0; i < 4; ++i) REQUIRE(addItem(doc, apptest::ids(), "quarterstaff", &catalog).changed);
    std::vector<std::string> ids;
    for (const auto& inst : doc.entity()["inventory"]["carried"])
        if (inst.value("itemId", std::string()) == "quarterstaff") ids.push_back(inst.value("id", std::string()));
    REQUIRE(ids.size() >= 4);
    for (int i = 0; i < 3; ++i) REQUIRE(toggleAttunement(doc, "quarterstaff", ids[i], &catalog).changed);
    *fourth = QString::fromStdString(ids[3]);
    const QString path = dir.path() + "/attuned.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(doc.serialize()));
    return QUrl::fromLocalFile(path);
}

} // namespace

TEST_CASE("a card that is stopped offers Overrule, says what stands, and goes ahead when the person agrees", "[app][overrule][dnd5e]") {
    QTemporaryDir dir;
    App app(madeFighter(dir));
    CharacterViewModel* vm = viewModelOf(app);
    vm->play()->useCard(QStringLiteral("action_surge"), QString(), QString(), QString(), QString(), QString(), QStringList(), false);   // the one use
    pump(300);

    QQuickItem* button = app.findAny(QStringLiteral("cardAct_action_surge"));
    REQUIRE(button != nullptr);
    CHECK(button->property("text").toString().startsWith(QStringLiteral("Overrule")));
    app.click(button);
    pump(400);
    QQuickItem* standing = app.findAny(QStringLiteral("useBlocks"));
    REQUIRE(standing != nullptr);
    CHECK(standing->isVisible());
    QQuickItem* go = app.findAny(QStringLiteral("useGo"));
    REQUIRE(go != nullptr);
    CHECK(go->property("text").toString() == QStringLiteral("Overrule"));
    app.click(go);
    waitFor([&] { return vm->message().contains(QStringLiteral("Overruled")); });
    CHECK(vm->message().contains(QStringLiteral("Overruled")));
}

TEST_CASE("a refused attunement shows an Overrule button on the sheet, and it attunes past the limit", "[app][overrule][dnd5e]") {
    QTemporaryDir dir;
    QString fourth;
    App app(madeWithThreeAttuned(dir, &fourth));
    CharacterViewModel* vm = viewModelOf(app);
    REQUIRE(vm->bag()->attunedCount() == 3);
    CHECK_FALSE(app.shown(QStringLiteral("overruleLast")));

    vm->bag()->toggleAttunement(QStringLiteral("quarterstaff"), fourth);
    pump(300);
    CHECK(vm->bag()->attunedCount() == 3);
    QQuickItem* overrule = app.wait(QStringLiteral("overruleLast"));
    app.click(overrule);
    waitFor([&] { return vm->bag()->attunedCount() == 4; });
    CHECK(vm->bag()->attunedCount() == 4);
    CHECK_FALSE(app.shown(QStringLiteral("overruleLast")));
}

// ── hit dice, beast forms and prerequisites in the window (ADR-015) ─────────────────────────────────────────────────────────

namespace {

QUrl writtenCharacter(QTemporaryDir& dir, const std::string& json, const char* name) {
    const QString path = dir.path() + "/" + name;
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(json));
    return QUrl::fromLocalFile(path);
}

QUrl madeDruid(QTemporaryDir& dir) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        catalog.addPack(OrderedJson::parse(readAll(QCoreApplication::applicationDirPath() + "/packs/" + pack).toStdString()));
    }
    CharacterSpec cs;
    cs.id = "shaper";
    cs.name = "Shaper";
    cs.rulesetId = "dnd5e-2014";
    cs.classId = "druid";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.level = 4;
    cs.stats = {{"str", 10}, {"dex", 13}, {"con", 14}, {"int", 12}, {"wis", 15}, {"cha", 8}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    return writtenCharacter(dir, made.character->serialize(), "shaper.json");
}

OrderedJson poolFeature(const std::string& id) {
    return OrderedJson{{"id", id},
                       {"name", id},
                       {"source", OrderedJson{{"kind", "class"}, {"refId", "fighter"}}},
                       {"level", 1},
                       {"isActive", true},
                       {"effects", OrderedJson::array()},
                       {"actions", OrderedJson::array()},
                       {"choices", OrderedJson::array()}};
}

// a fighter whose only waiting choice is a pool: Option B needs Option A, and Option C needs one that is not on offer at all
QUrl fighterWithPoolWaiting(QTemporaryDir& dir, bool second = false) {
    QFile in(QString::fromUtf8(GRIMOIRE_FIXTURES_DIR) + "/synthetic/choices-5e-fighter-L1.json");
    REQUIRE(in.open(QIODevice::ReadOnly));
    OrderedJson doc = OrderedJson::parse(in.readAll().toStdString());
    OrderedJson& entity = doc["entity"];
    auto needs = [](const std::string& id, const std::string& label) {
        return OrderedJson::array({OrderedJson{{"kind", "has_option"}, {"optionId", id}, {"label", label}}});
    };
    OrderedJson def = OrderedJson::object();
    def["id"] = "waiting_pool";
    def["kind"] = "feature_pool";
    def["prompt"] = "Pick an option.";
    def["count"] = 1;
    def["pool"] = OrderedJson::array(
        {OrderedJson{{"id", "opt_a"}, {"label", "Option A"}, {"value", poolFeature("feat_opt_a")}},
         OrderedJson{{"id", "opt_b"}, {"label", "Option B"}, {"requires", needs("opt_a", "Option A")}, {"value", poolFeature("feat_opt_b")}},
         OrderedJson{{"id", "opt_c"}, {"label", "Option C"}, {"requires", needs("opt_never", "Option Never")}, {"value", poolFeature("feat_opt_c")}}});
    def["grants"] = OrderedJson::array();
    def["required"] = true;
    def["replace"] = OrderedJson{{"timing", "level_up"}, {"rule", "Whenever you gain a level, you can replace this."}};
    entity["choices"] = OrderedJson::array(
        {OrderedJson{{"id", "waiting_pool"}, {"definition", def}, {"grantedAt", 1}, {"resolved", false}, {"selections", OrderedJson::array()}}});
    if (second) {   // another of the same, so that two are waiting
        def["id"] = "waiting_pool_2";
        def["prompt"] = "Pick another option.";
        entity["choices"].push_back(
            OrderedJson{{"id", "waiting_pool_2"}, {"definition", def}, {"grantedAt", 1}, {"resolved", false}, {"selections", OrderedJson::array()}});
    }
    return writtenCharacter(dir, doc.dump(), "waiting-pool.json");
}

bool holdsOption(CharacterViewModel* vm, const QString& optionId) {
    for (const QVariant& row : vm->progression()->replaceablePoolOptions())
        if (row.toMap().value("optionId").toString() == optionId) return true;
    return false;
}

} // namespace

TEST_CASE("a hit die button with none left reads Overrule, and the sheet offers to spend it anyway", "[app][overrule][dnd5e][hitdice]") {
    QTemporaryDir dir;
    App app(madeFighter(dir));   // third level: three hit dice
    CharacterViewModel* vm = viewModelOf(app);
    for (int i = 0; i < 3; ++i) vm->play()->spendHitDie(0, 3);
    vm->play()->damage(10, QString());
    pump(300);
    auto remaining = [&] { return vm->play()->hitDicePools().first().toMap().value("remaining").toInt(); };
    REQUIRE(remaining() == 0);

    QQuickItem* button = app.findAny(QStringLiteral("spendHitDie_10"));
    REQUIRE(button != nullptr);
    CHECK(button->property("text").toString().startsWith(QStringLiteral("Overrule")));
    CHECK_FALSE(app.shown(QStringLiteral("overruleLast")));
    app.click(button);
    pump(300);
    CHECK(remaining() == 0);                                           // asked, not done
    app.click(app.wait(QStringLiteral("overruleLast")));
    pump(400);   // stays: what follows must still be so after a while, so the wait is the point
    CHECK(remaining() == 0);                                           // spent, and none below none
    CHECK(vm->message().contains(QStringLiteral("Overruled")));
    CHECK_FALSE(app.shown(QStringLiteral("overruleLast")));
}

TEST_CASE("a beast form chosen while in one is refused in the Use dialog, and the sheet's Overrule changes the form", "[app][overrule][dnd5e][wildshape]") {
    QTemporaryDir dir;
    App app(madeDruid(dir));
    CharacterViewModel* vm = viewModelOf(app);
    QVariantList options;
    for (const QVariant& row : vm->play()->actionCards())
        if (row.toMap().value("featureId").toString() == QStringLiteral("wild_shape")) options = row.toMap().value("options").toList();
    REQUIRE(options.size() >= 2);
    // the second form first; the dialog offers the first, which is then the one to change to
    vm->play()->useCard(QStringLiteral("wild_shape"), QString(), options[1].toMap().value("id").toString(), QString(), QString(), QString(), QStringList(),
                        false);
    REQUIRE(vm->play()->wildShape().value("active").toBool());
    const QString worn = vm->play()->wildShape().value("formName").toString();
    vm->play()->endTurn();   // a new turn, so only the form is in the way
    pump(300);

    app.click(app.wait(QStringLiteral("cardAct_wild_shape")));
    pump(400);
    app.click(app.wait(QStringLiteral("useGo")));
    pump(400);   // stays: what follows must still be so after a while, so the wait is the point
    CHECK(vm->play()->wildShape().value("formName").toString() == worn);        // refused
    CHECK(vm->message().contains(QStringLiteral("Already in a beast form")));
    app.click(app.wait(QStringLiteral("overruleLast")));
    waitFor([&] { return vm->play()->wildShape().value("active").toBool(); });
    CHECK(vm->play()->wildShape().value("active").toBool());
    CHECK(vm->play()->wildShape().value("formName").toString() != worn);        // the form was changed for the next
    CHECK(vm->message().contains(QStringLiteral("Overruled")));
}

TEST_CASE("an option whose prerequisites are not met is shown with the reason and an Overrule, and is picked once set aside",
          "[app][overrule][dnd5e][prerequisites]") {
    QTemporaryDir dir;
    App app(fighterWithPoolWaiting(dir));
    CharacterViewModel* vm = viewModelOf(app);
    REQUIRE(vm->progression()->pendingChoices().size() == 1);

    app.clickText(QStringLiteral("Choose…"));
    pump(400);
    app.wait(QStringLiteral("choiceOptions"));
    QQuickItem* requires_ = app.wait(QStringLiteral("requires_opt_b"));
    CHECK(requires_->property("text").toString().startsWith(QStringLiteral("Requires: ")));
    CHECK_FALSE(app.shown(QStringLiteral("overrulePick_opt_a")));       // an option with nothing in its way has nothing to overrule

    // the row does not take a pick while its prerequisites stand
    app.clickIn(QStringLiteral("choiceOptions"), QStringLiteral("Option B"));
    pump(200);
    CHECK_FALSE(app.find(QStringLiteral("choiceConfirm"))->isEnabled());

    QQuickItem* overrule = app.wait(QStringLiteral("overrulePick_opt_b"));
    CHECK(overrule->property("text").toString() == QStringLiteral("Overrule"));
    app.click(overrule);
    pump(200);
    CHECK(app.find(QStringLiteral("requires_opt_b"))->property("text").toString().startsWith(QStringLiteral("Requirement set aside: ")));
    CHECK(app.find(QStringLiteral("overrulePick_opt_b"))->property("text").toString() == QStringLiteral("Undo"));

    // undone, it is as before; set aside again, it can be picked and taken
    app.click(app.find(QStringLiteral("overrulePick_opt_b")));
    pump(200);
    CHECK(app.find(QStringLiteral("requires_opt_b"))->property("text").toString().startsWith(QStringLiteral("Requires: ")));
    app.click(app.find(QStringLiteral("overrulePick_opt_b")));
    pump(200);
    app.clickIn(QStringLiteral("choiceOptions"), QStringLiteral("Option B"));
    pump(200);
    QQuickItem* confirm = app.find(QStringLiteral("choiceConfirm"));
    REQUIRE(confirm != nullptr);
    CHECK(confirm->isEnabled());
    app.click(confirm);
    waitFor([&] { return holdsOption(vm, QStringLiteral("opt_b")); });
    CHECK(holdsOption(vm, QStringLiteral("opt_b")));
    CHECK(vm->message().contains(QStringLiteral("Overruled")));
}

TEST_CASE("a swap to an option that needs something not held offers Overrule on its row, and the swap goes ahead", "[app][overrule][dnd5e][prerequisites]") {
    QTemporaryDir dir;
    App app(fighterWithPoolWaiting(dir));
    CharacterViewModel* vm = viewModelOf(app);
    vm->progression()->resolvePending(QStringLiteral("waiting_pool"), QStringLiteral("pool"), {QStringLiteral("opt_a")});
    REQUIRE(holdsOption(vm, QStringLiteral("opt_a")));
    pump(300);

    app.click(app.wait(QStringLiteral("actMore")));
    pump(200);
    app.click(app.wait(QStringLiteral("menuReplaceOption")));
    pump(400);
    app.clickText(QStringLiteral("Option A"));
    pump(300);
    CHECK_FALSE(app.shown(
        QStringLiteral("overruleCandidate_opt_b")));  // Option B is on offer as it stands (the swap itself takes its prerequisite: told when it is tried)
    app.click(app.wait(QStringLiteral("overruleCandidate_opt_c")));
    waitFor([&] { return holdsOption(vm, QStringLiteral("opt_c")); });
    CHECK(holdsOption(vm, QStringLiteral("opt_c")));
    CHECK_FALSE(holdsOption(vm, QStringLiteral("opt_a")));
}

TEST_CASE("a swap refused for the prerequisite it takes away says so in the dialog, and Overrule there goes ahead", "[app][overrule][dnd5e][prerequisites]") {
    QTemporaryDir dir;
    App app(fighterWithPoolWaiting(dir));
    CharacterViewModel* vm = viewModelOf(app);
    vm->progression()->resolvePending(QStringLiteral("waiting_pool"), QStringLiteral("pool"), {QStringLiteral("opt_a")});
    REQUIRE(holdsOption(vm, QStringLiteral("opt_a")));
    pump(300);

    app.click(app.wait(QStringLiteral("actMore")));
    pump(200);
    app.click(app.wait(QStringLiteral("menuReplaceOption")));
    pump(400);
    app.clickText(QStringLiteral("Option A"));
    pump(300);
    CHECK_FALSE(app.shown(QStringLiteral("overruleSwap")));
    app.clickText(QStringLiteral("Option B"));   // the candidate that needs what this swap gives up
    pump(400);
    QQuickItem* error = app.wait(QStringLiteral("swapError"));
    CHECK(error->property("text").toString().contains(QStringLiteral("requires")));
    CHECK(holdsOption(vm, QStringLiteral("opt_a")));
    app.click(app.wait(QStringLiteral("overruleSwap")));
    waitFor([&] { return holdsOption(vm, QStringLiteral("opt_b")); });
    CHECK(holdsOption(vm, QStringLiteral("opt_b")));
    CHECK_FALSE(holdsOption(vm, QStringLiteral("opt_a")));
}

// ── the sheet's waiting choices are taken in their rows ────────────────────────────────────────────────────────────────────

namespace {

int showingPanels(App& app) {
    int n = 0;
    std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
        if (item->objectName() == QStringLiteral("choiceOptions") && item->isVisible()) ++n;
        for (QQuickItem* child : item->childItems()) walk(child);
    };
    walk(app.window->contentItem());
    return n;
}

bool inAnOverlay(QQuickItem* item) {
    for (QQuickItem* p = item->parentItem(); p; p = p->parentItem())
        if (QString::fromLatin1(p->metaObject()->className()).contains(QStringLiteral("Overlay"))) return true;
    return false;
}

} // namespace

TEST_CASE("a waiting choice opens in its row on the sheet, one at a time, and closes again", "[app][sheet][choices][inplace]") {
    QTemporaryDir dir;
    App app(fighterWithPoolWaiting(dir, true));
    REQUIRE(viewModelOf(app)->progression()->pendingChoices().size() == 2);
    CHECK(showingPanels(app) == 0);

    QQuickItem* first = app.wait(QStringLiteral("chooseWaiting_waiting_pool"));
    app.click(first);
    pump(400);
    QQuickItem* options = app.wait(QStringLiteral("choiceOptions"));
    CHECK_FALSE(inAnOverlay(options));   // in the page with the row, not in a window over it
    CHECK(first->property("text").toString() == QStringLiteral("Close"));

    QQuickItem* second = app.wait(QStringLiteral("chooseWaiting_waiting_pool_2"));
    app.click(second);
    waitFor([&] { return showingPanels(app) == 1; });
    CHECK(showingPanels(app) == 1);   // the first closed as the second opened
    CHECK(first->property("text").toString() == QStringLiteral("Choose\u2026"));
    CHECK(second->property("text").toString() == QStringLiteral("Close"));

    app.click(second);
    pump(300);
    CHECK(showingPanels(app) == 0);
}

TEST_CASE("a waiting choice taken in its row is settled there and leaves the list", "[app][sheet][choices][inplace]") {
    QTemporaryDir dir;
    App app(fighterWithPoolWaiting(dir, true));
    CharacterViewModel* vm = viewModelOf(app);
    app.click(app.wait(QStringLiteral("chooseWaiting_waiting_pool")));
    pump(400);
    app.wait(QStringLiteral("choiceOptions"));
    app.clickIn(QStringLiteral("choiceOptions"), QStringLiteral("Option A"));
    pump(200);
    app.click(app.wait(QStringLiteral("choiceConfirm")));
    waitFor([&] { return holdsOption(vm, QStringLiteral("opt_a")); });
    CHECK(holdsOption(vm, QStringLiteral("opt_a")));
    CHECK(vm->progression()->pendingChoices().size() == 1);
    CHECK(showingPanels(app) == 0);   // settled: nothing is left open
    CHECK(app.findAny(QStringLiteral("characterSheet"))->property("openChoiceId").toString().isEmpty());
}

TEST_CASE("an ability score improvement or feat waiting on the sheet is also taken in its row", "[app][sheet][choices][inplace]") {
    QTemporaryDir dir;
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"})
        catalog.addPack(OrderedJson::parse(readAll(QCoreApplication::applicationDirPath() + "/packs/" + pack).toStdString()));
    CharacterSpec cs;
    cs.id = "improver";
    cs.name = "Improver";
    cs.rulesetId = "dnd5e-2014";
    cs.classId = "fighter";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.level = 4;
    cs.stats = {{"str", 15}, {"dex", 13}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 8}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    App app(writtenCharacter(dir, made.character->serialize(), "improver.json"));
    CharacterViewModel* vm = viewModelOf(app);
    QString asi;
    for (const QVariant& row : vm->progression()->pendingChoices())
        if (row.toMap().value("mode").toString() == QStringLiteral("asi")) asi = row.toMap().value("id").toString();
    REQUIRE_FALSE(asi.isEmpty());

    app.click(app.wait(QStringLiteral("chooseWaiting_") + asi));
    pump(400);
    QQuickItem* confirm = app.wait(QStringLiteral("choiceConfirm"));
    CHECK_FALSE(inAnOverlay(confirm));
    CHECK_FALSE(confirm->isEnabled());   // nothing picked yet
    app.clickText(QStringLiteral("+2 to one ability"));
    pump(200);
    CHECK_FALSE(app.find(QStringLiteral("choiceConfirm"))->isEnabled());   // the kind is chosen; which ability is still to say
}

TEST_CASE("a pick made in a waiting choice survives something else being done on the sheet", "[app][sheet][choices][inplace]") {
    QTemporaryDir dir;
    App app(fighterWithPoolWaiting(dir, true));
    CharacterViewModel* vm = viewModelOf(app);
    app.click(app.wait(QStringLiteral("chooseWaiting_waiting_pool")));
    pump(400);
    app.wait(QStringLiteral("choiceOptions"));
    app.clickIn(QStringLiteral("choiceOptions"), QStringLiteral("Option A"));
    pump(200);
    REQUIRE(app.find(QStringLiteral("choiceConfirm"))->isEnabled());

    vm->play()->damage(1, QString());   // another action on the sheet while the panel is open
    waitFor([&] { return showingPanels(app) == 1; });
    REQUIRE(showingPanels(app) == 1);
    CHECK(app.find(QStringLiteral("choiceConfirm"))->isEnabled());   // the pick is still there
}

TEST_CASE("Cancel in a waiting choice closes its panel and leaves the choice waiting", "[app][sheet][choices][inplace]") {
    QTemporaryDir dir;
    App app(fighterWithPoolWaiting(dir));
    CharacterViewModel* vm = viewModelOf(app);
    app.click(app.wait(QStringLiteral("chooseWaiting_waiting_pool")));
    pump(400);
    app.wait(QStringLiteral("choiceOptions"));
    app.clickText(QStringLiteral("Cancel"));
    pump(300);
    CHECK(showingPanels(app) == 0);
    CHECK(vm->progression()->pendingChoices().size() == 1);
}

// ── the trip to Homebrew from a choice waiting on the sheet ────────────────────────────────────────────────────────────────

namespace {

QUrl madeWizard(QTemporaryDir& dir) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"})
        catalog.addPack(OrderedJson::parse(readAll(QCoreApplication::applicationDirPath() + "/packs/" + pack).toStdString()));
    CharacterSpec cs;
    cs.id = "trip";
    cs.name = "Trip";
    cs.rulesetId = "dnd5e-2014";
    cs.classId = "wizard";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.level = 1;
    cs.stats = {{"str", 8}, {"dex", 14}, {"con", 13}, {"int", 15}, {"wis", 12}, {"cha", 10}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    return writtenCharacter(dir, made.character->serialize(), "trip.json");
}

// the wizard's waiting cantrip choice: its id, and the label of its first option
QString cantripChoice(CharacterViewModel* vm, QString* firstLabel) {
    for (const QVariant& row : vm->progression()->pendingChoices()) {
        const QVariantMap c = row.toMap();
        if (c.value("kind").toString() != QStringLiteral("spell") || !c.value("id").toString().contains(QStringLiteral("cantrip"))) continue;
        *firstLabel = c.value("options").toList().first().toMap().value("label").toString();
        return c.value("id").toString();
    }
    return {};
}

// opens the choice, picks its first option, and asks to make a spell: now in Homebrew, with the banner saying where it returns
void leaveForHomebrew(App& app, const QString& choiceId, const QString& firstLabel) {
    app.click(app.wait(QStringLiteral("chooseWaiting_") + choiceId));
    pump(400);
    app.wait(QStringLiteral("choiceOptions"));
    app.clickIn(QStringLiteral("choiceOptions"), firstLabel);
    pump(200);
    app.clickText(QStringLiteral("+ Create a new homebrew spell"));
    pump(500);
}

} // namespace

TEST_CASE("Create a new homebrew spell from a choice on the sheet goes to Homebrew, and Discard comes back to the same pick",
          "[app][sheet][choices][homebrew-trip]") {
    QTemporaryDir dir;
    App app(madeWizard(dir));
    CharacterViewModel* vm = viewModelOf(app);
    QString firstLabel;
    const QString choiceId = cantripChoice(vm, &firstLabel);
    REQUIRE_FALSE(choiceId.isEmpty());

    leaveForHomebrew(app, choiceId, firstLabel);
    QQuickItem* banner = app.wait(QStringLiteral("returnBanner"));
    CHECK(banner->property("text").toString().contains(QStringLiteral("the character sheet")));
    CHECK_FALSE(app.shown(QStringLiteral("chooseWaiting_") + choiceId));   // the sheet is not what is showing

    app.clickText(QStringLiteral("Discard"));
    pump(500);
    app.wait(QStringLiteral("choiceOptions"));   // back on the sheet, the same choice open
    CHECK(app.find(QStringLiteral("choiceRemaining"))
              ->property("text")
              .toString()
              .contains(QStringLiteral(" 1 of ")));   // and the pick made before leaving is still there
    CHECK(vm->progression()->pendingChoices().size() >= 1);
}

TEST_CASE("a homebrew spell made for a choice on the sheet is saved, and the pick is reopened where it was left", "[app][sheet][choices][homebrew-trip]") {
    QTemporaryDir dir;
    App app(madeWizard(dir));
    CharacterViewModel* vm = viewModelOf(app);
    QString firstLabel;
    const QString choiceId = cantripChoice(vm, &firstLabel);
    REQUIRE_FALSE(choiceId.isEmpty());

    leaveForHomebrew(app, choiceId, firstLabel);
    QQuickItem* page = app.findAny(QStringLiteral("homebrewPage"));
    REQUIRE(page != nullptr);
    QMetaObject::invokeMethod(page, "setField", Q_ARG(QVariant, QStringLiteral("name")), Q_ARG(QVariant, QStringLiteral("Sheet Zap")));
    QMetaObject::invokeMethod(page, "setField", Q_ARG(QVariant, QStringLiteral("description")), Q_ARG(QVariant, QStringLiteral("A small crackle of light.")));
    pump(800);
    app.clickText(QStringLiteral("Save to homebrew"));
    pump(600);

    app.wait(QStringLiteral("choiceOptions"));   // back on the sheet with the choice open
    CHECK(app.find(QStringLiteral("choiceRemaining"))->property("text").toString().contains(QStringLiteral(" 1 of ")));
    CHECK_FALSE(app.shown(QStringLiteral("returnBanner")));
    // and what was just made is among the picks the panel was opened with
    bool listed = false;
    for (const QVariant& row : vm->progression()->pendingChoices())
        if (row.toMap().value("id").toString() == choiceId)
            for (const QVariant& o : row.toMap().value("options").toList())
                listed = listed || o.toMap().value("label").toString() == QStringLiteral("Sheet Zap");
    CHECK(listed);
}

TEST_CASE("the Builder's trip to Homebrew still comes back to the Builder", "[app][builder][homebrew-trip]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* builder = app.findAny(QStringLiteral("builderPage"));
    REQUIRE(builder != nullptr);
    QMetaObject::invokeMethod(builder, "requestHomebrewCreate", Q_ARG(QString, QStringLiteral("race")), Q_ARG(QVariant, QVariant()));
    pump(500);
    QQuickItem* banner = app.wait(QStringLiteral("returnBanner"));
    CHECK(banner->property("text").toString().contains(QStringLiteral("the character builder")));
    app.clickText(QStringLiteral("Discard"));
    waitFor([&] { return builder->isVisible(); });
    CHECK(builder->isVisible());
    CHECK_FALSE(app.shown(QStringLiteral("returnBanner")));
}

// ── UX-CORRECT-001 in the real window: damage and healing are entered in the dialog, and the sheet's Undo and Redo take them back ──

TEST_CASE("damage and healing entered by mistake are undone and redone with the buttons on the sheet", "[app][sheet][correction][req-UX-CORRECT-001]") {
    QTemporaryDir dir;
    App app(madeFighter(dir));
    CharacterViewModel* vm = viewModelOf(app);
    const int full = vm->hp();
    auto enter = [&](const char* button, const QString& amount) {
        app.click(QStringLiteral("actHp"));
        pump(300);
        app.type(QStringLiteral("hpAmount"), amount);
        app.click(QString::fromLatin1(button));
        pump(300);
    };
    CHECK_FALSE(app.wait(QStringLiteral("actUndo"))->isEnabled());   // nothing has been done yet

    enter("hpDamage", QStringLiteral("7"));
    CHECK(vm->hp() == full - 7);
    CHECK(app.find(QStringLiteral("actUndo"))->isEnabled());
    app.click(QStringLiteral("actUndo"));
    pump(300);
    CHECK(vm->hp() == full);                                          // taken back
    app.click(QStringLiteral("actRedo"));
    pump(300);
    CHECK(vm->hp() == full - 7);                                      // and made again

    enter("hpHeal", QStringLiteral("5"));
    CHECK(vm->hp() == full - 2);
    app.click(QStringLiteral("actUndo"));
    pump(300);
    CHECK(vm->hp() == full - 7);                                      // the healing given by mistake is taken back, the damage stays
    app.click(QStringLiteral("actUndo"));
    pump(300);
    CHECK(vm->hp() == full);
    CHECK_FALSE(app.find(QStringLiteral("actUndo"))->isEnabled());    // all the way back: there is nothing left to undo
}

// Decision 10 of 2026-11-25 (as the phone does it): the forms past the Druid's limits wait behind one row; picked, the dialog says why and its
// button reads Overrule; going ahead takes the form.
TEST_CASE("the forms past a Druid's limits are shown on asking, and one is taken with Overrule", "[app][overrule][dnd5e][wildshape]") {
    QTemporaryDir dir;
    App app(madeDruid(dir));
    CharacterViewModel* vm = viewModelOf(app);
    QVariantMap past;
    for (const QVariant& row : vm->play()->actionCards()) {
        if (row.toMap().value("featureId").toString() != QStringLiteral("wild_shape")) continue;
        for (const QVariant& o : row.toMap().value("options").toList())
            if (past.isEmpty() && !o.toMap().value("overruleReason").toString().isEmpty()) past = o.toMap();
    }
    REQUIRE_FALSE(past.isEmpty());
    const QString pastId = past.value("id").toString();

    app.click(app.wait(QStringLiteral("cardAct_wild_shape")));
    pump(400);
    CHECK_FALSE(app.shown(QStringLiteral("useOption_") + pastId));   // not offered until asked for
    QQuickItem* show = app.wait(QStringLiteral("showPastLimits"));
    CHECK(show->property("text").toString().startsWith(QStringLiteral("Show ")));
    CHECK(show->property("text").toString().endsWith(QStringLiteral(" past your limits (Overrule)")));
    app.click(show);
    pump(300);
    app.click(app.wait(QStringLiteral("useOption_") + pastId));
    pump(300);
    CHECK(app.wait(QStringLiteral("useOverruleReason"))->property("text").toString() == past.value("overruleReason").toString());
    QQuickItem* go = app.wait(QStringLiteral("useGo"));
    CHECK(go->property("text").toString() == QStringLiteral("Overrule"));
    app.click(go);
    waitFor([&] { return vm->play()->wildShape().value("active").toBool(); });
    CHECK(vm->play()->wildShape().value("active").toBool());
    CHECK(past.value("label").toString().startsWith(vm->play()->wildShape().value("formName").toString()));
    CHECK(vm->message().contains(QStringLiteral("Overruled")));
    // the history says which form and that it was overruled, in the phone's words
    CHECK(vm->timeline().first().toMap().value("label").toString() ==
          QStringLiteral("Used Wild Shape: ") + past.value("label").toString() + QStringLiteral(" (overruled)"));
}

// Decision 1, widened (2026-11-25): beside Overrule, the sheet offers to raise the cap; it asks first, with the warning, then takes the improvement.
TEST_CASE("an improvement refused at the cap offers Raise the cap, which asks first and then takes it", "[app][overrule][dnd5e][caps]") {
    QTemporaryDir dir;
    App app(madeFighter(dir));
    CharacterViewModel* vm = viewModelOf(app);
    const int str = vm->abilities().at(0).toMap().value("score").toInt();
    const QVariantMap saved =
        vm->rules()->saveRuleProfile(QString(), QVariantMap{{"name", "Low cap"}, {"baseRulesetId", "dnd5e-2014"}, {"maxAbilityScore", str}});
    REQUIRE(saved.value("ok").toBool());
    vm->rules()->selectRuleProfile(saved.value("id").toString());
    vm->progression()->levelUp(QStringLiteral("fighter"), 0);   // fourth level: an improvement
    QString asi;
    for (const QVariant& c : vm->progression()->pendingChoices())
        if (c.toMap().value("kind").toString() == QStringLiteral("asi") || c.toMap().value("id").toString().contains(QStringLiteral("asi")))
            asi = c.toMap().value("id").toString();
    REQUIRE_FALSE(asi.isEmpty());
    vm->progression()->takeAsi(asi, {QStringLiteral("str"), QStringLiteral("str")});
    pump(300);

    QQuickItem* raise = app.wait(QStringLiteral("raiseCap"));
    CHECK(raise->property("text").toString() == QStringLiteral("Raise the cap to %1").arg(str + 2));
    CHECK(app.shown(QStringLiteral("overruleLast")));   // Overrule stays offered beside it
    app.click(raise);
    pump(300);
    CHECK(vm->abilities().at(0).toMap().value("score").toInt() == str);   // asked, not done
    CHECK(app.wait(QStringLiteral("raiseCapWarning"))->property("text").toString() == vm->overrulable().value("raiseCap").toMap().value("warning").toString());
    app.click(app.wait(QStringLiteral("raiseCapConfirm")));
    waitFor([&] { return vm->abilities().at(0).toMap().value("score").toInt() == str + 2; });
    CHECK(vm->abilities().at(0).toMap().value("score").toInt() == str + 2);
    CHECK_FALSE(app.shown(QStringLiteral("raiseCap")));
}
