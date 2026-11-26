// CRE-01 in the real window: the starting level is chosen on the first step, where it is easy to find, as well as in the Class step.
#include "ui/tests/AppHarness.h"

#include "ui/CharacterViewModel.h"

#include <catch2/catch_test_macros.hpp>

#include <QColor>
#include <QJsonDocument>
#include <QMap>
#include <QMetaObject>

using namespace apptest;

TEST_CASE("the starting level can be set on the first step", "[app][builder][cre-01]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* page = app.wait("builderPage");
    page->setProperty("stepId", "basics");
    pump(250);
    QQuickItem* shown = app.wait(QStringLiteral("basicsLevel"));
    CHECK(shown->property("text").toString() == QStringLiteral("1"));

    app.click(QStringLiteral("basicsLevelPlus"));
    app.click(QStringLiteral("basicsLevelPlus"));
    CHECK(page->property("level").toInt() == 3);
    CHECK(app.find(QStringLiteral("basicsLevel"))->property("text").toString() == QStringLiteral("3"));

    app.click(QStringLiteral("basicsLevelMinus"));
    CHECK(page->property("level").toInt() == 2);

    // never below the first level or above the twentieth
    app.click(QStringLiteral("basicsLevelMinus"));
    app.click(QStringLiteral("basicsLevelMinus"));
    CHECK(page->property("level").toInt() == 1);
    page->setProperty("level", 20);
    pump(150);
    app.click(QStringLiteral("basicsLevelPlus"));
    CHECK(page->property("level").toInt() == 20);
}

TEST_CASE("the level set on the first step is the one the Class step shows", "[app][builder][cre-01]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* page = app.wait("builderPage");
    page->setProperty("stepId", "basics");
    pump(250);
    app.click(QStringLiteral("basicsLevelPlus"));
    app.click(QStringLiteral("basicsLevelPlus"));
    app.click(QStringLiteral("basicsLevelPlus"));
    page->setProperty("stepId", "class");
    pump(250);
    CHECK(app.text(QStringLiteral("classLevel")) == QStringLiteral("4"));
    // and the other way round
    app.click(QStringLiteral("classLevelPlus"));
    page->setProperty("stepId", "basics");
    pump(250);
    CHECK(app.text(QStringLiteral("basicsLevel")) == QStringLiteral("5"));
}

// ── the levels step, a second class, and rolled hit points ────────────────────────────────────────────────────────────────

namespace {

QStringList stepIdsOf(QQuickItem* builder) {
    QStringList out;
    for (const QVariant& s : builder->property("steps").toList()) out << s.toMap().value("id").toString();
    return out;
}

CharacterViewModel* characterOf(QQuickItem* builder) {
    auto* vm = qobject_cast<CharacterViewModel*>(builder->property("character").value<QObject*>());
    REQUIRE(vm != nullptr);
    return vm;
}

void ready(QQuickItem* page, const char* classId, int level) {
    page->setProperty("raceId", "human");
    page->setProperty("backgroundId", "acolyte");
    REQUIRE(QMetaObject::invokeMethod(page, "pickClass", Q_ARG(QVariant, QString::fromLatin1(classId))));
    page->setProperty("level", level);
    page->setProperty("charName", "Levels");
    pump(250);
}

int planTotal(QQuickItem* page) {
    int total = 0;
    for (const QVariant& row : page->property("levelPlan").toList()) total += row.toMap().value("hitPoints").toInt();
    return total;
}

void chooseRollingTable(App& app, QQuickItem* page, const QString& name) {
    CharacterViewModel* vm = characterOf(page);
    QVariantMap draft;
    draft.insert("name", name);
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("hpMode", "rolled");
    REQUIRE(vm->saveRuleProfile(QString(), draft).value("ok").toBool());
    page->setProperty("stepId", "species");
    pump(100);
    page->setProperty("stepId", "basics");
    pump(250);
    app.clickIn(QStringLiteral("ruleProfileChips"), name);
}

} // namespace

