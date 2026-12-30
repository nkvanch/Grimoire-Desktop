// The campaign's pages, its board and the table screen in the real window (docs/architecture/CAMPAIGN_PAGES.md): as a DM uses them, from the
// mouse and from the keyboard, and what the players' screen shows of it.
#include "ui/AppSettings.h"
#include "ui/CampaignPagesModel.h"
#include "ui/CampaignViewModel.h"
#include "ui/LiveSession.h"
#include "ui/tests/AppHarness.h"

#include "core/ruleset/dnd5e/live/Encounter.h"

#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QPalette>
#include <QQmlContext>
#include <QScreen>
#include <QTemporaryDir>

using namespace apptest;

namespace {

CampaignViewModel* campaignsOf(App& app) {
    auto* vm = qobject_cast<CampaignViewModel*>(app.findAny(QStringLiteral("campaignsPage"))->property("viewModel").value<QObject*>());
    REQUIRE(vm != nullptr);
    return vm;
}

// a campaign on its page, with one person and one place written
struct Table {
    App app;
    CampaignViewModel* campaigns = campaignsOf(app);
    CampaignPagesModel* pages = campaigns->pages();
    QString id = campaigns->createCampaign(QStringLiteral("Ember Coast"));
    QString selka = pages->add(QStringLiteral("person"), QStringLiteral("Selka"));
    QString port = pages->add(QStringLiteral("place"), QStringLiteral("The port"));
    Table() {
        pages->setText(selka, QStringLiteral("SECRET: she burned **The port**."));
        pages->setForPlayers(selka, QStringLiteral("Watches the gate."));
        pages->refresh();
        app.click(QStringLiteral("navCampaigns"));
        pump(200);
    }
};

QQuickWindow* tableOf(const App& app) {
    for (QObject* o : app.window->findChildren<QObject*>())
        if (o->objectName() == QStringLiteral("tableScreen")) return qobject_cast<QQuickWindow*>(o);
    return nullptr;
}

// every word drawn on a window
QString wordsOn(const QQuickWindow* window) {
    QString out;
    std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
        if (!item->isVisible()) return;
        out += item->property("text").toString() + QLatin1Char('\n');
        for (QQuickItem* child : item->childItems()) walk(child);
    };
    walk(window->contentItem());
    return out;
}

void fightWithAHiddenOgre() {
    grimoire::Encounter e;
    e.name = "SECRET ambush";
    grimoire::Combatant ogre;
    ogre.name = "Ogre";
    ogre.kind = "monster";
    ogre.hp = 17;
    ogre.maxHp = 59;
    ogre.hideHp = true;
    e.add(ogre);
    LiveSession::instance().publish(QString::fromStdString(e.toJson().dump()));
}

}   // namespace

TEST_CASE("a page is made, written, left and read again", "[app][campaign][pages]") {
    Table t;
    t.app.click(QStringLiteral("openPages"));
    t.app.click(QStringLiteral("newPage"));
    t.app.type(QStringLiteral("newPageName"), QStringLiteral("Bodo"));
    t.app.click(QStringLiteral("newPageCreate"));
    QQuickItem* box = t.app.wait(QStringLiteral("pageText"));
    // the typed words stay when the box loses the focus, and go to this page only
    QQuickItem* area = nullptr;
    std::function<void(QQuickItem*)> walk = [&](QQuickItem* i) {
        if (i->inherits("QQuickTextArea") && i->isVisible()) area = i;
        for (QQuickItem* c : i->childItems()) walk(c);
    };
    walk(box);
    REQUIRE(area != nullptr);
    t.app.click(area);
    for (char c : QByteArray("Owes Selka")) QTest::keyClick(t.app.window, c);
    t.app.click(QStringLiteral("pageAlso"));
    CHECK(area->property("text").toString() == QStringLiteral("Owes Selka"));
    t.app.type(QStringLiteral("pageAlso"), QStringLiteral("The goblin"));
    t.pages->setPageId(t.pages->pageId());
    t.app.click(QStringLiteral("pageEdit"));
    CHECK(t.app.wait(QStringLiteral("pageDrawn"))->property("drawn").toString().contains(QStringLiteral("(page:") + t.selka));
    CHECK(t.pages->page().value("also").toString() == QStringLiteral("The goblin"));
    // the page it names is one press away, and says who names it
    t.app.click(QStringLiteral("pageLink"));
    CHECK(t.pages->pageId() == t.selka);
    CHECK(t.app.wait(QStringLiteral("pageMention")) != nullptr);
}

