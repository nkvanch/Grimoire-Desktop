// Reinforcement waves and monster recharge in the tracker, in the real window (phone features, Task 5).
#include "ui/tests/AppHarness.h"

#include "ui/CampaignViewModel.h"
#include "ui/EncounterViewModel.h"
#include "ui/LiveSession.h"
#include "core/io/CharacterDocument.h"

#include <catch2/catch_test_macros.hpp>

using namespace apptest;

namespace {

QVariantMap monsterRow(const char* id, int count, const char* wave) {
    return QVariantMap{{"monsterId", QString::fromLatin1(id)}, {"count", count}, {"wave", QString::fromLatin1(wave)}};
}

int fightSize(const grimoire::OrderedJson& fight) { return static_cast<int>(fight["combatants"].size()); }

} // namespace

TEST_CASE("a prepared fight with a wave runs without it, shows the wave, and Deploy brings it in", "[app][waves]") {
    QString campaign, fightId;
    {
        App app(QUrl(), QStringLiteral("campaigns"));
        auto* campaigns = qobject_cast<CampaignViewModel*>(app.wait(QStringLiteral("campaignsPage"))->property("viewModel").value<QObject*>());
        REQUIRE(campaigns != nullptr);
        campaign = campaigns->createCampaign(QStringLiteral("The Ash Road"));
        campaigns->setSelectedId(campaign);
        const QVariantList monsters{monsterRow("goblin", 2, ""), monsterRow("orc", 1, "wave_1")};
        const QVariantList waves{QVariantMap{{"id", "wave_1"}, {"name", "The orcs"}, {"trigger", "round"}, {"round", 2}, {"note", ""}}};
        fightId = campaigns->prepareEncounter(campaign, QStringLiteral("Ambush"), QString(), monsters, waves);
        REQUIRE_FALSE(fightId.isEmpty());

    // kept: the edit list gives the wave back, with who is in it
        CHECK(campaigns->encounterWaves(campaign, fightId).size() == 1);
        bool orcInWave = false;
        for (const QVariant& m : campaigns->encounterMonsters(campaign, fightId))
            orcInWave = orcInWave ||
                        (m.toMap().value("monsterId").toString() == QStringLiteral("orc") && m.toMap().value("wave").toString() == QStringLiteral("wave_1"));
        CHECK(orcInWave);

        campaigns->runEncounter(campaign, fightId);
        waitFor([&] { return fightSize(grimoire::OrderedJson::parse(LiveSession::instance().current().toStdString())) == 2; });
        CHECK(fightSize(grimoire::OrderedJson::parse(LiveSession::instance().current().toStdString())) == 2);   // the goblins only
    }

    App live(QUrl(), QStringLiteral("live"));
    auto* enc = live.wait(QStringLiteral("livePlayPage"))->findChild<EncounterViewModel*>();
    REQUIRE(enc != nullptr);
    CHECK(enc->waves().size() == 1);
    CHECK(enc->waves().at(0).toMap().value("when").toString() == QStringLiteral("Round 2"));
    CHECK(live.shown(QStringLiteral("wavesCard")));
    live.click(live.wait(QStringLiteral("waveDeploy")));
    waitFor([&] { return enc->waves().isEmpty(); });
    CHECK(enc->waves().isEmpty());
    CHECK(enc->combatants().size() == 3);
    CHECK_FALSE(live.shown(QStringLiteral("wavesCard")));
    enc->clearEncounter();
}

TEST_CASE("a breathing monster's ability is marked used, and comes back by the table's word or by the app's roll", "[app][recharge]") {
    App app(QUrl(), QStringLiteral("live"));
    auto* enc = app.wait(QStringLiteral("livePlayPage"))->findChild<EncounterViewModel*>();
    REQUIRE(enc != nullptr);
    enc->clearEncounter();
    enc->addMonster(QStringLiteral("adult_red_dragon"), 1);
    pump(300);
    REQUIRE(enc->combatants().size() == 1);
    const QString id = enc->combatants().at(0).toMap().value("id").toString();
    auto abilities = [&] { return enc->combatants().at(0).toMap().value("abilities").toList(); };
    REQUIRE(abilities().size() == 1);
    CHECK_FALSE(abilities().at(0).toMap().value("spent").toBool());
    CHECK(abilities().at(0).toMap().value("threshold").toInt() == 5);
    const QString breath = abilities().at(0).toMap().value("name").toString();
    CHECK(app.shown(QStringLiteral("rechargeCard")));

    app.click(app.wait(QStringLiteral("abilitySpent")));
    pump(300);
    CHECK(abilities().at(0).toMap().value("spent").toBool());
    app.click(app.wait(QStringLiteral("abilityRecharged")));
    pump(300);
    CHECK_FALSE(abilities().at(0).toMap().value("spent").toBool());

    // the app's own d6: whatever it rolls is said, and it restores the ability only at 5 or more
    bool restored = false, kept = false;
    for (int i = 0; i < 60 && !(restored && kept); ++i) {
        enc->markSpent(id, breath);
        const QString said = enc->rollRecharge(id, breath);
        const bool now = !abilities().at(0).toMap().value("spent").toBool();
        CHECK(said.contains(QStringLiteral("rolled")));
        (now ? restored : kept) = true;
        CHECK(said.contains(now ? QStringLiteral("recharged") : QStringLiteral("not recharged")));
    }
    CHECK(restored);
    CHECK(kept);
    // the state is read before the roll: the roll can change it
    const bool wasReady = !abilities().at(0).toMap().value("spent").toBool();
    CHECK(enc->rollRecharge(id, breath).contains(QStringLiteral("ready")) == wasReady);
    enc->clearEncounter();
}