TEST_CASE("a levels step lists what each level gave, once the character has more than the first", "[app][builder][cre-01]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* page = app.wait("builderPage");
    ready(page, "fighter", 1);
    CHECK_FALSE(stepIdsOf(page).contains(QStringLiteral("levels")));

    page->setProperty("level", 3);
    pump(250);
    const QStringList ids = stepIdsOf(page);
    const int at = ids.indexOf(QStringLiteral("levels"));
    REQUIRE(at >= 0);
    CHECK(at > ids.indexOf(QStringLiteral("class")));
    CHECK(at < ids.indexOf(QStringLiteral("background")));

    page->setProperty("stepId", "levels");
    pump(300);
    REQUIRE(page->property("levelPlan").toList().size() == 3);
    for (int n = 1; n <= 3; ++n) CHECK(app.find(QStringLiteral("levelRow_%1").arg(n)) != nullptr);
    CHECK(app.find(QStringLiteral("levelRow_4")) == nullptr);
    // the first level's hit points are the whole die: more than a later level's
    const QVariantList plan = page->property("levelPlan").toList();
    CHECK(plan[0].toMap().value("hitPoints").toInt() > plan[1].toMap().value("hitPoints").toInt());

    // what is told is what the character has
    const int told = planTotal(page);
    REQUIRE(QMetaObject::invokeMethod(page, "create"));
    pump(300);
    CHECK(characterOf(page)->maxHp() == told);
}

TEST_CASE("a second class is added in the Class step, with its levels, and the character is made with both", "[app][builder][cre-01]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* page = app.wait("builderPage");
    ready(page, "fighter", 3);
    page->setProperty("stepId", "class");
    pump(300);
    CHECK(page->property("extraClasses").toList().isEmpty());

    app.clickIn(QStringLiteral("addClassChips"), QStringLiteral("Wizard"));
    REQUIRE(page->property("extraClasses").toList().size() == 1);
    CHECK(page->property("totalLevels").toInt() == 4);
    // the class just added is no longer offered
    CHECK(app.findText(QStringLiteral("Wizard"), app.find(QStringLiteral("addClassChips"))) == nullptr);

    app.click(QStringLiteral("extraClassPlus_wizard"));
    CHECK(page->property("totalLevels").toInt() == 5);
    app.click(QStringLiteral("extraClassMinus_wizard"));
    app.click(QStringLiteral("extraClassMinus_wizard"));   // never below one level: take the class away instead
    CHECK(page->property("totalLevels").toInt() == 4);

    page->setProperty("stepId", "levels");
    pump(300);
    CHECK(page->property("levelPlan").toList().size() == 4);

    const int told = planTotal(page);
    REQUIRE(QMetaObject::invokeMethod(page, "create"));
    pump(300);
    CharacterViewModel* vm = characterOf(page);
    CHECK(vm->levelTargets().size() == 2);
    CHECK(vm->maxHp() == told);
}

TEST_CASE("a class added by mistake is taken away again", "[app][builder][cre-01]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* page = app.wait("builderPage");
    ready(page, "fighter", 3);
    page->setProperty("stepId", "class");
    pump(300);
    app.clickIn(QStringLiteral("addClassChips"), QStringLiteral("Wizard"));
    REQUIRE(page->property("extraClasses").toList().size() == 1);
    app.click(QStringLiteral("extraClassRemove_wizard"));
    CHECK(page->property("extraClasses").toList().isEmpty());
    CHECK(page->property("totalLevels").toInt() == 3);
    // and it can be offered again
    CHECK(app.findText(QStringLiteral("Wizard"), app.find(QStringLiteral("addClassChips"))) != nullptr);
}

TEST_CASE("the levels cannot go past twenty, with a second class", "[app][builder][cre-01]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* page = app.wait("builderPage");
    ready(page, "fighter", 19);
    page->setProperty("stepId", "class");
    pump(300);
    app.clickIn(QStringLiteral("addClassChips"), QStringLiteral("Wizard"));
    CHECK(page->property("totalLevels").toInt() == 20);
    app.click(QStringLiteral("extraClassPlus_wizard"));
    CHECK(page->property("totalLevels").toInt() == 20);   // the twentieth is the last
    // and the first class cannot be raised over it either
    app.click(QStringLiteral("classLevelPlus"));
    CHECK(page->property("totalLevels").toInt() == 20);
    CHECK(page->property("level").toInt() == 19);
    // no room for a third class: the chips are gone, and asking for one anyway is refused
    CHECK_FALSE(app.shown(QStringLiteral("addClassChips")));
    REQUIRE(QMetaObject::invokeMethod(page, "addExtraClass", Q_ARG(QVariant, QStringLiteral("rogue"))));
    CHECK(page->property("extraClasses").toList().size() == 1);
    CHECK(page->property("totalLevels").toInt() == 20);
}

