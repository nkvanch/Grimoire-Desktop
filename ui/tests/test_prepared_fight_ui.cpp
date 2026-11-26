// Prepared fights in the real window (phone-parity wave 4, D6): built on the Campaigns page from the monster library, then run in the tracker.
#include "ui/tests/AppHarness.h"

#include "ui/CampaignViewModel.h"
#include "ui/LiveSession.h"
#include "core/io/CharacterDocument.h"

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
