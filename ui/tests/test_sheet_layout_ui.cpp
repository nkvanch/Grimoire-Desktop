// CRE-02 and CRE-03 in the real window: the character page's scrolling area covers the whole height of the window, and the actions at the top are
// grouped by purpose instead of crowded into one grid.
#include "ui/tests/AppHarness.h"

#include "ui/CampaignViewModel.h"
#include "ui/CharacterViewModel.h"

#include <catch2/catch_test_macros.hpp>

#include <QUrl>

#include <cmath>
#include <functional>

using namespace apptest;

namespace {

double bottomOf(QQuickItem* item) { return item->mapToScene(QPointF(0, item->height())).y(); }
double topOf(QQuickItem* item) { return item->mapToScene(QPointF(0, 0)).y(); }

void scrollToEnd(QQuickItem* scroll) {
    auto* flick = scroll->property("contentItem").value<QQuickItem*>();
    REQUIRE(flick != nullptr);
    flick->setProperty("contentY", std::max(0.0, flick->property("contentHeight").toDouble() - flick->height()));
    pump(120);
}

QRectF sceneRect(QQuickItem* item) { return QRectF(item->mapToScene(QPointF(0, 0)), QSizeF(item->width(), item->height())); }

bool inside(QQuickItem* item, QQuickItem* outer) {
    for (QQuickItem* p = item; p; p = p->parentItem())
        if (p == outer) return true;
    return false;
}

const QStringList kActions = {"actLevelUp", "actUndo", "actRedo", "actHistory", "actFreeEdit", "actRules", "actCampaigns", "actMore"};

} // namespace

// asked 2026-11-19: the header stays, and under it the three columns each scroll on their own, down to the bottom of the window
TEST_CASE("each column of the sheet scrolls on its own over the whole height of the window, at any window size", "[app][layout][cre-02]") {
    App app(wizard());
    for (const QSize size : {QSize(1500, 1400), QSize(1500, 900), QSize(1500, 640), QSize(1500, 460), QSize(900, 700), QSize(900, 460)}) {
        app.window->resize(size);
        pump(350);
        INFO("window " << size.width() << " x " << size.height());
        const bool narrow = !app.shown(QStringLiteral("rightScroll"));   // a narrow window: the third column goes under the second
        CHECK(narrow == (size.width() < 1200));
        QQuickItem* header = app.wait(QStringLiteral("sheetHeader"));
        const double headerTop = topOf(header);
        const QList<QPair<QString, QString>> columns =
            narrow ? QList<QPair<QString, QString>>{{"leftScroll", "leftColumn"}, {"middleScroll", "sideColumn"}}
                   : QList<QPair<QString, QString>>{{"leftScroll", "leftColumn"}, {"middleScroll", "middleColumn"}, {"rightScroll", "sideColumn"}};
        for (const auto& [scrollName, lastName] : columns) {
            INFO(scrollName.toStdString());
            QQuickItem* scroll = app.wait(scrollName);
            CHECK(topOf(scroll) >= bottomOf(header) - 0.5);                  // under the header, which does not scroll
            CHECK(std::abs(bottomOf(scroll) - size.height()) <= 1.0);       // down to the bottom edge of the window
            scrollToEnd(scroll);
            CHECK(bottomOf(app.wait(lastName)) <= bottomOf(scroll) + 1.0);  // the end of the column can be brought into view
            CHECK(topOf(header) == headerTop);                               // the header is still where it was
        }
    }
}