TEST_CASE("a table that rolls its hit points asks for each level's roll, and the character has them", "[app][builder][cre-01]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* page = app.wait("builderPage");
    chooseRollingTable(app, page, QStringLiteral("CRE01 Dice hit points"));
    CHECK(page->property("rollsHitPoints").toBool());
    ready(page, "fighter", 3);

    page->setProperty("stepId", "levels");
    pump(300);
    // the first level is the whole die and has no roll; each level after has one to give
    CHECK(app.find(QStringLiteral("hpRoll_1")) == nullptr);
    CHECK(app.find(QStringLiteral("hpRoll_2")) != nullptr);
    CHECK(app.find(QStringLiteral("hpRoll_3")) != nullptr);
    QVariant complete;
    QMetaObject::invokeMethod(page, "completeOf", Q_RETURN_ARG(QVariant, complete), Q_ARG(QVariant, QStringLiteral("levels")));
    CHECK_FALSE(complete.toBool());

    // rolled for the person
    app.click(QStringLiteral("rollAllHitPoints"));
    const QVariantList rolls = page->property("hpRolls").toList();
    REQUIRE(rolls.size() == 2);
    for (const QVariant& r : rolls) {
        CHECK(r.toInt() >= 1);
        CHECK(r.toInt() <= 10);   // a d10
    }
    // or given: a roll typed in replaces one
    REQUIRE(QMetaObject::invokeMethod(page, "setHpRoll", Q_ARG(QVariant, 2), Q_ARG(QVariant, 9)));
    REQUIRE(QMetaObject::invokeMethod(page, "setHpRoll", Q_ARG(QVariant, 3), Q_ARG(QVariant, 4)));
    CHECK(page->property("hpRolls").toList()[0].toInt() == 9);
    CHECK(page->property("hpRolls").toList()[1].toInt() == 4);
    // one that is not on the die is not taken
    REQUIRE(QMetaObject::invokeMethod(page, "setHpRoll", Q_ARG(QVariant, 3), Q_ARG(QVariant, 11)));
    CHECK(page->property("hpRolls").toList()[1].toInt() == 4);
    QMetaObject::invokeMethod(page, "completeOf", Q_RETURN_ARG(QVariant, complete), Q_ARG(QVariant, QStringLiteral("levels")));
    CHECK(complete.toBool());

    // told with the rolls: the level that rolled 9 gave more than the one that rolled 4
    const QVariantList plan = page->property("levelPlan").toList();
    REQUIRE(plan.size() == 3);
    CHECK(plan[1].toMap().value("hitPoints").toInt() > plan[2].toMap().value("hitPoints").toInt());

    const int told = planTotal(page);
    REQUIRE(QMetaObject::invokeMethod(page, "create"));
    pump(300);
    CHECK(characterOf(page)->maxHp() == told);
}

TEST_CASE("changing the levels starts the rolls again, since they were for other levels", "[app][builder][cre-01]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* page = app.wait("builderPage");
    chooseRollingTable(app, page, QStringLiteral("CRE01 Dice hit points B"));
    ready(page, "fighter", 3);
    page->setProperty("stepId", "levels");
    pump(250);
    app.click(QStringLiteral("rollAllHitPoints"));
    REQUIRE(page->property("hpRolls").toList().size() == 2);
    page->setProperty("level", 4);
    pump(250);
    CHECK(page->property("hpRolls").toList().isEmpty());
}

TEST_CASE("a table that does not roll shows no roll fields", "[app][builder][cre-01]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* page = app.wait("builderPage");
    ready(page, "fighter", 3);
    page->setProperty("stepId", "levels");
    pump(300);
    CHECK_FALSE(page->property("rollsHitPoints").toBool());
    CHECK(app.find(QStringLiteral("hpRoll_2")) == nullptr);
    CHECK(app.find(QStringLiteral("rollAllHitPoints")) == nullptr);
}

