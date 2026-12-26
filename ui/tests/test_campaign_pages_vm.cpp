// The campaign's pages behind the window: what is kept on disk, pictures, Markdown files in and out, the search, and what the table screen is given
// (docs/architecture/CAMPAIGN_PAGES.md). The rules themselves are tested in tests/test_campaign_pages.cpp.
#include "ui/CampaignPagesModel.h"
#include "ui/CampaignPictures.h"
#include "ui/CampaignViewModel.h"
#include "ui/LiveSession.h"
#include "ui/TableScreenModel.h"
#include "ui/tests/EnvFor.h"

#include "core/ruleset/dnd5e/live/Encounter.h"

#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFile>
#include <QImage>
#include <QLocale>
#include <QScopeGuard>
#include <QTemporaryDir>

namespace {

// a campaign book of its own in a folder that goes away
struct Book {
    QTemporaryDir dir;
    EnvFor file{"GRIMOIRE_CAMPAIGNS_FILE", (dir.path() + QStringLiteral("/campaigns.json")).toUtf8()};
    CampaignViewModel campaigns;
    CampaignPagesModel& pages = *campaigns.pages();
    QString id = campaigns.createCampaign(QStringLiteral("Ember Coast"));
};

QUrl writeText(const QTemporaryDir& dir, const QString& name, const QByteArray& text) {
    QFile out(dir.filePath(name));
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(text);
    return QUrl::fromLocalFile(out.fileName());
}

QUrl writePicture(const QTemporaryDir& dir, const QString& name, QColor colour, QSize size = {400, 300}) {
    QImage image(size, QImage::Format_RGB32);
    image.fill(colour);
    REQUIRE(image.save(dir.filePath(name)));
    return QUrl::fromLocalFile(dir.filePath(name));
}

int keptPictures(const Book& book) { return static_cast<int>(QDir(book.dir.path() + QStringLiteral("/campaign-pictures")).entryList(QDir::Files).size()); }

QStringList namesOf(const QVariantList& rows) {
    QStringList out;
    for (const auto& r : rows) out << r.toMap().value(QStringLiteral("name")).toString();
    return out;
}

}   // namespace

TEST_CASE("a page is saved as it is typed and is there the next time", "[campaign][pages]") {
    Book book;
    const QString selka = book.pages.add(QStringLiteral("person"), QStringLiteral("Selka"));
    CHECK(book.pages.pageId() == selka);
    CHECK(book.pages.add(QStringLiteral("person"), QStringLiteral("  ")).isEmpty());
    book.pages.setText(selka, QStringLiteral("Watches <the> gate."));
    book.pages.setAlso(selka, QStringLiteral(" The rider, , Watcher"));
    book.pages.setText(selka, QStringLiteral("Watches <the> gate."));
    CHECK(book.pages.page().value("text").toString() == QStringLiteral("Watches <the> gate."));
    book.campaigns.addQuest(book.id, QStringLiteral("Find the rider"));

    CampaignViewModel again;
    again.pages()->setPageId(selka);
    const QVariantMap page = again.pages()->page();
    CHECK(page.value("text").toString() == QStringLiteral("Watches <the> gate."));
    CHECK(page.value("also").toString() == QStringLiteral("The rider, Watcher"));
    CHECK(page.value("mentions").toList().size() == 1);
    CHECK(again.pages()->linked(QStringLiteral("<b>Selka</b>")) == QStringLiteral("&lt;b&gt;<a href=\"page:%1\">Selka</a>&lt;/b&gt;").arg(selka));
    CHECK(CampaignPagesModel::pageOfLink(QStringLiteral("page:") + selka) == selka);
    CHECK(CampaignPagesModel::pageOfLink(QStringLiteral("https://example.com")).isEmpty());
}

