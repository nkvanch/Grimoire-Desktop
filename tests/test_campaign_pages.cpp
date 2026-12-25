// A campaign's pages (people, places, things, notes), the links between them, Markdown in and out, the search, and the board
// (docs/architecture/CAMPAIGN_PAGES.md).
#include "core/ruleset/dnd5e/live/Campaign.h"
#include "core/ruleset/dnd5e/live/CampaignMarkdown.h"
#include "core/ruleset/dnd5e/live/CampaignPages.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <ctime>

using namespace grimoire;

namespace {

CampaignPage page(const std::string& id, const std::string& kind, const std::string& name, std::vector<std::string> also = {}, const std::string& text = "") {
    CampaignPage p;
    p.id = id;
    p.kind = kind;
    p.name = name;
    p.also = std::move(also);
    p.text = text;
    return p;
}

// the text with each link written as <page id:words>
std::string marked(const std::string& text, const std::vector<CampaignPage>& pages, const std::string& self = {}) {
    std::string out;
    for (const auto& part : linkParts(text, pages, self)) out += part.pageId.empty() ? part.text : "<" + part.pageId + ":" + part.text + ">";
    return out;
}

const ImportedPage* named(const std::vector<ImportedPage>& pages, const std::string& name) {
    for (const auto& p : pages)
        if (p.name == name) return &p;
    return nullptr;
}

}   // namespace

TEST_CASE("a page's name written in a text is a link by itself", "[campaign][pages]") {
    const std::vector<CampaignPage> pages = {page("p1", "person", "Selka"), page("p2", "place", "Harun-Va")};
    CHECK(marked("Selka waits in Harun-Va.", pages) == "<p1:Selka> waits in <p2:Harun-Va>.");
    CHECK(marked("selka's debt", pages) == "<p1:selka>'s debt");   // typed in a hurry
    CHECK(marked("Selkana and Trivia", pages) == "Selkana and Trivia");   // whole words only
    CHECK(marked("nothing here", pages) == "nothing here");
    CHECK(marked("", pages).empty());
}

TEST_CASE("the longest name wins, and another name of a page links to it", "[campaign][pages]") {
    const std::vector<CampaignPage> pages = {page("p1", "place", "House Merrow"), page("p2", "person", "Halvard of House Merrow", {"Mr. Quill", "Halvard"})};
    CHECK(marked("Halvard of House Merrow left House Merrow", pages) == "<p2:Halvard of House Merrow> left <p1:House Merrow>");
    CHECK(marked("Mr. Quill, that is Halvard", pages) == "<p2:Mr. Quill>, that is <p2:Halvard>");
}

TEST_CASE("a page never links to itself, and a note links only as it is written", "[campaign][pages]") {
    const std::vector<CampaignPage> pages = {page("p1", "person", "Oswin"), page("p2", "note", "Goal")};
    CHECK(marked("Oswin has a goal: the Goal", pages, "p1") == "Oswin has a goal: the <p2:Goal>");
}

TEST_CASE("brackets name a page too, and one that does not exist is only its words", "[campaign][pages]") {
    const std::vector<CampaignPage> pages = {page("p1", "person", "Selka"), page("p2", "note", "Goal")};
    CHECK(marked("[[selka]] and [[Goal|the aim]] and [[Selka#Past]]", pages) == "<p1:selka> and <p2:the aim> and <p1:Selka>");
    CHECK(marked("[[Nobody]] and ![[map.png]] [[", pages) == "Nobody and map.png [[");
}

TEST_CASE("an address and a written link are left as they are", "[campaign][pages]") {
    const std::vector<CampaignPage> pages = {page("p1", "person", "Selka")};
    CHECK(marked("https://example.com/Selka then Selka", pages) == "https://example.com/Selka then <p1:Selka>");
    CHECK(marked("[about Selka](https://example.com) and Selka", pages) == "[about Selka](https://example.com) and <p1:Selka>");
}

TEST_CASE("letters outside English are part of a word", "[campaign][pages]") {
    const std::vector<CampaignPage> pages = {page("p1", "place", "서울"), page("p2", "person", "Ana")};
    CHECK(marked("서울, 서울에서", pages) == "<p1:서울>, 서울에서");
    CHECK(marked("Anaïs is not Ana", pages) == "Anaïs is not <p2:Ana>");
}

