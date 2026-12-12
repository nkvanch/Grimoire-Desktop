// CRE-09 in the real window: the Builder's Scores step can roll the scores (four dice, the lowest dropped, six times), the player gives each result to
// an ability, and a table that names rolling as its way starts the step on it.
#include "ui/tests/AppHarness.h"

#include "ui/CharacterViewModel.h"

#include <catch2/catch_test_macros.hpp>

#include <QMetaObject>
#include <QTest>

#include <algorithm>

using namespace apptest;

namespace {

const QStringList kAbilities = {"str", "dex", "con", "int", "wis", "cha"};

struct Builder {
    App app{QUrl(), QStringLiteral("builder")};
    QObject* flow = nullptr;
    CharacterViewModel* character = nullptr;
    Builder() {
        flow = builderFlow(app);
        character = qobject_cast<CharacterViewModel*>(flow->property("character").value<QObject*>());
        REQUIRE(character != nullptr);
    }
    void toScores() {
        flow->setProperty("stepId", "scores");
        pump(250);
    }
    QVariantMap scores() const { return flow->property("scores").toMap(); }
    QList<int> rolled() const {
        QList<int> out;
        for (const QVariant& v : flow->property("rolled").toList()) out << v.toInt();
        return out;
    }
    QList<int> scoreValues() const {
        QList<int> out;
        for (const QString& a : kAbilities) out << scores().value(a).toInt();
        return out;
    }
    // the five choices that make a character ready, short of the scores
    void fillIn() {
        flow->setProperty("raceId", "human");
        flow->setProperty("backgroundId", "acolyte");
        REQUIRE(QMetaObject::invokeMethod(flow, "pickClass", Q_ARG(QVariant, QStringLiteral("fighter"))));
        flow->setProperty("charName", "Roller");
        pump(200);
    }
};

QList<int> sorted(QList<int> values) {
    std::sort(values.begin(), values.end());
    return values;
}

} // namespace

TEST_CASE("the Scores step offers rolling, and nothing is made until the scores are rolled", "[app][builder][cre-09]") {
    Builder b;
    b.toScores();
    b.app.clickIn(QStringLiteral("scoreMethodChips"), QStringLiteral("Roll (4d6)"));
    CHECK(b.flow->property("method").toString() == QStringLiteral("roll"));
    CHECK(b.rolled().isEmpty());
    // nothing rolled: the scores are not a rolled set, so the character cannot be made yet
    b.fillIn();
    CHECK_FALSE(b.flow->property("scoresValid").toBool());
    CHECK_FALSE(b.flow->property("ready").toBool());

    b.app.click(QStringLiteral("rollScores"));
    const QList<int> rolled = b.rolled();
    REQUIRE(rolled.size() == 6);
    for (int v : rolled) {
        CHECK(v >= 3);
        CHECK(v <= 18);
    }
    // the results are given out in the order rolled, and the set is valid
    CHECK(b.scoreValues() == rolled);
    CHECK(b.flow->property("scoresValid").toBool());
    CHECK(b.flow->property("ready").toBool());
    // the tiles show them
    for (int i = 0; i < 6; ++i) CHECK(b.app.find(QStringLiteral("rolledResult_%1").arg(i)) != nullptr);
}

TEST_CASE("a rolled result is given to another ability by picking it and then the ability", "[app][builder][cre-09]") {
    Builder b;
    b.toScores();
    b.app.clickIn(QStringLiteral("scoreMethodChips"), QStringLiteral("Roll (4d6)"));
    b.app.click(QStringLiteral("rollScores"));
    const QList<int> rolled = b.rolled();
    REQUIRE(rolled.size() == 6);
    const QList<int> before = b.scoreValues();

    // the last result to Strength: Strength's own result goes where that one was, so nothing is lost or made twice
    b.app.click(QStringLiteral("rolledResult_5"));
    b.app.click(QStringLiteral("scoreTile_str"));
    const QList<int> after = b.scoreValues();
    CHECK(after[0] == rolled[5]);
    CHECK(after[5] == rolled[0]);
    CHECK(sorted(after) == sorted(rolled));
    CHECK(b.flow->property("scoresValid").toBool());
    CHECK(sorted(before) == sorted(after));

    // picking a tile with no result picked changes nothing
    const QList<int> same = b.scoreValues();
    b.app.click(QStringLiteral("scoreTile_dex"));
    CHECK(b.scoreValues() == same);
}

