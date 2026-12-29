#include "core/ruleset/dnd5e/rules/OptionLists.h"
#include "core/io/JsonMembers.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <map>
#include <regex>
#include <set>

namespace grimoire {

namespace {

const char* const kPool = "feature_pool";

bool names(const OrderedJson& list, const std::string& id) {
    return std::any_of(list.begin(), list.end(), [&](const OrderedJson& x) { return x.is_string() && x.get<std::string>() == id; });
}

// the option a record adds; `source` is that of the list's own options
OrderedJson optionOf(const OrderedJson& record, const std::string& name, const OrderedJson& source) {
    const std::string id = "option_" + textMember(record, "id");
    OrderedJson feature = objectOrEmpty(record, "feature");
    if (!feature.contains("effects") || !feature["effects"].is_array()) {   // told by its words
        const std::string description = textMember(record, "description");
        feature = OrderedJson{{"description", description.empty() ? name : description},
                              {"source", OrderedJson{{"kind", "manual"}, {"refId", id}}},
                              {"level", nullptr},
                              {"passive", true},
                              {"effects", OrderedJson::array()}};
    }
    feature["id"] = id;
    feature["name"] = name;
    for (const char* list : {"actions", "choices"})
        if (!feature.contains(list)) feature[list] = OrderedJson::array();
    if (source.is_object()) feature["source"] = source;
    OrderedJson out = {{"id", id}, {"label", name}};
    if (const int from = intMember(record, "minLevel"); from > 1) out["requires"] = OrderedJson::array({OrderedJson{{"kind", "level"}, {"min", from}}});
    out["value"] = std::move(feature);
    out["homebrew"] = true;
    return out;
}

// "Eldritch Invocations: choose 2 invocations." is the list "Eldritch Invocations"; "Choose a Fighting Style." is "Fighting Style"
std::string listName(const std::string& prompt) {
    static const std::regex ask(R"(^choose (one|your|an?|\d+)\s+)", std::regex::icase);
    const size_t colon = prompt.find(':');
    std::string name = colon != std::string::npos ? prompt.substr(0, colon) : std::regex_replace(prompt, ask, "");
    if (colon == std::string::npos && !name.empty() && name.back() == '.') name.pop_back();
    if (!name.empty()) name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
    return name;
}

void eachList(const OrderedJson& value, const std::function<void(const OrderedJson&)>& visit) {
    if (value.is_object() && textMember(value, "kind") == kPool && !textMember(value, "id").empty()) visit(value);
    else if (value.is_structured())
        for (const auto& inner : value) eachList(inner, visit);
}

}   // namespace

bool takesOwnOptions(const OrderedJson& list) {
    const OrderedJson& pool = arrayOrEmpty(list, "pool");
    if (textMember(list, "kind") != kPool || pool.empty()) return false;
    const std::string source = textMember(objectOrEmpty(objectOrEmpty(pool[0], "value"), "source"), "kind");
    if (source == "feat" || source == "race") return false;
    return std::none_of(pool.begin(), pool.end(), [](const OrderedJson& o) { return textMember(o, "id").rfind("wild_form_", 0) == 0; });
}

OrderedJson optionsOf(const OrderedJson& list, const ItemCatalog& catalog) {
    OrderedJson out = arrayOrEmpty(list, "pool");
    if (textMember(list, "kind") != kPool) return out;
    const std::string listId = textMember(list, "id");
    std::set<std::string> own;
    for (const auto& o : out) own.insert(textMember(o, "id"));
    const OrderedJson source = out.empty() ? OrderedJson() : objectOrEmpty(objectOrEmpty(out[0], "value"), "source");
    for (const OrderedJson* record : catalog.recordsFor(kOptionRecord, std::string())) {
        const std::string name = textMember(*record, "name");
        if (name.empty() || !names(arrayOrEmpty(*record, "lists"), listId) || own.count("option_" + textMember(*record, "id"))) continue;
        out.push_back(optionOf(*record, name, source.empty() ? OrderedJson() : source));
    }
    return out;
}

OrderedJson listWithPicks(const OrderedJson& list, const std::vector<std::string>& selections, const ItemCatalog& catalog) {
    if (!list.contains("pool") || !list["pool"].is_array()) return list;
    OrderedJson kept = OrderedJson::array();
    for (auto& o : optionsOf(list, catalog))
        if (!flagMember(o, "homebrew", false) || std::find(selections.begin(), selections.end(), textMember(o, "id")) != selections.end()) kept.push_back(o);
    OrderedJson out = list;
    out["pool"] = std::move(kept);
    return out;
}

std::vector<OptionList> optionListsOf(const std::vector<OptionListOwner>& owners) {
    std::vector<OptionList> out;
    std::map<std::string, size_t> known;   // owner and options -> where it is in `out`
    for (const auto& owner : owners) {
        eachList(owner.from, [&](const OrderedJson& list) {
            if (!takesOwnOptions(list)) return;
            std::set<std::string> options;
            for (const auto& o : list["pool"]) options.insert(textMember(o, "id"));
            std::string key = owner.name;
            for (const auto& o : options) key += "|" + o;
            const auto [at, fresh] = known.emplace(key, out.size());
            if (fresh) out.push_back({owner.name + ": " + listName(textMember(list, "prompt")), {}});
            std::vector<std::string>& ids = out[at->second].ids;
            const std::string id = textMember(list, "id");
            if (std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
        });
    }
    std::stable_sort(out.begin(), out.end(), [](const OptionList& a, const OptionList& b) { return a.label < b.label; });
    return out;
}

}   // namespace grimoire
