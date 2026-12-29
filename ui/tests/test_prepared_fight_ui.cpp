// Prepared fights in the real window (phone-parity wave 4, D6): built on the Campaigns page from the monster library, then run in the tracker.
#include "ui/tests/AppHarness.h"

#include "ui/CampaignViewModel.h"
#include "ui/EncounterViewModel.h"
#include "ui/LiveSession.h"
#include "core/io/CharacterDocument.h"
#include "core/io/JsonParse.h"
#include "core/io/JsonMembers.h"

#include <catch2/catch_test_macros.hpp>

#include <functional>

using namespace apptest;

TEST_CASE("the Campaigns page prepares a fight from the library and runs it", "[app][prepared-fight]") {
    App app(QUrl(), QStringLiteral("campaigns"));
    auto* campaigns = qobject_cast<CampaignViewModel*>(app.wait(QStringLiteral("campaignsPage"))->property("viewModel").value<QObject*>());
    REQUIRE(campaigns != nullptr);
    campaigns->setSelectedId(campaigns->createCampaign(QStringLiteral("The Ash Road")));
    pump(200);

    app.click(app.wait(QStringLiteral("prepareFight")));
    pump(200);
    REQUIRE(app.shown(QStringLiteral("prepareFightDialog")));
    app.type(QStringLiteral("fightName"), QStringLiteral("Ambush"));
    app.type(QStringLiteral("fightSearch"), QStringLiteral("goblin"));
    pump(200);
    app.click(app.wait(QStringLiteral("fightAddMonster")));
    app.click(app.wait(QStringLiteral("fightCountPlus")));
    app.click(QStringLiteral("fightCountPlus"));
    CHECK(app.text(QStringLiteral("fightCount")) == QStringLiteral("3"));
    app.click(QStringLiteral("fightSave"));
    pump(300);

    QQuickItem* row = app.wait(QStringLiteral("fightRowName"));
    CHECK(row->property("fightName").toString() == QStringLiteral("Ambush"));
    CHECK(app.shown(QStringLiteral("fightEdit")));
    CHECK(app.shown(QStringLiteral("fightExport")));

    app.click(QStringLiteral("fightRun"));
    pump(400);
    const auto fight = grimoire::OrderedJson::parse(LiveSession::instance().current().toStdString());
    int goblins = 0;
    for (const auto& c : fight["combatants"]) goblins += c.value("refId", std::string()) == "goblin" ? 1 : 0;
    CHECK(goblins == 3);

    // a fight put aside from the tracker is a record of play: no Edit, and no Export (the export is for prepared fights only)
    campaigns->saveCurrentEncounter(campaigns->selectedId(), QStringLiteral("From the table"));
    app.click(QStringLiteral("navCampaigns"));
    pump(400);
    auto countShown = [&](const char* name) {
        int n = 0;
        std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
            if (item->objectName() == QLatin1String(name) && item->isVisible()) ++n;
            for (QQuickItem* child : item->childItems()) walk(child);
        };
        walk(app.window->contentItem());
        return n;
    };
    REQUIRE(campaigns->selected().value("encounters").toList().size() == 2);
    CHECK(countShown("fightRun") == 2);
    CHECK(countShown("fightEdit") == 1);
    CHECK(countShown("fightExport") == 1);
}

// Both pickers start on the campaign's rules, and the other edition's monsters are one click away (2026-12-27).
TEST_CASE("a fight takes the campaign's edition of a monster, or the edition picked", "[app][prepared-fight][editions]") {
    App app(QUrl(), QStringLiteral("campaigns"));
    auto* campaigns = qobject_cast<CampaignViewModel*>(app.wait(QStringLiteral("campaignsPage"))->property("viewModel").value<QObject*>());
    REQUIRE(campaigns != nullptr);
    const QString id = campaigns->createCampaign(QStringLiteral("The Ash Road"));
    campaigns->setSelectedId(id);
    campaigns->setRules(id, QVariantMap{{"rulesetId", "dnd5e-2024"}});
    pump(200);

    SECTION("prepared ahead of time") {
        app.click(app.wait(QStringLiteral("prepareFight")));
        pump(200);
        app.type(QStringLiteral("fightSearch"), QStringLiteral("aboleth"));
        app.click(app.wait(QStringLiteral("fightAddMonster")));
        app.clickIn(QStringLiteral("monsterEdition"), QStringLiteral("D&D 5e (2014)"));
        app.click(app.wait(QStringLiteral("fightAddMonster")));
        app.type(QStringLiteral("fightSearch"), QStringLiteral("no such beast"));
        CHECK(app.shown(QStringLiteral("noMonsters")));   // said, not an empty box
        app.click(QStringLiteral("fightSave"));
        pump(300);
        const QVariantList fights = campaigns->selected().value("encounters").toList();
        REQUIRE(fights.size() == 1);
        QStringList chosen;
        for (const QVariant& m : campaigns->encounterMonsters(id, fights.at(0).toMap().value("id").toString())) {
            CHECK(m.toMap().value("installed").toBool());
            chosen << m.toMap().value("monsterId").toString();
        }
        CHECK(chosen == QStringList{QStringLiteral("aboleth_2024"), QStringLiteral("aboleth")});
    }
    SECTION("added to the fight in progress") {
        app.click(app.wait(QStringLiteral("navLiveplay")));
        auto* enc = app.wait(QStringLiteral("livePlayPage"))->findChild<EncounterViewModel*>();
        REQUIRE(enc != nullptr);
        enc->clearEncounter();
        app.clickText(QStringLiteral("Add combatants"));
        pump(200);
        app.type(QStringLiteral("monsterSearch"), QStringLiteral("aboleth"));
        app.click(app.wait(QStringLiteral("addMonster")));
        app.clickIn(QStringLiteral("monsterEdition"), QStringLiteral("D&D 5e (2014)"));
        app.click(app.wait(QStringLiteral("addMonster")));
        QStringList added;
        for (const QVariant& c : enc->combatants()) added << c.toMap().value("refId").toString();
        CHECK(added == QStringList{QStringLiteral("aboleth_2024"), QStringLiteral("aboleth")});
        enc->clearEncounter();
    }
}