TEST_CASE("the prepare-a-fight dialog makes a wave and puts a monster in it", "[app][waves]") {
    App app(QUrl(), QStringLiteral("campaigns"));
    auto* campaigns = qobject_cast<CampaignViewModel*>(app.wait(QStringLiteral("campaignsPage"))->property("viewModel").value<QObject*>());
    REQUIRE(campaigns != nullptr);
    const QString campaign = campaigns->createCampaign(QStringLiteral("The Ash Road"));
    campaigns->setSelectedId(campaign);
    pump(200);
    app.click(app.wait(QStringLiteral("prepareFight")));
    pump(200);
    app.type(QStringLiteral("fightName"), QStringLiteral("Ambush"));
    app.type(QStringLiteral("fightSearch"), QStringLiteral("goblin"));
    pump(200);
    app.click(app.wait(QStringLiteral("fightAddMonster")));
    CHECK_FALSE(app.shown(QStringLiteral("fightWave")));   // no wave yet: nothing to choose
    app.click(QStringLiteral("fightAddWave"));
    pump(200);
    app.type(QStringLiteral("waveName"), QStringLiteral("Cavalry"));
    pump(200);
    app.clickIn(QStringLiteral("fightWave"), QStringLiteral("Cavalry"));
    app.click(QStringLiteral("fightSave"));
    pump(300);
    const QVariantList saved = campaigns->selected().value("encounters").toList();
    REQUIRE(saved.size() == 1);
    const QString id = saved.at(0).toMap().value("id").toString();
    const QVariantList waves = campaigns->encounterWaves(campaign, id);
    REQUIRE(waves.size() == 1);
    CHECK(waves.at(0).toMap().value("name").toString() == QStringLiteral("Cavalry"));
    const QVariantList monsters = campaigns->encounterMonsters(campaign, id);
    REQUIRE(monsters.size() == 1);
    CHECK(monsters.at(0).toMap().value("wave").toString() == waves.at(0).toMap().value("id").toString());
}

TEST_CASE("a fight whose monsters are all in a wave still shows the wave to deploy", "[app][waves]") {
    QString campaign, fightId;
    {
        App app(QUrl(), QStringLiteral("campaigns"));
        auto* campaigns = qobject_cast<CampaignViewModel*>(app.wait(QStringLiteral("campaignsPage"))->property("viewModel").value<QObject*>());
        REQUIRE(campaigns != nullptr);
        campaign = campaigns->createCampaign(QStringLiteral("The Ash Road"));
        campaigns->setSelectedId(campaign);
        fightId = campaigns->prepareEncounter(
            campaign, QStringLiteral("Ambush"), QString(), QVariantList{monsterRow("orc", 2, "wave_1")},
            QVariantList{QVariantMap{{"id", "wave_1"}, {"name", "Everyone"}, {"trigger", "manual"}, {"round", 0}, {"note", "when the bell rings"}}});
        REQUIRE_FALSE(fightId.isEmpty());
        campaigns->runEncounter(campaign, fightId);
        pump(400);
    }
    App live(QUrl(), QStringLiteral("live"));
    auto* enc = live.wait(QStringLiteral("livePlayPage"))->findChild<EncounterViewModel*>();
    REQUIRE(enc != nullptr);
    CHECK(enc->combatants().isEmpty());
    CHECK(enc->waves().at(0).toMap().value("when").toString() == QStringLiteral("When you say: when the bell rings"));
    live.click(live.wait(QStringLiteral("waveDeploy")));
    waitFor([&] { return enc->combatants().size() == 2; });
    CHECK(enc->combatants().size() == 2);
    enc->clearEncounter();
}
