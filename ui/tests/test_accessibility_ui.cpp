// Accessibility in the real window (PLAT-KEY-001, PLAT-FOCUS-001, PLAT-A11Y-001): the shared controls work from the keyboard, show the keyboard
// focus, and tell a screen reader what they are.
#include "ui/tests/AppHarness.h"

#include <catch2/catch_test_macros.hpp>

#include "ui/CampaignPagesModel.h"
#include "ui/CampaignViewModel.h"

#include <QAccessible>
#include <QCoreApplication>
#include <QKeyEvent>
#include <QSet>
#include <QSettings>
#include <QQmlEngine>

#include <functional>

using namespace apptest;

namespace {

QAccessibleInterface* accessibleOf(QQuickItem* item) {
    QAccessible::setActive(true);
    return QAccessible::queryAccessibleInterface(item);
}

QObject* service(App& app, const char* name) { return app.engine.singletonInstance<QObject*>("Grimoire", name); }

} // namespace

TEST_CASE("chips and toggles are reached and used from the keyboard", "[app][a11y]") {
    App app(QUrl(), QStringLiteral("settings"));
    QQuickItem* toggle = app.wait(QStringLiteral("settingsOnlyProtected"));
    CHECK(toggle->property("activeFocusOnTab").toBool());
    QObject* client = service(app, "RoomClientService");
    const bool before = client->property("onlyProtected").toBool();
    toggle->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(app.window, Qt::Key_Space);
    pump(100);
    CHECK(client->property("onlyProtected").toBool() == !before);
    QTest::keyClick(app.window, Qt::Key_Space);
    pump(100);
    CHECK(client->property("onlyProtected").toBool() == before);

    app.click(QStringLiteral("navLibrary"));
    pump(300);
    QQuickItem* categories = app.wait(QStringLiteral("libraryCategories"));
    CHECK(categories->property("activeFocusOnTab").toBool());
    const QString first = categories->property("value").toString();
    categories->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(app.window, Qt::Key_Right);
    pump(200);
    CHECK(categories->property("value").toString() != first);
}

TEST_CASE("shared controls tell a screen reader what they are", "[app][a11y]") {
    App app(QUrl(), QStringLiteral("settings"));
    QAccessibleInterface* toggle = accessibleOf(app.wait(QStringLiteral("settingsOnlyProtected")));
    REQUIRE(toggle != nullptr);
    CHECK(toggle->role() == QAccessible::CheckBox);
    CHECK(toggle->text(QAccessible::Name).startsWith(QStringLiteral("Only join protected rooms")));

    QAccessibleInterface* button = accessibleOf(app.wait(QStringLiteral("settingsAbout")));
    REQUIRE(button != nullptr);
    CHECK(button->role() == QAccessible::Button);
    CHECK(button->text(QAccessible::Name) == QStringLiteral("About & legal"));

    app.click(QStringLiteral("navLibrary"));
    pump(300);
    QQuickItem* categories = app.wait(QStringLiteral("libraryCategories"));
    QAccessibleInterface* group = accessibleOf(categories);
    REQUIRE(group != nullptr);
    bool sawRadio = false;
    std::function<void(QAccessibleInterface*)> walk = [&](QAccessibleInterface* node) {
        if (!node) return;
        if (node->role() == QAccessible::RadioButton && node->text(QAccessible::Name) == QStringLiteral("Spells")) sawRadio = true;
        for (int i = 0; i < node->childCount(); ++i) walk(node->child(i));
    };
    walk(group);
    CHECK(sawRadio);
}

TEST_CASE("the focus ring shows for the keyboard, not for the mouse", "[app][a11y]") {
    App app(QUrl(), QStringLiteral("settings"));
    QQuickItem* about = app.wait(QStringLiteral("settingsAbout"));
    QQuickItem* rules = app.wait(QStringLiteral("settingsRules"));
    about->forceActiveFocus(Qt::TabFocusReason);
    pump(100);
    QQuickItem* ring = app.find(QStringLiteral("focusRing"), about);
    REQUIRE(ring != nullptr);
    CHECK(ring->isVisible());
    rules->forceActiveFocus(Qt::MouseFocusReason);
    pump(100);
    bool rulesRingShown = false;
    std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
        if (item->objectName() == QStringLiteral("focusRing") && item->isVisible()) rulesRingShown = true;
        for (QQuickItem* child : item->childItems()) walk(child);
    };
    walk(rules);
    CHECK_FALSE(rulesRingShown);
}

