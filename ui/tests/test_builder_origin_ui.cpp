// What a species and a background ask while a character is made: an ancestry and the ability scores raised. Clicked as a person does, up to the character.
#include "ui/CharacterViewModel.h"
#include "ui/tests/AppHarness.h"

using namespace apptest;

namespace {

CharacterViewModel* characterOf(QObject* flow) {
    auto* vm = qobject_cast<CharacterViewModel*>(flow->property("character").value<QObject*>());
    REQUIRE(vm != nullptr);
    return vm;
}

int total(QObject* flow, const char* ability) { return flow->property("totalScores").toMap().value(QString::fromLatin1(ability)).toInt(); }

void begin(QObject* flow, const char* ruleset, const char* race, const char* classId, const char* background) {
    flow->setProperty("rulesetId", QString::fromLatin1(ruleset));
    pump(100);
    flow->setProperty("raceId", QString::fromLatin1(race));
    flow->setProperty("classId", QString::fromLatin1(classId));
    flow->setProperty("backgroundId", QString::fromLatin1(background));
    flow->setProperty("charName", "Mira");
    flow->setProperty("method", "manual");
    flow->setProperty("scores", QVariantMap{{"str", 8}, {"dex", 14}, {"con", 13}, {"int", 10}, {"wis", 12}, {"cha", 15}});
    pump(200);
}

}   // namespace

TEST_CASE("a dragonborn picks an ancestry before going on", "[app][builder][origin]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    begin(flow, "dnd5e-2014", "dragonborn", "fighter", "acolyte");
    CHECK_FALSE(flow->property("ready").toBool());
    flow->setProperty("stepId", "species");
    pump(200);
    app.clickIn(QStringLiteral("ancestryChips"), QStringLiteral("Black"));
    CHECK(flow->property("ready").toBool());
    CHECK(flow->property("stateJson").toString().contains(QStringLiteral("\"ancestryId\":\"black\"")));
}

TEST_CASE("a half-elf picks two abilities, and the character has them", "[app][builder][origin]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    begin(flow, "dnd5e-2014", "half_elf", "bard", "acolyte");
    CHECK_FALSE(flow->property("ready").toBool());   // the species still asks
    flow->setProperty("stepId", "species");
    pump(200);

    // going on is refused with the reason, and the step stays
    QMetaObject::invokeMethod(flow, "next");
    CHECK(flow->property("stepId").toString() == QStringLiteral("species"));
    CHECK(flow->property("error").toString().startsWith(QStringLiteral("Finish the choices of your race")));

    CHECK_FALSE(app.shown(QStringLiteral("ancestryChips")));   // its one trait is simply had
    QQuickItem* raise = app.wait(QStringLiteral("speciesRaise"));
    CHECK(app.findText(QStringLiteral("CHA"), raise) == nullptr);   // raised by the species already
    app.clickIn(QStringLiteral("speciesRaise"), QStringLiteral("DEX"));
    app.clickIn(QStringLiteral("speciesRaise"), QStringLiteral("WIS"));
    app.clickIn(QStringLiteral("speciesRaise"), QStringLiteral("CON"));   // one too many takes the place of the last
    CHECK(flow->property("error").toString().isEmpty());
    CHECK(flow->property("ready").toBool());
    CHECK(total(flow, "dex") == 15);
    CHECK(total(flow, "con") == 14);
    CHECK(total(flow, "wis") == 12);
    CHECK(total(flow, "cha") == 17);

    // the builder keeps them with its own state
    const QString state = flow->property("stateJson").toString();
    CHECK(state.contains(QStringLiteral("\"abilities\":[\"dex\",\"con\"]")));

    QMetaObject::invokeMethod(flow, "create");
    pump(300);
    CharacterViewModel* vm = characterOf(flow);
    QMap<QString, int> scores;
    for (const QVariant& a : vm->abilities()) scores[a.toMap().value("abbr").toString()] = a.toMap().value("score").toInt();
    CHECK(scores.value("DEX") == 15);
    CHECK(scores.value("CON") == 14);
    CHECK(scores.value("CHA") == 17);
}

TEST_CASE("a 2024 background raises two abilities or three, and another background asks anew", "[app][builder][origin]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    begin(flow, "dnd5e-2024", "human_2024", "fighter_2024", "soldier_2024");
    flow->setProperty("stepId", "background");
    pump(200);
    CHECK_FALSE(flow->property("ready").toBool());
    app.clickIn(QStringLiteral("backgroundRaise"), QStringLiteral("STR"));
    app.clickIn(QStringLiteral("backgroundRaise"), QStringLiteral("CON"));
    CHECK(flow->property("ready").toBool());
    CHECK(total(flow, "str") == 10);
    CHECK(total(flow, "con") == 14);

    app.clickIn(QStringLiteral("abilityWays"), QStringLiteral("+1 to three"));
    CHECK_FALSE(flow->property("ready").toBool());
    for (const char* a : {"STR", "DEX", "CON"}) app.clickIn(QStringLiteral("backgroundRaise"), QString::fromLatin1(a));
    CHECK(flow->property("ready").toBool());
    CHECK(total(flow, "str") == 9);
    CHECK(total(flow, "dex") == 15);
    CHECK(total(flow, "con") == 14);

    flow->setProperty("backgroundId", "sage_2024");
    pump(100);
    CHECK_FALSE(flow->property("ready").toBool());
}

TEST_CASE("a species that asks nothing shows no questions", "[app][builder][origin]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    begin(flow, "dnd5e-2014", "human", "fighter", "acolyte");
    flow->setProperty("stepId", "species");
    pump(200);
    CHECK(flow->property("ready").toBool());
    CHECK_FALSE(app.shown(QStringLiteral("ancestryChips")));
    CHECK_FALSE(app.shown(QStringLiteral("abilityPicks")));
}

TEST_CASE("parts that make no character together leave the scores as they were set, never blank", "[app][builder][origin]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    begin(flow, "dnd5e-2014", "human", "fighter", "acolyte");
    CHECK(total(flow, "dex") == 15);
    flow->setProperty("subraceId", "high_elf");   // no human has it
    CHECK(total(flow, "dex") == 14);
}
