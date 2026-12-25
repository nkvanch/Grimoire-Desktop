#include "core/ruleset/dnd5e/live/CampaignPages.h"
#include "core/io/UnknownMembers.h"
#include "core/ruleset/dnd5e/live/Campaign.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <regex>

namespace grimoire {

namespace {

std::string trimmed(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
std::string lowered(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), lower);
    return s;
}

// Part of a word: a letter or digit, or a byte of a letter outside English. The dashes and quotes of U+2000..U+206F and the signs of U+0080..U+00BF
// are not letters, so "Selka’s" and "Selka—" still name Selka.
bool wordAt(const std::string& s, size_t i) {
    if (i >= s.size()) return false;
    const auto b = static_cast<unsigned char>(s[i]);
    if (b < 0x80) return (b >= '0' && b <= '9') || (lower(s[i]) >= 'a' && lower(s[i]) <= 'z') || b == '_';
    if (b == 0xC2) return false;
    if (b == 0xE2 && i + 1 < s.size()) return static_cast<unsigned char>(s[i + 1]) > 0x81;
    return true;
}
// An id of the kind both apps make ("page7", "page_mf3k_x1"). One from a backup is written into a link, so one that could end the link is not linked.
bool linkableId(const std::string& id) {
    return std::all_of(id.begin(), id.end(), [](unsigned char c) { return c < 0x80 && (std::isalnum(c) || c == '_' || c == '-'); });
}
bool wordBefore(const std::string& s, size_t i) {
    if (i == 0) return false;
    size_t start = i - 1;
    while (start > 0 && (static_cast<unsigned char>(s[start]) & 0xC0) == 0x80) --start;   // the first byte of the letter before
    return wordAt(s, start);
}

struct Name {
    std::string low;
    std::string written;
    const CampaignPage* page;
    bool anyCapitals;
};

// every name and other name, by its first byte, the longest first
using Names = std::array<std::vector<Name>, 256>;
Names namesOf(const std::vector<CampaignPage>& pages) {
    Names names;
    for (const auto& p : pages) {
        const bool any = p.kind == "person" || p.kind == "place" || p.kind == "thing";
        auto add = [&](const std::string& name) {
            const std::string written = trimmed(name);
            if (written.empty()) return;
            const std::string low = lowered(written);
            names[static_cast<unsigned char>(low[0])].push_back({low, written, &p, any});
        };
        add(p.name);
        for (const auto& other : p.also) add(other);
    }
    for (auto& bucket : names) std::stable_sort(bucket.begin(), bucket.end(), [](const Name& a, const Name& b) { return a.low.size() > b.low.size(); });
    return names;
}

const Name* nameAt(const std::string& text, const std::string& low, size_t i, const Names& names) {
    for (const auto& n : names[static_cast<unsigned char>(low[i])]) {
        if (low.compare(i, n.low.size(), n.low) != 0) continue;
        if (!n.anyCapitals && text.compare(i, n.written.size(), n.written) != 0) continue;
        if (wordAt(text, i) && wordBefore(text, i)) continue;
        const size_t end = i + n.low.size();
        if (wordBefore(text, end) && wordAt(text, end)) continue;
        return &n;
    }
    return nullptr;
}

// the page that brackets name, in any capitals, or null
const CampaignPage* pageNamed(const std::string& name, const Names& names) {
    const std::string low = lowered(trimmed(name));
    if (low.empty()) return nullptr;
    for (const auto& n : names[static_cast<unsigned char>(low[0])])
        if (n.low == low) return n.page;
    return nullptr;
}

// How many bytes from `i` are an address or a written link, [words](address), to be left as they are; 0 when neither starts here.
size_t addressAt(const std::string& s, size_t i) {
    if (s.compare(i, 7, "http://") == 0 || s.compare(i, 8, "https://") == 0) {
        const size_t end = s.find_first_of(" \t\r\n)>\"", i);
        return (end == std::string::npos ? s.size() : end) - i;
    }
    if (s[i] != '[') return 0;
    const size_t close = s.find_first_of("]\n", i + 1);
    if (close == std::string::npos || s[close] != ']' || close + 1 >= s.size() || s[close + 1] != '(') return 0;
    const size_t end = s.find_first_of(")\n", close);
    return end == std::string::npos || s[end] != ')' ? 0 : end + 1 - i;
}

std::string escapedLinkText(const std::string& s) {
    std::string out;
    for (const char c : s) {
        if (c == '<') {
            out += "&lt;";
            continue;
        }
        if (std::string("\\[]*_`").find(c) != std::string::npos) out += '\\';
        out += c;
    }
    return out;
}

// Markdown as words on one line, its marks taken out
std::string wordsOf(const std::string& text) {
    static const std::regex heading("(^|\\n)#+ "), marks("\\*+|`+|\\[\\[|\\]\\]|-{3,}"), gaps("[| \\t\\r\\n]+");
    return trimmed(std::regex_replace(std::regex_replace(std::regex_replace(text, heading, "$1"), marks, ""), gaps, " "));
}

// about `size` bytes of the text around `at`, on one line, cut between letters
std::string excerptOf(const std::string& text, size_t at = 0, size_t size = 90) {
    size_t from = at > size / 3 ? at - size / 3 : 0;
    if (from > 0) {
        const size_t space = text.find(' ', from);
        from = space != std::string::npos && space < at ? space + 1 : at;
    }
    size_t to = std::min(text.size(), from + size);
    while (to > from && to < text.size() && (static_cast<unsigned char>(text[to]) & 0xC0) == 0x80) --to;
    return (from > 0 ? "…" : "") + wordsOf(text.substr(from, to - from)) + (to < text.size() ? "…" : "");
}

// everything in the campaign that is written, in the order it is listed: what it is, its title, and the texts under it
struct Written {
    CampaignHit hit;
    std::vector<const std::string*> texts;
    bool titled;   // the title is a name, not the text itself cut short
};
std::vector<Written> writtenIn(const Campaign& c) {
    std::vector<Written> out;
    for (const auto& p : c.pages) out.push_back({{"page", p.id, p.name, {}}, {&p.text, &p.forPlayers}, true});
    for (const auto& q : c.quests) out.push_back({{"quest", q.id, q.title, {}}, {&q.notes}, true});
    for (const auto& e : c.encounters) out.push_back({{"fight", e.id, e.name, {}}, {&e.notes}, true});
    for (auto e = c.sessionLog.rbegin(); e != c.sessionLog.rend(); ++e) out.push_back({{"log", e->id, excerptOf(e->text), {}}, {&e->text}, false});
    out.push_back({{"about", {}, "About this campaign", {}}, {&c.description}, false});
    out.push_back({{"notes", {}, "Session notes", {}}, {&c.notes}, false});
    return out;
}

int held(int value, int low, int high) { return std::max(low, std::min(high, value)); }
void keepInReach(BoardWindow& w) {
    w.x = held(w.x, -kBoardReach, kBoardReach);
    w.y = held(w.y, -kBoardReach, kBoardReach);
    w.w = held(w.w, kBoardMinSize, kBoardMaxSize);
    w.h = held(w.h, kBoardMinSize, kBoardMaxSize);
}

// the name as a folder that is there has it, in any capitals; otherwise as it was typed
std::string folderNamed(const std::vector<std::string>& folders, const std::string& name) {
    const std::string typed = trimmed(name);
    const auto it = std::find_if(folders.begin(), folders.end(), [&](const std::string& f) { return lowered(f) == lowered(typed); });
    return it == folders.end() ? typed : *it;
}

template <class T> auto withId(std::vector<T>& list, const std::string& id) {
    return std::find_if(list.begin(), list.end(), [&](const T& x) { return x.id == id; });
}

}   // namespace