// Audit of 2026-12-07, finding 15: "Run" put a prepared fight in the place of the one in progress, and the deletes of a prepared fight, a quest and a
// log entry took one click, with no way back. Each asks now; Cancel keeps everything.
TEST_CASE("the Campaigns page asks before it replaces a fight in progress or deletes a fight, a quest or a log entry", "[app][prepared-fight][discard]") {
    App app(QUrl(), QStringLiteral("campaigns"));
    auto* campaigns = qobject_cast<CampaignViewModel*>(app.wait(QStringLiteral("campaignsPage"))->property("viewModel").value<QObject*>());
    REQUIRE(campaigns != nullptr);
    const QString id = campaigns->createCampaign(QStringLiteral("The Ash Road"));
    campaigns->setSelectedId(id);
    QVariantMap goblins;
    goblins.insert("monsterId", "goblin");
    goblins.insert("count", 2);
    REQUIRE_FALSE(campaigns->prepareEncounter(id, QStringLiteral("Ambush"), QString(), QVariantList{goblins}).isEmpty());
    campaigns->addQuest(id, QStringLiteral("Find the bell"));
    campaigns->addSessionLogEntry(id, QStringLiteral("note"), QStringLiteral("The bridge is out"));
    emit LiveSession::instance().encounterReplaced(QStringLiteral(R"({"name":"","combatants":[]})"));   // an earlier case may have left a fight in progress
    pump(300);
    auto goblinsInTracker = [] {
        int n = 0;
        const grimoire::OrderedJson fight = grimoire::tryParseJson(LiveSession::instance().current().toStdString());
        for (const auto& c : grimoire::arrayOrEmpty(fight, "combatants")) n += grimoire::textMember(c, "refId") == "goblin" ? 1 : 0;
        return n;
    };

    app.click(app.wait(QStringLiteral("fightRun")));   // nothing in progress: it runs, unasked
    pump(400);
    CHECK_FALSE(app.shown(QStringLiteral("askQuestion")));
    REQUIRE(goblinsInTracker() == 2);
    emit LiveSession::instance().encounterReplaced(QStringLiteral(R"({"name":"Other","combatants":[{"id":"c1","name":"Ogre","refId":"ogre"}]})"));
    pump(300);
    app.click(QStringLiteral("navCampaigns"));
    pump(300);
    app.click(app.wait(QStringLiteral("fightRun")));   // a fight in progress: asked
    pump(250);
    REQUIRE(app.shown(QStringLiteral("askQuestion")));
    app.click(app.wait(QStringLiteral("askKeep")));
    pump(250);
    CHECK(goblinsInTracker() == 0);   // the fight in progress stays
    app.click(app.wait(QStringLiteral("fightRun")));
    pump(250);
    app.click(app.wait(QStringLiteral("askGo")));
    pump(400);
    CHECK(goblinsInTracker() == 2);
    app.click(QStringLiteral("navCampaigns"));
    pump(300);

    auto count = [&](const char* list) { return campaigns->selected().value(QLatin1String(list)).toList().size(); };
    const qsizetype fights = count("encounters");
    app.click(app.wait(QStringLiteral("fightDelete")));
    pump(250);
    REQUIRE(app.shown(QStringLiteral("askQuestion")));
    app.click(app.wait(QStringLiteral("askKeep")));
    pump(250);
    CHECK(count("encounters") == fights);
    app.click(app.wait(QStringLiteral("fightDelete")));
    pump(250);
    app.click(app.wait(QStringLiteral("askGo")));
    pump(300);
    CHECK(count("encounters") == fights - 1);

    for (const char* remove : {"questRemove", "logRemove"}) {
        const char* list = QLatin1String(remove) == QLatin1String("questRemove") ? "quests" : "sessionLog";
        REQUIRE(count(list) == 1);
        app.click(app.wait(QLatin1String(remove)));
        pump(250);
        REQUIRE(app.shown(QStringLiteral("askQuestion")));
        app.click(app.wait(QStringLiteral("askKeep")));
        pump(250);
        CHECK(count(list) == 1);
        app.click(app.wait(QLatin1String(remove)));
        pump(250);
        app.click(app.wait(QStringLiteral("askGo")));
        pump(300);
        CHECK(count(list) == 0);
    }
}
