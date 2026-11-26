// The active campaign in the real window (phone-parity wave 3, D1): "Make active" on the Campaigns page, and Home's card for it.
#include "ui/tests/AppHarness.h"

#include "ui/CampaignViewModel.h"

#include <catch2/catch_test_macros.hpp>

using namespace apptest;

TEST_CASE("a campaign made active shows on Home", "[app][campaign][active]") {
    App app(QUrl(), QStringLiteral("campaigns"));
    app.wait(QStringLiteral("campaignsPage"));
    auto* campaigns = qobject_cast<CampaignViewModel*>(app.find(QStringLiteral("campaignsPage"))->property("viewModel").value<QObject*>());
    REQUIRE(campaigns != nullptr);
    const QString id = campaigns->createCampaign(QStringLiteral("The Ash Road"));
    const QString other = campaigns->createCampaign(QStringLiteral("Sunless Sea"));
    campaigns->setSelectedId(id);
    pump(200);

    app.click(app.wait(QStringLiteral("makeActive")));
    pump(200);
    CHECK(campaigns->activeCampaign().value("marked").toBool());

    app.click(QStringLiteral("navHome"));
    pump(300);
    QQuickItem* card = app.wait(QStringLiteral("activeCampaignCard"));
    CHECK(card->property("campaignName").toString() == QStringLiteral("The Ash Road"));
    CHECK(card->property("marked").toBool());

    campaigns->setSelectedId(other);   // the card opens the campaign it shows, whatever was picked before
    app.click(card);
    pump(300);
    CHECK(campaigns->selectedId() == id);
    CHECK(app.shown(QStringLiteral("campaignsPage")));
}

TEST_CASE("live play's room tools change the campaigns through the same book, so they never write back an old copy", "[app][campaign][active]") {
    App app;
    QObject* shared = app.findAny(QStringLiteral("campaignsPage"))->property("viewModel").value<QObject*>();
    QQuickItem* live = app.findAny(QStringLiteral("livePlayPage"));
    REQUIRE(live != nullptr);
    CHECK(live->property("roomCampaigns").value<QObject*>() == shared);
}