TEST_CASE("a second class is offered its subclass once its levels unlock one, and the choice is made with the character", "[app][builder][cre-01]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* page = app.wait("builderPage");
    ready(page, "fighter", 3);
    page->setProperty("stepId", "class");
    pump(300);
    app.clickIn(QStringLiteral("addClassChips"), QStringLiteral("Wizard"));
    REQUIRE(page->property("extraClasses").toList().size() == 1);
    // a wizard chooses its school at the second level, so one level offers nothing yet
    CHECK_FALSE(app.shown(QStringLiteral("extraSubclass_wizard")));
    app.click(QStringLiteral("extraClassPlus_wizard"));
    pump(200);
    QQuickItem* chips = app.wait(QStringLiteral("extraSubclass_wizard"));

    CharacterViewModel* vm = characterOf(page);
    const QVariantList schools = vm->subclassesFor(QStringLiteral("wizard"));
    REQUIRE_FALSE(schools.isEmpty());
    const QString schoolId = schools[0].toMap().value("id").toString();
    const QString schoolName = schools[0].toMap().value("name").toString();
    app.clickIn(QStringLiteral("extraSubclass_wizard"), schoolName);
    CHECK(page->property("extraClasses").toList()[0].toMap().value("subclassId").toString() == schoolId);
    Q_UNUSED(chips);

    // taking the level away takes the school with it: it would not be a legal character
    app.click(QStringLiteral("extraClassMinus_wizard"));
    pump(200);
    CHECK(page->property("extraClasses").toList()[0].toMap().value("subclassId").toString().isEmpty());
    app.click(QStringLiteral("extraClassPlus_wizard"));
    pump(200);
    app.clickIn(QStringLiteral("extraSubclass_wizard"), schoolName);
    CHECK(page->property("extraClasses").toList()[0].toMap().value("subclassId").toString() == schoolId);

    REQUIRE(QMetaObject::invokeMethod(page, "create"));
    pump(300);
    // the school is taken: the only subclass still waiting is the fighter's, which this test left to choose later
    int waiting = 0;
    for (const QVariant& row : characterOf(page)->pendingChoices())
        if (row.toMap().value("kind").toString() == QStringLiteral("subclass")) ++waiting;
    CHECK(waiting == 1);
}

TEST_CASE("a table without multiclassing is not offered additional classes in the Builder", "[app][builder][cre-01][multiclass]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* page = app.wait("builderPage");
    ready(page, "fighter", 3);
    CharacterViewModel* vm = characterOf(page);
    QVariantMap draft;
    draft.insert("name", "Single class table");
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("hpMode", "fixed");
    draft.insert("allowMulticlass", false);
    REQUIRE(vm->saveRuleProfile(QString(), draft).value("ok").toBool());
    page->setProperty("stepId", "species");
    pump(100);
    page->setProperty("stepId", "basics");
    pump(250);
    app.clickIn(QStringLiteral("ruleProfileChips"), QStringLiteral("Single class table"));
    pump(200);
    page->setProperty("stepId", "class");
    pump(300);
    CHECK_FALSE(app.shown(QStringLiteral("addClassChips")));
    CHECK(page->property("extraClasses").toList().isEmpty());
}

TEST_CASE("the Builder says what a second class needs that the scores do not give, and still makes the character", "[app][builder][cre-01][prerequisites]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* page = app.wait("builderPage");
    ready(page, "fighter", 3);
    page->setProperty("stepId", "class");
    pump(300);
    CHECK_FALSE(app.shown(QStringLiteral("multiclassNeeds")));
    app.clickIn(QStringLiteral("addClassChips"), QStringLiteral("Sorcerer"));   // Charisma is the lowest of the standard array's scores
    pump(300);
    QQuickItem* note = app.wait(QStringLiteral("multiclassNeeds"));
    CHECK(note->property("text").toString().contains(QStringLiteral("Charisma 13")));
    // told, not stopped: the character is made
    REQUIRE(QMetaObject::invokeMethod(page, "create"));
    pump(300);
    CHECK(characterOf(page)->levelTargets().size() == 2);
}

// ── the detail of a class and of a species, as the window shows it ───────────────────────────────────────────────────────────

namespace {

QObject* openDetail(App& app, const char* kind, const char* id, const char* layer) {
    QQuickItem* page = app.wait("builderPage");
    QObject* dialog = page->findChild<QObject*>(QStringLiteral("creationDetailDialog"));
    REQUIRE(dialog != nullptr);
    QMetaObject::invokeMethod(dialog, "openFor", Q_ARG(QVariant, QString::fromLatin1(kind)), Q_ARG(QVariant, QString::fromLatin1(id)),
                              Q_ARG(QVariant, QColor(QStringLiteral("#6fa8e8"))), Q_ARG(QVariant, false));
    dialog->setProperty("layer", QString::fromLatin1(layer));
    pump(300);
    return dialog;
}

// every showing item with this objectName under the window, in the order they are found
std::vector<QQuickItem*> allNamed(App& app, const QString& name) {
    std::vector<QQuickItem*> out;
    std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
        if (item->objectName() == name && item->isVisible()) out.push_back(item);
        for (QQuickItem* child : item->childItems()) walk(child);
    };
    walk(app.window->contentItem());
    return out;
}

} // namespace