TEST_CASE("another campaign shows its own pages", "[campaign][pages]") {
    Book book;
    book.pages.add(QStringLiteral("note"), QStringLiteral("One"));
    book.campaigns.createCampaign(QStringLiteral("Other"));
    CHECK(book.pages.pages().isEmpty());
    CHECK(book.pages.pageId().isEmpty());
    book.campaigns.setSelectedId(book.id);
    CHECK(namesOf(book.pages.pages()) == QStringList{QStringLiteral("One")});
}

TEST_CASE("a page's picture is a file beside the campaigns, and goes when no page has it", "[campaign][pages][pictures]") {
    Book book;
    const QString a = book.pages.add(QStringLiteral("place"), QStringLiteral("Town"));
    const QString b = book.pages.add(QStringLiteral("place"), QStringLiteral("Port"));
    const QUrl map = writePicture(book.dir, QStringLiteral("map.png"), Qt::darkGreen, {4000, 1000});
    CHECK(book.pages.setPicture(a, map).isEmpty());
    CHECK(book.pages.setPicture(b, map).isEmpty());
    CHECK(keptPictures(book) == 1);   // the same picture is kept once
    const QString kept = QUrl(book.pages.pageById(a).value("picture").toString()).toLocalFile();
    CHECK(QImage(kept).width() == 2560);   // large enough for a television, no larger
    book.pages.clearPicture(a);
    CHECK(keptPictures(book) == 1);
    book.pages.remove(b);
    CHECK(keptPictures(book) == 0);

    CHECK_FALSE(book.pages.setPicture(a, writeText(book.dir, QStringLiteral("not.png"), "words")).isEmpty());
    CHECK(book.pages.pageById(a).value("picture").toString().isEmpty());
}

TEST_CASE("a picture's name cannot lead out of the folder", "[campaign][pages][security]") {
    Book book;
    writePicture(book.dir, QStringLiteral("secret.png"), Qt::red);
    QDir().mkpath(book.dir.filePath(QStringLiteral("campaign-pictures")));
    CHECK(campaignpictures::pathOf(QStringLiteral("../secret.png")).isEmpty());
    CHECK(campaignpictures::pathOf(book.dir.filePath(QStringLiteral("secret.png"))).isEmpty());
}

TEST_CASE("a backup carries the pages' pictures, and one that was changed is left out", "[campaign][pages][pictures]") {
    grimoire::OrderedJson backup;
    {
        Book book;
        const QString town = book.pages.add(QStringLiteral("place"), QStringLiteral("Town"));
        book.pages.setPicture(town, writePicture(book.dir, QStringLiteral("map.png"), Qt::darkGreen));
        backup = book.campaigns.bookJsonWithPictures();
    }
    REQUIRE(backup["pictures"].size() == 1);
    {
        Book other;
        CHECK(other.campaigns.mergeBook(backup) == 1);
        CHECK(keptPictures(other) == 1);
        CHECK_FALSE(other.campaigns.bookJson().contains("pictures"));   // never in campaigns.json
    }
    backup["pictures"].begin().value() = "AAAA";
    Book third;
    third.campaigns.mergeBook(backup);
    CHECK(keptPictures(third) == 0);
}

TEST_CASE("a phone's backup brings its pictures under the names the phone gave them, and only pictures", "[campaign][pages][pictures]") {
    // the phone names a picture by an id (its keepPicture), not by the content
    const auto book = grimoire::OrderedJson::parse(R"({"next": 1, "campaigns": [{"id": "camp-phone", "name": "The Ash Road", "pages": [
        {"id": "p1", "kind": "place", "name": "Salt Gate", "text": "A door", "picture": "pic_mb1_a2.jpg", "updatedAt": 5},
        {"id": "p2", "kind": "place", "name": "Marsh", "text": "", "picture": "pic_mb1_b3.png", "updatedAt": 5}]}],
        "pictures": {"pic_mb1_a2.jpg": "/9j/4AAQ", "pic_mb1_b3.png": "AAAA", "../pic_mb1_c4.jpg": "/9j/4AAQ", "other.jpg": "/9j/4AAQ"}})");
    Book here;
    CHECK(here.campaigns.mergeBook(book) == 1);
    CHECK_FALSE(campaignpictures::pathOf(QStringLiteral("pic_mb1_a2.jpg")).isEmpty());
    CHECK(keptPictures(here) == 1);   // not the one that is no picture, nor the names that are neither app's
}

