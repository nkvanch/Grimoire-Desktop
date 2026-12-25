#pragma once

#include "core/io/JsonMembers.h"

#include <cstdint>
#include <string>
#include <vector>

namespace grimoire {

struct Campaign;

// The pages of a campaign: one for each person, place, thing or note the DM keeps, linked to each other by their names. The design and its
// reasons: docs/architecture/CAMPAIGN_PAGES.md.

struct CampaignPage {
    std::string id;
    std::string kind = "note";        // "person" | "place" | "thing" | "note"; another word is kept and treated as a note
    std::string name;
    std::vector<std::string> also;    // other names it goes by; each is a link to it too
    std::string text;                 // the DM's own, in Markdown; never shown to players
    std::string forPlayers;           // what the players may know, in Markdown
    std::string picture;              // the name of a file in the campaigns' picture folder; empty for none
    std::string folder;               // the name of the folder the DM put it in; empty for none
    int64_t updatedAt = 0;
    OrderedJson extra = nullptr;      // members this version does not know, kept and written back
};
OrderedJson pageToJson(const CampaignPage& page);
CampaignPage pageFromJson(const OrderedJson& json);

// The folders of the campaign's pages: those the DM made, in that order, and any other a page names.
std::vector<std::string> foldersOf(const Campaign& campaign);

// One window on a campaign's board: where it lies on the surface, how large it is, and what it shows.
struct BoardWindow {
    std::string id;
    std::string kind;   // "page" | "picture" (of the page `ref`), "note" (its own `text`), "party", "fight", "quests", "log"
    std::string ref;
    std::string text;
    int x = 0;
    int y = 0;
    int w = 320;
    int h = 260;
    OrderedJson extra = nullptr;   // members this version does not know, kept and written back
};
inline constexpr int kBoardMinSize = 160;
inline constexpr int kBoardMaxSize = 3000;
inline constexpr int kBoardReach = 20000;   // how far from the middle a window can lie
OrderedJson boardWindowToJson(const BoardWindow& window);
BoardWindow boardWindowFromJson(const OrderedJson& json);

// A piece of a text: plain, or a link to a page.
struct TextPart {
    std::string text;     // as it is read
    std::string pageId;   // empty for plain text
    std::string source;   // as it was written: "[[Selka|the rider]]" where `text` is "the rider"
};
// The text cut where a page is named. Whole words only, the longest name first; a page never links to itself (`selfId`). People, places and
// things match in any capitals; a note only as it is written, since a note's name ("Goal") is often an ordinary word. [[Name]] and
// [[Name|words]] always link when the page exists. Addresses and written links are left alone.
std::vector<TextPart> linkParts(const std::string& text, const std::vector<CampaignPage>& pages, const std::string& selfId = {});

// The text as Markdown that is safe to draw: page names are links to "page:<id>", a new line stays one, and neither HTML nor a picture named in the
// text gets through, so opening someone's document loads nothing.
std::string pageMarkdown(const std::string& text, const std::vector<CampaignPage>& pages, const std::string& selfId = {});

// Something in a campaign that a page is mentioned in, or that a search found.
struct CampaignHit {
    std::string kind;      // "page" | "quest" | "log" | "fight" | "about" | "notes"
    std::string id;        // empty for "about" and "notes"
    std::string title;
    std::string excerpt;   // the words around what was found; empty when the title says it
};
std::vector<CampaignHit> mentionsOf(const Campaign& campaign, const std::string& pageId);
// What a campaign holds with these words in it: those named so first, then those that say so.
std::vector<CampaignHit> searchCampaign(const Campaign& campaign, const std::string& query);

}   // namespace grimoire