// Audit of 2026-12-28, 18: the line lay under the "New folder" button
TEST_CASE("a campaign without pages says so under its folder buttons", "[app][campaign][pages][audit]") {
    App app;
    campaignsOf(app)->createCampaign(QStringLiteral("Empty Coast"));
    app.click(QStringLiteral("navCampaigns"));
    app.click(QStringLiteral("openPages"));
    QQuickItem* button = app.wait(QStringLiteral("newFolder"));
    QQuickItem* line = app.findText(QStringLiteral("No pages yet."));
    REQUIRE(line != nullptr);
    CHECK(line->mapToScene(QPointF(0, 0)).y() >= button->mapToScene(QPointF(0, button->height())).y());
}

TEST_CASE("a box left by picking another page keeps its words for its own page", "[app][campaign][pages]") {
    Table t;
    t.app.click(QStringLiteral("openPages"));
    t.pages->setPageId(t.selka);
    pump(100);
    t.app.click(QStringLiteral("pageEdit"));
    t.app.type(QStringLiteral("pageAlso"), QStringLiteral("The rider"));
    t.app.click(t.app.findText(QStringLiteral("The port"), t.app.wait(QStringLiteral("pageList"))));
    CHECK(t.pages->pageId() == t.port);
    CHECK(t.pages->pageById(t.selka).value("also").toString() == QStringLiteral("The rider"));
    CHECK(t.pages->pageById(t.port).value("also").toString().isEmpty());
}

TEST_CASE("a folder is made on the list, a page is moved into it, and deleting it keeps the page", "[app][campaign][pages]") {
    Table t;
    t.app.click(QStringLiteral("openPages"));
    CHECK_FALSE(t.app.shown(QStringLiteral("renameFolder")));
    t.app.click(QStringLiteral("newFolder"));
    t.app.type(QStringLiteral("nameField"), QStringLiteral("Session 5"));
    t.app.click(QStringLiteral("nameSave"));
    QQuickItem* list = t.app.wait(QStringLiteral("pageList"));
    CHECK(t.app.findText(QStringLiteral("Nothing in this folder yet."), list) != nullptr);   // it opens
    t.app.click(QStringLiteral("newPage"));
    t.app.type(QStringLiteral("newPageName"), QStringLiteral("Plan"));
    t.app.click(QStringLiteral("newPageCreate"));
    CHECK(t.pages->page().value("folder").toString() == QStringLiteral("Session 5"));
    CHECK(list->property("count").toInt() == 1);

    // another page is moved from its own form, and to a folder that is new
    t.pages->setPageId(t.selka);
    t.app.click(QStringLiteral("pageNewFolder"));
    t.app.type(QStringLiteral("nameField"), QStringLiteral("Factions"));
    t.app.click(QStringLiteral("nameSave"));
    CHECK(t.pages->pageById(t.selka).value("folder").toString() == QStringLiteral("Factions"));
    t.app.clickIn(QStringLiteral("pageFolder"), QStringLiteral("Session 5"));
    CHECK(t.pages->pageById(t.selka).value("folder").toString() == QStringLiteral("Session 5"));
    CHECK(list->property("count").toInt() == 2);

    t.app.click(QStringLiteral("renameFolder"));
    t.app.type(QStringLiteral("nameField"), QStringLiteral("factions"));
    t.app.click(QStringLiteral("nameSave"));
    CHECK(t.app.findText(QStringLiteral("There is a folder of that name already.")) != nullptr);
    t.app.type(QStringLiteral("nameField"), QStringLiteral("Session 6"));
    t.app.click(QStringLiteral("nameSave"));
    CHECK(t.pages->folders() == QStringList{QStringLiteral("Factions"), QStringLiteral("Session 6")});
    CHECK(list->property("count").toInt() == 2);   // still the open one
    t.app.click(QStringLiteral("deleteFolder"));
    t.app.click(QStringLiteral("askGo"));
    CHECK(t.pages->folders() == QStringList{QStringLiteral("Factions")});
    CHECK(list->property("count").toInt() == 3);
}