TEST_CASE("a page is drawn without raw HTML and without loading a picture it names", "[campaign][pages][security]") {
    const std::vector<CampaignPage> pages = {page("p1", "person", "Selka")};
    const std::string drawn = pageMarkdown("<img src=\"http://x/y.png\"> ![a](http://x/y.png) Selka", pages);
    CHECK(drawn.find('<') == std::string::npos);
    CHECK(drawn.find("![") == std::string::npos);
    CHECK(drawn.find("[Selka](page:p1)") != std::string::npos);
    CHECK(pageMarkdown("\\![a](http://x/y.png)", pages).find("![") == std::string::npos);   // a backslash typed before it changes nothing
    CHECK(pageMarkdown("Look!Selka", pages).find("![") == std::string::npos);
    // nor does an id someone put in a backup: a page like that is written as plain words
    std::vector<CampaignPage> forged = pages;
    forged[0].id = "p) ![a](http://x/y.png";
    CHECK(pageMarkdown("Ask Selka there", forged) == "Ask Selka there");
    CHECK(linkParts("Ask Selka there", forged).size() == 1);
    forged[0].id = "page_mf3k-9Z";
    CHECK(pageMarkdown("Selka", forged) == "[Selka](page:page_mf3k-9Z)");
    CHECK(pageMarkdown("one\ntwo", {}) == "one  \ntwo");   // a new line stays a new line
}

TEST_CASE("pages are added, changed, removed, and kept over a save and a load", "[campaign][pages]") {
    CampaignBook book;
    const std::string camp = book.create("Ember", 1);
    const std::string a = book.addPage(camp, "person", "  Selka ", 2);
    REQUIRE_FALSE(a.empty());
    CHECK(book.addPage(camp, "person", "   ", 2).empty());   // a page needs a name to be linked by
    CHECK(book.addPage("nope", "person", "X", 2).empty());
    CampaignPage changed = *book.findPage(camp, a);
    CHECK(changed.name == "Selka");
    changed.also = {"The witcher"};
    changed.text = "Owes the king.";
    changed.forPlayers = "A quiet rider.";
    changed.picture = "abc.jpg";
    CHECK(book.updatePage(camp, changed, 3));
    changed.name = " ";
    CHECK_FALSE(book.updatePage(camp, changed, 4));

    const CampaignBook back = CampaignBook::fromJson(book.toJson());
    REQUIRE(back.find(camp)->pages.size() == 1);
    const CampaignPage& p = back.find(camp)->pages[0];
    CHECK(p.id == a);
    CHECK(p.kind == "person");
    CHECK(p.also == std::vector<std::string>{"The witcher"});
    CHECK(p.text == "Owes the king.");
    CHECK(p.forPlayers == "A quiet rider.");
    CHECK(p.picture == "abc.jpg");
    CHECK(p.updatedAt == 3);
    CHECK(book.removePage(camp, a, 5));
    CHECK_FALSE(book.removePage(camp, a, 5));
}