TEST_CASE("rolling again gives a new set, and the old assignment is gone", "[app][builder][cre-09]") {
    Builder b;
    b.toScores();
    b.app.clickIn(QStringLiteral("scoreMethodChips"), QStringLiteral("Roll (4d6)"));
    b.app.click(QStringLiteral("rollScores"));
    const QList<int> first = b.rolled();
    bool changed = false;
    for (int i = 0; i < 20 && !changed; ++i) {
        b.app.click(QStringLiteral("rollScores"));
        changed = b.rolled() != first;
    }
    CHECK(changed);
    CHECK(b.scoreValues() == b.rolled());
    CHECK(b.flow->property("scoresValid").toBool());
}

TEST_CASE("a table that rolls its scores starts the Scores step on rolling", "[app][builder][cre-09]") {
    Builder b;
    QVariantMap draft;
    draft.insert("name", "CRE09 Dice table");
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("abilityGenerationMode", "roll");
    const QVariantMap saved = b.character->rules()->saveRuleProfile(QString(), draft);
    REQUIRE(saved.value("ok").toBool());

    b.flow->setProperty("stepId", "species");
    pump(100);
    b.flow->setProperty("stepId", "basics");
    pump(250);
    CHECK(b.flow->property("method").toString() == QStringLiteral("standard"));   // as written first
    b.app.clickIn(QStringLiteral("ruleProfileChips"), QStringLiteral("CRE09 Dice table"));
    CHECK(b.flow->property("method").toString() == QStringLiteral("roll"));
    CHECK_FALSE(b.flow->property("scoresValid").toBool());
    // the player can still take another way
    b.toScores();
    b.app.clickIn(QStringLiteral("scoreMethodChips"), QStringLiteral("Standard array"));
    CHECK(b.flow->property("method").toString() == QStringLiteral("standard"));
    CHECK(b.flow->property("scoresValid").toBool());
    // going back to the book's own rules leaves the way the player had taken: only a table that is chosen names one
    b.app.clickIn(QStringLiteral("scoreMethodChips"), QStringLiteral("Roll (4d6)"));
    CHECK(b.flow->property("method").toString() == QStringLiteral("roll"));
    b.flow->setProperty("stepId", "basics");
    pump(250);
    b.app.clickIn(QStringLiteral("ruleProfileChips"), QStringLiteral("As written"));
    CHECK(b.flow->property("method").toString() == QStringLiteral("roll"));
    // and choosing a table that names nothing starts the step on the standard array, as the phone app does
    QVariantMap plain;
    plain.insert("name", "CRE09 Plain table");
    plain.insert("baseRulesetId", "dnd5e-2014");
    REQUIRE(b.character->rules()->saveRuleProfile(QString(), plain).value("ok").toBool());
    b.flow->setProperty("stepId", "species");
    pump(100);
    b.flow->setProperty("stepId", "basics");
    pump(250);
    b.app.clickIn(QStringLiteral("ruleProfileChips"), QStringLiteral("CRE09 Plain table"));
    CHECK(b.flow->property("method").toString() == QStringLiteral("standard"));
}

