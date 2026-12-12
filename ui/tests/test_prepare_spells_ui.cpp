// CRE-05 in the real window: a cleric's sheet says how many spells it has prepared against how many it may, and the Prepare dialog chooses them from the class
// list, up to that number, as one step that Undo takes back.
#include "ui/tests/UiSupport.h"
#include "ui/tests/AppHarness.h"

#include "ui/CharacterViewModel.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QMetaObject>
#include <QFile>
#include <QTemporaryDir>

using namespace apptest;
using namespace grimoire;

namespace {

QUrl madeCaster(QTemporaryDir& dir, const char* classId, int level, const char* name) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        catalog.addPack(OrderedJson::parse(readAll(QCoreApplication::applicationDirPath() + "/packs/" + pack).toStdString()));
    }
    CharacterSpec cs;
    cs.id = std::string("prep-") + name;
    cs.name = name;
    cs.classId = classId;
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.level = level;
    cs.stats = {{"str", 10}, {"dex", 12}, {"con", 14}, {"int", 13}, {"wis", 15}, {"cha", 11}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    const QString path = dir.path() + "/" + name + ".json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(made.character->serialize()));
    out.close();
    return QUrl::fromLocalFile(path);
}

} // namespace

TEST_CASE("a cleric's sheet tells how many spells it has prepared, and the dialog chooses them", "[app][spells][cre-05]") {
    QTemporaryDir dir;
    App app(madeCaster(dir, "cleric", 3, "Cleric"));
    CharacterViewModel* vm = viewModelOf(app);
    const int limit = vm->spells()->preparedSummary().value("limit").toInt();
    REQUIRE(limit >= 2);

    QQuickItem* line = app.wait(QStringLiteral("preparedLine"));
    CHECK(line->property("text").toString() == QStringLiteral("Prepared 0 of %1").arg(limit));

    app.click(QStringLiteral("prepareButton"));
    pump(300);
    QQuickItem* body = app.findAny(QStringLiteral("prepareDialogBody"));
    REQUIRE(body != nullptr);
    QQuickItem* count = app.findAny(QStringLiteral("prepareCount"));
    REQUIRE(count != nullptr);
    CHECK(count->property("text").toString() == QStringLiteral("0 of %1 chosen").arg(limit));

    for (const char* id : {"prepareRow_bless", "prepareRow_cure_wounds"}) {
        QQuickItem* row = app.findAny(QString::fromLatin1(id));
        REQUIRE(row != nullptr);
        app.click(row);
        pump(100);
    }
    CHECK(count->property("text").toString() == QStringLiteral("2 of %1 chosen").arg(limit));

    app.click(app.findAny(QStringLiteral("prepareSave")));
    pump(300);
    CHECK(vm->spells()->preparedSummary().value("prepared").toInt() == 2);
    CHECK(line->property("text").toString() == QStringLiteral("Prepared 2 of %1").arg(limit));

    // one step: Undo takes it back
    REQUIRE(vm->canUndo());
    vm->undo();
    pump(300);
    CHECK(vm->spells()->preparedSummary().value("prepared").toInt() == 0);
}