TEST_CASE("a folder is made, renamed with its pages, and deleted without them", "[campaign][pages]") {
    CampaignBook book;
    const std::string camp = book.create("Ember", 1);
    const auto folders = [&] { return foldersOf(*book.find(camp)); };
    CHECK(book.addPageFolder(camp, "  Session 10 ", 2) == "Session 10");
    CHECK(book.addPageFolder(camp, "session 10", 2) == "Session 10");   // the one that is there, in any capitals
    CHECK(book.addPageFolder(camp, "  ", 2).empty());
    CHECK(book.addPageFolder("nope", "A", 2).empty());
    auto pageIn = [&](const char* name, const char* folder) {
        CampaignPage p = *book.findPage(camp, book.addPage(camp, "note", name, 3));
        p.folder = folder;
        REQUIRE(book.updatePage(camp, p, 3));
        return p.id;
    };
    const std::string plan = pageIn("Plan", " SESSION 10");
    const std::string recap = pageIn("Recap", "Session 2");   // a new one, named on the page
    CHECK(book.findPage(camp, plan)->folder == "Session 10");
    CHECK(folders() == std::vector<std::string>{"Session 10", "Session 2"});

    CHECK_FALSE(book.renamePageFolder(camp, "Session 2", "session 10", 4));   // another folder has that name
    CHECK_FALSE(book.renamePageFolder(camp, "Session 2", " ", 4));
    CHECK_FALSE(book.renamePageFolder(camp, "not here", "X", 4));
    CHECK(book.renamePageFolder(camp, "Session 10", "SESSION 10", 4));   // only its capitals
    CHECK(book.renamePageFolder(camp, "Session 2", " Before", 4));
    CHECK(book.findPage(camp, plan)->folder == "SESSION 10");
    CHECK(book.findPage(camp, recap)->folder == "Before");

    book.removePage(camp, recap, 5);
    const CampaignBook back = CampaignBook::fromJson(book.toJson());
    CHECK(foldersOf(*back.find(camp)) == std::vector<std::string>{"SESSION 10", "Before"});   // empty, and still there
    CHECK(back.findPage(camp, plan)->folder == "SESSION 10");
    CHECK(book.removePageFolder(camp, "SESSION 10", 6));
    CHECK_FALSE(book.removePageFolder(camp, "SESSION 10", 6));
    CHECK(book.findPage(camp, plan)->folder.empty());
    CHECK(book.removePageFolder(camp, "Before", 6));
    CHECK_FALSE(book.toJson()["campaigns"][0].contains("pageFolders"));
}

TEST_CASE("a campaign without pages is written as it always was", "[campaign][pages]") {
    CampaignBook book;
    book.create("A", 1);
    const OrderedJson j = book.toJson()["campaigns"][0];
    CHECK_FALSE(j.contains("pages"));
    CHECK_FALSE(j.contains("board"));
    CHECK_FALSE(j.contains("pageFolders"));
    CHECK_FALSE(pageToJson(page("p1", "note", "A")).contains("folder"));
}

TEST_CASE("pages and board entries of the wrong kind are read as nothing, and unknown members are kept", "[campaign][pages][wrong-kinds]") {
    const OrderedJson j = OrderedJson::parse(R"({"next":9,"campaigns":[{"id":"camp1","name":"A",
        "pages":[7,null,{"id":"page2","name":5,"also":"x","text":[1]},{"id":"page3","name":"Selka","also":[1,"Riv"],"mood":"sad","folder":[2]},
                 {"id":"page4","name":"Plan","folder":" Session 5 "}],
        "pageFolders":[4," ","Empty yet"],
        "board":[3,{"id":"win4","kind":"note","x":"left","w":1e99,"glow":true}]}]})");
    const CampaignBook book = CampaignBook::fromJson(j);
    const Campaign& c = book.campaigns.at(0);
    REQUIRE(c.pages.size() == 3);
    CHECK(foldersOf(c) == std::vector<std::string>{"Empty yet", "Session 5"});
    CHECK(c.pages[1].also == std::vector<std::string>{"Riv"});
    REQUIRE(c.board.size() == 1);
    CHECK(c.board[0].x == 0);
    CHECK(c.board[0].w <= kBoardMaxSize);
    const OrderedJson out = book.toJson()["campaigns"][0];
    CHECK(out["pages"][1]["mood"] == "sad");
    CHECK(out["board"][0]["glow"] == true);
}

TEST_CASE("a page says where it is mentioned", "[campaign][pages]") {
    CampaignBook book;
    const std::string camp = book.create("Ember", 1);
    const std::string selka = book.addPage(camp, "person", "Selka", 1);
    const std::string town = book.addPage(camp, "place", "Harun-Va", 1);
    CampaignPage p = *book.findPage(camp, town);
    p.text = "Selka sleeps here.";
    book.updatePage(camp, p, 1);
    const std::string quest = book.addQuest(camp, "Find selka", 1);
    const std::string log = book.addSessionLogEntry(camp, "note", "The party met Selka and left.", 1);
    book.addSessionLogEntry(camp, "note", "Nothing happened.", 1);
    book.setNotes(camp, "Ask what Selka wants", 1);

    const auto found = mentionsOf(*book.find(camp), selka);
    REQUIRE(found.size() == 4);
    CHECK(found[0].kind == "page");
    CHECK(found[0].id == town);
    CHECK(found[0].title == "Harun-Va");
    CHECK(found[1].kind == "quest");
    CHECK(found[1].id == quest);
    CHECK(found[2].kind == "log");
    CHECK(found[2].id == log);
    CHECK(found[2].title == "The party met Selka and left.");
    CHECK(found[3].kind == "notes");
    CHECK(mentionsOf(*book.find(camp), "nope").empty());
}

