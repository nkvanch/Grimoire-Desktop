// The active campaign in the real window (phone-parity wave 3, D1): "Make active" on the Campaigns page, and Home's card for it.
#include "ui/tests/AppHarness.h"

#include "ui/CampaignViewModel.h"

#include "core/io/JsonMembers.h"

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

// Audit of 2026-12-07, finding 4: the page went on showing the notes as they were when the campaign was picked. A box that lost the focus
// went back to that text, and the next key saved the old text and that key over everything typed before.
TEST_CASE("campaign notes and the description keep what was typed when the box is left and typed in again", "[app][campaign]") {
    App app(QUrl(), QStringLiteral("campaigns"));
    app.wait(QStringLiteral("campaignsPage"));
    auto* campaigns = qobject_cast<CampaignViewModel*>(app.find(QStringLiteral("campaignsPage"))->property("viewModel").value<QObject*>());
    REQUIRE(campaigns != nullptr);
    const QString id = campaigns->createCampaign(QStringLiteral("The Ash Road"));
    campaigns->setSelectedId(id);
    pump(200);
    auto saved = [&](const char* member) {
        const grimoire::OrderedJson book = campaigns->bookJson();   // held: the loop reads members of it
        for (const auto& c : grimoire::arrayOrEmpty(book, "campaigns"))
            if (grimoire::textMember(c, "id") == id.toStdString()) return QString::fromStdString(grimoire::textMember(c, member));
        return QString();
    };
    auto typeLeaveType = [&](const QString& box, const QString& other) {
        app.type(box, QStringLiteral("ash"));
        app.click(app.wait(other));   // the box is left
        pump(150);
        app.click(app.wait(box));
        QTest::keyClick(app.window, Qt::Key_End, Qt::ControlModifier);
        QTest::keyClick(app.window, 'y');
        pump(150);
    };

    typeLeaveType(QStringLiteral("campaignNotes"), QStringLiteral("campaignDescription"));
    CHECK(saved("notes") == QStringLiteral("ashy"));
    typeLeaveType(QStringLiteral("campaignDescription"), QStringLiteral("campaignNotes"));
    CHECK(saved("description") == QStringLiteral("ashy"));
    CHECK(saved("notes") == QStringLiteral("ashy"));
}
