#include "core/ruleset/dnd5e/rules/SpellBrowse.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/RecordOverlay.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

#include <algorithm>
#include <cctype>
#include <map>

namespace grimoire {

namespace {

bool flag(const OrderedJson& j, const char* key) { return j.is_object() && j.contains(key) && j[key].is_boolean() && j[key].get<bool>(); }

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string ordinal(int n) {
    const int tens = n % 100;
    if (tens >= 11 && tens <= 13) return std::to_string(n) + "th";
    switch (n % 10) {
    case 1: return std::to_string(n) + "st";
    case 2: return std::to_string(n) + "nd";
    case 3: return std::to_string(n) + "rd";
    default: return std::to_string(n) + "th";
    }
}

// "sorcerer_2024" with no record to name it: "Sorcerer"
std::string readable(std::string id) {
    id = dnd5e::baseRecordId(id);
    std::replace(id.begin(), id.end(), '_', ' ');
    if (!id.empty()) id[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(id[0])));
    return id;
}

std::string levelLabel(int level) { return level == 0 ? std::string("Cantrip") : ordinal(level); }

// "wizard_2024" is the class "wizard"
std::string baseClassId(const std::string& id) { return dnd5e::baseRecordId(id); }

std::vector<std::string> classesOf(const OrderedJson& spell) {
    std::vector<std::string> out;
    if (spell.contains("classes") && spell["classes"].is_array()) {
        for (const auto& c : spell["classes"]) {
            if (c.is_string()) out.push_back(baseClassId(c.get<std::string>()));
        }
    }
    return out;
}

bool startsWith(const std::string& s, const std::string& prefix) { return s.compare(0, prefix.size(), prefix) == 0; }

} // namespace

std::string castingTimeKind(const std::string& castingTime) {
    const std::string t = lower(castingTime);
    if (startsWith(t, "1 action") || startsWith(t, "action")) return "Action";
    if (startsWith(t, "1 bonus action") || startsWith(t, "bonus action")) return "Bonus action";
    if (startsWith(t, "1 reaction") || startsWith(t, "reaction")) return "Reaction";
    if (t.find("minute") != std::string::npos || t.find("hour") != std::string::npos || t.find("day") != std::string::npos) return "Longer";
    return "Other";
}

OrderedJson spellDetail(const std::string& spellId, const std::string& rulesetId, const ItemCatalog& catalog, const OrderedJson* entity) {
    OrderedJson out = OrderedJson::object();
    const OrderedJson* record = catalog.findSpell(spellId, rulesetId);
    if (!record) {
        out["found"] = false;
        return out;
    }
    // as the character's features change it (core/ruleset/dnd5e/rules/RecordOverlay), when there is a character
    const OrderedJson overlaid = entity ? applyOverlays(*record, "spell", *entity) : *record;
    const OrderedJson* spell = &overlaid;
    if (spell->contains("changedBy")) out["changedBy"] = (*spell)["changedBy"];
    const int level = intMember(*spell, "level");
    const std::string school = textMember(*spell, "school");
    out["found"] = true;
    out["id"] = spellId;
    out["name"] = textMember(*spell, "name");
    out["level"] = level;
    out["school"] = school;
    out["levelText"] = level == 0 ? school + " cantrip" : ordinal(level) + "-level " + lower(school);
    out["castingTime"] = textMember(*spell, "castingTime");
    out["range"] = textMember(*spell, "range");
    std::string components;
    if (spell->contains("components") && (*spell)["components"].is_array()) {
        for (const auto& c : (*spell)["components"]) {
            if (!c.is_string()) continue;
            components += (components.empty() ? "" : ", ") + c.get<std::string>();
        }
    }
    const std::string material = textMember(*spell, "material");
    if (!material.empty() && components.find('M') != std::string::npos) components += " (" + material + ")";
    out["components"] = components;
    out["duration"] = textMember(*spell, "duration");
    const bool concentration = flag(*spell, "concentration");
    const bool ritual = flag(*spell, "ritual");
    out["concentration"] = concentration;
    out["ritual"] = ritual;
    std::string tags;
    if (ritual) tags += "Ritual";
    if (concentration) tags += (tags.empty() ? "" : ", ") + std::string("Concentration");
    out["tags"] = tags;
    out["description"] = textMember(*spell, "description");
    out["upcast"] = textMember(*spell, "upcast");
    std::string classes;
    if (spell->contains("classes") && (*spell)["classes"].is_array()) {
        for (const auto& c : (*spell)["classes"]) {
            if (!c.is_string()) continue;
            const OrderedJson* classRecord = catalog.findClass(c.get<std::string>());
            const std::string name =
                classRecord && !textMember(*classRecord, "name").empty() ? textMember(*classRecord, "name") : readable(c.get<std::string>());
            classes += (classes.empty() ? "" : ", ") + name;
        }
    }
    out["classes"] = classes;
    return out;
}