TEST_CASE("looking at another way of making the scores loses nothing: each way keeps what was set", "[app][builder][scores]") {
    Builder b;
    b.toScores();
    auto give = [&](const char* ability, int value) {
        REQUIRE(QMetaObject::invokeMethod(b.flow, "giveValue", Q_ARG(QVariant, QString::fromLatin1(ability)), Q_ARG(QVariant, value)));
    };
    auto buy = [&](const char* ability, int times) {
        for (int i = 0; i < times; ++i) REQUIRE(QMetaObject::invokeMethod(b.flow, "bump", Q_ARG(QVariant, QString::fromLatin1(ability)), Q_ARG(QVariant, 1)));
    };
    // the standard array, arranged for a wizard: Intelligence takes the 15
    give("int", 15);
    const QVariantMap arranged = b.scores();
    REQUIRE(arranged.value("int").toInt() == 15);
    REQUIRE(arranged.value("str").toInt() == 12);

    // rolled, and one result moved
    b.app.clickIn(QStringLiteral("scoreMethodChips"), QStringLiteral("Roll (4d6)"));
    b.app.click(QStringLiteral("rollScores"));
    b.app.click(QStringLiteral("rolledResult_5"));
    b.app.click(QStringLiteral("scoreTile_str"));
    const QList<int> rolled = b.rolled();
    const QVariantMap rolledScores = b.scores();
    REQUIRE(rolled.size() == 6);

    // a point buy, part bought
    b.app.clickIn(QStringLiteral("scoreMethodChips"), QStringLiteral("Point buy"));
    buy("int", 7);
    buy("con", 5);
    const QVariantMap bought = b.scores();
    REQUIRE(bought.value("int").toInt() == 15);

    // each way is as it was left
    b.app.clickIn(QStringLiteral("scoreMethodChips"), QStringLiteral("Standard array"));
    CHECK(b.scores() == arranged);
    b.app.clickIn(QStringLiteral("scoreMethodChips"), QStringLiteral("Roll (4d6)"));
    CHECK(b.rolled() == rolled);
    CHECK(b.scores() == rolledScores);
    CHECK(b.flow->property("scoresValid").toBool());
    b.app.clickIn(QStringLiteral("scoreMethodChips"), QStringLiteral("Point buy"));
    CHECK(b.scores() == bought);
    // picking the way already shown changes nothing either
    b.app.clickIn(QStringLiteral("scoreMethodChips"), QStringLiteral("Point buy"));
    CHECK(b.scores() == bought);
    // and what each way was left at is kept with the unfinished character
    CHECK(b.flow->property("stateJson").toString().contains(QStringLiteral("\"scoreMemory\":{")));

    // starting over forgets all of it
    REQUIRE(QMetaObject::invokeMethod(b.flow, "startOver"));
    pump(200);
    b.toScores();
    CHECK(b.scores().value("str").toInt() == 15);
    b.app.clickIn(QStringLiteral("scoreMethodChips"), QStringLiteral("Point buy"));
    CHECK(b.scores().value("int").toInt() == 8);
}

TEST_CASE("a point buy with points still to spend is not finished, and nothing is made from it", "[app][builder][scores][pointbuy]") {
    Builder b;
    b.toScores();
    b.fillIn();
    REQUIRE(b.flow->property("ready").toBool());   // the standard array is a finished set
    b.app.clickIn(QStringLiteral("scoreMethodChips"), QStringLiteral("Point buy"));
    // nothing bought: six 8s and 27 points in hand
    CHECK_FALSE(b.flow->property("scoresValid").toBool());
    CHECK_FALSE(b.flow->property("ready").toBool());
    QQuickItem* left = b.app.wait(QStringLiteral("pointBuyLeft"));
    CHECK(left->property("text").toString().contains(QStringLiteral("27 points left")));

    // 15 15 15 8 8 8 is the whole 27
    for (const char* ability : {"str", "dex", "con"}) {
        for (int i = 0; i < 7; ++i) REQUIRE(QMetaObject::invokeMethod(b.flow, "bump", Q_ARG(QVariant, QString::fromLatin1(ability)), Q_ARG(QVariant, 1)));
    }
    CHECK(b.flow->property("scoresValid").toBool());
    CHECK(b.flow->property("ready").toBool());
    CHECK_FALSE(b.app.shown(QStringLiteral("pointBuyLeft")));
}

TEST_CASE("the rolled set is kept with the unfinished character", "[app][builder][cre-09]") {
    Builder b;
    b.toScores();
    b.app.clickIn(QStringLiteral("scoreMethodChips"), QStringLiteral("Roll (4d6)"));
    b.app.click(QStringLiteral("rollScores"));
    const QString state = b.flow->property("stateJson").toString();
    // saved under its own key, so that resuming gives back the same set
    CHECK(state.contains(QStringLiteral("\"rolled\":[")));
    CHECK(state.contains(QStringLiteral("\"method\":\"roll\"")));
}