TEST_CASE("the export asks what its new folder is called", "[app][campaign][markdown]") {
    Table t;
    t.app.click(QStringLiteral("openPages"));
    t.app.click(QStringLiteral("exportPagesButton"));
    CHECK(t.app.wait(QStringLiteral("nameField"))->property("text").toString() == QStringLiteral("Ember Coast"));
    QTemporaryDir out;
    // the system's own window that asks where is not opened in a test: this is what it calls
    QMetaObject::invokeMethod(t.app.findAny(QStringLiteral("campaignsPage")), "exportPages", Q_ARG(QVariant, QUrl::fromLocalFile(out.path())),
                              Q_ARG(QVariant, QStringLiteral("For Obsidian")));
    CHECK(QFile::exists(out.filePath(QStringLiteral("For Obsidian/Selka.md"))));
    CHECK(t.app.text(QStringLiteral("pagesNote")).contains(QStringLiteral("For Obsidian")));
}

TEST_CASE("a name in the session log opens its page", "[app][campaign][pages]") {
    Table t;
    t.campaigns->addSessionLogEntry(t.id, QStringLiteral("note"), QStringLiteral("Selka"));
    pump(200);
    QQuickItem* line = t.app.wait(QStringLiteral("logText"));
    t.app.reveal(line);
    QTest::mouseClick(t.app.window, Qt::LeftButton, Qt::NoModifier, line->mapToScene(QPointF(8, line->height() / 2)).toPoint());
    pump(200);
    CHECK(t.pages->pageId() == t.selka);
    CHECK(t.app.shown(QStringLiteral("campaignPagesView")));
    t.app.click(QStringLiteral("campaignBack"));
    CHECK_FALSE(t.app.shown(QStringLiteral("campaignPagesView")));
    CHECK(t.app.shown(QStringLiteral("campaignDescription")));   // the campaign's own page is as it was
}

TEST_CASE("a link in a page is drawn in the theme's own colour", "[app][campaign][pages]") {
    Table t;
    auto& settings = *t.app.engine.rootContext()->contextProperty(QStringLiteral("appSettings")).value<AppSettings*>();
    const QString before = settings.theme();
    const auto links = [] { return QGuiApplication::palette().color(QPalette::Link); };
    settings.setTheme(QStringLiteral("dark"));
    pump(50);
    const QColor dark = links();
    CHECK(dark == t.app.window->property("linkColour").value<QColor>());
    settings.setTheme(QStringLiteral("light"));
    pump(50);
    CHECK(links() == t.app.window->property("linkColour").value<QColor>());
    CHECK(links() != dark);
    settings.setTheme(before);   // the setting is kept in a file the next test reads
}

TEST_CASE("the quick search finds a page and opens it", "[app][campaign][pages]") {
    Table t;
    t.app.click(QStringLiteral("navHome"));
    QTest::keyClick(t.app.window, Qt::Key_K, Qt::ControlModifier);
    pump(200);
    for (char c : QByteArray("selka")) QTest::keyClick(t.app.window, c);
    pump(200);
    CHECK(t.app.findText(QStringLiteral("Start a homebrew copy")) == nullptr);   // it did nothing here
    QTest::keyClick(t.app.window, Qt::Key_Return);
    pump(300);
    CHECK(t.app.shown(QStringLiteral("campaignPagesView")));
    CHECK(t.pages->pageId() == t.selka);
}