TEST_CASE("a renamed page keeps the links written with its old name", "[campaign][pages]") {
    CampaignBook book;
    const std::string camp = book.create("Ember", 1);
    const std::string small = book.addPage(camp, "person", "Mr. Thorn", 1);
    CHECK(book.renamePage(camp, small, "Mr. Little", 1));
    CHECK(book.findPage(camp, small)->also.empty());   // nothing was written with the old name
    book.addQuest(camp, "Follow Mr. Little", 1);
    CHECK(book.renamePage(camp, small, " Toren ", 1));
    CHECK(book.findPage(camp, small)->name == "Toren");
    CHECK(book.findPage(camp, small)->also == std::vector<std::string>{"Mr. Little"});
    CHECK(mentionsOf(*book.find(camp), small).size() == 1);
    CHECK_FALSE(book.renamePage(camp, small, "  ", 1));
    CHECK_FALSE(book.renamePage(camp, "nope", "X", 1));
}

TEST_CASE("the campaign is searched by name first and then by what is written", "[campaign][pages]") {
    CampaignBook book;
    const std::string camp = book.create("Ember", 1);
    const std::string town = book.addPage(camp, "place", "Harun-Va", 1);
    CampaignPage p = *book.findPage(camp, town);
    p.text = "A long road leads to where Selka sleeps, behind the market.";
    p.also = {"The Guildhall"};
    book.updatePage(camp, p, 1);
    const std::string selka = book.addPage(camp, "person", "Selka", 1);
    book.addQuest(camp, "Find Selka", 1);
    const auto found = searchCampaign(*book.find(camp), "sel");
    REQUIRE(found.size() == 3);
    CHECK(found[0].id == selka);
    CHECK(found[1].kind == "quest");
    CHECK(found[2].id == town);
    CHECK(found[2].excerpt.find("Selka sleeps") != std::string::npos);
    CHECK(searchCampaign(*book.find(camp), "guildhall").size() == 1);
    CHECK(searchCampaign(*book.find(camp), "  ").empty());
}

TEST_CASE("what a search found is shown as words, without the marks of Markdown", "[campaign][pages]") {
    CampaignBook book;
    const std::string camp = book.create("Ember", 1);
    CampaignPage p = *book.findPage(camp, book.addPage(camp, "place", "Harun-Va", 1));
    p.text = "## Rumors\n\n| Roll | Rumor |\n|---|---|\n| 1 | **Zed** owes [[Selka]] |";
    book.updatePage(camp, p, 1);
    const auto found = searchCampaign(*book.find(camp), "rumors");
    REQUIRE(found.size() == 1);
    CHECK(found[0].excerpt == "Rumors Roll Rumor 1 Zed owes Selka");
}

TEST_CASE("a document is split into pages at its headings", "[campaign][markdown]") {
    const std::string doc = "Before anything.\n\n"
                            "# PART 3 — THE FIVE CITY-PORTS\n\nOne land.\n\n"
                            "## Harun-Va — Guildhall\n\nSmoke.\n\n### Streets\n\nNarrow.\n\n---\n\n"
                            "# PART 8 — KEY NPCS\n\n"
                            "## Halvard the Third of House Merrow — \"Mr. Quill\"\n\nSmiles.\n\n"
                            "## The King\n\nOld.\n"
                            "```\n# not a heading\n```\n"
                            "# PART 13 — RUMOR TABLES\n\n## The King\n\nHe is dead.\n";
    CHECK(headingCounts(doc) == std::vector<int>{3, 4, 1, 0, 0, 0});
    const auto pages = pagesFromMarkdown(doc, 2, "Ember Coast");
    REQUIRE(pages.size() == 7);
    CHECK(pages[0].name == "Ember Coast");
    CHECK(pages[0].text == "Before anything.");

    const ImportedPage* cities = named(pages, "THE FIVE CITY-PORTS");
    REQUIRE(cities);
    CHECK(cities->text == "One land.\n\n- [[Harun-Va]]");   // the parts of a chapter are listed in it

    const ImportedPage* town = named(pages, "Harun-Va");
    REQUIRE(town);
    CHECK(town->kind == "place");
    CHECK(town->text == "Guildhall\n\nSmoke.\n\n### Streets\n\nNarrow.");   // a deeper heading stays in the page; the closing rule goes

    const ImportedPage* peace = named(pages, "Halvard the Third of House Merrow");
    REQUIRE(peace);
    CHECK(peace->kind == "person");
    CHECK(peace->also == std::vector<std::string>{"Mr. Quill", "Halvard"});

    const ImportedPage* king = named(pages, "The King");   // written about twice: one page with both
    REQUIRE(king);
    CHECK(king->text.find("# not a heading") != std::string::npos);
    CHECK(king->text.find("## RUMOR TABLES\n\nHe is dead.") != std::string::npos);
}