TEST_CASE("the scores scroll with the left column, and the other columns stay where they are", "[app][layout][cre-02]") {
    App app(wizard());
    app.window->resize(1500, 420);
    pump(350);
    QQuickItem* left = app.wait(QStringLiteral("leftScroll"));
    auto* flick = left->property("contentItem").value<QQuickItem*>();
    REQUIRE(flick->property("contentHeight").toDouble() > left->height());
    QQuickItem* abilities = app.wait(QStringLiteral("abilitiesColumn"));
    QQuickItem* skills = app.wait(QStringLiteral("sheetSkills"));
    QQuickItem* attacks = app.wait(QStringLiteral("attacksCard"));
    QQuickItem* spells = app.wait(QStringLiteral("spellsCard"));
    const double abilitiesBefore = topOf(abilities), skillsBefore = topOf(skills), attacksBefore = topOf(attacks), spellsBefore = topOf(spells);
    flick->setProperty("contentY", 200.0);
    pump(120);
    CHECK(topOf(abilities) < abilitiesBefore - 150.0);   // the scores go up with the skills, they are not pinned
    CHECK(topOf(skills) < skillsBefore - 150.0);
    CHECK(topOf(attacks) == attacksBefore);              // the middle and right columns did not move
    CHECK(topOf(spells) == spellsBefore);
}

// 2026-11-14, the layout the person arranged: scores and skills on the left, what the character does in the middle, spells and belongings on the right
TEST_CASE("the sheet has three columns: scores and skills, then attacks, then spells and equipment", "[app][layout][sheet-columns]") {
    App app(wizard());
    app.window->resize(1600, 1000);
    pump(350);
    QQuickItem* abilities = app.wait(QStringLiteral("abilitiesColumn"));
    QQuickItem* skills = app.wait(QStringLiteral("sheetSkills"));
    QQuickItem* attacks = app.wait(QStringLiteral("attacksCard"));
    QQuickItem* spells = app.wait(QStringLiteral("spellsCard"));
    QQuickItem* bag = app.wait(QStringLiteral("sheetBag"));
    const double left = sceneRect(abilities).left();
    CHECK(std::abs(sceneRect(skills).left() - left) <= 1.0);   // skills under the scores
    CHECK(sceneRect(attacks).left() >= sceneRect(skills).right());
    CHECK(sceneRect(spells).left() >= sceneRect(attacks).right());
    CHECK(std::abs(sceneRect(bag).left() - sceneRect(spells).left()) <= 1.0);
    // about 28 / 39 / 33 of the width
    const double whole = sceneRect(spells).right() - left;
    CHECK(std::abs(sceneRect(skills).width() / whole - 0.28) < 0.03);
    CHECK(std::abs(sceneRect(attacks).width() / whole - 0.39) < 0.03);

    // Notes is a tab of its own, beside Combat and Exploration
    CHECK_FALSE(app.shown(QStringLiteral("sheetNotes")));
    app.clickIn(QStringLiteral("sheetMode"), QStringLiteral("Notes"));
    pump(250);
    CHECK(app.shown(QStringLiteral("sheetNotes")));
    CHECK_FALSE(app.shown(QStringLiteral("attacksCard")));
    CHECK(app.shown(QStringLiteral("abilitiesColumn")));
}

// ── CRE-03: the actions at the top, grouped by purpose ───────────────────────────────────────────────────────────────────

