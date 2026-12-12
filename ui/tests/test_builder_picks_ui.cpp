// The Builder's picks, as a first-time player meets them: a caster made at a higher level is asked for its spells once, not once for each level,
// and a pick is taken without hunting for a Confirm button.
#include "ui/tests/AppHarness.h"

#include "ui/CharacterViewModel.h"

#include <catch2/catch_test_macros.hpp>

#include <QMetaObject>

using namespace apptest;

namespace {

CharacterViewModel* characterOf(QObject* flow) {
    auto* vm = qobject_cast<CharacterViewModel*>(flow->property("character").value<QObject*>());
    REQUIRE(vm != nullptr);
    return vm;
}

void ready(QObject* flow, const char* classId, int level) {
    flow->setProperty("raceId", "human");
    flow->setProperty("backgroundId", "acolyte");
    REQUIRE(QMetaObject::invokeMethod(flow, "pickClass", Q_ARG(QVariant, QString::fromLatin1(classId))));
    flow->setProperty("level", level);
    flow->setProperty("charName", "Picks");
    pump(250);
}

QVariantList rowsOf(QObject* flow) { return flow->property("rows").toList(); }

// the step's row whose question has these words in it
QVariantMap rowWith(QObject* flow, const QString& words) {
    for (const QVariant& r : rowsOf(flow)) {
        if (r.toMap().value("prompt").toString().contains(words)) return r.toMap();
    }
    FAIL("no row asks about " << words.toStdString());
    return {};
}

void openRow(App& app, const QString& id) {
    app.click(QStringLiteral("choiceOpen_") + id);
    pump(250);
}

} // namespace

TEST_CASE("the background step lists the backgrounds and a click on one picks it", "[app][builder][picks]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    REQUIRE(QMetaObject::invokeMethod(flow, "goTo", Q_ARG(QVariant, QStringLiteral("background"))));
    pump(300);
    flow->setProperty("backgroundId", QString());   // a fresh builder may already hold one
    app.clickIn(QStringLiteral("backgroundCards"), QStringLiteral("Acolyte"));
    CHECK(flow->property("backgroundId").toString() == QStringLiteral("acolyte"));
}

TEST_CASE("a starting weapon picked from a list is taken by the click, with no Confirm", "[app][builder][picks]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    ready(flow, "sorcerer", 1);
    REQUIRE(QMetaObject::invokeMethod(flow, "goTo", Q_ARG(QVariant, QStringLiteral("equipment"))));
    pump(400);
    const QString id = rowWith(flow, QStringLiteral("any simple weapon")).value("id").toString();
    openRow(app, id);
    // open, the row's own button says it closes the list: it is not where the pick is confirmed
    CHECK(app.find(QStringLiteral("choiceOpen_") + id)->property("text").toString() == QStringLiteral("Close"));

    app.clickIn(QStringLiteral("choiceOptions"), QStringLiteral("A simple weapon"));
    pump(150);
    app.clickIn(QStringLiteral("itemFilterList"), QStringLiteral("Club"));
    pump(300);
    const QVariantMap row = rowWith(flow, QStringLiteral("any simple weapon"));
    CHECK(row.value("resolved").toBool());
    CHECK(row.value("picked").toString().contains(QStringLiteral("Club"), Qt::CaseInsensitive));
}

TEST_CASE("a one-card equipment pick is taken by clicking the card, and Change takes it back", "[app][builder][picks]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    ready(flow, "sorcerer", 1);
    REQUIRE(QMetaObject::invokeMethod(flow, "goTo", Q_ARG(QVariant, QStringLiteral("equipment"))));
    pump(400);
    const QString id = rowWith(flow, QStringLiteral("component pouch")).value("id").toString();
    openRow(app, id);
    CHECK_FALSE(app.shown(QStringLiteral("choiceTopBar")));   // nothing to confirm: the card is the pick
    app.clickIn(QStringLiteral("choiceOptions"), QStringLiteral("Arcane Focus"));
    pump(300);
    CHECK(rowWith(flow, QStringLiteral("component pouch")).value("resolved").toBool());
    app.click(QStringLiteral("equipChange_") + id);
    pump(300);
    CHECK_FALSE(rowWith(flow, QStringLiteral("component pouch")).value("resolved").toBool());
}