TEST_CASE("a document is one page when it is not split, whatever it holds", "[campaign][markdown]") {
    const auto whole = pagesFromMarkdown("\xEF\xBB\xBF# One\r\n\r\ntext\r\n", 0, "My note");
    REQUIRE(whole.size() == 1);
    CHECK(whole[0].name == "My note");
    CHECK(whole[0].text == "# One\n\ntext");
    CHECK(pagesFromMarkdown("", 2, "Empty").empty());
    CHECK(pagesFromMarkdown("", 0, "Not written yet").size() == 1);
    CHECK(pagesFromMarkdown("#hashtag\n#\n", 2, "T").size() == 1);   // neither is a heading with words
}

TEST_CASE("a campaign written as Markdown files reads back as the same pages", "[campaign][markdown]") {
    CampaignBook book;
    const std::string camp = book.create("Ember", 1);
    const std::string selka = book.addPage(camp, "person", "Selka", 1);
    CampaignPage p = *book.findPage(camp, selka);
    p.also = {"The rider"};
    p.text = "Lives in harun-va.\n\nSee [[Harun-Va|the city]].";
    p.forPlayers = "A quiet rider.";
    p.picture = "abc.jpg";
    book.updatePage(camp, p, 1);
    book.addPage(camp, "place", "Harun-Va", 1);
    book.addPage(camp, "note", "What: now?", 1);
    book.addQuest(camp, "Find Selka", 1);
    // just before and just after midnight here: one of them is another day in Greenwich, wherever this runs
    auto at = [](int day, int hour) {
        std::tm t{};
        t.tm_year = 126, t.tm_mon = 11, t.tm_mday = day, t.tm_hour = hour, t.tm_min = 30, t.tm_isdst = -1;
        return static_cast<int64_t>(std::mktime(&t));
    };
    book.addSessionLogEntry(camp, "note", "Met Selka.", at(23, 23));
    book.addSessionLogEntry(camp, "note", "Left.", at(24, 0));

    const auto files = campaignMarkdownFiles(*book.find(camp));
    auto fileNamed = [&](const std::string& name) -> std::string {
        for (const auto& f : files)
            if (f.name == name) return f.text;
        return "missing";
    };
    const std::string text = fileNamed("Selka.md");
    CHECK(text.find("aliases:") != std::string::npos);
    CHECK(text.find("![[abc.jpg]]") != std::string::npos);
    CHECK(text.find("Lives in [[Harun-Va|harun-va]].") != std::string::npos);   // a link by itself here is a written one there
    CHECK(text.find("See [[Harun-Va|the city]].") != std::string::npos);
    CHECK(fileNamed("What- now-.md") != "missing");   // no character a file name cannot hold
    CHECK(fileNamed("Quests.md").find("[[Selka]]") != std::string::npos);
    CHECK(fileNamed("Session log.md") == "- 2026-12-23: Met [[Selka]].\n- 2026-12-24: Left.\n");

    const auto back = pagesFromMarkdown(text, 0, "Selka");
    REQUIRE(back.size() == 1);
    CHECK(back[0].kind == "person");
    CHECK(back[0].also == std::vector<std::string>{"The rider"});
    CHECK(back[0].forPlayers == "A quiet rider.");
    CHECK(back[0].picture == "abc.jpg");
    CHECK(back[0].text == "Lives in [[Harun-Va|harun-va]].\n\nSee [[Harun-Va|the city]].");
}