TEST_CASE("the actions at the top of the page are grouped by purpose, at a wide and a narrow window", "[app][layout][cre-03]") {
    App app(wizard());
    for (const QSize size : {QSize(1900, 900), QSize(1500, 900), QSize(1470, 800), QSize(1400, 800), QSize(1300, 800), QSize(1100, 800), QSize(900, 700),
                             QSize(880, 700)}) {   // 880: the window's smallest width (Main.qml)
        app.window->resize(size);
        pump(350);
        INFO("window " << size.width() << " x " << size.height());
        QQuickItem* header = app.wait(QStringLiteral("sheetHeader"));
        QQuickItem* history = app.wait(QStringLiteral("historyGroup"));
        QQuickItem* table = app.wait(QStringLiteral("tableGroup"));

        // the groups hold what they should
        for (const char* name : {"actUndo", "actRedo", "actHistory"}) CHECK(inside(app.wait(QString::fromLatin1(name)), history));
        for (const char* name : {"actFreeEdit", "actRules", "actCampaigns"}) CHECK(inside(app.wait(QString::fromLatin1(name)), table));
        // one primary action, and it is Level up (unless choices are waiting, when those are the main thing to do)
        auto* character = qobject_cast<CharacterViewModel*>(app.findAny(QStringLiteral("characterSheet"))->property("viewModel").value<QObject*>());
        REQUIRE(character != nullptr);
        CHECK(app.wait(QStringLiteral("actLevelUp"))->property("primary").toBool() == character->progression()->pendingChoices().isEmpty());
        for (const QString& name : kActions)
            if (name != QStringLiteral("actLevelUp")) CHECK_FALSE(app.wait(name)->property("primary").toBool());
        // Export and Delete are not buttons on the page: they are in the More menu
        CHECK(app.findText(QString::fromUtf8("Export\xE2\x80\xA6")) == nullptr);
        CHECK(app.findText(QString::fromUtf8("Delete\xE2\x80\xA6")) == nullptr);

        // History above the Table group
        CHECK(topOf(table) >= bottomOf(history) - 1.0);

        // everything is inside the header and the window, nothing sits on anything else, and the hit points and the title are left alone
        QQuickItem* hitPoints = app.wait(QStringLiteral("hitPointsRow"));
        QQuickItem* identity = app.wait(QStringLiteral("identityColumn"));
        QList<QQuickItem*> items;
        for (const QString& name : kActions) items << app.wait(name);
        for (int i = 0; i < items.size(); ++i) {
            const QRectF r = sceneRect(items[i]);
            INFO("action " << kActions[i].toStdString());
            CHECK(r.left() >= 0.0);
            CHECK(r.right() <= size.width() + 0.5);
            CHECK(r.top() >= sceneRect(header).top() - 0.5);
            CHECK(r.bottom() <= sceneRect(header).bottom() + 0.5);
            CHECK_FALSE(r.intersects(sceneRect(hitPoints)));
            CHECK_FALSE(r.intersects(sceneRect(identity)));
            for (int j = i + 1; j < items.size(); ++j) CHECK_FALSE(r.intersects(sceneRect(items[j])));
        }
        // the header's line runs under the hit points and the title, never through them (found 2026-11-19: at a narrow window the header kept a
        // fixed height and its line crossed the hit points)
        CHECK(sceneRect(hitPoints).bottom() <= sceneRect(header).bottom() + 0.5);
        CHECK(sceneRect(identity).bottom() <= sceneRect(header).bottom() + 0.5);
    }
}

TEST_CASE("Export and Delete are in the More menu, and Delete asks before it deletes anything", "[app][layout][cre-03]") {
    App app(wizard());
    app.click(QStringLiteral("actMore"));
    QQuickItem* exportItem = app.wait(QStringLiteral("menuExport"));
    QQuickItem* deleteItem = app.wait(QStringLiteral("menuDelete"));
    CHECK(exportItem->isVisible());
    CHECK_FALSE(app.shown(QStringLiteral("deleteCharacterDialog")));

    app.click(deleteItem);
    QQuickItem* dialog = app.wait(QStringLiteral("deleteCharacterDialog"));
    CHECK(dialog->isVisible());
    // asked, not done: the page is still the character's, and cancelling leaves it as it was
    CHECK(app.shown(QStringLiteral("sheetBody")));
    app.clickText(QStringLiteral("Cancel"));
    pump(200);
    CHECK_FALSE(app.shown(QStringLiteral("deleteCharacterDialog")));
    CHECK(app.shown(QStringLiteral("sheetBody")));
}