// the person's decision (2026-11-15): past the allowance the dialog asks "Prepare anyway?" instead of refusing, as the phone app does
TEST_CASE("the dialog asks before preparing more spells than the class may, and prepares them all when told to", "[app][spells][cre-05]") {
    QTemporaryDir dir;
    App app(madeCaster(dir, "cleric", 1, "Few"));
    CharacterViewModel* vm = viewModelOf(app);
    const int limit = vm->spells()->preparedSummary().value("limit").toInt();
    REQUIRE(limit >= 1);

    app.click(QStringLiteral("prepareButton"));
    pump(300);
    // choose one more than the number allowed
    const QVariantList rows = vm->spells()->preparableSpells(QStringLiteral("cleric"));
    REQUIRE(rows.size() > limit);
    for (int i = 0; i <= limit; ++i) {
        QQuickItem* row = app.findAny(QStringLiteral("prepareRow_") + rows[i].toMap().value("id").toString());
        REQUIRE(row != nullptr);
        app.click(row);
        pump(100);
    }
    app.click(app.wait(QStringLiteral("prepareSave")));
    REQUIRE(app.shown(QStringLiteral("prepareOverAsk")));
    CHECK(vm->spells()->preparedSummary().value("prepared").toInt() == 0);   // asked, nothing done yet
    app.click(app.wait(QStringLiteral("prepareOverBack")));
    CHECK_FALSE(app.shown(QStringLiteral("prepareOverAsk")));
    CHECK(vm->spells()->preparedSummary().value("prepared").toInt() == 0);

    app.click(app.wait(QStringLiteral("prepareSave")));
    app.click(app.wait(QStringLiteral("prepareAnyway")));
    pump(300);
    CHECK(vm->spells()->preparedSummary().value("prepared").toInt() == limit + 1);
}

TEST_CASE("a character who knows its spells is offered no Prepare button", "[app][spells][cre-05]") {
    QTemporaryDir dir;
    App app(madeCaster(dir, "bard", 1, "Bard"));
    viewModelOf(app);
    pump(300);
    CHECK_FALSE(app.shown(QStringLiteral("preparedLine")));
    QQuickItem* button = app.find(QStringLiteral("prepareButton"));
    CHECK((button == nullptr || !button->isVisible()));
}

TEST_CASE("the Builder's spells step explains known and prepared, and a cleric can prepare there", "[app][builder][spells][cre-05]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    flow->setProperty("raceId", "human");
    flow->setProperty("backgroundId", "acolyte");
    REQUIRE(QMetaObject::invokeMethod(flow, "pickClass", Q_ARG(QVariant, QStringLiteral("cleric"))));
    flow->setProperty("charName", "Cleric");
    pump(200);
    REQUIRE(QMetaObject::invokeMethod(flow, "goTo", Q_ARG(QVariant, QStringLiteral("spells"))));
    pump(300);
    QQuickItem* note = app.wait(QStringLiteral("spellsExplanation"));
    CHECK(note->property("text").toString().contains(QStringLiteral("prepare their spells")));
    app.click(QStringLiteral("builderPrepare"));
    pump(300);
    QQuickItem* count = app.findAny(QStringLiteral("prepareCount"));
    REQUIRE(count != nullptr);
    CHECK(count->property("text").toString().contains(QStringLiteral("0 of")));

    // a class that knows its spells is told that instead, and has no Prepare button
    App other(QUrl(), QStringLiteral("builder"));
    QObject* flow2 = builderFlow(other);
    flow2->setProperty("raceId", "human");
    flow2->setProperty("backgroundId", "acolyte");
    REQUIRE(QMetaObject::invokeMethod(flow2, "pickClass", Q_ARG(QVariant, QStringLiteral("bard"))));
    flow2->setProperty("charName", "Bard");
    pump(200);
    REQUIRE(QMetaObject::invokeMethod(flow2, "goTo", Q_ARG(QVariant, QStringLiteral("spells"))));
    pump(300);
    CHECK(other.wait(QStringLiteral("spellsExplanation"))->property("text").toString().contains(QStringLiteral("knows its spells")));
    CHECK_FALSE(other.shown(QStringLiteral("builderPrepare")));
}