TEST_CASE("a document is read, seen as pages, and taken in without those left out or already here", "[campaign][markdown]") {
    Book book;
    book.pages.add(QStringLiteral("person"), QStringLiteral("the king"));
    const QUrl doc = writeText(book.dir, QStringLiteral("Master.md"), "# KEY NPCS\n\n## Selka\n\nWatches.\n\n## The King\n\nOld.\n\n## Bodo\n\nA goblin.\n");
    const QVariantMap read = book.pages.readDocuments({doc});
    CHECK(read.value("error").toString().isEmpty());
    CHECK(read.value("headings").toList() == QVariantList{1, 3, 0});
    const QVariantList rows = book.pages.importPreview(2);
    CHECK(namesOf(rows) == QStringList{QStringLiteral("KEY NPCS"), QStringLiteral("Selka"), QStringLiteral("The King"), QStringLiteral("Bodo")});
    CHECK(rows[2].toMap().value("here").toBool());
    CHECK_FALSE(rows[1].toMap().value("here").toBool());
    CHECK(book.pages.importPages(2, {QStringLiteral("Bodo")}) == 2);
    CHECK(namesOf(book.pages.pages()) == QStringList{QStringLiteral("KEY NPCS"), QStringLiteral("Selka"), QStringLiteral("the king")});
    CHECK(book.pages.importPages(2, {}) == 0);   // the document was taken in: nothing is kept waiting
}

TEST_CASE("a file that is not text is refused with its name", "[campaign][markdown]") {
    Book book;
    const QVariantMap read = book.pages.readDocuments({writeText(book.dir, QStringLiteral("odd.md"), QByteArray("\xff\xfe\x00", 3))});
    CHECK(read.value("error").toString().contains(QStringLiteral("odd.md")));
    CHECK(book.pages.importPreview(1).isEmpty());
}

TEST_CASE("a campaign goes out as a folder and comes back the same, pictures too, and never over an older export", "[campaign][markdown]") {
    Book book;
    const QString selka = book.pages.add(QStringLiteral("person"), QStringLiteral("Selka"));
    book.pages.setText(selka, QStringLiteral("Lives in the port."));
    book.pages.setPicture(selka, writePicture(book.dir, QStringLiteral("face.png"), Qt::blue));
    book.pages.setFolder(selka, QStringLiteral("People"));
    book.pages.add(QStringLiteral("place"), QStringLiteral("The port"));

    QTemporaryDir out;
    const QVariantMap first = book.pages.exportMarkdown(QUrl::fromLocalFile(out.path()));
    REQUIRE(first.value("ok").toBool());
    CHECK(first.value("folder").toString().endsWith(QStringLiteral("/Ember Coast")));
    const QVariantMap second = book.pages.exportMarkdown(QUrl::fromLocalFile(out.path()));
    CHECK(second.value("folder").toString().endsWith(QStringLiteral("/Ember Coast 2")));

    const QString folder = first.value("folder").toString();
    Book other;
    QList<QUrl> files;
    for (const char* name : {"People/Selka.md", "The port.md"}) files << QUrl::fromLocalFile(folder + QLatin1Char('/') + QString::fromLatin1(name));
    other.pages.readDocuments(files);
    CHECK(other.pages.importPages(0, {}) == 2);
    other.pages.setPageId(other.pages.pages().at(0).toMap().value("id").toString());
    CHECK(other.pages.page().value("name").toString() == QStringLiteral("Selka"));
    CHECK(other.pages.page().value("kind").toString() == QStringLiteral("person"));
    CHECK(other.pages.page().value("folder").toString() == QStringLiteral("People"));
    CHECK_FALSE(other.pages.page().value("picture").toString().isEmpty());   // beside the folder of the page's file

    const QVariantMap named = book.pages.exportMarkdown(QUrl::fromLocalFile(out.path()), QStringLiteral(" For: Obsidian "));
    CHECK(named.value("folder").toString().endsWith(QStringLiteral("/For- Obsidian")));
}