TEST_CASE("the Campaigns action lists the campaigns and changes the party from the character's page", "[app][layout][cre-03]") {
    App app(wizard());
    QQuickItem* sheet = app.findAny(QStringLiteral("characterSheet"));
    REQUIRE(sheet != nullptr);
    auto* campaigns = qobject_cast<CampaignViewModel*>(sheet->property("campaigns").value<QObject*>());
    REQUIRE(campaigns != nullptr);
    auto* character = qobject_cast<CharacterViewModel*>(sheet->property("viewModel").value<QObject*>());
    REQUIRE(character != nullptr);
    const QString campaign = campaigns->createCampaign(QStringLiteral("CRE03 Ash Road"));
    REQUIRE_FALSE(campaign.isEmpty());
    const QString who = character->currentId();
    REQUIRE_FALSE(who.isEmpty());
    auto member = [&] {
        for (const QVariant& row : campaigns->membership(who))
            if (row.toMap().value("id").toString() == campaign) return row.toMap().value("member").toBool();
        return false;
    };
    REQUIRE_FALSE(member());

    app.click(QStringLiteral("actCampaigns"));
    app.wait(QStringLiteral("campaignMembershipDialog"));
    QQuickItem* toggle = app.wait(QStringLiteral("membership_") + campaign);
    app.click(toggle);
    CHECK(member());
    app.click(app.wait(QStringLiteral("membership_") + campaign));
    CHECK_FALSE(member());
    app.click(QStringLiteral("campaignMembershipDone"));
    pump(200);
    CHECK_FALSE(app.shown(QStringLiteral("campaignMembershipDialog")));
    campaigns->deleteCampaign(campaign);
}

// ── the bag's loadouts ───────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a loadout saved on the bag is listed there, and gone from it when it is deleted", "[app][bag][loadout][req-G07]") {
    App app(wizard());
    app.wait(QStringLiteral("noLoadouts"));                // none yet, and it says so
    CHECK_FALSE(app.shown(QStringLiteral("loadoutRow")));

    app.type(QStringLiteral("loadoutName"), QStringLiteral("Staff ready"));
    app.click(QStringLiteral("loadoutSave"));
    pump(300);
    REQUIRE(app.shown(QStringLiteral("loadoutRow")));      // the list shows what was saved
    CHECK_FALSE(app.shown(QStringLiteral("noLoadouts")));  // and no longer says there are none

    app.click(QStringLiteral("loadoutDelete"));
    pump(300);
    CHECK_FALSE(app.shown(QStringLiteral("loadoutRow")));
    CHECK(app.shown(QStringLiteral("noLoadouts")));
}

// found 2026-11-14: in the narrower columns a row of buttons ran past the right edge of its card (the rests, an item in the bag)
TEST_CASE("nothing on the sheet reaches past the right edge of its column", "[app][layout][sheet-columns]") {
    App app(wizard());
    QStringList outside;
    for (const QSize size : {QSize(1600, 1000), QSize(1300, 900), QSize(1000, 800)}) {
        app.window->resize(size);
        pump(400);
        for (const char* name : {"leftColumn", "middleColumn", "sideColumn"}) {
            QQuickItem* column = app.find(QString::fromLatin1(name));
            if (!column) continue;
            const double right = sceneRect(column).right();
            std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
                if (!item->isVisible() || item->opacity() == 0) return;
                if (item->width() > 0 && item->height() > 0 && sceneRect(item).right() > right + 1.0) {
                    const QString text = item->property("text").toString();
                    outside << QStringLiteral("%1 %2 %3 '%4' by %5")
                                   .arg(size.width())
                                   .arg(QString::fromLatin1(name), QString::fromLatin1(item->metaObject()->className()), text)
                                   .arg(sceneRect(item).right() - right);
                    return;   // its children are reported through it
                }
                if (item->clip()) return;   // what a clipping area hides on purpose (a list that scrolls) is not outside
                for (QQuickItem* c : item->childItems()) walk(c);
            };
            for (QQuickItem* c : column->childItems()) walk(c);
        }
    }
    INFO(outside.join(QStringLiteral("; ")).toStdString());
    CHECK(outside.isEmpty());
}

