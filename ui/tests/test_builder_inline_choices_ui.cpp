// CRE-04 in the real window: an ordinary choice (skills, equipment, spells) is made in the Builder's step itself, with the options shown there and the
// number still to choose; a dialog is left for the rare complex ones (an ability score improvement, a feat).
#include "ui/tests/AppHarness.h"
#include "ui/tests/EnvFor.h"
#include <QTemporaryDir>
#include "ui/ContentService.h"
#include "ui/CampaignViewModel.h"

#include "ui/CharacterViewModel.h"

#include <catch2/catch_test_macros.hpp>

#include <QMetaObject>

using namespace apptest;

namespace {

bool inside(QQuickItem* item, QQuickItem* outer) {
    for (QQuickItem* p = item; p; p = p->parentItem())
        if (p == outer) return true;
    return false;
}

struct Builder {
    App app{QUrl(), QStringLiteral("builder")};
    QQuickItem* page = nullptr;
    QObject* flow = nullptr;
    Builder() {
        page = app.wait("builderPage");
        flow = builderFlow(page);
    }
    // a character ready to be made, taken to the named step (which makes the draft the choices are on)
    void openStep(const char* classId, int level, const char* step) {
        flow->setProperty("raceId", "human");
        flow->setProperty("backgroundId", "acolyte");
        REQUIRE(QMetaObject::invokeMethod(flow, "pickClass", Q_ARG(QVariant, QString::fromLatin1(classId))));
        flow->setProperty("level", level);
        flow->setProperty("charName", "Inline");
        pump(200);
        REQUIRE(QMetaObject::invokeMethod(flow, "goTo", Q_ARG(QVariant, QString::fromLatin1(step))));
        pump(300);
    }
    // the first row of the step that is not yet chosen
    QQuickItem* firstChooseButton() { return app.findText(QStringLiteral("Choose\xE2\x80\xA6")); }
    // the Choose button of the waiting choice of this kind (a step holds several: a species' language comes before the class's skills)
    QQuickItem* chooseButtonOf(const char* kind) {
        auto* character = qobject_cast<CharacterViewModel*>(page->property("character").value<QObject*>());
        REQUIRE(character != nullptr);
        for (const QVariant& row : character->progression()->pendingChoices()) {
            const QVariantMap c = row.toMap();
            if (c.value("kind").toString() != QString::fromLatin1(kind)) continue;
            QQuickItem* rowItem = app.find(QStringLiteral("choiceRow_") + c.value("id").toString());
            if (rowItem) return app.findText(QStringLiteral("Choose\xE2\x80\xA6"), rowItem);
        }
        return nullptr;
    }
    int optionCount() {
        QQuickItem* list = app.find(QStringLiteral("choiceOptions"));
        return list ? list->property("count").toInt() : -1;
    }
};

} // namespace

TEST_CASE("a skill choice is made in the step, with the count still to choose", "[app][builder][cre-04]") {
    Builder b;
    b.openStep("fighter", 1, "skills");
    QQuickItem* choose = b.chooseButtonOf("skill");
    REQUIRE(choose != nullptr);
    CHECK_FALSE(b.app.shown(QStringLiteral("choiceOptions")));
    b.app.click(choose);

    // the options are in the page, not in a dialog over it
    QQuickItem* options = b.app.wait(QStringLiteral("choiceOptions"));
    CHECK(inside(options, b.page));
    QQuickItem* remaining = b.app.wait(QStringLiteral("choiceRemaining"));
    const QString before = remaining->property("text").toString();
    CHECK(before.contains(QStringLiteral("2")));   // two still to choose

    // picking one leaves one; the options stay on the page
    b.app.clickIn(QStringLiteral("choiceOptions"), QStringLiteral("Athletics"));
    CHECK(b.app.find(QStringLiteral("choiceRemaining"))->property("text").toString() != before);
    CHECK(b.app.find(QStringLiteral("choiceRemaining"))->property("text").toString().contains(QStringLiteral("1")));
    b.app.clickIn(QStringLiteral("choiceOptions"), QStringLiteral("Perception"));
    CHECK(b.app.find(QStringLiteral("choiceRemaining"))->property("text").toString().contains(QStringLiteral("0")));
}