OrderedJson pageToJson(const CampaignPage& p) {
    OrderedJson j = OrderedJson{{"id", p.id}, {"kind", p.kind}, {"name", p.name}};
    if (!p.also.empty()) j["also"] = p.also;
    j["text"] = p.text;
    if (!p.forPlayers.empty()) j["forPlayers"] = p.forPlayers;
    if (!p.picture.empty()) j["picture"] = p.picture;
    if (!p.folder.empty()) j["folder"] = p.folder;
    j["updatedAt"] = p.updatedAt;
    restoreUnknownMembers(j, p.extra);
    return j;
}

CampaignPage pageFromJson(const OrderedJson& j) {
    CampaignPage p;
    p.id = textMember(j, "id");
    p.kind = textMember(j, "kind", "note");
    p.name = textMember(j, "name");
    for (const auto& name : arrayOrEmpty(j, "also"))
        if (name.is_string()) p.also.push_back(name.get<std::string>());
    p.text = textMember(j, "text");
    p.forPlayers = textMember(j, "forPlayers");
    p.picture = textMember(j, "picture");
    p.folder = trimmed(textMember(j, "folder"));
    p.updatedAt = longMember(j, "updatedAt");
    p.extra = unknownMembersOf(j, {"id", "kind", "name", "also", "text", "forPlayers", "picture", "folder", "updatedAt"});
    return p;
}