TEST_CASE("the spell filters take one row until they are opened", "[app][spells][browse][d10]") {
    QTemporaryDir dir;
    App app(madeCaster(dir, "cleric", 3, "Compact"));
    viewModelOf(app);
    app.click(QStringLiteral("prepareButton"));
    pump(300);
    QQuickItem* bar = app.findAny(QStringLiteral("prepareFilters"));
    REQUIRE(bar != nullptr);
    QQuickItem* toggle = app.wait(QStringLiteral("spellFiltersToggle"));
    // closed: the search and the Filters button, nothing else; the bar is one line tall
    CHECK_FALSE(app.shown(QStringLiteral("spellFilterBody")));
    CHECK_FALSE(app.shown(QStringLiteral("spellLevelChips")));
    CHECK(bar->height() < 60);
    // opened: every way to narrow is there
    app.click(toggle);
    pump(200);
    CHECK(app.shown(QStringLiteral("spellFilterBody")));
    CHECK(app.shown(QStringLiteral("spellLevelChips")));
    CHECK(app.shown(QStringLiteral("spellConcentrationFilter")));
    // a filter that is on is counted on the button, closed or not
    app.clickIn(QStringLiteral("spellLevelChips"), QStringLiteral("2nd"));
    pump(200);
    app.click(toggle);
    pump(200);
    CHECK_FALSE(app.shown(QStringLiteral("spellFilterBody")));
    CHECK(toggle->property("text").toString().contains(QStringLiteral("(1)")));
    app.click(app.findAny(QStringLiteral("spellFilterClear")));
}

TEST_CASE("the Prepare dialog narrows its list and shows a spell in full", "[app][spells][browse][cre-05]") {
    QTemporaryDir dir;
    App app(madeCaster(dir, "cleric", 3, "Browse"));
    viewModelOf(app);
    app.click(QStringLiteral("prepareButton"));
    pump(300);
    QQuickItem* list = app.findAny(QStringLiteral("prepareList"));
    REQUIRE(list != nullptr);
    const int all = list->property("count").toInt();
    REQUIRE(all > 6);

    // a name narrows it
    QQuickItem* search = app.findAny(QStringLiteral("spellSearch"));
    REQUIRE(search != nullptr);
    search->setProperty("text", QStringLiteral("bless"));
    pump(300);
    CHECK(list->property("count").toInt() == 1);
    CHECK(app.findAny(QStringLiteral("prepareRow_bless")) != nullptr);

    // clearing it brings the rest back; a level narrows too
    app.click(app.findAny(QStringLiteral("spellFilterClear")));
    pump(300);
    CHECK(list->property("count").toInt() == all);
    app.openSpellFilters();
    app.clickIn(QStringLiteral("spellLevelChips"), QStringLiteral("2nd"));
    pump(300);
    const int second = list->property("count").toInt();
    CHECK(second > 0);
    CHECK(second < all);

    // a spell in full
    app.click(app.findAny(QStringLiteral("spellFilterClear")));
    pump(200);
    search->setProperty("text", QStringLiteral("bless"));
    pump(300);
    app.click(app.findAny(QStringLiteral("prepareDetails_bless")));
    pump(500);
    QQuickItem* name = app.findAny(QStringLiteral("spellDrawerName"));
    REQUIRE(name != nullptr);
    CHECK(name->property("text").toString() == QStringLiteral("Bless"));
    QQuickItem* description = app.findAny(QStringLiteral("spellDescription"));
    REQUIRE(description != nullptr);
    CHECK(description->property("text").toString().contains(QStringLiteral("bless up to three creatures")));
    // opening the drawer did not choose the spell
    CHECK(app.findAny(QStringLiteral("prepareCount"))->property("text").toString().startsWith(QStringLiteral("0 of")));
}

