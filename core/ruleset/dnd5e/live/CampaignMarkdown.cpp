#include "core/ruleset/dnd5e/live/CampaignMarkdown.h"
#include "core/ruleset/dnd5e/live/Campaign.h"

#include <algorithm>
#include <ctime>
#include <map>
#include <set>
#include <sstream>

namespace grimoire {

namespace {

constexpr const char* kForPlayersHeading = "## What players may know";

std::string trimmed(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}
std::string lowered(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    return s;
}
bool startsWith(const std::string& s, const char* with) { return s.rfind(with, 0) == 0; }

std::vector<std::string> linesOf(const std::string& document) {
    std::istringstream in(startsWith(document, "\xEF\xBB\xBF") ? document.substr(3) : document);
    std::vector<std::string> lines;
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    return lines;
}
std::string joined(const std::vector<std::string>& lines) {
    std::string out;
    for (const auto& line : lines) out += line + "\n";
    return trimmed(out);
}

// Says of each line in turn whether it is a heading, which it is not inside a block of code.
class Headings {
public:
    // the level of the heading and its words, or 0
    int read(const std::string& line, std::string& words) {
        const std::string t = trimmed(line);
        if (startsWith(t, "```") || startsWith(t, "~~~")) inCode_ = !inCode_;
        if (inCode_) return 0;
        const size_t level = line.find_first_not_of('#');
        if (level == 0 || level == std::string::npos || level > 6 || (line[level] != ' ' && line[level] != '\t')) return 0;
        words = trimmed(line.substr(level));
        std::erase_if(words, [](char c) { return c == '*' || c == '`' || c == '[' || c == ']'; });
        while (!words.empty() && (words.back() == '#' || words.back() == ' ')) words.pop_back();
        return words.empty() ? 0 : static_cast<int>(level);
    }

private:
    bool inCode_ = false;
};

bool isOneOf(const std::string& word, std::initializer_list<const char*> words) {
    return std::any_of(words.begin(), words.end(), [&](const char* w) { return word == w; });
}

// "PART 8", "Sessions 4-5", "PC 1": a number of something, not a name
bool isNumbered(const std::string& s) {
    const auto space = s.find(' ');
    if (space == std::string::npos || s.find_first_of("0123456789") == std::string::npos) return false;
    return isOneOf(lowered(s.substr(0, space)),
                   {"part", "parts", "chapter", "chapters", "act", "session", "sessions", "scene", "day", "section", "pc", "npc"}) &&
           s.find_first_not_of("0123456789-+. ", space) == std::string::npos;
}

// "Halvard the Third" is spoken of as Halvard, "Ursin, Lord of the Sea" as Ursin; "The King" and "Desert Warlock" are not names cut short
std::string firstNameOf(const std::string& name) {
    const auto space = name.find(' ');
    if (space == std::string::npos) return {};
    std::string first = name.substr(0, space);
    const bool comma = first.back() == ',';
    if (comma) first.pop_back();
    const std::string next = lowered(name.substr(space + 1, name.find(' ', space + 1) - space - 1));
    if (!comma && !isOneOf(next, {"the", "of", "son", "daughter", "de", "von", "van"})) return {};
    if (first.size() < 3 || isOneOf(lowered(first), {"the", "king", "queen", "lord", "lady", "prince", "princess", "house", "order", "captain", "master"}))
        return {};
    return first;
}

struct Heading {
    std::string name;
    std::string also;
    std::string rest;   // what the heading said besides the name
};
Heading headingOf(const std::string& words) {
    for (const char* dash : {" — ", " – ", " - "}) {
        const auto at = words.find(dash);
        if (at == std::string::npos) continue;
        const std::string left = trimmed(words.substr(0, at));
        std::string right = trimmed(words.substr(at + std::string(dash).size()));
        if (left.empty() || right.empty()) break;
        if (isNumbered(left)) return {right, {}, {}};
        for (const auto& [open, close] : {std::pair<std::string, std::string>{"\"", "\""}, {"“", "”"}}) {
            if (right.size() > open.size() + close.size() && startsWith(right, open.c_str()) && right.ends_with(close))
                return {left, trimmed(right.substr(open.size(), right.size() - open.size() - close.size())), {}};
        }
        return {left, {}, right};
    }
    return {words, {}, {}};
}

// what a chapter's pages are, from the chapter's name
std::string kindUnder(const std::string& chapter) {
    const std::string low = lowered(chapter);
    auto says = [&](std::initializer_list<const char*> words) {
        return std::any_of(words.begin(), words.end(), [&](const char* w) { return low.find(w) != std::string::npos; });
    };
    if (says({"npc", "character", "people", "villain"})) return "person";
    if (says({"city", "cities", "town", "village", "location", "places", "regions"})) return "place";
    if (says({"items", "treasure", "loot", "artifact"})) return "thing";
    return "note";
}

// without blank lines at either end and without a rule (---) that only closed the part
std::string sectionText(std::vector<std::string> lines) {
    while (!lines.empty() && (trimmed(lines.back()).empty() || trimmed(lines.back()) == "---")) lines.pop_back();
    return joined(lines);
}

// ── one file as one page ────────────────────────────────────────────────────────────────────────────────────────────────

std::string unquoted(const std::string& value) {
    const std::string s = trimmed(value);
    return s.size() > 1 && (s.front() == '"' || s.front() == '\'') && s.back() == s.front() ? s.substr(1, s.size() - 2) : s;
}

std::vector<std::string> listOf(std::string value) {
    std::vector<std::string> out;
    std::erase_if(value, [](char c) { return c == '[' || c == ']'; });
    std::istringstream in(value);
    for (std::string item; std::getline(in, item, ',');) {
        item = unquoted(item);
        if (!item.empty()) out.push_back(item);
    }
    return out;
}

// The properties Obsidian keeps at the top of a file, between two lines of "---"; they are taken off the lines. Read: aliases, kind and folder.
void takeProperties(std::vector<std::string>& lines, ImportedPage& page) {
    if (lines.empty() || trimmed(lines[0]) != "---") return;
    const auto end = std::find_if(lines.begin() + 1, lines.end(), [](const std::string& l) { return trimmed(l) == "---"; });
    if (end == lines.end()) return;
    std::string key;
    for (auto it = lines.begin() + 1; it != end; ++it) {
        const std::string line = trimmed(*it);
        if (startsWith(line, "- ") && key == "aliases") {
            for (auto& name : listOf(line.substr(2))) page.also.push_back(name);
            continue;
        }
        const auto colon = line.find(':');
        if (colon == std::string::npos) continue;
        key = lowered(trimmed(line.substr(0, colon)));
        const std::string value = trimmed(line.substr(colon + 1));
        if (key == "aliases") page.also = listOf(value);
        if (key == "kind" && isOneOf(value, {"person", "place", "thing", "note"})) page.kind = value;
        if (key == "folder") page.folder = trimmed(unquoted(value));
    }
    lines.erase(lines.begin(), end + 1);
}

// A picture as the first thing in the file, ![[map.png]] or ![map](map.png), is the page's own. Only a plain file name: a document cannot reach
// into another folder.
void takePicture(std::vector<std::string>& lines, ImportedPage& page) {
    const auto it = std::find_if(lines.begin(), lines.end(), [](const std::string& l) { return !trimmed(l).empty(); });
    if (it == lines.end()) return;
    const std::string line = trimmed(*it);
    std::string file;
    if (startsWith(line, "![[") && line.ends_with("]]")) file = line.substr(3, line.size() - 5);
    else if (const auto at = line.find("]("); startsWith(line, "![") && at != std::string::npos && line.back() == ')')
        file = line.substr(at + 2, line.size() - at - 3);
    file = file.substr(0, file.find('|'));
    const auto dot = file.rfind('.');
    if (dot == std::string::npos || file.find_first_of("/\\:") != std::string::npos) return;
    if (!isOneOf(lowered(file.substr(dot + 1)), {"png", "jpg", "jpeg", "webp", "gif", "bmp"})) return;
    page.picture = file;
    lines.erase(lines.begin(), it + 1);
}

// ── writing ─────────────────────────────────────────────────────────────────────────────────────────────────────────────

class FileNames {
public:
    explicit FileNames(std::set<std::string> taken = {}) : taken_(std::move(taken)) {}
    std::string take(const std::string& name) {
        const std::string stem = safeFileName(name);
        std::string one = stem;
        for (int n = 2; !taken_.insert(lowered(one)).second; ++n) one = stem + " " + std::to_string(n);
        return one;
    }

private:
    std::set<std::string> taken_;
};

using Stems = std::map<std::string, std::string>;   // page id -> its file, without the ending
std::string withWrittenLinks(const std::string& text, const Campaign& c, const Stems& stems, const std::string& selfId = {}) {
    std::string out;
    for (const auto& part : linkParts(text, c.pages, selfId)) {
        if (part.pageId.empty()) {
            out += part.source;
            continue;
        }
        std::string shown = part.text;
        std::replace(shown.begin(), shown.end(), '|', '/');
        const std::string& stem = stems.at(part.pageId);
        out += shown == stem ? "[[" + stem + "]]" : "[[" + stem + "|" + shown + "]]";
    }
    return out;
}

std::string dayOf(int64_t seconds) {
    if (seconds <= 0) return {};
    const std::time_t at = seconds;
    std::tm day{};   // the person's own day, as the app shows it
#ifdef _WIN32
    if (localtime_s(&day, &at) != 0) return {};
#else
    if (!localtime_r(&at, &day)) return {};
#endif
    char out[40];
    return std::strftime(out, sizeof out, "%Y-%m-%d", &day) ? out : "";
}

std::string pageFile(const CampaignPage& p, const Campaign& c, const Stems& stems) {
    std::string out = "---\nkind: " + p.kind + "\n";
    if (!p.folder.empty()) out += "folder: \"" + p.folder + "\"\n";
    if (!p.also.empty()) {
        out += "aliases:\n";
        for (const auto& name : p.also) out += "  - \"" + name + "\"\n";
    }
    out += "---\n";
    if (!p.picture.empty()) out += "\n![[" + p.picture + "]]\n";
    if (!p.text.empty()) out += "\n" + withWrittenLinks(p.text, c, stems, p.id) + "\n";
    if (!p.forPlayers.empty()) out += std::string("\n") + kForPlayersHeading + "\n\n" + withWrittenLinks(p.forPlayers, c, stems, p.id) + "\n";
    return out;
}

}   // namespace

std::string safeFileName(const std::string& name) {
    std::string out;
    for (const char c : name) out += static_cast<unsigned char>(c) < 0x20 || std::string("\\/:*?\"<>|#^[]").find(c) != std::string::npos ? '-' : c;
    size_t size = std::min<size_t>(out.size(), 100);
    while (size < out.size() && size > 0 && (static_cast<unsigned char>(out[size]) & 0xC0) == 0x80) --size;
    out.resize(size);
    const auto a = out.find_first_not_of(". ");
    out = a == std::string::npos ? "Page" : out.substr(a, out.find_last_not_of(". ") - a + 1);
    const std::string base = lowered(out.substr(0, out.find('.')));   // Windows keeps these names for devices, with any ending
    const bool device = isOneOf(base, {"con", "prn", "aux", "nul"}) ||
                        (base.size() == 4 && (startsWith(base, "com") || startsWith(base, "lpt")) && base[3] >= '0' && base[3] <= '9');
    return device ? "_" + out : out;
}

std::vector<int> headingCounts(const std::string& document) {
    std::vector<int> counts(6, 0);
    Headings headings;
    std::string words;
    for (const auto& line : linesOf(document))
        if (const int level = headings.read(line, words)) ++counts[static_cast<size_t>(level - 1)];
    return counts;
}

std::vector<ImportedPage> pagesFromMarkdown(const std::string& document, int maxLevel, const std::string& title) {
    std::vector<std::string> lines = linesOf(document);
    ImportedPage first;
    first.name = title;
    takeProperties(lines, first);
    if (maxLevel <= 0) {
        takePicture(lines, first);
        const auto shared = std::find_if(lines.begin(), lines.end(), [](const std::string& l) { return trimmed(l) == kForPlayersHeading; });
        first.forPlayers = shared == lines.end() ? std::string() : joined({shared + 1, lines.end()});
        first.text = joined({lines.begin(), shared});
        return {first};   // an empty file too: in Obsidian that is a note not written yet
    }

    // the document cut at its headings; section 0 is what stands before the first one
    struct Section {
        int level = 0;
        Heading heading;
        std::vector<std::string> lines;
        int parent = -1;
    };
    std::vector<Section> sections(1);
    sections[0].heading.name = title;
    Headings headings;
    std::string words;
    for (const auto& line : lines) {
        const int level = headings.read(line, words);
        if (level == 0 || level > maxLevel) {
            sections.back().lines.push_back(line);
            continue;
        }
        int parent = static_cast<int>(sections.size()) - 1;
        while (parent > 0 && sections[static_cast<size_t>(parent)].level >= level) parent = sections[static_cast<size_t>(parent)].parent;
        sections.push_back({level, headingOf(words), {}, std::max(parent, 0)});
    }

    std::vector<std::string> partsOf(sections.size());   // for each chapter, the pages right under it as a list
    for (size_t i = 1; i < sections.size(); ++i)
        if (sections[i].parent > 0) partsOf[static_cast<size_t>(sections[i].parent)] += "- [[" + sections[i].heading.name + "]]\n";

    std::vector<ImportedPage> pages;
    std::map<std::string, size_t> byName;
    for (size_t i = 0; i < sections.size(); ++i) {
        const Section& s = sections[i];
        std::string text = sectionText(s.lines);
        if (!s.heading.rest.empty()) text = s.heading.rest + (text.empty() ? "" : "\n\n" + text);
        text = trimmed(text + "\n\n" + partsOf[i]);
        if (i == 0 && text.empty()) continue;

        const std::string chapter = s.parent > 0 ? sections[static_cast<size_t>(s.parent)].heading.name : std::string();
        const auto [known, isNew] = byName.emplace(lowered(s.heading.name), pages.size());
        if (!isNew) {   // the same name again: one page, with both texts
            if (!text.empty())
                pages[known->second].text +=
                    (pages[known->second].text.empty() ? "## " : "\n\n## ") + (chapter.empty() ? s.heading.name : chapter) + "\n\n" + text;
            continue;
        }
        ImportedPage page;
        page.name = s.heading.name;
        page.kind = kindUnder(chapter);
        if (!s.heading.also.empty()) page.also.push_back(s.heading.also);
        if (page.kind == "person")
            if (const std::string name = firstNameOf(page.name); !name.empty()) page.also.push_back(name);
        page.text = text;
        pages.push_back(page);
    }
    return pages;
}

std::vector<MarkdownFile> campaignMarkdownFiles(const Campaign& c) {
    FileNames names;
    Stems stems;
    for (const auto& p : c.pages) stems[p.id] = names.take(p.name);
    FileNames directoryNames({"pictures"});   // the pictures' own folder
    std::map<std::string, std::string> directories = {{"", ""}};   // a folder of pages -> what stands before its files' names
    for (const auto& p : c.pages)
        if (!directories.contains(p.folder)) directories[p.folder] = directoryNames.take(p.folder) + "/";
    std::vector<MarkdownFile> files;
    for (const auto& p : c.pages) files.push_back({directories[p.folder] + stems[p.id] + ".md", pageFile(p, c, stems)});

    auto addFile = [&](const std::string& name, const std::string& text) {
        if (!trimmed(text).empty()) files.push_back({names.take(name) + ".md", text});
    };
    std::string quests;
    for (const auto& q : c.quests) {
        quests += "- [" + std::string(q.status == "completed" ? "x" : " ") + "] " + withWrittenLinks(q.title, c, stems);
        if (q.status != "active" && q.status != "completed") quests += " (" + q.status + ")";
        quests += "\n";
        if (!trimmed(q.notes).empty()) quests += "  " + withWrittenLinks(q.notes, c, stems) + "\n";
    }
    addFile("Quests", quests);
    std::string log;
    for (const auto& e : c.sessionLog) {
        const std::string day = dayOf(e.at);
        log += "- " + (day.empty() ? "" : day + ": ") + withWrittenLinks(e.text, c, stems) + "\n";
    }
    addFile("Session log", log);
    std::string own = trimmed(withWrittenLinks(c.description, c, stems));
    if (!trimmed(c.notes).empty()) own += (own.empty() ? "" : "\n\n") + std::string("## Session notes\n\n") + withWrittenLinks(c.notes, c, stems);
    addFile(c.name, own.empty() ? own : own + "\n");
    return files;
}

}   // namespace grimoire