TEST_CASE("confirming an in-place choice settles it and closes the options", "[app][builder][cre-04]") {
    Builder b;
    b.openStep("fighter", 1, "skills");
    const int doneBefore = b.flow->property("progress").toMap().value("skills").toMap().value("done").toInt();
    b.app.click(b.chooseButtonOf("skill"));
    b.app.wait(QStringLiteral("choiceOptions"));
    b.app.clickIn(QStringLiteral("choiceOptions"), QStringLiteral("Athletics"));
    b.app.clickIn(QStringLiteral("choiceOptions"), QStringLiteral("Perception"));
    b.app.click(QStringLiteral("choiceConfirm"));
    pump(300);
    CHECK_FALSE(b.app.shown(QStringLiteral("choiceOptions")));
    CHECK(b.flow->property("progress").toMap().value("skills").toMap().value("done").toInt() == doneBefore + 1);   // progress counts choices, not picks
}

TEST_CASE("cancelling an in-place choice closes it and chooses nothing", "[app][builder][cre-04]") {
    Builder b;
    b.openStep("fighter", 1, "skills");
    const int doneBefore = b.flow->property("progress").toMap().value("skills").toMap().value("done").toInt();
    b.app.click(b.chooseButtonOf("skill"));
    b.app.wait(QStringLiteral("choiceOptions"));
    b.app.clickIn(QStringLiteral("choiceOptions"), QStringLiteral("Athletics"));
    b.app.clickText(QStringLiteral("Cancel"));
    pump(200);
    CHECK_FALSE(b.app.shown(QStringLiteral("choiceOptions")));
    CHECK(b.flow->property("progress").toMap().value("skills").toMap().value("done").toInt() == doneBefore);
}

TEST_CASE("only one choice is open in the step at a time", "[app][builder][cre-04]") {
    Builder b;
    b.openStep("fighter", 1, "equipment");
    b.app.click(b.firstChooseButton());
    b.app.wait(QStringLiteral("choiceOptions"));
    const QString first = b.flow->property("openChoiceId").toString();
    CHECK_FALSE(first.isEmpty());
    // choosing on another row opens that one and closes the first
    QList<QQuickItem*> buttons;
    std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
        if (item->isVisible() && item->property("text").toString() == QStringLiteral("Choose\xE2\x80\xA6") && item->width() > 0) buttons << item;
        for (QQuickItem* c : item->childItems()) walk(c);
    };
    walk(b.app.window->contentItem());
    REQUIRE(buttons.size() >= 1);
    b.app.click(buttons.last());
    const QString second = b.flow->property("openChoiceId").toString();
    if (buttons.size() > 1) CHECK(second != first);
    int panels = 0;
    std::function<void(QQuickItem*)> count = [&](QQuickItem* item) {
        if (item->objectName() == QStringLiteral("choiceOptions") && item->isVisible()) ++panels;
        for (QQuickItem* c : item->childItems()) count(c);
    };
    count(b.app.window->contentItem());
    CHECK(panels == 1);
}

TEST_CASE("a spell choice is a searchable list in the step", "[app][builder][cre-04]") {
    Builder b;
    b.openStep("wizard", 1, "spells");
    QQuickItem* choose = b.firstChooseButton();
    REQUIRE(choose != nullptr);
    b.app.click(choose);
    b.app.wait(QStringLiteral("choiceOptions"));
    QQuickItem* search = b.app.wait(QStringLiteral("spellSearch"));   // a spell choice has the spell filters' own search
    CHECK(inside(search, b.page));
    const int all = b.optionCount();
    REQUIRE(all > 12);
    b.app.type(QStringLiteral("spellSearch"), QStringLiteral("light"));
    pump(200);
    const int some = b.optionCount();
    CHECK(some > 0);
    CHECK(some < all);
}

TEST_CASE("an ability score improvement still opens its dialog", "[app][builder][cre-04]") {
    Builder b;
    b.openStep("fighter", 4, "feats");
    QQuickItem* choose = b.firstChooseButton();
    REQUIRE(choose != nullptr);
    b.app.click(choose);
    pump(300);
    // it is a dialog over the page: its Confirm is not inside the page
    QQuickItem* confirm = b.app.wait(QStringLiteral("choiceConfirm"));
    CHECK_FALSE(inside(confirm, b.page));
}