TEST_CASE("a class and a casting time narrow the Prepare dialog's list", "[app][spells][browse][cre-05]") {
    QTemporaryDir dir;
    App app(madeCaster(dir, "cleric", 5, "ByClass"));
    viewModelOf(app);
    app.click(QStringLiteral("prepareButton"));
    pump(300);
    QQuickItem* list = app.findAny(QStringLiteral("prepareList"));
    REQUIRE(list != nullptr);
    const int all = list->property("count").toInt();

    // the class list of a cleric has spells that other classes share; one class narrows it to its own
    app.openSpellFilters();
    REQUIRE(app.findAny(QStringLiteral("spellClassChips")) != nullptr);
    app.clickIn(QStringLiteral("spellClassChips"), QStringLiteral("Cleric"));
    pump(300);
    CHECK(list->property("count").toInt() == all);   // all of these are the cleric's already
    app.click(app.findAny(QStringLiteral("spellFilterClear")));
    pump(200);

    app.clickIn(QStringLiteral("spellTimeChips"), QStringLiteral("Bonus action"));
    pump(300);
    const int bonus = list->property("count").toInt();
    CHECK(bonus > 0);
    CHECK(bonus < all);
    app.clickIn(QStringLiteral("spellTimeChips"), QStringLiteral("Longer"));   // any one of the times chosen
    pump(300);
    CHECK(list->property("count").toInt() >= bonus);
}

TEST_CASE("the Replace dialog narrows what it finds and shows a spell in full, and a look replaces nothing", "[app][spells][browse][cre-05]") {
    QTemporaryDir dir;
    App app(madeCaster(dir, "wizard", 1, "Replacing"));
    CharacterViewModel* vm = viewModelOf(app);

    // the wizard's cantrips are chosen, so there is a spell to replace
    QString choiceId;
    QStringList picks;
    for (const QVariant& row : vm->progression()->pendingChoices()) {
        const QVariantMap c = row.toMap();
        if (c.value("kind").toString() != QStringLiteral("spell") || !c.value("id").toString().contains(QStringLiteral("cantrip"))) continue;
        choiceId = c.value("id").toString();
        for (const QVariant& o : c.value("options").toList()) {
            if (picks.size() < c.value("count").toInt()) picks << o.toMap().value("id").toString();
        }
    }
    REQUIRE_FALSE(choiceId.isEmpty());
    vm->progression()->resolvePending(choiceId, QStringLiteral("spell"), picks);
    pump(300);
    const QVariantList replaceable = vm->spells()->replaceableSpellChoices();
    REQUIRE_FALSE(replaceable.isEmpty());
    const QString first = replaceable[0].toMap().value("spellId").toString();

    app.click(QStringLiteral("replaceSpellButton"));
    pump(300);
    app.click(app.findAny(QStringLiteral("replaceChoice_") + first));
    pump(400);

    QQuickItem* results = app.findAny(QStringLiteral("replaceResults"));
    REQUIRE(results != nullptr);
    REQUIRE(app.findAny(QStringLiteral("replaceFilters")) != nullptr);
    const int all = results->property("count").toInt();
    REQUIRE(all > 50);

    // narrowed to one class, then by casting time
    app.openSpellFilters();
    app.clickIn(QStringLiteral("spellClassChips"), QStringLiteral("Wizard"));
    pump(300);
    const int wizards = results->property("count").toInt();
    CHECK(wizards > 0);
    CHECK(wizards < all);
    app.clickIn(QStringLiteral("spellTimeChips"), QStringLiteral("Reaction"));
    pump(300);
    CHECK(results->property("count").toInt() < wizards);
    CHECK(results->property("count").toInt() > 0);

    // a spell in full, without replacing anything
    app.click(app.findAny(QStringLiteral("spellFilterClear")));
    pump(200);
    app.findAny(QStringLiteral("replaceSearch"))->setProperty("text", QStringLiteral("light"));
    QMetaObject::invokeMethod(app.findAny(QStringLiteral("replaceSearch")), "textEdited");
    pump(400);
    QQuickItem* details = app.findAny(QStringLiteral("replaceDetails_light"));
    REQUIRE(details != nullptr);
    app.click(details);
    waitFor([&] { return app.findAny(QStringLiteral("spellDrawerName"))->property("text").toString() == QStringLiteral("Light"); });
    CHECK(app.findAny(QStringLiteral("spellDrawerName"))->property("text").toString() == QStringLiteral("Light"));
    CHECK(vm->spells()->replaceableSpellChoices() == replaceable);   // nothing was replaced by looking
}