// found 2026-11-14: the Builder's + button stopped every score at 20, whatever the table's cap (30, or none at all)
TEST_CASE("typed-in scores go as high as the table's cap allows: 20 as written, 30 on a table of 30, past 20 with no cap", "[app][builder][scores]") {
    Builder b;
    auto table = [&](const QString& name, const QVariant& cap) {
        QVariantMap draft;
        draft.insert("name", name);
        draft.insert("baseRulesetId", "dnd5e-2014");
        draft.insert("maxAbilityScore", cap);
        REQUIRE(b.character->rules()->saveRuleProfile(QString(), draft).value("ok").toBool());
        b.flow->setProperty("stepId", "species");
        pump(100);
        b.flow->setProperty("stepId", "basics");
        pump(250);
        b.app.clickIn(QStringLiteral("ruleProfileChips"), name);
    };
    auto raiseStrength = [&](int times) {
        b.toScores();
        b.app.clickIn(QStringLiteral("scoreMethodChips"), QStringLiteral("Manual"));
        for (int i = 0; i < times; ++i) REQUIRE(QMetaObject::invokeMethod(b.flow, "bump", Q_ARG(QVariant, QStringLiteral("str")), Q_ARG(QVariant, 1)));
        return b.scores().value("str").toInt();
    };
    CHECK(raiseStrength(20) == 20);   // as written

    table(QStringLiteral("CAP Thirty"), 30);
    CHECK(raiseStrength(20) == 30);

    table(QStringLiteral("CAP None"), QVariant());
    CHECK(raiseStrength(20) > 20);
}

// asked 2026-11-19: in Manual a score can be typed, not only stepped with - and +
TEST_CASE("a score is typed into its tile in Manual, kept to what the table allows", "[app][builder][scores][manual]") {
    Builder b;
    b.toScores();
    b.app.clickIn(QStringLiteral("scoreMethodChips"), QStringLiteral("Manual"));
    b.app.type(QStringLiteral("scoreField_str"), QStringLiteral("17"));
    QTest::keyClick(b.app.window, Qt::Key_Return);
    pump(120);
    CHECK(b.scores().value("str").toInt() == 17);
    b.app.type(QStringLiteral("scoreField_dex"), QStringLiteral("25"));   // past the table's 20
    QTest::keyClick(b.app.window, Qt::Key_Return);
    pump(120);
    CHECK(b.scores().value("dex").toInt() == 20);
    b.app.clickIn(QStringLiteral("scoreMethodChips"), QStringLiteral("Standard array"));
    pump(120);
    CHECK_FALSE(b.app.shown(QStringLiteral("scoreField_str")));   // only Manual types
}

// found 2026-11-19: changing a score threw away the skills already picked
TEST_CASE("changing a score after skills were picked keeps the picks", "[app][builder][scores][draft-scores]") {
    Builder b;
    b.fillIn();
    b.toScores();
    b.app.clickIn(QStringLiteral("scoreMethodChips"), QStringLiteral("Manual"));
    pump(150);
    REQUIRE(QMetaObject::invokeMethod(b.flow, "goTo", Q_ARG(QVariant, QStringLiteral("skills"))));
    pump(300);
    REQUIRE(b.character->drafting());
    QString skillChoice;
    for (const QVariant& c : b.character->progression()->pendingChoices())
        if (c.toMap().value("kind").toString() == QStringLiteral("skill")) skillChoice = c.toMap().value("id").toString();
    REQUIRE_FALSE(skillChoice.isEmpty());
    b.character->progression()->resolvePending(skillChoice, QStringLiteral("pick"), QStringList{QStringLiteral("athletics"), QStringLiteral("perception")});
    pump(200);
    auto picked = [&] {
        for (const QVariant& c : b.character->progression()->pendingChoices())
            if (c.toMap().value("id").toString() == skillChoice) return false;
        return true;
    };
    REQUIRE(picked());

    b.toScores();
    REQUIRE(QMetaObject::invokeMethod(b.flow, "bump", Q_ARG(QVariant, QStringLiteral("con")), Q_ARG(QVariant, 2)));
    pump(300);
    CHECK(b.character->drafting());
    CHECK(picked());   // still made
    CHECK(b.scores().value("con").toInt() == 12);
}