TEST_CASE("a spell list's Confirm and count sit above the list, not under it", "[app][builder][picks]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    ready(flow, "sorcerer", 7);
    REQUIRE(QMetaObject::invokeMethod(flow, "goTo", Q_ARG(QVariant, QStringLiteral("spells"))));
    pump(400);
    openRow(app, rowWith(flow, QStringLiteral("Sorcerer spells")).value("id").toString());
    QQuickItem* confirm = app.wait(QStringLiteral("choiceConfirm"));
    QQuickItem* count = app.wait(QStringLiteral("choiceRemaining"));
    QQuickItem* list = app.wait(QStringLiteral("choiceOptions"));
    CHECK(confirm->isVisible());
    CHECK(count->property("text").toString().contains(QStringLiteral("0 of 8 picked")));
    CHECK(confirm->mapToScene(QPointF(0, 0)).y() < list->mapToScene(QPointF(0, 0)).y());
    CHECK(count->mapToScene(QPointF(0, 0)).y() < list->mapToScene(QPointF(0, 0)).y());
    CHECK_FALSE(confirm->property("enabled").toBool());   // nothing picked yet
}

TEST_CASE("the builder asks a sorcerer made at level 7 for its cantrips once and its spells once", "[app][builder][picks]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    ready(flow, "sorcerer", 7);
    REQUIRE(QMetaObject::invokeMethod(flow, "goTo", Q_ARG(QVariant, QStringLiteral("spells"))));
    pump(400);

    const QVariantList rows = rowsOf(flow);
    QStringList prompts;
    for (const QVariant& r : rows) prompts << r.toMap().value("prompt").toString();
    INFO(prompts.join(QStringLiteral(" / ")).toStdString());
    REQUIRE(rows.size() == 2);
    CHECK(prompts.contains(QStringLiteral("Choose 5 Sorcerer cantrips.")));
    CHECK(prompts.contains(QStringLiteral("Choose 8 Sorcerer spells.")));
    CharacterViewModel* vm = characterOf(flow);
    CHECK(vm->progression()->choiceProgress().value("spells").toMap().value("total").toInt() == 2);

    // the one row takes the eight spells in one pick, and every level's choice behind it is made
    QString spellsId;
    for (const QVariant& r : rows) {
        if (r.toMap().value("prompt").toString().contains(QStringLiteral("spells"))) spellsId = r.toMap().value("id").toString();
    }
    QStringList picks;
    for (const QVariant& o : vm->spells()->spellOptions(spellsId, QString())) {
        if (picks.size() < 8) picks << o.toMap().value("id").toString();
    }
    REQUIRE(picks.size() == 8);
    vm->progression()->resolvePending(spellsId, QStringLiteral("spell"), picks);
    pump(250);
    const QVariantMap spells = vm->progression()->choiceProgress().value("spells").toMap();
    CHECK(spells.value("done").toInt() == 1);
    bool shownMade = false;
    for (const QVariant& r : rowsOf(flow)) {
        const QVariantMap row = r.toMap();
        if (row.value("id").toString() != spellsId) continue;
        shownMade = row.value("resolved").toBool();
        CHECK(row.value("picked").toString().split(QStringLiteral(", ")).size() == 8);   // every level's picks, on the one row
    }
    CHECK(shownMade);
}