OrderedJson spellFacets(const std::vector<std::string>& spellIds, const std::string& rulesetId, const ItemCatalog& catalog) {
    std::set<int> levels;
    std::set<std::string> schools, times;
    std::map<std::string, std::string> classes;   // the class's own id to its name
    for (const auto& id : spellIds) {
        const OrderedJson* spell = catalog.findSpell(id, rulesetId);
        if (!spell) continue;
        levels.insert(intMember(*spell, "level"));
        if (!textMember(*spell, "school").empty()) schools.insert(textMember(*spell, "school"));
        times.insert(castingTimeKind(textMember(*spell, "castingTime")));
        for (const auto& classId : classesOf(*spell)) {
            const OrderedJson* record = catalog.findClass(classId);
            classes[classId] = record && !textMember(*record, "name").empty() ? textMember(*record, "name") : readable(classId);
        }
    }
    OrderedJson out = OrderedJson::object();
    out["levels"] = OrderedJson::array();
    for (int level : levels) out["levels"].push_back(OrderedJson{{"value", level}, {"label", levelLabel(level)}});
    out["schools"] = OrderedJson::array();
    for (const auto& s : schools) out["schools"].push_back(s);
    // by name, so the list reads the way a person looks for a class
    std::vector<std::pair<std::string, std::string>> byName;   // name, id
    for (const auto& [id, name] : classes) byName.push_back({name, id});
    std::sort(byName.begin(), byName.end());
    out["classes"] = OrderedJson::array();
    for (const auto& [name, id] : byName) out["classes"].push_back(OrderedJson{{"id", id}, {"label", name}});
    out["castingTimes"] = OrderedJson::array();
    for (const char* kind : {"Action", "Bonus action", "Reaction", "Longer", "Other"}) {
        if (times.count(kind)) out["castingTimes"].push_back(kind);
    }
    return out;
}

std::vector<std::string> filterSpells(const std::vector<std::string>& spellIds, const SpellFilter& filter, const std::string& rulesetId,
                                      const ItemCatalog& catalog) {
    std::vector<std::string> kept;
    const std::string needle = lower(filter.text);
    for (const auto& id : spellIds) {
        const OrderedJson* spell = catalog.findSpell(id, rulesetId);
        if (!spell) continue;
        if (!needle.empty() && lower(textMember(*spell, "name")).find(needle) == std::string::npos) continue;
        if (!filter.levels.empty() && !filter.levels.count(intMember(*spell, "level"))) continue;
        if (!filter.schools.empty() && !filter.schools.count(textMember(*spell, "school"))) continue;
        if (filter.concentration >= 0 && flag(*spell, "concentration") != (filter.concentration == 1)) continue;
        if (filter.ritual >= 0 && flag(*spell, "ritual") != (filter.ritual == 1)) continue;
        if (!filter.castingTimes.empty() && !filter.castingTimes.count(castingTimeKind(textMember(*spell, "castingTime")))) continue;
        if (!filter.classId.empty()) {
            const std::vector<std::string> classes = classesOf(*spell);
            if (std::find(classes.begin(), classes.end(), baseClassId(filter.classId)) == classes.end()) continue;
        }
        kept.push_back(id);
    }
    return kept;
}

} // namespace grimoire