TEST_CASE("names with numbers are in number order on a computer with no language set", "[campaign][pages]") {
    const QLocale before;
    const auto restore = qScopeGuard([&before] { QLocale::setDefault(before); });
    QLocale::setDefault(QLocale::c());   // what a Linux computer without LANG has
    Book book;
    for (const char* name : {"PC 10", "PC 2"}) book.pages.add(QStringLiteral("person"), QString::fromLatin1(name));
    for (const char* name : {"Session 10", "Session 2"}) book.pages.addFolder(QString::fromLatin1(name));
    CHECK(namesOf(book.pages.pages()) == QStringList{QStringLiteral("PC 2"), QStringLiteral("PC 10")});
    CHECK(book.pages.folders() == QStringList{QStringLiteral("Session 2"), QStringLiteral("Session 10")});
}

TEST_CASE("folders of pages: listed by number, kept, and what comes in while one is open goes into it", "[campaign][pages]") {
    Book book;
    for (const char* name : {"Session 10", "Session 2", "factions"}) CHECK(book.pages.addFolder(QString::fromLatin1(name)) == QString::fromLatin1(name));
    CHECK(book.pages.folders() == QStringList{QStringLiteral("factions"), QStringLiteral("Session 2"), QStringLiteral("Session 10")});
    CHECK(book.pages.renameFolder(QStringLiteral("factions"), QStringLiteral("session 2")) == QStringLiteral("There is a folder of that name already."));
    CHECK(book.pages.renameFolder(QStringLiteral("factions"), QStringLiteral("Factions")).isEmpty());

    const QString plan = book.pages.add(QStringLiteral("note"), QStringLiteral("Plan"), QStringLiteral("Session 2"));
    CHECK(book.pages.page().value("folder").toString() == QStringLiteral("Session 2"));
    book.pages.setFolder(plan, QStringLiteral("Session 11"));
    CHECK(book.pages.folders().last() == QStringLiteral("Session 11"));
    const QUrl own = writeText(book.dir, QStringLiteral("Guild.md"), "---\nfolder: \"factions\"\n---\nSalt.\n");
    const QUrl none = writeText(book.dir, QStringLiteral("Dunmar.md"), "A port.\n");
    book.pages.readDocuments({own, none});
    CHECK(book.pages.importPages(0, {}, QStringLiteral("Session 2")) == 2);

    CampaignViewModel again;
    QStringList rows;
    for (const auto& p : again.pages()->pages()) rows << p.toMap().value("name").toString() + QLatin1Char('/') + p.toMap().value("folder").toString();
    CHECK(rows == QStringList{QStringLiteral("Dunmar/Session 2"), QStringLiteral("Guild/Factions"), QStringLiteral("Plan/Session 11")});
    again.pages()->removeFolder(QStringLiteral("Session 11"));
    CHECK(again.pages()->pageById(plan).value("folder").toString().isEmpty());
    CHECK(again.pages()->folders().size() == 3);
}

TEST_CASE("the quick search finds what every campaign holds, the open one first", "[campaign][pages]") {
    Book book;
    book.campaigns.addQuest(book.id, QStringLiteral("Find Selka"));
    const QString other = book.campaigns.createCampaign(QStringLiteral("Other"));
    book.pages.add(QStringLiteral("person"), QStringLiteral("Selka"));
    const QVariantList rows = book.pages.search(QStringLiteral("selka"));
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].toMap().value("campaignId").toString() == other);
    CHECK(rows[0].toMap().value("a").toString() == QStringLiteral("Page"));
    CHECK(rows[1].toMap().value("b").toString() == QStringLiteral("Ember Coast"));
    CHECK(book.pages.searchDetail(rows[1].toMap()).value("title").toString() == QStringLiteral("Find Selka"));
}