TEST_CASE("a spell choice in the step is narrowed by level and school, and a spell is read in a drawer without being chosen",
          "[app][builder][spells][browse][cre-05]") {
    Builder b;
    b.openStep("wizard", 1, "spells");
    b.app.click(b.firstChooseButton());
    b.app.wait(QStringLiteral("choiceOptions"));
    const int all = b.optionCount();
    REQUIRE(all > 12);

    // the first choice is cantrips: every one is a cantrip, so the schools are what narrows it
    b.app.openSpellFilters();
    QQuickItem* schools = b.app.wait(QStringLiteral("spellSchoolChips"));
    CHECK(inside(schools, b.page));
    b.app.clickIn(QStringLiteral("spellSchoolChips"), QStringLiteral("Evocation"));
    pump(300);
    const int evocation = b.optionCount();
    CHECK(evocation > 0);
    CHECK(evocation < all);
    b.app.click(b.app.wait(QStringLiteral("spellFilterClear")));
    pump(300);
    CHECK(b.optionCount() == all);

    // a spell in full, and nothing was picked by looking
    QQuickItem* details = b.app.findAny(QStringLiteral("spellDetails_light"));
    REQUIRE(details != nullptr);
    b.app.click(details);
    pump(500);
    QQuickItem* name = b.app.findAny(QStringLiteral("spellDrawerName"));
    REQUIRE(name != nullptr);
    CHECK(name->property("text").toString() == QStringLiteral("Light"));
    CHECK(b.app.findAny(QStringLiteral("spellCastingTime"))->property("text").toString().contains(QStringLiteral("action")));
    // the page has margins: the text does not sit on the drawer's edges
    QQuickItem* body = b.app.findAny(QStringLiteral("spellDrawerBody"));
    REQUIRE(body != nullptr);
    CHECK(body->x() >= 20);
    CHECK(body->y() >= 20);
    b.app.click(b.app.findAny(QStringLiteral("spellDrawerClose")));
    waitFor([&] { return b.app.find(QStringLiteral("choiceRemaining"))->property("text").toString().contains(QStringLiteral("0 of")); });
    CHECK(b.app.find(QStringLiteral("choiceRemaining"))->property("text").toString().contains(QStringLiteral("0 of")));
}

TEST_CASE("the extra spell dialog narrows what it found and shows a spell in full, and a look does not add it", "[app][builder][spells][browse][cre-05]") {
    Builder b;
    b.openStep("wizard", 1, "spells");
    b.app.clickText(QStringLiteral("+ Add an extra spell"));
    pump(400);
    QQuickItem* list = b.app.findAny(QStringLiteral("extraSpellResults"));
    REQUIRE(list != nullptr);
    const int all = list->property("count").toInt();
    REQUIRE(all > 50);

    b.app.openSpellFilters();
    b.app.click(b.app.findAny(QStringLiteral("spellConcentrationFilter")));
    pump(400);
    const int concentrating = list->property("count").toInt();
    CHECK(concentrating > 0);
    CHECK(concentrating < all);
    b.app.click(b.app.findAny(QStringLiteral("spellFilterClear")));
    pump(300);
    CHECK(list->property("count").toInt() == all);

    b.app.type(QStringLiteral("extraSpellSearch"), QStringLiteral("fireball"));   // a list only builds the rows in view, so find the one wanted
    waitFor([&] { return list->property("count").toInt() < all; });
    CHECK(list->property("count").toInt() < all);
    b.app.click(b.app.findAny(QStringLiteral("extraSpellDetails_fireball")));
    pump(500);
    QQuickItem* name = b.app.findAny(QStringLiteral("spellDrawerName"));
    REQUIRE(name != nullptr);
    CHECK(name->property("text").toString() == QStringLiteral("Fireball"));
    CHECK(list->property("count").toInt() < all);   // looking added nothing: the list is as it was
}