TEST_CASE("a class reads summary, then progression, then features, with its role and abilities in colours", "[app][builder][detail][req-CREATE-FLOW-001]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* dialog = openDetail(app, "class", "wizard", "summary");
    QStringList order;
    for (const auto& l : dialog->property("layers").toList()) order << l.toMap().value("id").toString();
    CHECK(order == QStringList({"summary", "progression", "features"}));

    // a spellcaster is blue, a controller purple, Intelligence blue, a d6 the colour of the smallest hit die, a complex class red
    QMap<QString, QString> pills;
    for (QQuickItem* pill : allNamed(app, QStringLiteral("metaPill")))
        pills.insert(pill->property("pillText").toString(), pill->property("pillColor").toString());
    CHECK(pills.value("Spellcaster") == "#6fa8e8");
    CHECK(pills.value("Control") == "#a08cf5");
    CHECK(pills.value("Intelligence") == "#6fa8e8");
    CHECK(pills.contains("d6"));
    CHECK(pills.value("Complex").toLower() == QColor(QStringLiteral("#e46c5f")).name());
    // and the proficiencies are there to read without opening anything
    CHECK(dialog->property("profsOpen").toBool());

    // a fighter is read the same way, with its own groups
    openDetail(app, "class", "fighter", "summary");
    QStringList fighter;
    for (QQuickItem* pill : allNamed(app, QStringLiteral("metaPill"))) fighter << pill->property("pillText").toString();
    CHECK(fighter.contains("Frontline"));
    CHECK(fighter.contains("Damage"));
    CHECK(fighter.contains("Strength"));
    CHECK_FALSE(fighter.contains("Spellcaster"));
}

TEST_CASE("the table of levels has a column for each spell level of a caster and none for a fighter", "[app][builder][detail][req-CREATE-FLOW-001]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* wizard = openDetail(app, "class", "wizard", "progression");
    CHECK(wizard->property("slotColumns").toInt() == 9);
    CHECK(app.shown(QStringLiteral("slotsCaption")));
    QObject* fighter = openDetail(app, "class", "fighter", "progression");
    CHECK(fighter->property("slotColumns").toInt() == 0);
    CHECK_FALSE(app.shown(QStringLiteral("slotsCaption")));
}

TEST_CASE("a feature wears chips for how it is used, so that it can be scanned without being opened", "[app][builder][detail][req-CREATE-FLOW-001]") {
    App app(QUrl(), QStringLiteral("builder"));
    openDetail(app, "class", "fighter", "features");
    // Second Wind is a bonus action that comes back on a short rest
    bool found = false;
    for (QQuickItem* chips : allNamed(app, QStringLiteral("featureTags"))) {
        QStringList words;
        for (QQuickItem* child : chips->childItems()) {
            for (QQuickItem* grand : child->childItems()) {
                if (grand->property("text").isValid() && !grand->property("text").toString().isEmpty()) words << grand->property("text").toString();
            }
        }
        if (words.contains("Bonus action") && words.contains("Short rest")) found = true;
    }
    CHECK(found);
}

TEST_CASE("what a pack wrote in a description, a fact or a name is shown as written and never read as markup",
          "[app][builder][detail][security][req-CREATE-FLOW-001]") {
    App app(QUrl(), QStringLiteral("builder"));
    // a species with facts and a description, a class with facts, a species with subraces: every text that comes from a pack is plain text
    for (const char* layer : {"summary", "features", "subraces"}) {
        openDetail(app, "species", "dwarf_2024", layer);
        openDetail(app, "species", "elf", layer);
    }
    openDetail(app, "species", "dwarf_2024", "summary");
    int plain = 0;
    for (QQuickItem* item : allNamed(app, QStringLiteral("detailPlain"))) {
        CHECK(item->property("textFormat").toInt() == 0);   // Text.PlainText
        ++plain;
    }
    CHECK(plain >= 3);   // the description and its facts were found, or the check above would pass for nothing
    openDetail(app, "class", "wizard", "summary");
    for (QQuickItem* item : allNamed(app, QStringLiteral("detailPlain"))) CHECK(item->property("textFormat").toInt() == 0);
    openDetail(app, "class", "fighter", "features");
    for (QQuickItem* item : allNamed(app, QStringLiteral("detailPlain"))) CHECK(item->property("textFormat").toInt() == 0);
}

