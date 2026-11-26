// CRE-07 in the real window: the Builder's first step offers a campaign, and the character made is in its party.
#include "ui/tests/AppHarness.h"

#include "ui/CampaignViewModel.h"
#include "ui/CharacterViewModel.h"

#include <catch2/catch_test_macros.hpp>

#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>

using namespace apptest;

namespace {

struct Builder {
    App app{QUrl(), QStringLiteral("builder")};
    QQuickItem* page = nullptr;
    CampaignViewModel* campaigns = nullptr;
    CharacterViewModel* character = nullptr;
    Builder() {
        page = app.wait("builderPage");
        campaigns = qobject_cast<CampaignViewModel*>(page->property("campaigns").value<QObject*>());
        character = qobject_cast<CharacterViewModel*>(page->property("character").value<QObject*>());
        REQUIRE(campaigns != nullptr);
        REQUIRE(character != nullptr);
    }
    // the five choices that make a character ready, then Create
    QString make(const QString& name) {
        page->setProperty("raceId", "human");
        page->setProperty("backgroundId", "acolyte");
        REQUIRE(QMetaObject::invokeMethod(page, "pickClass", Q_ARG(QVariant, QStringLiteral("fighter"))));
        page->setProperty("charName", name);
        pump(200);
        REQUIRE(page->property("ready").toBool());
        REQUIRE(QMetaObject::invokeMethod(page, "create"));
        pump(300);
        return character->currentId();
    }
    bool inParty(const QString& campaignId, const QString& characterId) {
        for (const QVariant& row : campaigns->membership(characterId))
            if (row.toMap().value("id").toString() == campaignId) return row.toMap().value("member").toBool();
        return false;
    }
};

} // namespace

TEST_CASE("a character made for an existing campaign is in its party", "[app][builder][cre-07]") {
    Builder b;
    const QString ash = b.campaigns->createCampaign(QStringLiteral("CRE07 Ash Road"));
    REQUIRE_FALSE(ash.isEmpty());
    // chosen on the first step, from the chips of the campaigns there are
    b.page->setProperty("stepId", "basics");
    pump(250);
    CHECK(b.app.find(QStringLiteral("campaignChips")) != nullptr);
    b.app.clickIn(QStringLiteral("campaignChips"), QStringLiteral("CRE07 Ash Road"));
    CHECK(b.page->property("campaignId").toString() == ash);
    const QString id = b.make(QStringLiteral("Joined"));
    REQUIRE_FALSE(id.isEmpty());
    CHECK(b.inParty(ash, id));
    // the page is blank again for the next character, with no campaign carried over
    CHECK(b.page->property("campaignId").toString().isEmpty());
    b.campaigns->deleteCampaign(ash);
}

TEST_CASE("a character made with a new campaign's name makes the campaign", "[app][builder][cre-07]") {
    Builder b;
    const int before = b.campaigns->campaigns().size();
    b.page->setProperty("stepId", "basics");
    pump(250);
    b.app.clickIn(QStringLiteral("campaignChips"), QStringLiteral("New campaign"));
    QQuickItem* field = b.app.wait(QStringLiteral("newCampaignField"));
    CHECK(field->isVisible());
    b.page->setProperty("newCampaignName", "CRE07 Low Tide");
    const QString id = b.make(QStringLiteral("Founder"));
    REQUIRE_FALSE(id.isEmpty());
    CHECK(b.campaigns->campaigns().size() == before + 1);
    QString made;
    for (const QVariant& row : b.campaigns->campaigns())
        if (row.toMap().value("name").toString() == QStringLiteral("CRE07 Low Tide")) made = row.toMap().value("id").toString();
    REQUIRE_FALSE(made.isEmpty());
    CHECK(b.inParty(made, id));
    b.campaigns->deleteCampaign(made);
}

TEST_CASE("a character made with no campaign chosen touches none", "[app][builder][cre-07]") {
    Builder b;
    const QString ash = b.campaigns->createCampaign(QStringLiteral("CRE07 Untouched"));
    const int before = b.campaigns->campaigns().size();
    const QString id = b.make(QStringLiteral("Wanderer"));
    REQUIRE_FALSE(id.isEmpty());
    CHECK(b.campaigns->campaigns().size() == before);
    CHECK_FALSE(b.inParty(ash, id));
    b.campaigns->deleteCampaign(ash);
}

TEST_CASE("the campaign chosen is kept with the unfinished character", "[app][builder][cre-07]") {
    Builder b;
    const QString ash = b.campaigns->createCampaign(QStringLiteral("CRE07 Kept"));
    b.page->setProperty("campaignId", ash);
    pump(200);
    // the page's saved state names it under its own key, which is how it is read back when the unfinished character is resumed
    const QJsonObject state = QJsonDocument::fromJson(b.page->property("stateJson").toString().toUtf8()).object();
    CHECK(state.value("campaignId").toString() == ash);
    b.campaigns->deleteCampaign(ash);
}