std::vector<std::string> foldersOf(const Campaign& c) {
    std::vector<std::string> folders = c.pageFolders;
    for (const auto& p : c.pages)
        if (!p.folder.empty() && std::find(folders.begin(), folders.end(), p.folder) == folders.end()) folders.push_back(p.folder);
    return folders;
}

OrderedJson boardWindowToJson(const BoardWindow& w) {
    OrderedJson j = OrderedJson{{"id", w.id}, {"kind", w.kind}, {"x", w.x}, {"y", w.y}, {"w", w.w}, {"h", w.h}};
    if (!w.ref.empty()) j["ref"] = w.ref;
    if (!w.text.empty()) j["text"] = w.text;
    restoreUnknownMembers(j, w.extra);
    return j;
}

BoardWindow boardWindowFromJson(const OrderedJson& j) {
    BoardWindow w;
    w.id = textMember(j, "id");
    w.kind = textMember(j, "kind");
    w.ref = textMember(j, "ref");
    w.text = textMember(j, "text");
    w.x = intMember(j, "x", w.x);
    w.y = intMember(j, "y", w.y);
    w.w = intMember(j, "w", w.w);
    w.h = intMember(j, "h", w.h);
    keepInReach(w);
    w.extra = unknownMembersOf(j, {"id", "kind", "ref", "text", "x", "y", "w", "h"});
    return w;
}

std::vector<TextPart> linkParts(const std::string& text, const std::vector<CampaignPage>& pages, const std::string& selfId) {
    const Names names = namesOf(pages);
    const std::string low = lowered(text);
    std::vector<TextPart> parts;
    auto plain = [&](const std::string& shown, const std::string& source) {
        if (parts.empty() || !parts.back().pageId.empty()) parts.emplace_back();
        parts.back().text += shown;
        parts.back().source += source;
    };
    auto link = [&](const CampaignPage& page, const std::string& shown, const std::string& source) {
        if (page.id == selfId || !linkableId(page.id)) plain(shown, source);
        else parts.push_back({shown, page.id, source});
    };
    size_t i = 0;
    while (i < text.size()) {
        const bool embed = text.compare(i, 3, "![[") == 0;
        if (embed || text.compare(i, 2, "[[") == 0) {
            const size_t start = i + (embed ? 3 : 2);
            const size_t end = text.find("]]", start);
            if (end != std::string::npos && text.find('\n', start) > end) {
                const std::string inside = text.substr(start, end - start);
                const size_t bar = inside.find('|');
                const std::string target = inside.substr(0, std::min(inside.find('#'), bar));   // "Selka#Past" is the page Selka
                const std::string shown = bar == std::string::npos ? target : inside.substr(bar + 1);
                const std::string source = text.substr(i, end + 2 - i);
                const CampaignPage* page = embed ? nullptr : pageNamed(target, names);
                if (page) link(*page, shown, source);
                else plain(shown, source);
                i = end + 2;
                continue;
            }
        }
        size_t taken = addressAt(text, i);
        if (taken == 0) {
            if (const Name* n = nameAt(text, low, i, names)) {
                const std::string shown = text.substr(i, n->low.size());
                link(*n->page, shown, shown);
                i += shown.size();
                continue;
            }
            taken = 1;
        }
        const std::string same = text.substr(i, taken);
        plain(same, same);
        i += taken;
    }
    return parts;
}

