#pragma once

#include "core/ruleset/dnd5e/live/CampaignPages.h"

#include <string>
#include <vector>

namespace grimoire {

// A campaign's pages from and to Markdown files: a long document split at its headings, or a folder of files that Obsidian opens.

// How many headings the document has of each level: six counts, the first for "#".
std::vector<int> headingCounts(const std::string& document);

struct ImportedPage {
    std::string name;
    std::string kind = "note";
    std::vector<std::string> also;
    std::string text;
    std::string forPlayers;
    std::string picture;   // the name of a picture file beside the document; empty for none
    std::string folder;    // the folder of pages it was in when it was exported; empty for none
};
// The pages of a document: one for every heading of `maxLevel` or higher ("#" is 1), or the whole of it as one page for 0. What stands before the first
// heading is a page named `title`. In a heading "Harun-Va — Guildhall" the name is what stands before the dash, unless that is only a number ("PART 8
// — KEY NPCS"); a nickname in quotes is another name. A name with two headings is one page with both texts, and a chapter lists the pages under it.
std::vector<ImportedPage> pagesFromMarkdown(const std::string& document, int maxLevel, const std::string& title);

// a name a file or folder can have on Windows, Linux and a phone, and that an Obsidian link can hold
std::string safeFileName(const std::string& name);

struct MarkdownFile {
    std::string name;   // "Selka.md", or "Factions/Selka.md" for a page in a folder: safe on every system, no two the same in any capitals
    std::string text;
};
// A file for each page, and one each for the quests, the log and the campaign's own notes when there are any. A page's name in a text is written
// as [[Name]], which Obsidian links by, in whatever folder the file is.
std::vector<MarkdownFile> campaignMarkdownFiles(const Campaign& campaign);

}   // namespace grimoire