TEST_CASE("a list that asks for two weapons waits for the second before it is taken", "[app][builder][picks]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    ready(flow, "fighter", 1);
    REQUIRE(QMetaObject::invokeMethod(flow, "goTo", Q_ARG(QVariant, QStringLiteral("equipment"))));
    pump(400);
    const QString id = rowWith(flow, QStringLiteral("two martial weapons")).value("id").toString();
    openRow(app, id);
    app.click(app.wait(QStringLiteral("equipCard_two_martial")));
    pump(200);
    app.clickIn(QStringLiteral("itemFilterList"), QStringLiteral("Longsword"));
    pump(250);
    CHECK_FALSE(rowWith(flow, QStringLiteral("two martial weapons")).value("resolved").toBool());
    CHECK(app.shown(QStringLiteral("itemFilterList")));   // still picking
    CHECK_FALSE(app.shown(QStringLiteral("itemFilterConfirm")));   // in the Builder the last pick takes it: no Confirm to find
    app.clickIn(QStringLiteral("itemFilterList"), QStringLiteral("Warhammer"));
    pump(300);
    const QVariantMap row = rowWith(flow, QStringLiteral("two martial weapons"));
    CHECK(row.value("resolved").toBool());
}

// asked 2026-11-19: the spells step lists what was chosen, an extra spell says it was taken, and a spell taken is not offered again
TEST_CASE("the spells step lists the spells chosen, and a spell taken is not offered again", "[app][builder][picks][spells-chosen]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    ready(flow, "wizard", 1);
    REQUIRE(QMetaObject::invokeMethod(flow, "goTo", Q_ARG(QVariant, QStringLiteral("spells"))));
    pump(400);
    CharacterViewModel* vm = characterOf(flow);
    const QString cantripsId = rowWith(flow, QStringLiteral("cantrips")).value("id").toString();
    QStringList picks;
    for (const QVariant& o : vm->spells()->spellOptions(cantripsId, QString()))
        if (picks.size() < 3) picks << o.toMap().value("id").toString();
    REQUIRE(picks.size() == 3);
    vm->progression()->resolvePending(cantripsId, QStringLiteral("spell"), picks);
    pump(250);

    // listed on the step
    QQuickItem* chosen = app.wait(QStringLiteral("chosenSpells"));
    CHECK(chosen->isVisible());
    for (const QString& id : picks) CHECK(app.find(QStringLiteral("chosenSpell_") + id) != nullptr);

    // the picks of a choice stay pickable in that choice, and are taken for any other
    const QStringList takenElsewhere = vm->spells()->spellsTaken(QStringLiteral("not-this-one"));
    for (const QString& id : picks) CHECK(takenElsewhere.contains(id));
    for (const QString& id : vm->spells()->spellsTaken(cantripsId)) CHECK_FALSE(picks.contains(id));

    // an extra spell: said to be added, and gone from the search
    app.clickText(QStringLiteral("+ Add an extra spell"));
    pump(250);
    QQuickItem* results = app.wait(QStringLiteral("extraSpellResults"));
    const QVariantList before = results->property("model").toList();
    for (const QVariant& r : before) CHECK_FALSE(picks.contains(r.toMap().value("id").toString()));   // the cantrips taken are not offered
    REQUIRE_FALSE(before.isEmpty());
    QVariantMap first;   // a 1st-level spell, which a 1st-level wizard can take
    for (const QVariant& r : before)
        if (first.isEmpty() && r.toMap().value("level").toInt() == 1) first = r.toMap();
    REQUIRE_FALSE(first.isEmpty());
    app.clickIn(QStringLiteral("extraSpellResults"), first.value("name").toString());
    pump(250);
    INFO("refused: " << flow->property("extraSpellError").toString().toStdString());
    CHECK(app.shown(QStringLiteral("extraSpellAdded")));
    CHECK(app.text(QStringLiteral("extraSpellAdded")).contains(first.value("name").toString()));
    bool stillOffered = false;
    for (const QVariant& r : results->property("model").toList()) stillOffered = stillOffered || r.toMap().value("id") == first.value("id");
    CHECK_FALSE(stillOffered);
    CHECK(app.find(QStringLiteral("chosenSpell_") + first.value("id").toString()) != nullptr);
}
