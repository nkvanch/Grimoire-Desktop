#include "core/ruleset/dnd5e/rules/ItemCustomize.h"
#include "core/io/JsonMembers.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <set>

namespace grimoire {

namespace {

std::string trimmed(std::string s) {
    const auto notSpace = [](unsigned char c) { return !std::isspace(c); };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
    s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
    return s;
}

std::string numberText(double v) {
    if (v == std::floor(v) && std::fabs(v) < 9e15) return std::to_string(static_cast<long long>(v));
    char buf[40];
    std::snprintf(buf, sizeof buf, "%g", v);
    return buf;
}

OrderedJson numberJson(double v) {
    if (v == std::floor(v) && std::fabs(v) < 9e15) return OrderedJson(static_cast<long long>(v));
    return OrderedJson(v);
}

bool digit(char c) { return c >= '0' && c <= '9'; }
bool alpha(char c) { return std::isalpha(static_cast<unsigned char>(c)) != 0; }

// `text` with the whole numbers named in `swap` written as their replacements, all in one pass (a replacement is never replaced again). A number counts only
// when it stands alone: not inside a longer number, not stuck to a letter ("1d6", "d6", "1st"). A "-" in front is part of the number.
std::string replaceNumbers(const std::string& text, const std::map<std::string, std::string>& swap) {
    std::string out;
    size_t i = 0;
    while (i < text.size()) {
        if (!digit(text[i])) {
            out += text[i++];
            continue;
        }
        size_t end = i;
        while (end < text.size() && (digit(text[end]) || (text[end] == '.' && end + 1 < text.size() && digit(text[end + 1]) && end > i))) ++end;
        const bool beforeOk = i == 0 || (!alpha(text[i - 1]) && !(text[i - 1] == '.' && i > 1 && digit(text[i - 2])));
        const bool afterOk = end >= text.size() || !alpha(text[end]);
        const std::string token = text.substr(i, end - i);
        const bool negative = i > 0 && text[i - 1] == '-';
        if (beforeOk && afterOk) {
            const auto neg = negative ? swap.find("-" + token) : swap.end();
            const auto pos = swap.find(token);
            if (neg != swap.end()) {
                out.pop_back();   // the "-" belongs to the number
                out += neg->second;
                i = end;
                continue;
            }
            if (pos != swap.end() && !negative) {
                out += pos->second;
                i = end;
                continue;
            }
        }
        out += token;
        i = end;
    }
    return out;
}

std::string labelOf(const std::string& target) {
    static const std::map<std::string, std::string> names = {
        {"str", "Strength"}, {"dex", "Dexterity"},  {"con", "Constitution"}, {"int", "Intelligence"},      {"wis", "Wisdom"},
        {"cha", "Charisma"}, {"ac", "Armor Class"}, {"speed", "Speed"},      {"initiative", "Initiative"}, {"passivePerception", "Passive Perception"}};
    const auto it = names.find(target);
    if (it != names.end()) return it->second;
    const std::string prefix = "savingThrows.";
    if (target.rfind(prefix, 0) == 0) {
        std::string ability = target.substr(prefix.size());
        std::transform(ability.begin(), ability.end(), ability.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        return ability + " save";
    }
    return target;
}

} // namespace

std::vector<EditableEffect> editableEffects(const OrderedJson& item) {
    std::vector<EditableEffect> out;
    if (!item.contains("features") || !item["features"].is_array()) return out;
    for (size_t fi = 0; fi < item["features"].size(); ++fi) {
        const OrderedJson& feature = item["features"][fi];
        if (!feature.contains("effects") || !feature["effects"].is_array()) continue;
        for (size_t ei = 0; ei < feature["effects"].size(); ++ei) {
            const OrderedJson& effect = feature["effects"][ei];
            if (textMember(effect, "type") != "stat_modifier" || !effect.contains("value") || !effect["value"].is_number()) continue;
            out.push_back({std::to_string(fi) + "." + std::to_string(ei), labelOf(textMember(effect, "target")), textMember(effect, "operation"),
                           effect["value"].get<double>()});
        }
    }
    return out;
}

namespace {

const char* const kAbilities[] = {"str", "dex", "con", "int", "wis", "cha"};

// a mode's ability changes as the form shows them: an add with a floor on the same ability reads as an add with a minimum (the phone's abilityChangesOf)
std::map<std::string, AbilityChange> abilityChangesOf(const OrderedJson& effects) {
    std::map<std::string, AbilityChange> out;
    if (!effects.is_array()) return out;
    for (const char* ab : kAbilities) {
        const OrderedJson* add = nullptr;
        const OrderedJson* set = nullptr;
        for (const auto& e : effects) {
            if (!e.is_object() || textMember(e, "type") != "stat_modifier" || textMember(e, "target") != ab || !e.contains("value") || !e["value"].is_number())
                continue;
            if (textMember(e, "operation") == "add" && !add) add = &e;
            if (textMember(e, "operation") == "set" && !set) set = &e;
        }
        if (add) out[ab] = AbilityChange{"add", (*add)["value"].get<double>(), set ? std::optional<double>((*set)["value"].get<double>()) : std::nullopt};
        else if (set) out[ab] = AbilityChange{"set", (*set)["value"].get<double>(), std::nullopt};
    }
    return out;
}

// the effects for these changes: a set as a floor, an add, and an add's minimum as a floor after it (the phone's abilityChangeEffects)
OrderedJson abilityChangeEffects(const std::map<std::string, AbilityChange>& changes) {
    OrderedJson out = OrderedJson::array();
    for (const char* ab : kAbilities) {
        const auto it = changes.find(ab);
        if (it == changes.end() || (it->second.operation != "set" && it->second.operation != "add")) continue;
        const AbilityChange& c = it->second;
        OrderedJson effect{
            {"type", "stat_modifier"}, {"target", ab}, {"operation", c.operation}, {"value", static_cast<int>(std::lround(c.value))}, {"condition", nullptr}};
        if (c.operation == "set") effect["atLeast"] = true;
        out.push_back(effect);
        if (c.operation == "add" && c.minimum)
            out.push_back(OrderedJson{{"type", "stat_modifier"},
                                      {"target", ab},
                                      {"operation", "set"},
                                      {"value", static_cast<int>(std::lround(*c.minimum))},
                                      {"condition", nullptr},
                                      {"atLeast", true}});
    }
    return out;
}

} // namespace

OrderedJson modesJson(const std::vector<ModeEdits>& modes) {
    OrderedJson out = OrderedJson::array();
    for (size_t i = 0; i < modes.size(); ++i) {
        std::string name = modes[i].name;
        while (!name.empty() && name.back() == ' ') name.pop_back();
        while (!name.empty() && name.front() == ' ') name.erase(name.begin());
        out.push_back(OrderedJson{{"id", modes[i].id.empty() ? "mode" + std::to_string(i + 1) : modes[i].id},
                                  {"name", name.empty() ? "Mode " + std::to_string(i + 1) : name},
                                  {"effects", abilityChangeEffects(modes[i].abilities)}});
    }
    return out;
}

ItemEdits itemEditsOf(const OrderedJson& item) {
    ItemEdits e;
    e.name = textMember(item, "name");
    if (item.contains("features") && item["features"].is_array() && !item["features"].empty()) e.description = textMember(item["features"][0], "description");
    for (const auto& effect : editableEffects(item)) e.effects[effect.key] = effect.value;
    if (item.contains("resources") && item["resources"].is_array() && !item["resources"].empty()) {
        const OrderedJson& pool = item["resources"][0];
        e.usesMaximum = pool.contains("maximum") && pool["maximum"].is_number() ? static_cast<int>(pool["maximum"].get<double>()) : 0;
        const std::string recharge = textMember(pool, "recharge");
        if (!recharge.empty()) e.usesRecharge = recharge;
    }
    if (item.contains("features") && item["features"].is_array() && !item["features"].empty() && item["features"][0].contains("modes") &&
        item["features"][0]["modes"].is_array()) {
        for (const auto& m : item["features"][0]["modes"]) {
            if (!m.is_object()) continue;
            e.modes.push_back(
                ModeEdits{textMember(m, "id"), textMember(m, "name"), abilityChangesOf(m.contains("effects") ? m["effects"] : OrderedJson::array())});
        }
    }
    return e;
}

bool usesEditable(const OrderedJson& item) {
    if (!item.contains("resources") || !item["resources"].is_array() || item["resources"].empty()) return true;
    const OrderedJson& pool = item["resources"][0];
    for (const char* key : {"perProficiencyBonus", "perAbilityModifier", "perLevel", "maxFormula"}) {
        if (pool.contains(key) && !pool[key].is_null() && !(pool[key].is_boolean() && !pool[key].get<bool>())) return false;
    }
    return true;
}

bool hasEdits(const OrderedJson& item, const ItemEdits& edits) {
    const ItemEdits start = itemEditsOf(item);
    const std::string name = trimmed(edits.name);
    const bool usesChanged =
        usesEditable(item) && (edits.usesMaximum != start.usesMaximum || (edits.usesMaximum > 0 && edits.usesRecharge != start.usesRecharge));
    return (!name.empty() && name != start.name) || edits.description != start.description || edits.effects != start.effects || usesChanged ||
           modesJson(edits.modes) != modesJson(start.modes);
}

OrderedJson customizedCopy(const OrderedJson& item, const ItemEdits& edits, const std::string& newId) {
    const std::string oldId = textMember(item, "id");
    const std::string typed = trimmed(edits.name);
    const std::string name = typed.empty() ? textMember(item, "name") : typed;
    const ItemEdits start = itemEditsOf(item);

    // the pools of uses, each under an id of its own, and the ids what spends them must now name
    OrderedJson pools = OrderedJson::array();
    std::map<std::string, std::string> poolIds;
    if (item.contains("resources") && item["resources"].is_array()) {
        for (size_t i = 0; i < item["resources"].size(); ++i) {
            OrderedJson pool = item["resources"][i];
            const std::string was = textMember(pool, "resourceId");
            const std::string now = newId + "_uses" + (i == 0 ? std::string() : std::to_string(i + 1));
            if (!was.empty()) poolIds[was] = now;
            pool["resourceId"] = now;
            pools.push_back(std::move(pool));
        }
    }
    // the uses, only when they were edited (and are a plain number to edit)
    const bool usesChanged =
        usesEditable(item) && (edits.usesMaximum != start.usesMaximum || (edits.usesMaximum > 0 && edits.usesRecharge != start.usesRecharge));
    if (usesChanged) {
        if (edits.usesMaximum <= 0) {
            if (!pools.empty()) pools.erase(pools.begin());   // only the pool the form showed
        } else if (!pools.empty()) {
            pools[0]["maximum"] = edits.usesMaximum;
            pools[0]["recharge"] = edits.usesRecharge;
        } else {
            pools.push_back(
                OrderedJson{{"resourceId", newId + "_uses"}, {"name", name + " uses"}, {"maximum", edits.usesMaximum}, {"recharge", edits.usesRecharge}});
        }
    }

    // the numbers that changed, as old text to new text: only a number that one effect carries, or that every effect carrying it changed to the same number
    std::map<std::string, std::string> swap;
    {
        std::map<std::string, std::set<std::string>> to;   // old value -> the values its effects now have
        for (const auto& e : editableEffects(item)) {
            const auto it = edits.effects.find(e.key);
            to[numberText(e.value)].insert(numberText(it != edits.effects.end() ? it->second : e.value));
        }
        for (const auto& [from, now] : to) {
            if (now.size() == 1 && *now.begin() != from) swap[from] = *now.begin();
        }
    }

    OrderedJson out = item;
    out.erase("homebrewDraft");
    out.erase("resources");
    out["id"] = newId;
    out["name"] = name;
    out["srd"] = false;

    OrderedJson features = OrderedJson::array();
    if (item.contains("features") && item["features"].is_array()) {
        for (size_t fi = 0; fi < item["features"].size(); ++fi) {
            OrderedJson f = item["features"][fi];
            const std::string id = textMember(f, "id");
            f["id"] = id.rfind(oldId, 0) == 0 ? newId + id.substr(oldId.size()) : newId + "_" + id;
            if (!f.contains("source") || !f["source"].is_object()) f["source"] = OrderedJson{{"kind", "item"}};
            f["source"]["refId"] = newId;
            if (f.contains("effects") && f["effects"].is_array()) {
                for (size_t ei = 0; ei < f["effects"].size(); ++ei) {
                    const auto it = edits.effects.find(std::to_string(fi) + "." + std::to_string(ei));
                    if (it != edits.effects.end() && f["effects"][ei].contains("value") && f["effects"][ei]["value"].is_number())
                        f["effects"][ei]["value"] = numberJson(it->second);
                }
            }
            // what spends a pool now spends the copy's own
            if (f.contains("activation") && f["activation"].is_object() && f["activation"].contains("resourceCost") &&
                f["activation"]["resourceCost"].is_object()) {
                const auto moved = poolIds.find(textMember(f["activation"]["resourceCost"], "resourceId"));
                if (moved != poolIds.end()) f["activation"]["resourceCost"]["resourceId"] = moved->second;
            }
            if (!swap.empty()) f["description"] = replaceNumbers(textMember(f, "description"), swap);
            features.push_back(std::move(f));
        }
    }
    // the modes, only when they were edited, so a mode with more than ability changes is kept as it was otherwise
    if (!features.empty() && modesJson(edits.modes) != modesJson(start.modes)) {
        const OrderedJson modes = modesJson(edits.modes);
        if (modes.empty()) features[0].erase("modes");
        else features[0]["modes"] = modes;
    }
    if (edits.description != start.description) {
        if (features.empty()) {
            features.push_back(OrderedJson{{"id", newId + "_desc"},
                                           {"name", name},
                                           {"description", edits.description},
                                           {"source", OrderedJson{{"kind", "item"}, {"refId", newId}}},
                                           {"level", nullptr},
                                           {"effects", OrderedJson::array()},
                                           {"actions", OrderedJson::array()},
                                           {"choices", OrderedJson::array()},
                                           {"passive", true}});
        } else {
            features[0]["description"] = edits.description;
        }
    }
    out["features"] = features;

    OrderedJson properties = out.contains("properties") && out["properties"].is_array() ? out["properties"] : OrderedJson::array();
    if (std::find(properties.begin(), properties.end(), OrderedJson("customized")) == properties.end()) properties.push_back("customized");
    out["properties"] = properties;
    if (!pools.empty()) out["resources"] = pools;
    return out;
}

}   // namespace grimoire