std::string pageMarkdown(const std::string& text, const std::vector<CampaignPage>& pages, const std::string& selfId) {
    std::string joined;
    for (const auto& part : linkParts(text, pages, selfId)) {
        if (!part.pageId.empty()) {
            joined += "[" + escapedLinkText(part.text) + "](page:" + part.pageId + ")";
            continue;
        }
        for (size_t i = 0; i < part.text.size(); ++i) {
            const char c = part.text[i];
            if (c == '<') joined += "&lt;";
            // "![" would name a picture to load; the end of a part may be followed by a link's "[". Not a backslash: one already typed would undo it
            else if (c == '!' && (i + 1 == part.text.size() || part.text[i + 1] == '[')) joined += "&#33;";
            else joined += c;
        }
    }
    std::string out;
    for (const char c : joined) {
        if (c == '\n' && !out.empty() && out.back() != '\n') out += "  ";   // Markdown joins lines; two spaces keep the new line the DM typed
        out += c;
    }
    return out;
}

std::vector<CampaignHit> mentionsOf(const Campaign& c, const std::string& pageId) {
    std::vector<CampaignHit> out;
    const auto page = std::find_if(c.pages.begin(), c.pages.end(), [&](const CampaignPage& p) { return p.id == pageId; });
    if (page == c.pages.end()) return out;
    for (const auto& w : writtenIn(c)) {
        if (w.hit.kind == "page" && w.hit.id == pageId) continue;
        auto names = [&](const std::string& text) {
            const auto parts = linkParts(text, c.pages);
            return std::any_of(parts.begin(), parts.end(), [&](const TextPart& p) { return p.pageId == pageId; });
        };
        if (std::any_of(w.texts.begin(), w.texts.end(), [&](const std::string* t) { return names(*t); }) ||
            (w.titled && w.hit.kind != "page" && names(w.hit.title)))
            out.push_back(w.hit);
    }
    return out;
}

std::vector<CampaignHit> searchCampaign(const Campaign& c, const std::string& query) {
    const std::string needle = lowered(trimmed(query));
    std::vector<CampaignHit> named, said;
    if (needle.empty()) return named;
    auto holds = [&](const std::string& text) { return lowered(text).find(needle); };
    for (const auto& w : writtenIn(c)) {
        bool byName = w.titled && holds(w.hit.title) != std::string::npos;
        if (w.hit.kind == "page") {
            const auto page = std::find_if(c.pages.begin(), c.pages.end(), [&](const CampaignPage& p) { return p.id == w.hit.id; });
            for (const auto& other : page->also) byName = byName || holds(other) != std::string::npos;
        }
        if (byName) {
            named.push_back(w.hit);
            continue;
        }
        for (const auto* text : w.texts) {
            const size_t at = holds(*text);
            if (at == std::string::npos) continue;
            said.push_back(w.hit);
            said.back().excerpt = excerptOf(*text, at);
            break;
        }
    }
    named.insert(named.end(), said.begin(), said.end());
    return named;
}

// ── the book's pages and board ──────────────────────────────────────────────────────────────────────────────────────────

std::string CampaignBook::addPage(const std::string& id, const std::string& kind, const std::string& name, int64_t now) {
    Campaign* c = find(id);
    if (!c || trimmed(name).empty()) return {};
    CampaignPage p;
    p.id = "page" + std::to_string(next_++);
    p.kind = kind;
    p.name = trimmed(name);
    p.updatedAt = now;
    c->pages.push_back(p);
    c->updatedAt = now;
    return p.id;
}

const CampaignPage* CampaignBook::findPage(const std::string& id, const std::string& pageId) const {
    const Campaign* c = find(id);
    if (!c) return nullptr;
    const auto it = std::find_if(c->pages.begin(), c->pages.end(), [&](const CampaignPage& p) { return p.id == pageId; });
    return it == c->pages.end() ? nullptr : &*it;
}

bool CampaignBook::updatePage(const std::string& id, const CampaignPage& page, int64_t now) {
    Campaign* c = find(id);
    if (!c || trimmed(page.name).empty()) return false;
    const auto it = withId(c->pages, page.id);
    if (it == c->pages.end()) return false;
    const std::string folder = folderNamed(foldersOf(*c), page.folder);
    *it = page;
    it->name = trimmed(page.name);
    it->folder = folder;
    c->pageFolders = foldersOf(*c);   // a folder a page was in stays when the page leaves
    it->updatedAt = now;
    c->updatedAt = now;
    return true;
}