TEST_CASE("the table is given what the players may know of a page, never the DM's text", "[campaign][table][security]") {
    Book book;
    const QString small = book.pages.add(QStringLiteral("person"), QStringLiteral("Mr. Thorn"));
    book.pages.setText(small, QStringLiteral("SECRET: he ordered it."));
    book.pages.showPage(small);
    CHECK(book.pages.onTable().value("title").toString() == QStringLiteral("Mr. Thorn"));
    CHECK(book.pages.onTable().value("text").toString().isEmpty());
    for (const auto& value : book.pages.onTable()) CHECK_FALSE(value.toString().contains(QStringLiteral("SECRET")));
    book.pages.setForPlayers(small, QStringLiteral("Keeps the ledgers."));
    CHECK(book.pages.onTable().value("text").toString().isEmpty());   // half a sentence is not put on the television
    book.pages.showPage(small);
    CHECK(book.pages.onTable().value("text").toString() == QStringLiteral("Keeps the ledgers."));
    book.pages.showPicture(small);   // it has none: what is shown stays
    CHECK(book.pages.onTable().value("title").toString() == QStringLiteral("Mr. Thorn"));
    book.pages.setPicture(small, writePicture(book.dir, QStringLiteral("face.png"), Qt::blue));
    book.pages.showPicture(small);
    CHECK(book.pages.onTable().value("title").toString().isEmpty());   // a face without its name
    CHECK_FALSE(book.pages.onTable().value("picture").toString().isEmpty());
    book.pages.clearTable();
    CHECK(book.pages.onTable().isEmpty());
}

TEST_CASE("the table follows the fight only while it is open", "[live][table]") {
    grimoire::Encounter e;
    grimoire::Combatant ogre;
    ogre.name = "Ogre";
    ogre.kind = "monster";
    ogre.hp = 17;
    ogre.maxHp = 59;
    ogre.hideHp = true;
    e.add(ogre);
    TableScreenModel table;
    LiveSession::instance().publish(QString::fromStdString(e.toJson().dump()));
    CHECK(table.fight().isEmpty());
    table.setOpen(true);
    REQUIRE(table.fight().value("rows").toList().size() == 1);
    CHECK(table.fight().value("rows").toList()[0].toMap().value("hp").toString() == QStringLiteral("Bloodied"));
    table.setRules({{QStringLiteral("monsterHpDisplay"), QStringLiteral("off")}});
    CHECK(table.fight().value("rows").toList()[0].toMap().value("hp").toString().isEmpty());
    LiveSession::instance().publish(QStringLiteral("not a fight"));
    CHECK(table.fight().isEmpty());
}

TEST_CASE("the board's windows keep where they were put", "[campaign][board]") {
    Book book;
    const QString town = book.pages.add(QStringLiteral("place"), QStringLiteral("Town"));
    int told = 0;
    QObject::connect(&book.pages, &CampaignPagesModel::boardChanged, [&] { ++told; });
    const QString page = book.pages.addWindow(QStringLiteral("page"), town, 10, 20);
    const QString note = book.pages.addWindow(QStringLiteral("note"), QString(), 50, 60);
    CHECK(told == 2);
    book.pages.placeWindow(page, -300, 40, 500, 400);
    book.pages.setWindowText(note, QStringLiteral("Remember the bell"));
    book.pages.raiseWindow(page);
    book.campaigns.addSessionLogEntry(book.id, QStringLiteral("note"), QStringLiteral("typed in the log's own window"));
    CHECK(told == 2);   // a window that is being moved or typed in is not made again under the hand
    CampaignViewModel again;
    REQUIRE(again.pages()->board().size() == 2);
    CHECK(again.pages()->board()[0].toMap().value("text").toString() == QStringLiteral("Remember the bell"));
    CHECK(again.pages()->board()[1].toMap().value("x").toInt() == -300);
    book.pages.remove(town);
    CHECK(book.pages.board().size() == 1);
    book.pages.closeWindow(note);
    CHECK(book.pages.board().isEmpty());
}
