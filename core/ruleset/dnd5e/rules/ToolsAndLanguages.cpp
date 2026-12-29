#include "core/ruleset/dnd5e/rules/ToolsAndLanguages.h"

#include "core/io/JsonMembers.h"

#include <algorithm>
#include <cctype>
#include <set>

namespace grimoire {

namespace {

std::string lowered(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// letters and digits, and every byte of a letter outside ASCII
bool isWordByte(unsigned char c) { return c >= 0x80 || std::isalnum(c); }

// "Old Gearish and Gnomish" -> {"old", "gearish", "and", "gnomish"}, with an empty word where a comma or "&" ends a name
std::vector<std::string> wordsOf(const std::string& text) {
    std::vector<std::string> out;
    std::string word;
    const auto close = [&] {
        if (!word.empty()) out.push_back(word);
        word.clear();
    };
    for (const char c : lowered(text)) {
        if (isWordByte(static_cast<unsigned char>(c))) word += c;
        else {
            close();
            if (c == ',' || c == '&') out.emplace_back();
        }
    }
    close();
    return out;
}

const dnd5e::VocabularyEntry* entryById(const std::vector<dnd5e::VocabularyEntry>& list, const std::string& id) {
    const auto it = std::find_if(list.begin(), list.end(), [&](const dnd5e::VocabularyEntry& e) { return e.id == id; });
    return it == list.end() ? nullptr : &*it;
}

std::string joinedBy(const std::vector<std::string>& words, char between) {
    std::string out;
    for (const auto& w : words) out += (out.empty() ? "" : std::string(1, between)) + w;
    return out;
}

// "old_gearish" -> "Old Gearish"
std::string inCapitals(std::string id) {
    bool start = true;
    for (char& c : id) {
        if (c == '_') c = ' ';
        else if (start) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        start = c == ' ';
    }
    return id;
}

}   // namespace

dnd5e::Vocabulary vocabularyFor(const ItemCatalog* catalog) { return catalog ? dnd5e::dnd5eVocabulary(*catalog) : dnd5e::bookVocabulary(); }

std::string toolKey(const std::string& named, const dnd5e::Vocabulary& vocabulary) {
    std::string id;
    for (size_t i = 0; i < named.size(); ++i) {
        const char c = named[i];
        if (c == '\'') continue;
        if (named.compare(i, 3, "\xE2\x80\x99") == 0) {   // the curly apostrophe
            i += 2;
            continue;
        }
        if (!std::isspace(static_cast<unsigned char>(c))) id += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        else if (!id.empty() && id.back() != ' ') id += ' ';
    }
    while (!id.empty() && id.back() == ' ') id.pop_back();
    std::replace(id.begin(), id.end(), ' ', '_');
    if (entryById(vocabulary.tools, id)) return id;
    std::string words = named;
    std::replace(words.begin(), words.end(), '_', ' ');
    return words;
}

std::vector<std::string> toolsOf(const OrderedJson& effect, const dnd5e::Vocabulary& vocabulary) {
    std::vector<std::string> out;
    if (textMember(effect, "type") != "grant_proficiency" || textMember(effect, "operation") != "add") return out;
    const std::string target = textMember(effect, "target");
    if (target.rfind("tool:", 0) == 0) out.push_back(toolKey(target.substr(5), vocabulary));
    if (target == "tools") {
        for (const auto& name : arrayOrEmpty(effect, "value")) {
            if (name.is_string()) out.push_back(toolKey(name.get<std::string>(), vocabulary));
        }
    }
    return out;
}

std::string toolName(const std::string& key, const dnd5e::Vocabulary& vocabulary) {
    const auto* entry = entryById(vocabulary.tools, key);
    return entry ? entry->name : inCapitals(key);
}

std::string languageName(const std::string& id, const dnd5e::Vocabulary& vocabulary) {
    const auto* entry = entryById(vocabulary.languages, id);
    return entry ? entry->name : inCapitals(id);
}

std::vector<std::string> spokenLanguageIds(const OrderedJson& names, const dnd5e::Vocabulary& vocabulary) {
    static const std::set<std::string> noLanguage = {"choice", "choose", "any", "language", "languages", "none"};
    std::vector<std::string> out;
    std::vector<std::string> name;
    const auto close = [&] {
        const bool asks = std::any_of(name.begin(), name.end(), [&](const std::string& w) { return noLanguage.count(w) > 0; });
        std::string id = asks ? std::string() : joinedBy(name, '_');
        for (const auto& known : vocabulary.languages) {
            if (!id.empty() && wordsOf(known.name) == name) id = known.id;
        }
        if (!id.empty() && std::find(out.begin(), out.end(), id) == out.end()) out.push_back(id);
        name.clear();
    };
    if (!names.is_array()) return out;
    for (const auto& text : names) {
        if (!text.is_string()) continue;
        for (const auto& word : wordsOf(text.get<std::string>())) {
            if (word.empty() || word == "and") close();
            else name.push_back(word);
        }
        close();
    }
    return out;
}

SpokenLanguages spokenLanguagesOf(const OrderedJson& race, const OrderedJson* subrace) {
    const bool own = subrace && subrace->contains("languages") && (*subrace)["languages"].is_array();
    SpokenLanguages out;
    out.names = own ? (*subrace)["languages"] : arrayOrEmpty(race, "languages");
    for (const auto& choice : arrayOrEmpty(race, "pendingChoices")) {
        if (!own || textMember(choice, "kind") != "language") out.pendingChoices.push_back(choice);
    }
    if (subrace) {
        for (const auto& choice : arrayOrEmpty(*subrace, "pendingChoices")) out.pendingChoices.push_back(choice);
    }
    return out;
}

OrderedJson backgroundLanguages(const OrderedJson& background) {
    if (background.contains("languages") && background["languages"].is_array()) return background["languages"];
    OrderedJson out = OrderedJson::array();
    if (background.contains("homebrewDraft") && background["homebrewDraft"].is_object()) {
        const std::string drafted = textMember(background["homebrewDraft"], "languages");
        if (!drafted.empty()) out.push_back(drafted);
    }
    return out;
}

}   // namespace grimoire