TEST_CASE("a filter is remembered from one list to the next, and cleared for both together", "[app][builder][spells][browse][cre-05]") {
    Builder b;
    b.openStep("wizard", 1, "spells");
    b.app.click(b.firstChooseButton());
    b.app.wait(QStringLiteral("choiceOptions"));
    // narrowed in the spell choice by school ...
    b.app.openSpellFilters();
    b.app.clickIn(QStringLiteral("spellSchoolChips"), QStringLiteral("Evocation"));
    pump(300);
    const int narrowed = b.optionCount();
    REQUIRE(narrowed > 0);

    // ... the extra spell dialog opens already narrowed the same way
    b.app.clickText(QStringLiteral("+ Add an extra spell"));
    pump(500);
    QQuickItem* extra = b.app.findAny(QStringLiteral("extraSpellResults"));
    REQUIRE(extra != nullptr);
    QQuickItem* dialogFilters = b.app.findAny(QStringLiteral("extraSpellFilters"));   // this dialog's own bar, not the panel's
    REQUIRE(dialogFilters != nullptr);
    QQuickItem* clear = b.app.findText(QStringLiteral("Clear"), dialogFilters);
    REQUIRE(clear != nullptr);   // shown, so a filter is on, and it was not set here
    const int extraNarrowed = extra->property("count").toInt();
    CHECK(extraNarrowed > narrowed);   // the whole library's evocation spells are more than the cantrips of the choice
    // clearing there clears it for the next list too
    b.app.click(clear);
    pump(300);
    CHECK(extra->property("count").toInt() > extraNarrowed);

    // a class picked there that the wizard's cantrips do not have narrows nothing here: a remembered choice is used only as far as a list has it
    const int panelAll = b.optionCount();
    b.app.clickIn(QStringLiteral("extraSpellFilters"), QStringLiteral("Paladin"));
    pump(300);
    CHECK(extra->property("count").toInt() < 60);   // the dialog is narrowed to the paladin's
    CHECK(b.optionCount() == panelAll);             // and the choice behind it still lists its cantrips
}

namespace {
QStringList* g_messages = nullptr;
void collectMessages(QtMsgType, const QMessageLogContext&, const QString& text) {
    if (g_messages) g_messages->append(text);
}
} // namespace

TEST_CASE("confirming an in-place choice leaves nothing open in the step and raises no script error", "[app][builder][cre-04]") {
    QStringList messages;
    g_messages = &messages;
    const QtMessageHandler before = qInstallMessageHandler(collectMessages);
    struct Restore {
        QtMessageHandler before;
        ~Restore() {
            qInstallMessageHandler(before);
            g_messages = nullptr;
        }
    } restore{before};

    Builder b;
    b.openStep("fighter", 1, "skills");
    b.app.click(b.chooseButtonOf("skill"));
    REQUIRE(b.flow->property("openChoiceId").toString().length() > 0);   // it is open
    b.app.wait(QStringLiteral("choiceOptions"));
    b.app.clickIn(QStringLiteral("choiceOptions"), QStringLiteral("Athletics"));
    b.app.clickIn(QStringLiteral("choiceOptions"), QStringLiteral("Perception"));
    messages.clear();
    b.app.click(QStringLiteral("choiceConfirm"));
    pump(300);

    CHECK(b.flow->property("openChoiceId").toString().isEmpty());   // the panel said it was finished
    for (const QString& m : messages) {
        INFO(m.toStdString());
        CHECK_FALSE(m.contains(QStringLiteral("is not a function")));
        CHECK_FALSE(m.contains(QStringLiteral("invalid context")));
    }
}

TEST_CASE("the skills step adds another skill and another tool, and lists them", "[app][builder][custom-feature]") {
    Builder b;
    b.openStep("fighter", 1, "skills");
    b.app.click(b.app.wait(QStringLiteral("addExtraSkill")));
    b.app.clickIn(QStringLiteral("extraSkillChoice"), QStringLiteral("Stealth"));
    b.app.click(QStringLiteral("extraSkillSave"));
    pump(300);
    QQuickItem* list = b.app.wait(QStringLiteral("extraProficiencies"));
    CHECK(list->property("names").toString().contains(QStringLiteral("Extra skill: Stealth")));

    b.app.click(QStringLiteral("addExtraTool"));
    b.app.type(QStringLiteral("extraToolName"), QStringLiteral("Thieves' tools"));
    b.app.click(QStringLiteral("extraToolSave"));
    pump(300);
    CHECK(list->property("names").toString().contains(QStringLiteral("Extra tool: Thieves' tools")));

    b.app.click(b.app.wait(QStringLiteral("removeExtraProficiency")));
    pump(300);
    CHECK_FALSE(list->property("names").toString().contains(QStringLiteral("Extra skill: Stealth")));
    CHECK(list->property("names").toString().contains(QStringLiteral("Extra tool: Thieves' tools")));
}