bool CampaignBook::renamePage(const std::string& id, const std::string& pageId, const std::string& name, int64_t now) {
    const CampaignPage* old = findPage(id, pageId);
    if (!old) return false;
    CampaignPage page = *old;
    page.name = trimmed(name);
    if (page.name == old->name) return true;
    if (!mentionsOf(*find(id), pageId).empty() && std::find(page.also.begin(), page.also.end(), old->name) == page.also.end()) page.also.push_back(old->name);
    return updatePage(id, page, now);
}

bool CampaignBook::removePage(const std::string& id, const std::string& pageId, int64_t now) {
    Campaign* c = find(id);
    if (!c) return false;
    const auto it = withId(c->pages, pageId);
    if (it == c->pages.end()) return false;
    c->pages.erase(it);
    std::erase_if(c->board, [&](const BoardWindow& w) { return w.ref == pageId; });
    c->updatedAt = now;
    return true;
}

std::string CampaignBook::addPageFolder(const std::string& id, const std::string& name, int64_t now) {
    Campaign* c = find(id);
    if (!c || trimmed(name).empty()) return {};
    std::vector<std::string> folders = foldersOf(*c);
    const std::string made = folderNamed(folders, name);
    if (std::find(folders.begin(), folders.end(), made) == folders.end()) folders.push_back(made);
    c->pageFolders = folders;
    c->updatedAt = now;
    return made;
}

bool CampaignBook::renamePageFolder(const std::string& id, const std::string& from, const std::string& to, int64_t now) {
    Campaign* c = find(id);
    if (!c || trimmed(to).empty()) return false;
    std::vector<std::string> folders = foldersOf(*c);
    const auto it = std::find(folders.begin(), folders.end(), from);
    if (it == folders.end()) return false;
    it->clear();   // its own name in other capitals is not another folder's
    const std::string name = folderNamed(folders, to);
    if (std::find(folders.begin(), folders.end(), name) != folders.end()) return false;
    *it = name;
    c->pageFolders = folders;
    for (auto& p : c->pages)
        if (p.folder == from) p.folder = name;
    c->updatedAt = now;
    return true;
}

bool CampaignBook::removePageFolder(const std::string& id, const std::string& name, int64_t now) {
    Campaign* c = find(id);
    if (!c) return false;
    c->pageFolders = foldersOf(*c);
    if (std::erase(c->pageFolders, name) == 0) return false;
    for (auto& p : c->pages)
        if (p.folder == name) p.folder.clear();
    c->updatedAt = now;
    return true;
}

std::string CampaignBook::addBoardWindow(const std::string& id, BoardWindow window, int64_t now) {
    Campaign* c = find(id);
    if (!c) return {};
    window.id = "win" + std::to_string(next_++);
    keepInReach(window);
    c->board.push_back(window);
    c->updatedAt = now;
    return window.id;
}

bool CampaignBook::updateBoardWindow(const std::string& id, const BoardWindow& window, int64_t now) {
    Campaign* c = find(id);
    if (!c) return false;
    const auto it = withId(c->board, window.id);
    if (it == c->board.end()) return false;
    *it = window;
    keepInReach(*it);
    c->updatedAt = now;
    return true;
}

bool CampaignBook::raiseBoardWindow(const std::string& id, const std::string& windowId, int64_t now) {
    Campaign* c = find(id);
    if (!c) return false;
    const auto it = withId(c->board, windowId);
    if (it == c->board.end()) return false;
    std::rotate(it, it + 1, c->board.end());
    c->updatedAt = now;
    return true;
}

bool CampaignBook::removeBoardWindow(const std::string& id, const std::string& windowId, int64_t now) {
    Campaign* c = find(id);
    if (!c) return false;
    const auto it = withId(c->board, windowId);
    if (it == c->board.end()) return false;
    c->board.erase(it);
    c->updatedAt = now;
    return true;
}

}   // namespace grimoire