// ── phone-parity plan, Task 4: a homebrew ruleset is made from the Builder's first step ─────────────────────────────────────

TEST_CASE("a homebrew ruleset is created from the Builder's first step and is chosen for the character", "[app][builder][rules]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* page = app.wait("builderPage");
    page->setProperty("stepId", "basics");
    pump(250);
    app.click(QStringLiteral("createRuleset"));   // there with no house rules kept yet
    pump(300);

    // a ruleset with no name is not saved, and the character's rules stay as they were
    app.click(QStringLiteral("ruleProfileSave"));
    pump(200);
    CHECK(page->property("ruleProfileId").toString().isEmpty());

    app.type(QStringLiteral("ruleProfileName"), QStringLiteral("Our table"));
    app.click(QStringLiteral("ruleProfileSave"));
    pump(300);
    CHECK_FALSE(page->property("ruleProfileId").toString().isEmpty());   // chosen for the character
    QQuickItem* chips = app.wait(QStringLiteral("ruleProfileChips"));
    CHECK(app.findText(QStringLiteral("Our table"), chips) != nullptr);   // and listed with the house rules
}

TEST_CASE("a homebrew ruleset made in the Builder is based on the rules the character is being built under", "[app][builder][rules]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* page = app.wait("builderPage");
    page->setProperty("rulesetId", "dnd5e-2024");
    page->setProperty("stepId", "basics");
    pump(250);
    app.click(QStringLiteral("createRuleset"));
    pump(300);
    app.type(QStringLiteral("ruleProfileName"), QStringLiteral("Our 2024 table"));
    app.click(QStringLiteral("ruleProfileSave"));
    pump(300);
    QString base;
    for (const auto& p : characterOf(page)->ruleProfiles()) {
        if (p.toMap().value("name").toString() == QStringLiteral("Our 2024 table")) base = p.toMap().value("baseRulesetId").toString();
    }
    CHECK(base == QStringLiteral("dnd5e-2024"));
}

// found 2026-11-14: picking a subrace showed only its name; what it gives was a tab away in the species details
TEST_CASE("the picked subrace shows what it gives under the subrace choice", "[app][builder][subrace]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* page = app.wait("builderPage");
    page->setProperty("stepId", "species");
    pump(250);
    REQUIRE(QMetaObject::invokeMethod(page, "pickRace", Q_ARG(QVariant, QStringLiteral("elf"))));
    pump(250);
    CHECK(app.find(QStringLiteral("subraceDetail")) == nullptr);   // none picked yet

    page->setProperty("subraceId", "high_elf");
    pump(250);
    QQuickItem* detail = app.wait("subraceDetail");
    for (const char* trait : {"Cantrip", "Elf Weapon Training", "Extra Language"}) CHECK(app.findText(QString::fromLatin1(trait), detail) != nullptr);
    CHECK(app.findText(QStringLiteral("+1 INT"), detail) != nullptr);
}

// found 2026-11-14: the table's house rules were small pills with a name only; each is now a card that says what the set changes
TEST_CASE("each saved set of house rules is a card that says what it changes", "[app][builder][houserules]") {
    App app(QUrl(), QStringLiteral("builder"));
    QQuickItem* page = app.wait("builderPage");
    CharacterViewModel* vm = characterOf(page);
    QVariantMap draft;
    draft.insert("name", "Epic Table");
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("hpMode", "rolled");
    draft.insert("maxAbilityScore", 30);
    REQUIRE(vm->saveRuleProfile(QString(), draft).value("ok").toBool());
    page->setProperty("stepId", "species");
    pump(100);
    page->setProperty("stepId", "basics");
    pump(250);

    QQuickItem* sets = app.wait("ruleProfileChips");
    CHECK(app.findText(QStringLiteral("As written"), sets) != nullptr);
    CHECK(app.findText(QStringLiteral("Epic Table"), sets) != nullptr);
    CHECK(app.findText(QStringLiteral("Ability scores up to 30 \u00b7 Hit points rolled"), sets) != nullptr);
    app.clickIn(QStringLiteral("ruleProfileChips"), QStringLiteral("Epic Table"));
    CHECK(page->property("ruleProfileId").toString().length() > 0);
}