// asked 2026-11-19: another language, beside another skill and another tool
TEST_CASE("the skills step adds another language, which the character then speaks and no longer offers", "[app][builder][custom-feature][language]") {
    Builder b;
    b.openStep("fighter", 1, "skills");
    b.app.click(b.app.wait(QStringLiteral("addExtraLanguage")));
    b.app.clickIn(QStringLiteral("extraLanguageChoice"), QStringLiteral("Draconic"));
    b.app.click(QStringLiteral("extraLanguageSave"));
    pump(300);
    QQuickItem* list = b.app.wait(QStringLiteral("extraProficiencies"));
    CHECK(list->property("names").toString().contains(QStringLiteral("Extra language: Draconic")));
    auto* character = qobject_cast<CharacterViewModel*>(b.page->property("character").value<QObject*>());
    REQUIRE(character != nullptr);
    bool offered = false;
    for (const QVariant& l : character->edits()->languagesToAdd()) offered = offered || l.toMap().value("id").toString() == QStringLiteral("draconic");
    CHECK_FALSE(offered);
}

TEST_CASE("the same tool cannot be added twice, and changing the class says the extras were cleared", "[app][builder][custom-feature][cleanup]") {
    Builder b;
    b.openStep("fighter", 1, "skills");
    b.app.click(b.app.wait(QStringLiteral("addExtraTool")));
    b.app.type(QStringLiteral("extraToolName"), QStringLiteral("Thieves' tools"));
    b.app.click(QStringLiteral("extraToolSave"));
    pump(300);
    b.app.click(QStringLiteral("addExtraTool"));
    b.app.type(QStringLiteral("extraToolName"), QStringLiteral("thieves' tools"));
    pump(150);
    CHECK_FALSE(b.app.find(QStringLiteral("extraToolSave"))->property("enabled").toBool());   // already there
    QTest::keyClick(b.app.window, Qt::Key_Escape);
    pump(150);

    CHECK_FALSE(b.app.shown(QStringLiteral("extrasClearedNote")));
    REQUIRE(QMetaObject::invokeMethod(b.flow, "pickClass", Q_ARG(QVariant, QStringLiteral("rogue"))));   // starts the character again
    pump(300);
    CHECK(b.app.shown(QStringLiteral("extrasClearedNote")));
}

TEST_CASE("a character made for a campaign is shown what its package rules refuse, and cannot take it", "[app][builder][packages][cleanup5]") {
    QTemporaryDir dir;
    EnvFor campaignsFile("GRIMOIRE_CAMPAIGNS_FILE", (dir.path() + QStringLiteral("/campaigns.json")).toUtf8());
    using grimoire::OrderedJson;
    ContentService::instance().library()->recordInstalledPackage(
        "pkg_arcana", "Arcana Pack", OrderedJson::array({OrderedJson{{"type", "spell"}, {"id", "magic_missile"}, {"included", "selected"}}}), "1.0.0", "me");
    {
        Builder b;
        auto* campaigns = qobject_cast<CampaignViewModel*>(b.app.findAny(QStringLiteral("campaignsPage"))->property("viewModel").value<QObject*>());
        REQUIRE(campaigns != nullptr);
        const QString campaign = campaigns->createCampaign(QStringLiteral("Strict table"));
        campaigns->setRules(campaign, QVariantMap{{"bannedPackIds", QStringList{"pkg_arcana"}}});
        b.flow->setProperty("campaignId", campaign);
        b.openStep("wizard", 1, "spells");
        // the spell choice that offers Magic Missile (a wizard has cantrips first), opened, and the list searched (rows off the screen are not built)
        auto* character = qobject_cast<CharacterViewModel*>(b.page->property("character").value<QObject*>());
        REQUIRE(character != nullptr);
        QString choiceId;
        for (const auto& c : character->progression()->pendingChoices()) {
            for (const auto& o : c.toMap().value("options").toList())
                if (o.toMap().value("id").toString() == QStringLiteral("magic_missile")) choiceId = c.toMap().value("id").toString();
        }
        REQUIRE_FALSE(choiceId.isEmpty());
        REQUIRE(QMetaObject::invokeMethod(b.flow, "openChoice", Q_ARG(QVariant, choiceId)));   // what the row's Choose button does
        pump(300);
        QQuickItem* search = b.app.wait(QStringLiteral("spellSearch"));   // a spell choice's own search (the list builds only the rows on screen)
        b.app.click(search);
        for (char c : std::string("magic missile")) QTest::keyClick(b.app.window, c);
        pump(300);
        QQuickItem* note = b.app.wait(QStringLiteral("campaignRefusal_magic_missile"));
        CHECK(note->property("text").toString().contains(QStringLiteral("Strict table")));
    }
    ContentService::instance().library()->removeInstalledPackage("pkg_arcana");
}