TEST_CASE("a board window is laid down, moved and sized by mouse and keyboard, and stays there", "[app][campaign][board]") {
    Table t;
    t.app.click(QStringLiteral("openBoard"));
    t.app.click(QStringLiteral("boardAdd_note"));
    REQUIRE(t.pages->board().size() == 1);
    QQuickItem* note = t.app.wait(QStringLiteral("boardWindow"));
    const QPoint bar = note->mapToScene(QPointF(40, 16)).toPoint();
    const int x = static_cast<int>(note->x()), w = static_cast<int>(note->width());
    QTest::mousePress(t.app.window, Qt::LeftButton, Qt::NoModifier, bar);
    for (int step = 1; step <= 10; ++step) QTest::mouseMove(t.app.window, bar + QPoint(step * 10, step * 4), 5);
    QTest::mouseRelease(t.app.window, Qt::LeftButton, Qt::NoModifier, bar + QPoint(100, 40));
    pump(100);
    CHECK(note->x() > x + 60);
    const QString id = t.pages->board()[0].toMap().value("id").toString();
    const auto kept = [&] {
        CampaignViewModel* vm = t.campaigns;
        for (const auto& row : vm->pages()->board())
            if (row.toMap().value("id").toString() == id) return row.toMap();
        return QVariantMap();
    };
    t.pages->refresh();
    CHECK(kept().value("x").toInt() == qRound(note->x()));
    // the keyboard does the same from the bar
    const int moved = kept().value("x").toInt();
    t.app.click(QStringLiteral("boardZoom"));
    QQuickItem* handle = nullptr;
    for (QQuickItem* child : note->childItems())
        if (child->activeFocusOnTab()) handle = child;
    REQUIRE(handle != nullptr);
    handle->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(t.app.window, Qt::Key_Left);
    QTest::keyClick(t.app.window, Qt::Key_Right, Qt::ShiftModifier);
    t.pages->refresh();
    CHECK(kept().value("x").toInt() == moved - 20);
    CHECK(kept().value("w").toInt() == w + 20);
    t.app.click(QStringLiteral("windowClose"));
    CHECK(t.pages->board().isEmpty());
}

TEST_CASE("every kind of window opens with something in it, and a name on one lays its page beside it", "[app][campaign][board]") {
    Table t;
    t.campaigns->addQuest(t.id, QStringLiteral("Find Selka"));
    t.app.click(QStringLiteral("openBoard"));
    for (const char* kind : {"note", "party", "fight", "quests", "log"}) t.app.click(QStringLiteral("boardAdd_") + QString::fromLatin1(kind));
    t.app.click(QStringLiteral("boardAdd_party"));
    CHECK(t.pages->board().size() == 5);   // a second press only brings the party to the front
    t.app.click(QStringLiteral("boardAddPage"));
    t.app.type(QStringLiteral("boardPageSearch"), QStringLiteral("selka"));
    t.app.click(QStringLiteral("boardPagePick"));
    CHECK(t.pages->board().size() == 6);
    // each in a place of its own
    QList<QRect> places;
    for (const QVariant& v : t.pages->board()) {
        const QVariantMap w = v.toMap();
        const QRect here(w["x"].toInt(), w["y"].toInt(), w["w"].toInt(), w["h"].toInt());
        for (const QRect& other : places) CHECK_FALSE(here.intersects(other));
        places << here;
    }
    // typing in the log's window, brought to the front first: the window stays, with the focus in it
    t.app.click(QStringLiteral("boardAdd_log"));
    t.app.type(QStringLiteral("boardLogField"), QStringLiteral("They met"));
    QTest::keyClick(t.app.window, Qt::Key_Return);
    pump(100);
    CHECK(t.app.wait(QStringLiteral("boardLogField"))->hasActiveFocus());
    CHECK(t.campaigns->selected().value("sessionLog").toList().size() == 1);
    t.app.click(QStringLiteral("boardFit"));
    const double zoom = t.app.wait(QStringLiteral("campaignBoard"))->property("zoom").toDouble();
    CHECK(zoom > 0.2);
    CHECK(zoom <= 1);
}