// found 2026-11-20: a prepared caster's leveled spell has a Prepare button as well, and in a windowed sheet the row's buttons were wider than the
// right column: the name had no room left and the buttons went past the column's edge (an Wizard's Magic Missile and Melf's Acid Arrow)
// Audit of 2026-12-28, 18: a preview stood at the start of a line, in front of the button after it, and a lone ✕ fell under its row
TEST_CASE("a rest and its preview, and Equip and the cross, stay on one line at any window width", "[app][layout][audit]") {
    App app(wizard());
    for (const int width : {1900, 1500, 1300, 1210, 1100, 900}) {
        app.window->resize(width, 900);
        pump(300);
        INFO("window " << width << " wide");
        int previews = 0, crosses = 0;
        std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
            if (!item->isVisible()) return;
            QStringList words;   // the buttons laid side by side in this item
            for (QQuickItem* child : item->childItems())
                if (child->isVisible() && child->property("primary").isValid()) words << child->property("text").toString();
            for (qsizetype i = 0; i < words.size(); ++i) {
                if (words[i] == QStringLiteral("Preview…")) {
                    ++previews;
                    REQUIRE(i > 0);
                    CHECK(words[i - 1].contains(QStringLiteral(" rest (")));
                }
                if (words[i] == QStringLiteral("✕") && i > 0 && (words[i - 1] == QStringLiteral("Equip") || words[i - 1] == QStringLiteral("Put away"))) {
                    ++crosses;
                }
            }
            // a row of its own keeps the two together; in the wrapping line itself they part when the column is narrow
            const bool wraps = QString::fromLatin1(item->metaObject()->className()).startsWith(QStringLiteral("QQuickFlow"));
            CHECK_FALSE((wraps && (words.contains(QStringLiteral("Preview…")) || words.contains(QStringLiteral("✕")))));
            for (QQuickItem* child : item->childItems()) walk(child);
        };
        walk(app.wait(QStringLiteral("characterSheet")));
        CHECK(previews >= 1);
        CHECK(crosses >= 1);
    }
}

TEST_CASE("a spell row with Prepare keeps its name and its buttons inside the column, at any window width", "[app][layout][sheet-columns]") {
    App app(QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/sheet-prepare-a-second-spell.json")));
    for (const QSize size : {QSize(1600, 1000), QSize(1300, 900), QSize(1150, 800), QSize(1000, 800), QSize(880, 700)}) {
        app.window->resize(size);
        pump(400);
        INFO("window " << size.width());
        QQuickItem* column = app.wait(QStringLiteral("sideColumn"));
        int prepared = 0;
        std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
            if (!item->isVisible()) return;
            const QString name = item->objectName();
            if (name.startsWith(QStringLiteral("cardAct_")) || name.startsWith(QStringLiteral("cardStar_"))) {
                QQuickItem* rowItem = item;   // the spell's own row (CardRow): its buttons stay inside it, not only inside the column
                while (rowItem && !rowItem->property("isSpell").isValid()) rowItem = rowItem->parentItem();
                REQUIRE(rowItem != nullptr);
                CHECK(sceneRect(item).right() <= sceneRect(rowItem).right() + 1.0);
            }
            if (name.startsWith(QStringLiteral("cardName_"))) {
                INFO(item->property("text").toString().toStdString());
                CHECK(sceneRect(item).width() >= 80.0);                    // the name has room to be read
                CHECK(sceneRect(item).right() <= sceneRect(column).right() + 1.0);
            }
            if (item->property("text").toString() == QStringLiteral("Prepare") || item->property("text").toString() == QStringLiteral("Prepared")) {
                ++prepared;
                CHECK(sceneRect(item).right() <= sceneRect(column).right() + 1.0);
            }
            for (QQuickItem* c : item->childItems()) walk(c);
        };
        walk(column);
        CHECK(prepared > 0);   // the case is there: rows with a Prepare button
    }
}