// ── dialogs and the tab order ─────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {

bool insidePopup(QQuickItem* item) {
    for (QQuickItem* p = item; p; p = p->parentItem())
        if (QString::fromLatin1(p->metaObject()->className()).startsWith(QStringLiteral("QQuickOverlay"))) return true;
    return false;
}

} // namespace

TEST_CASE("a dialog takes the focus and gives it back", "[app][a11y][a11y-dialog]") {
    App app(QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/choices-5e-fighter-L1.json")));
    pump(300);
    QQuickItem* levelUp = app.wait(QStringLiteral("actLevelUp"));
    levelUp->forceActiveFocus(Qt::TabFocusReason);
    pump(100);
    REQUIRE(app.window->activeFocusItem() == levelUp);
    QTest::keyClick(app.window, Qt::Key_Return);
    pump(400);
    // the dialog's first control has the focus, so the keyboard carries on inside it
    QQuickItem* inDialog = app.window->activeFocusItem();
    REQUIRE(inDialog != nullptr);
    CHECK(insidePopup(inDialog));
    CHECK(inDialog->property("activeFocusOnTab").toBool());
    QTest::keyClick(app.window, Qt::Key_Escape);
    waitFor([&] { return app.window->activeFocusItem() == levelUp; });
    CHECK(app.window->activeFocusItem() == levelUp);
}

namespace {

QString describe(QQuickItem* item) {
    if (!item) return QStringLiteral("(nothing)");
    QString where;
    for (QQuickItem* p = item; p && where.isEmpty(); p = p->parentItem()) where = p->objectName();
    QAccessibleInterface* a = QAccessible::queryAccessibleInterface(item);
    return QString::fromLatin1(item->metaObject()->className()).section(QLatin1Char('_'), 0, 0) + QStringLiteral(" \"") +
           (a ? a->text(QAccessible::Name).left(30) : QString()) + QStringLiteral("\" near ") + where;
}

// presses Tab round the page: each press moves on, only showing and usable items are visited, none twice, and it comes back to the first
QStringList tabRoundProblems(App& app, const QString& page) {
    QStringList out;
    app.window->contentItem()->forceActiveFocus();
    QTest::keyClick(app.window, Qt::Key_Tab);
    QQuickItem* first = app.window->activeFocusItem();
    if (!first || first == app.window->contentItem()) return {page + QStringLiteral(": Tab reaches nothing")};
    QSet<QQuickItem*> seen{first};
    QQuickItem* last = first;
    for (int i = 0; i < 800; ++i) {
        QTest::keyClick(app.window, Qt::Key_Tab);
        QQuickItem* now = app.window->activeFocusItem();
        if (now == first) return out;
        if (!now || now == last) return out << page + QStringLiteral(": Tab is stuck on ") + describe(last);
        if (!now->isVisible() || !now->isEnabled()) out << page + QStringLiteral(": Tab visits a hidden or disabled ") + describe(now);
        if (seen.contains(now)) return out << page + QStringLiteral(": Tab goes round without coming back to the first, at ") + describe(now);
        seen.insert(now);
        last = now;
    }
    return out << page + QStringLiteral(": Tab never comes round");
}

} // namespace

TEST_CASE("the tab order visits every reachable item once and comes round", "[app][a11y][a11y-tab]") {
    QStringList all;
    App app(QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/choices-5e-fighter-L1.json")));
    pump(300);
    all << tabRoundProblems(app, QStringLiteral("sheet"));
    for (const char* nav : {"navHome", "navCharacters", "navBuilder", "navCampaigns", "navHomebrew", "navLibrary", "navLiveplay", "navAbout", "navSettings"}) {
        app.click(QString::fromLatin1(nav));
        pump(400);
        if (QQuickItem* resume = app.find(QStringLiteral("resumeStartNew")); resume && resume->isVisible()) {
            app.click(resume);
            pump(300);
        }
        all << tabRoundProblems(app, QString::fromLatin1(nav).mid(3));
    }
    INFO(all.join(QStringLiteral("\n")).toStdString());
    CHECK(all.isEmpty());
}

// ── every clickable area, on every page ──────────────────────────────────────────────────────────────────────────────────────────

namespace {

// a MouseArea that takes clicks (not one that only hovers or scrolls) must sit on something the keyboard reaches and a screen reader can name:
// itself, its parent or its parent's parent, focusable by tab and with an accessible name
QStringList unreachableClickAreas(App& app, const QString& page) {
    QStringList out;
    QAccessible::setActive(true);
    std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
        if (!item->isVisible()) return;
        if (QString::fromLatin1(item->metaObject()->className()).startsWith(QStringLiteral("QQuickMouseArea")) && item->isEnabled() &&
            item->property("acceptedButtons").toInt() != 0 &&
            item->objectName() != QStringLiteral("pointerOnly")) {   // the window's resize edges: the keyboard resizes through the system menu
            // reached: something within four levels takes the tab focus (a row of chips is one tab stop); named: something within three levels has a name
            bool reached = false, named = false;
            QQuickItem* owner = item;
            for (int depth = 0; owner && depth < 5; ++depth, owner = owner->parentItem()) {
                if (owner->property("activeFocusOnTab").toBool() || owner->property("reachedByArrows").toBool()) reached = true;
                if (depth < 4) {
                    QAccessibleInterface* a = QAccessible::queryAccessibleInterface(owner);
                    // a name has a letter or a digit in it: a Text that is only "✕" or "☆" says nothing a person could use
                    if (a && a->text(QAccessible::Name).contains(QRegularExpression(QStringLiteral("[\\p{L}\\p{N}]")))) named = true;
                }
            }
            const bool ok = reached && named;
            if (!ok) {
                QString where;
                for (QQuickItem* p = item; p && where.isEmpty(); p = p->parentItem()) where = p->objectName();
                QString text;
                std::function<void(QQuickItem*)> firstText = [&](QQuickItem* i) {
                    if (!text.isEmpty()) return;
                    if (i->property("text").isValid() && !i->property("text").toString().isEmpty()) text = i->property("text").toString().left(30);
                    for (QQuickItem* c : i->childItems()) firstText(c);
                };
                firstText(item->parentItem());
                out << page + QStringLiteral(": near \"") + where + QStringLiteral("\" (") + text + QStringLiteral(")");
            }
        }
        for (QQuickItem* child : item->childItems()) walk(child);
    };
    walk(app.window->contentItem());
    out.removeDuplicates();
    return out;
}

}   // namespace

TEST_CASE("every page's clickable areas can be reached from the keyboard and are named", "[app][a11y][a11y-audit]") {
    QStringList all;
    {
        App app(QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/choices-5e-fighter-L1.json")));
        pump(300);
        all << unreachableClickAreas(app, QStringLiteral("sheet"));
        app.clickIn(QStringLiteral("sheetMode"), QStringLiteral("Exploration"));
        pump(300);
        all << unreachableClickAreas(app, QStringLiteral("sheet (exploration)"));
        for (const char* nav :
             {"navHome", "navCharacters", "navBuilder", "navCampaigns", "navHomebrew", "navLibrary", "navLiveplay", "navAbout", "navSettings"}) {
            app.click(QString::fromLatin1(nav));
            pump(400);
            // a modal popup over a page (the Builder's "resume your unfinished character?") is audited with it, then put away so the rail can be reached
            all << unreachableClickAreas(app, QString::fromLatin1(nav).mid(3));
            if (QQuickItem* resume = app.find(QStringLiteral("resumeStartNew")); resume && resume->isVisible()) {
                app.click(resume);
                pump(300);
            }
            INFO(nav);
            CHECK(app.find(QString::fromLatin1(nav))->property("on").toBool());   // the audit really looked at that page
            if (QString::fromLatin1(nav) == QStringLiteral("navCampaigns")) {
                auto* campaigns = qobject_cast<CampaignViewModel*>(app.find(QStringLiteral("campaignsPage"))->property("viewModel").value<QObject*>());
                REQUIRE(campaigns != nullptr);
                campaigns->setSelectedId(campaigns->createCampaign(QStringLiteral("Audit Road")));
                pump(300);
                all << unreachableClickAreas(app, QStringLiteral("Campaigns (one picked)"));
                CampaignPagesModel* pages = campaigns->pages();
                const QString selka = pages->add(QStringLiteral("person"), QStringLiteral("Selka"));
                pages->setText(pages->add(QStringLiteral("note"), QStringLiteral("Port")), QStringLiteral("Selka"));
                pages->refresh();
                app.click(QStringLiteral("openPages"));
                all << unreachableClickAreas(app, QStringLiteral("Campaigns (a page)"));
                app.click(QStringLiteral("pageEdit"));
                all << unreachableClickAreas(app, QStringLiteral("Campaigns (a page being written)"));
                app.click(QStringLiteral("campaignBack"));
                app.click(QStringLiteral("openBoard"));
                for (const char* kind : {"note", "party", "fight", "quests", "log"}) pages->addWindow(QString::fromLatin1(kind), QString(), 0, 0);
                pages->addWindow(QStringLiteral("page"), selka, 0, 0);
                pump(200);
                all << unreachableClickAreas(app, QStringLiteral("Campaigns (the board)"));
            }
        }
    }
    all.removeDuplicates();
    INFO(all.join(QStringLiteral("\n")).toStdString());
    CHECK(all.isEmpty());
}

// not a check: renders Home, the Builder and the sheet to PNG files in GRIMOIRE_SHOT_DIR, to compare the look before and after a colour change;
// GRIMOIRE_SHOT_PALETTE names a palette trial pick (private builds only, e.g. p3) to render them in
TEST_CASE("screenshots of the main pages", "[.][screenshots]") {
    const QString dir = qEnvironmentVariable("GRIMOIRE_SHOT_DIR");
    REQUIRE_FALSE(dir.isEmpty());
    const QString tag = qEnvironmentVariable("GRIMOIRE_SHOT_TAG", QStringLiteral("shot"));
    const QString palette = qEnvironmentVariable("GRIMOIRE_SHOT_PALETTE");
    QSettings settings;
    settings.setValue(QStringLiteral("paletteTrial/on"), !palette.isEmpty());
    settings.setValue(QStringLiteral("paletteTrial/pick"), palette);
    settings.sync();
    {
        App app(QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/choices-5e-fighter-L1.json")));
        pump(500);
        app.window->resize(1400, 900);
        pump(500);   // stays: a picture of the page once it has drawn, not a check of it
        CHECK(app.window->grabWindow().save(dir + QStringLiteral("/") + tag + QStringLiteral("-sheet.png")));
        for (const char* nav : {"navHome", "navBuilder"}) {
            app.click(QString::fromLatin1(nav));
            pump(600);   // stays: a picture of the page once it has drawn, not a check of it
            CHECK(app.window->grabWindow().save(dir + QStringLiteral("/") + tag + QStringLiteral("-") + QString::fromLatin1(nav).mid(3).toLower() +
                                                QStringLiteral(".png")));
        }
    }
    settings.remove(QStringLiteral("paletteTrial"));
}

// ── after the review ─────────────────────────────────────────────────────────────────────────────────────────────────────────────

#include "ui/CharacterViewModel.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>

namespace {

bool ringShown(QQuickItem* item) {
    if (item->property("visualFocus").toBool()) return true;
    for (QQuickItem* c : item->childItems())
        if (c->objectName() == QStringLiteral("focusRing") && c->isVisible()) return true;
    return false;
}

// the item's rectangle lies inside the visible part of the scroll area around it
bool inView(QQuickItem* item, QQuickItem* area) {
    const QRectF r = item->mapRectToItem(area, QRectF(0, 0, item->width(), item->height()));
    return r.top() >= -1 && r.bottom() <= area->height() + 1;
}

}   // namespace

TEST_CASE("the resume question puts the focus on Resume, so Enter keeps the unfinished character", "[app][a11y][a11y-review]") {
    {
        CharacterViewModel vm;
        vm.creation()->saveBuilderDraft(QStringLiteral("{\"name\":\"Rowan Vale\",\"stepId\":\"equipment\"}"));
    }
    App app;   // the question is asked when the Builder is first shown, from the rail
    app.click(QStringLiteral("navBuilder"));
    QQuickItem* resume = app.wait(QStringLiteral("resumeContinue"));
    pump(300);
    CHECK(app.window->activeFocusItem() == resume);
    QTest::keyClick(app.window, Qt::Key_Return);
    pump(300);
    CharacterViewModel after;
    CHECK(after.creation()->savedBuilderDraft().value("exists").toBool());
    after.creation()->clearSavedBuilderDraft();
}

TEST_CASE("a dialog opened from the keyboard shows where the focus is, one opened with the mouse does not", "[app][a11y][a11y-review]") {
    App app(QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/choices-5e-fighter-L1.json")));
    pump(300);
    QQuickItem* levelUp = app.wait(QStringLiteral("actLevelUp"));
    levelUp->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(app.window, Qt::Key_Return);
    waitFor([&] { return insidePopup(app.window->activeFocusItem()); });
    REQUIRE(insidePopup(app.window->activeFocusItem()));
    CHECK(ringShown(app.window->activeFocusItem()));
    QTest::keyClick(app.window, Qt::Key_Escape);
    pump(400);
    app.click(levelUp);
    waitFor([&] { return insidePopup(app.window->activeFocusItem()); });
    REQUIRE(insidePopup(app.window->activeFocusItem()));
    CHECK_FALSE(ringShown(app.window->activeFocusItem()));
}

TEST_CASE("a chip row's arrow keys start from the chip picked with the mouse, and the row says what is picked", "[app][a11y][a11y-review]") {
    App app(QUrl(), QStringLiteral("library"));
    QQuickItem* categories = app.wait(QStringLiteral("libraryCategories"));
    const QStringList ids = [&] {
        QStringList out;
        for (const QVariant& o : categories->property("options").toList())
            out << (o.typeId() == QMetaType::QString ? o.toString() : o.toMap().value("id").toString());
        return out;
    }();
    REQUIRE(ids.size() >= 3);
    categories->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(app.window, Qt::Key_Right);
    pump(200);
    // the mouse picks the last but one; Right from there goes to the last
    QMetaObject::invokeMethod(categories, "picked", Q_ARG(QVariant, QVariant(ids.at(ids.size() - 2))));
    pump(200);
    categories->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(app.window, Qt::Key_Right);
    pump(200);
    CHECK(categories->property("value").toString() == ids.last());
    QAccessibleInterface* group = accessibleOf(categories);
    REQUIRE(group != nullptr);
    CHECK(group->text(QAccessible::Name).startsWith(QStringLiteral("Category: ")));
    CHECK(group->text(QAccessible::Name).size() > QStringLiteral("Category: ").size());
}

TEST_CASE("Down and Up walk the whole library list, rows below the first screen included", "[app][a11y][a11y-review]") {
    App app(QUrl(), QStringLiteral("library"));
    app.clickIn(QStringLiteral("libraryCategories"), QStringLiteral("Spells"));
    pump(400);
    QQuickItem* list = app.wait(QStringLiteral("libraryList"));
    REQUIRE(list->property("count").toInt() > 40);
    QQuickItem* first = app.find(QStringLiteral("libraryRowTap"), list);
    REQUIRE(first != nullptr);
    first->forceActiveFocus(Qt::TabFocusReason);
    for (int i = 0; i < 35; ++i) {
        QTest::keyClick(app.window, Qt::Key_Down);
        pump(20);
    }
    pump(200);
    QQuickItem* now = app.window->activeFocusItem();
    REQUIRE(now != nullptr);
    CHECK(now->objectName() == QStringLiteral("libraryRowTap"));
    CHECK(now->parentItem()->property("rowIndex").toInt() == 35);
    CHECK(inView(now, list));
    QTest::keyClick(app.window, Qt::Key_Up);
    pump(200);
    CHECK(app.window->activeFocusItem()->parentItem()->property("rowIndex").toInt() == 34);
}

TEST_CASE("Tab scrolls whatever it reaches into view", "[app][a11y][a11y-review]") {
    App app(QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/choices-5e-fighter-L1.json")));
    app.window->resize(1000, 600);
    pump(400);
    // the sheet's columns scroll on their own (2026-11-19): what Tab reaches is checked against the column it is in
    const QList<QQuickItem*> scrolls = {app.wait(QStringLiteral("leftScroll")), app.wait(QStringLiteral("middleScroll")),
                                        app.find(QStringLiteral("rightScroll"))};
    app.window->contentItem()->forceActiveFocus();
    QStringList outOfView;
    int inside = 0;
    for (int i = 0; i < 120; ++i) {
        QTest::keyClick(app.window, Qt::Key_Tab);
        pump(30);
        QQuickItem* now = app.window->activeFocusItem();
        QQuickItem* scroll = nullptr;
        for (QQuickItem* p = now; p && !scroll; p = p->parentItem())
            if (scrolls.contains(p)) scroll = p;
        if (!scroll) continue;
        ++inside;
        if (!inView(now, scroll)) outOfView << describe(now);
    }
    CHECK(inside > 20);
    INFO(outOfView.join(QStringLiteral("\n")).toStdString());
    CHECK(outOfView.isEmpty());
}

TEST_CASE("every radio button or check box made with Tappable reports whether it is picked", "[app][a11y][a11y-review]") {
    // read from the QML itself, so a dialog the window tests never open is covered too
    const QDir qml(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/../../ui/qml"));
    REQUIRE(qml.exists());
    QStringList offenders;
    const QRegularExpression roleRe(QStringLiteral("role: Accessible\\.(RadioButton|CheckBox)"));
    for (const QString& name : qml.entryList({QStringLiteral("*.qml")})) {
        QFile f(qml.filePath(name));
        REQUIRE(f.open(QIODevice::ReadOnly));
        int line = 0;
        for (const QByteArray& raw : f.readAll().split('\n')) {
            ++line;
            const QString text = QString::fromUtf8(raw);
            if (text.contains(QStringLiteral("Tappable {")) && roleRe.match(text).hasMatch() && !text.contains(QStringLiteral("checked:")))
                offenders << name + QStringLiteral(":") + QString::number(line);
        }
    }
    INFO(offenders.join(QStringLiteral(", ")).toStdString());
    CHECK(offenders.isEmpty());
}

// ── small fixes from the review ──────────────────────────────────────────────────────────────────────────────────────────────

namespace {

// the first thing inside `item` the keyboard can stop on (a delegate holds its Tappable as a child)
QQuickItem* tabStopIn(QQuickItem* item) {
    if (item->property("activeFocusOnTab").toBool()) return item;
    for (QQuickItem* c : item->childItems())
        if (QQuickItem* hit = tabStopIn(c)) return hit;
    return nullptr;
}

// a key press as a held key sends it: the system repeats it with the auto-repeat flag set
void pressRepeating(App& app, int key) {
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier, QString(), true, 1);
    QCoreApplication::sendEvent(app.window, &press);
    pump(50);
}

}   // namespace

TEST_CASE("a held key presses a control once, not over and over", "[app][a11y][a11y-small]") {
    // a Tappable: the rail's Characters item
    App app(QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/choices-5e-fighter-L1.json")));
    pump(300);
    app.click(QStringLiteral("navHome"));
    pump(300);
    QQuickItem* characters = app.wait(QStringLiteral("navCharacters"));
    tabStopIn(characters)->forceActiveFocus(Qt::TabFocusReason);
    pressRepeating(app, Qt::Key_Return);
    CHECK_FALSE(characters->property("on").toBool());
    QTest::keyClick(app.window, Qt::Key_Return);
    pump(200);
    CHECK(characters->property("on").toBool());

    // a Toggle
    app.click(QStringLiteral("navSettings"));
    pump(300);
    QQuickItem* toggle = app.wait(QStringLiteral("settingsOnlyProtected"));
    QObject* client = app.engine.singletonInstance<QObject*>("Grimoire", "RoomClientService");
    const bool before = client->property("onlyProtected").toBool();
    toggle->forceActiveFocus(Qt::TabFocusReason);
    pressRepeating(app, Qt::Key_Space);
    CHECK(client->property("onlyProtected").toBool() == before);
    QTest::keyClick(app.window, Qt::Key_Space);
    pump(100);
    CHECK(client->property("onlyProtected").toBool() == !before);
    QTest::keyClick(app.window, Qt::Key_Space);   // put back
    pump(100);

    // a PushButton: Level up… on the sheet
    app.click(QStringLiteral("navCharacters"));
    pump(300);
    QQuickItem* levelUp = app.findAny(QStringLiteral("actLevelUp"));
    if (levelUp) {
        levelUp->forceActiveFocus(Qt::TabFocusReason);
        pressRepeating(app, Qt::Key_Return);
        pump(300);
        CHECK_FALSE(insidePopup(app.window->activeFocusItem()));
    }
}

TEST_CASE("the Builder's step list says which step is current, and About's links say what they are", "[app][a11y][a11y-small]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    flow->setProperty("stepId", "basics");
    pump(300);
    QQuickItem* basics = app.wait(QStringLiteral("stepTap_basics"));
    CHECK(basics->property("checkable").toBool());
    CHECK(basics->property("checked").toBool());
    QQuickItem* other = app.find(QStringLiteral("stepTap_species"));
    REQUIRE(other != nullptr);
    CHECK_FALSE(other->property("checked").toBool());

    App about(QUrl(), QStringLiteral("about"));
    QQuickItem* link = about.wait(QStringLiteral("aboutLink_0"));
    QAccessibleInterface* a = accessibleOf(tabStopIn(link));
    REQUIRE(a != nullptr);
    const QString name = a->text(QAccessible::Name);
    CHECK_FALSE(name.startsWith(QStringLiteral("http")));
    CHECK(name.contains(QStringLiteral("browser")));
}

// FieldText says what is typed only through `edited`: its `text` changes only when the page sets it. A page that reads a field's text and does not
// take `edited` reads what it put there itself, never what was typed. Found 2026-12-05: Room tools' effect name (so "Put it on them" stayed off for
// a named effect) and the secret roll's reason and modifier (the modifier was always 0). Read from the QML, so a dialog no test opens is covered.
TEST_CASE("every text field whose text a page reads takes what is typed", "[app][fields]") {
    const QDir qml(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/../../ui/qml"));
    REQUIRE(qml.exists());
    QStringList offenders;
    const QRegularExpression fieldRe(QStringLiteral("FieldText\\s*\\{"));
    const QRegularExpression idRe(QStringLiteral("\\bid:\\s*(\\w+)"));
    int found = 0;
    for (const QString& name : qml.entryList({QStringLiteral("*.qml")})) {
        QFile f(qml.filePath(name));
        REQUIRE(f.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(f.readAll());
        for (auto it = fieldRe.globalMatch(text); it.hasNext();) {
            const auto m = it.next();
            qsizetype end = m.capturedEnd();   // the block, to its closing brace
            for (int depth = 1; depth > 0 && end < text.size(); ++end) depth += text[end] == u'{' ? 1 : text[end] == u'}' ? -1 : 0;
            const QString block = text.mid(m.capturedStart(), end - m.capturedStart());
            ++found;
            const auto id = idRe.match(block);
            if (!id.hasMatch() || block.contains(QStringLiteral("onEdited"))) continue;
            if (text.contains(QRegularExpression(QStringLiteral("\\b") + id.captured(1) + QStringLiteral("\\.text\\b"))))
                offenders << name + QStringLiteral(":") + id.captured(1);
        }
    }
    CHECK(found > 40);   // the fields were found: QML written another way must not pass by matching nothing
    INFO(offenders.join(QStringLiteral(", ")).toStdString());
    CHECK(offenders.isEmpty());
}