TEST_CASE("the table screen shows what the players may know and nothing else", "[app][campaign][table][security]") {
    Table t;
    fightWithAHiddenOgre();
    t.app.click(QStringLiteral("openPages"));
    t.pages->setPageId(t.selka);
    pump(100);
    QQuickWindow* table = tableOf(t.app);
    REQUIRE(table != nullptr);
    CHECK_FALSE(table->isVisible());
    t.app.click(QStringLiteral("pageShow"));
    REQUIRE(waitFor([&] { return table->isVisible(); }));
    pump(200);
    const QString words = wordsOn(table);
    CHECK(words.contains(QStringLiteral("Selka")));
    CHECK(words.contains(QStringLiteral("Watches the gate.")));
    CHECK(words.contains(QStringLiteral("Ogre")));
    CHECK(words.contains(QStringLiteral("Bloodied")));
    CHECK_FALSE(words.contains(QStringLiteral("SECRET")));
    CHECK_FALSE(words.contains(QStringLiteral("17")));
    t.app.window->requestActivate();
    t.app.click(QStringLiteral("tableFight"));
    CHECK_FALSE(wordsOn(table).contains(QStringLiteral("Ogre")));
    t.app.click(QStringLiteral("tableClear"));
    CHECK_FALSE(wordsOn(table).contains(QStringLiteral("Selka")));
    CHECK(wordsOn(table).contains(QStringLiteral("Ember Coast")));
    // closing Grimoire closes it too: alone it would keep the program running
    t.app.window->close();
    pump(100);
    CHECK_FALSE(table->isVisible());
}

// one monitor in an ordinary run; with two, QT_QPA_PLATFORM=offscreen:configfile=ui/tests/fixtures/two-screens.json
TEST_CASE("the table screen takes the other monitor when there is one", "[app][campaign][table]") {
    Table t;
    QQuickWindow* table = tableOf(t.app);
    t.app.click(QStringLiteral("tableToggle"));
    REQUIRE(waitFor([&] { return table->isVisible(); }));
    const bool two = QGuiApplication::screens().size() > 1;
    CHECK((table->screen() != t.app.window->screen()) == two);
    CHECK((table->visibility() == QWindow::FullScreen) == two);
    // F11 takes and leaves the whole screen, wherever it is
    table->requestActivate();
    REQUIRE(QTest::qWaitForWindowActive(table));
    QTest::keyClick(table, Qt::Key_F11);
    CHECK((table->visibility() == QWindow::FullScreen) == !two);
}

TEST_CASE("a document's pages are seen before they come in", "[app][campaign][markdown]") {
    Table t;
    QTemporaryDir dir;
    QFile doc(dir.filePath(QStringLiteral("Master.md")));
    REQUIRE(doc.open(QIODevice::WriteOnly));
    doc.write("# KEY NPCS\n\n## Selka\n\nOld.\n\n## Bodo\n\nA goblin.\n\n## Harun-Va\n\nWatches the sky.\n");
    doc.close();
    t.app.click(QStringLiteral("openPages"));
    QObject* dialog = nullptr;
    for (QObject* o : t.app.window->findChildren<QObject*>())
        if (QString::fromLatin1(o->metaObject()->className()).startsWith(QStringLiteral("ImportPagesDialog"))) dialog = o;
    REQUIRE(dialog != nullptr);
    QMetaObject::invokeMethod(dialog, "read", Q_ARG(QVariant, QVariant::fromValue(QList<QUrl>{QUrl::fromLocalFile(doc.fileName())})));
    pump(300);
    CHECK(t.app.findText(QStringLiteral("Bring in 3 pages")) != nullptr);   // the chapter and the two that are not here yet
    CHECK(t.app.findText(QStringLiteral("Here already, left as it is")) != nullptr);
    t.app.clickText(QStringLiteral("Bodo"));
    t.app.click(QStringLiteral("importGo"));
    CHECK(t.pages->pages().size() == 4);
    CHECK(t.app.text(QStringLiteral("pagesNote")) == QStringLiteral("2 pages came in."));
}