TEST_CASE("the pages of a folder are written in a folder, by a name that is safe and only its own", "[campaign][markdown][security]") {
    CampaignBook book;
    const std::string camp = book.create("A", 1);
    // the phone app's cases (its src/engine/__tests__/campaignMarkdown.test.ts)
    const std::vector<std::pair<std::string, std::string>> cases = {
        {"Selka", "Session 5: the port"}, {"selka", "../../evil"}, {"Tide", "Pictures"}, {"Ebb", "a/b"}, {"Flow", "A-B"}, {"Loose", ""}};
    for (const auto& [name, folder] : cases) {
        CampaignPage p = *book.findPage(camp, book.addPage(camp, "note", name, 1));
        p.folder = folder;
        if (folder.empty()) p.text = "See Tide.";
        book.updatePage(camp, p, 1);
    }
    const auto files = campaignMarkdownFiles(*book.find(camp));
    std::vector<std::string> names;
    for (const auto& f : files) names.push_back(f.name);
    CHECK(names ==
          std::vector<std::string>{"Session 5- the port/Selka.md", "-..-evil/selka 2.md", "Pictures 2/Tide.md", "a-b/Ebb.md", "A-B 2/Flow.md", "Loose.md"});
    CHECK(files.back().text.find("See [[Tide]].") != std::string::npos);   // Obsidian finds a file by its name in any folder
    for (size_t i = 0; i < files.size(); ++i) CHECK(pagesFromMarkdown(files[i].text, 0, "x")[0].folder == cases[i].second);
}

TEST_CASE("file names are safe on every system and never the same", "[campaign][markdown][security]") {
    CampaignBook book;
    const std::string camp = book.create("A", 1);
    for (const char* name : {"../../evil", "CON", "Quests", "selka", "Selka", "a."}) book.addPage(camp, "note", name, 1);
    std::vector<std::string> names;
    for (const auto& f : campaignMarkdownFiles(*book.find(camp))) names.push_back(f.name);
    for (const auto& n : names) {
        CHECK(n.find('/') == std::string::npos);
        CHECK(n.find('\\') == std::string::npos);
        CHECK(n.rfind("..", 0) != 0);
    }
    CHECK(std::count(names.begin(), names.end(), "CON.md") == 0);
    CHECK(std::count(names.begin(), names.end(), "selka.md") + std::count(names.begin(), names.end(), "Selka.md") == 1);   // Windows sees one name
}

TEST_CASE("the board keeps its windows, and a removed page takes its windows with it", "[campaign][board]") {
    CampaignBook book;
    const std::string camp = book.create("A", 1);
    const std::string page1 = book.addPage(camp, "place", "Town", 1);
    BoardWindow w;
    w.kind = "page";
    w.ref = page1;
    w.x = -40;
    w.y = 25;
    w.w = 300;
    w.h = 200;
    const std::string a = book.addBoardWindow(camp, w, 2);
    w.kind = "note";
    w.ref.clear();
    w.text = "Remember";
    const std::string b = book.addBoardWindow(camp, w, 2);
    REQUIRE(book.find(camp)->board.size() == 2);
    CHECK(book.raiseBoardWindow(camp, a, 3));
    CHECK(book.find(camp)->board.back().id == a);   // the last one is on top
    w = book.find(camp)->board.back();
    w.w = 5;
    w.x = 2000000;
    CHECK(book.updateBoardWindow(camp, w, 3));
    CHECK(book.find(camp)->board.back().w == kBoardMinSize);   // never too small to take hold of, never out of reach
    CHECK(book.find(camp)->board.back().x == kBoardReach);

    const CampaignBook back = CampaignBook::fromJson(book.toJson());
    REQUIRE(back.find(camp)->board.size() == 2);
    CHECK(back.find(camp)->board[0].text == "Remember");

    CHECK(book.removePage(camp, page1, 4));
    REQUIRE(book.find(camp)->board.size() == 1);
    CHECK(book.find(camp)->board[0].id == b);
    CHECK(book.removeBoardWindow(camp, b, 4));
    CHECK_FALSE(book.removeBoardWindow(camp, b, 4));
}