// not a check: the pages, the board and the table screen as PNG files in GRIMOIRE_SHOT_DIR, filled from the document GRIMOIRE_SHOT_DOC names
TEST_CASE("pictures of the campaign pages", "[.][screenshots-pages]") {
    const QString dir = qEnvironmentVariable("GRIMOIRE_SHOT_DIR") + QLatin1Char('/');
    const QUrl doc = QUrl::fromLocalFile(qEnvironmentVariable("GRIMOIRE_SHOT_DOC"));
    Table t;
    const auto shot = [&](QQuickWindow* window, const char* name) {
        pump(500);   // stays: a picture once it has drawn, not a check of it
        CHECK(window->grabWindow().save(dir + QString::fromLatin1(name) + QStringLiteral(".png")));
    };
    t.app.window->resize(1360, 820);
    REQUIRE(t.pages->readDocuments({doc}).value("error").toString().isEmpty());
    t.pages->importPages(2, {});
    {
        QFile list(dir + QStringLiteral("links.txt"));
        REQUIRE(list.open(QIODevice::WriteOnly));
        for (const auto& row : t.pages->pages()) {
            const QVariantMap page = t.pages->pageById(row.toMap().value("id").toString());
            QStringList in;
            for (const auto& m : page.value("mentions").toList()) in << m.toMap().value("title").toString();
            list.write((page.value("name").toString() + QStringLiteral(" | ") + page.value("kind").toString() + QStringLiteral(" | ") +
                        page.value("also").toString() + QStringLiteral(" | ") + QString::number(in.size()) + QStringLiteral(" | ") +
                        in.join(QStringLiteral("; ")).left(160) + QLatin1Char('\n'))
                           .toUtf8());
        }
    }
    t.campaigns->addQuest(t.id, QStringLiteral("Find Selka"));
    t.campaigns->addSessionLogEntry(t.id, QStringLiteral("note"), QStringLiteral("They met Selka at The port."));
    shot(t.app.window, "campaign");
    t.app.click(QStringLiteral("openPages"));
    shot(t.app.window, "pages-none");
    t.pages->setPageId(t.pages->pages().at(t.pages->pages().size() / 2).toMap().value("id").toString());
    shot(t.app.window, "pages-one");
    // folders: the list with a long name in it, one open, the form of a page in one, and the export's question
    t.pages->setFolder(t.selka, QStringLiteral("Session 5"));
    t.pages->setFolder(t.port, QStringLiteral("Everything the party has not found out yet"));
    shot(t.app.window, "folders-all");
    t.app.clickIn(QStringLiteral("folderList"), QStringLiteral("Session 5"));
    t.pages->setPageId(t.selka);
    t.app.click(QStringLiteral("pageEdit"));
    shot(t.app.window, "folders-one");
    t.app.click(QStringLiteral("exportPagesButton"));
    shot(t.app.window, "folders-export");
    QTest::keyClick(t.app.window, Qt::Key_Escape);
    t.app.clickIn(QStringLiteral("folderList"), QStringLiteral("All pages"));
    t.app.click(QStringLiteral("pageEdit"));
    auto& theme = *t.app.engine.rootContext()->contextProperty(QStringLiteral("appSettings")).value<AppSettings*>();
    const QString themeBefore = theme.theme();
    theme.setTheme(QStringLiteral("light"));
    shot(t.app.window, "pages-light");
    theme.setTheme(QStringLiteral("dark"));
    t.app.window->resize(880, 540);
    shot(t.app.window, "pages-small");
    t.app.click(QStringLiteral("navLiveplay"));
    shot(t.app.window, "live-small");
    t.app.click(QStringLiteral("navCampaigns"));
    t.app.click(QStringLiteral("campaignBack"));
    t.app.click(QStringLiteral("openBoard"));
    shot(t.app.window, "board-small");
    t.app.window->resize(1360, 820);
    pump(200);
    t.app.click(QStringLiteral("campaignBack"));
    t.app.click(QStringLiteral("openBoard"));
    fightWithAHiddenOgre();
    t.pages->addWindow(QStringLiteral("page"), t.selka, 0, 0);
    t.pages->addWindow(QStringLiteral("page"), t.pages->pages().at(5).toMap().value("id").toString(), 400, 0);
    t.pages->addWindow(QStringLiteral("quests"), QString(), 800, 0);
    t.pages->addWindow(QStringLiteral("log"), QString(), 800, 400);
    t.pages->addWindow(QStringLiteral("fight"), QString(), 1160, 0);
    t.pages->addWindow(QStringLiteral("note"), QString(), 60, 440);
    t.app.click(QStringLiteral("boardFit"));
    shot(t.app.window, "board");
    t.pages->showPage(t.selka);
    t.app.click(QStringLiteral("tableToggle"));
    QQuickWindow* table = tableOf(t.app);
    table->resize(1280, 720);
    shot(table, "table");
    theme.setTheme(themeBefore);
}
