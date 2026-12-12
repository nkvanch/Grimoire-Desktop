#include "core/ruleset/dnd5e/rules/Summons.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Rest.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>

namespace grimoire {

namespace {

// the features that carry a summon, by id
std::map<std::string, const OrderedJson*> templatesOf(const OrderedJson& entity) {
    std::map<std::string, const OrderedJson*> out;
    const auto features = entity.find("features");
    if (features == entity.end() || !features->is_array()) return out;
    for (const auto& f : *features) {
        if (!f.is_object() || !flagMember(f, "isActive", true)) continue;
        const auto t = f.find("companionTemplate");
        if (t != f.end() && t->is_object()) out[textMember(f, "id")] = &*t;
    }
    return out;
}

// a whole number from a number or a formula; nothing when it cannot be worked out
std::optional<int> wholeFrom(const OrderedJson& value, const FormulaInputs& inputs) {
    if (value.is_number()) return static_cast<int>(value.get<double>());
    if (!value.is_string()) return std::nullopt;
    const auto v = evaluateFormula(value.get<std::string>(), inputs);
    if (!v || !v->isPlainNumber() || v->flat > 100000 || v->flat < -100000) return std::nullopt;
    return static_cast<int>(std::floor(v->flat));
}

int hpMaxOf(const OrderedJson& tmpl, const FormulaInputs& inputs) {
    std::optional<int> hp;
    if (tmpl.contains("hpFormula")) hp = wholeFrom(tmpl["hpFormula"], inputs);
    if (!hp && tmpl.contains("hp")) hp = wholeFrom(tmpl["hp"], inputs);
    return std::max(1, hp.value_or(1));
}

std::string capacityNameOf(const OrderedJson& tmpl, const std::string& featureId) {
    const auto c = tmpl.find("capacity");
    const std::string name = c != tmpl.end() && c->is_object() ? textMember(*c, "name") : std::string();
    return name.empty() ? featureId : name;
}

int weightOf(const OrderedJson& tmpl) { return std::max(1, intMember(tmpl, "weight", 1)); }

// the capacity's maximum: none for unlimited; one when the template names no capacity
struct Limit {
    bool unlimited = false;
    std::optional<int> max;   // empty with unlimited false: the formula cannot be worked out
};
Limit limitOf(const OrderedJson& tmpl, const FormulaInputs& inputs) {
    Limit limit;
    const auto c = tmpl.find("capacity");
    if (c == tmpl.end() || !c->is_object() || !c->contains("max")) {
        limit.max = 1;
        return limit;
    }
    const OrderedJson& max = (*c)["max"];
    if (max.is_string() && max.get<std::string>() == "unlimited") {
        limit.unlimited = true;
        return limit;
    }
    limit.max = wholeFrom(max, inputs);
    if (limit.max) limit.max = std::max(0, *limit.max);
    return limit;
}

int usedOf(const OrderedJson& entity, const std::string& capacity) {
    int used = 0;
    const auto summons = entity.find("summons");
    if (summons == entity.end() || !summons->is_array()) return 0;
    for (const auto& s : *summons) {
        if (textMember(s, "capacity") == capacity) used += std::max(1, intMember(s, "weight", 1));
    }
    return used;
}

OrderedJson* summonOf(OrderedJson& entity, const std::string& id) {
    const auto summons = entity.find("summons");
    if (summons == entity.end() || !summons->is_array()) return nullptr;
    for (auto& s : *summons) {
        if (textMember(s, "id") == id) return &s;
    }
    return nullptr;
}

void removeSummon(OrderedJson& entity, const std::string& id) {
    OrderedJson kept = OrderedJson::array();
    for (const auto& s : entity["summons"]) {
        if (textMember(s, "id") != id) kept.push_back(s);
    }
    if (kept.empty()) entity.erase("summons");
    else entity["summons"] = kept;
}

// the final scores, as the sheet's list uses them
FormulaInputs inputsOf(const CharacterDocument& character, const ItemCatalog* items) {
    return formulaInputsFrom(character.entity(), recomputeDerived(character, items).abilityScores);
}

} // namespace

OrderedJson summonablesOf(const OrderedJson& entity, const FormulaInputs& inputs) {
    OrderedJson out = OrderedJson::array();
    for (const auto& [featureId, tmpl] : templatesOf(entity)) {
        OrderedJson row = OrderedJson::object();
        row["featureId"] = featureId;
        row["name"] = textMember(*tmpl, "name");
        row["ac"] = intMember(*tmpl, "ac");
        row["hpMax"] = hpMaxOf(*tmpl, inputs);
        row["speed"] = intMember(*tmpl, "speed");
        row["attacks"] = tmpl->contains("attacks") && (*tmpl)["attacks"].is_array() ? (*tmpl)["attacks"] : OrderedJson::array();
        const std::string capacity = capacityNameOf(*tmpl, featureId);
        const Limit limit = limitOf(*tmpl, inputs);
        const int used = usedOf(entity, capacity);
        const int weight = weightOf(*tmpl);
        row["capacity"] =
            OrderedJson{{"name", capacity}, {"used", used}, {"max", limit.unlimited || !limit.max ? OrderedJson(nullptr) : OrderedJson(*limit.max)}};
        row["weight"] = weight;
        std::string reason;
        if (!limit.unlimited && !limit.max) reason = "The capacity's formula cannot be worked out.";
        else if (!limit.unlimited && used + weight > *limit.max) {
            reason = capacity + " is full: " + std::to_string(used) + " of " + std::to_string(*limit.max) +
                     (weight > 1 ? ", and this one takes " + std::to_string(weight) : "") + ".";
        }
        row["canSummon"] = reason.empty();
        if (!reason.empty()) row["reason"] = reason;
        out.push_back(row);
    }
    return out;
}

OrderedJson summonsOf(const OrderedJson& entity) {
    OrderedJson out = OrderedJson::array();
    const auto summons = entity.find("summons");
    if (summons == entity.end() || !summons->is_array()) return out;
    const auto templates = templatesOf(entity);
    for (const auto& s : *summons) {
        OrderedJson row = OrderedJson::object();
        row["id"] = textMember(s, "id");
        row["featureId"] = textMember(s, "featureId");
        row["name"] = textMember(s, "name");
        row["hp"] = intMember(s, "hp");
        row["hpMax"] = intMember(s, "hpMax");
        const auto t = templates.find(textMember(s, "featureId"));
        if (t != templates.end()) {
            row["ac"] = intMember(*t->second, "ac");
            row["speed"] = intMember(*t->second, "speed");
            row["attacks"] = t->second->contains("attacks") && (*t->second)["attacks"].is_array() ? (*t->second)["attacks"] : OrderedJson::array();
            row["immunities"] = t->second->contains("immunities") && (*t->second)["immunities"].is_array() ? (*t->second)["immunities"] : OrderedJson::array();
        }
        out.push_back(row);
    }
    return out;
}

SummonResult summonCreature(CharacterDocument& character, const std::string& featureId, const ItemCatalog* items) {
    SummonResult result;
    OrderedJson& entity = character.entity();
    const FormulaInputs inputs = inputsOf(character, items);
    for (const auto& row : summonablesOf(entity, inputs)) {
        if (textMember(row, "featureId") != featureId) continue;
        if (!flagMember(row, "canSummon", false)) {
            result.reason = textMember(row, "reason");
            return result;
        }
        int n = 0;
        if (entity.contains("summons") && entity["summons"].is_array()) {
            for (const auto& s : entity["summons"]) {
                const std::string id = textMember(s, "id");
                if (id.rfind("summon_", 0) == 0 && id.size() > 7 && id.size() < 14 && id.find_first_not_of("0123456789", 7) == std::string::npos)
                    n = std::max(n, std::stoi(id.substr(7)));
            }
        } else {
            entity["summons"] = OrderedJson::array();
        }
        const int hpMax = intMember(row, "hpMax", 1);
        OrderedJson summon = OrderedJson::object();
        summon["id"] = "summon_" + std::to_string(n + 1);
        summon["featureId"] = featureId;
        summon["name"] = textMember(row, "name");
        summon["hp"] = hpMax;
        summon["hpMax"] = hpMax;
        summon["capacity"] = textMember(row["capacity"], "name", featureId);
        summon["weight"] = intMember(row, "weight", 1);
        entity["summons"].push_back(summon);
        result.ok = true;
        result.id = summon["id"].get<std::string>();
        reconcileEntity(character, items);
        return result;
    }
    result.reason = "There is nothing to summon with that.";
    return result;
}

bool dismissSummon(CharacterDocument& character, const std::string& summonId, const ItemCatalog* items) {
    if (!summonOf(character.entity(), summonId)) return false;
    removeSummon(character.entity(), summonId);
    reconcileEntity(character, items);
    return true;
}

HpChange damageSummon(CharacterDocument& character, const std::string& summonId, int amount, const std::string& damageType, const ItemCatalog* items) {
    HpChange result;
    OrderedJson& entity = character.entity();
    OrderedJson* summon = summonOf(entity, summonId);
    if (!summon || amount <= 0) return result;
    const std::string name = textMember(*summon, "name");
    const auto templates = templatesOf(entity);
    const auto t = templates.find(textMember(*summon, "featureId"));
    if (t != templates.end() && !damageType.empty() && t->second->contains("immunities") && (*t->second)["immunities"].is_array()) {
        for (const auto& immune : (*t->second)["immunities"]) {
            if (immune.is_string() && immune.get<std::string>() == damageType) {
                result.note = name + " is immune to " + damageType + " damage";
                return result;
            }
        }
    }
    const int hp = intMember(*summon, "hp");
    const int applied = std::min(hp, amount);
    result.changed = true;
    result.applied = applied;
    if (hp - applied > 0) {
        (*summon)["hp"] = hp - applied;
        result.note = name + " took " + std::to_string(applied) + (damageType.empty() ? "" : " " + damageType) + " damage";
    } else {
        removeSummon(entity, summonId);
        result.note = name + " fell";
    }
    reconcileEntity(character, items);
    return result;
}

HpChange healSummon(CharacterDocument& character, const std::string& summonId, int amount) {
    HpChange result;
    OrderedJson* summon = summonOf(character.entity(), summonId);
    if (!summon || amount <= 0) return result;
    const int hp = intMember(*summon, "hp");
    const int healed = std::min(intMember(*summon, "hpMax"), hp + amount);
    (*summon)["hp"] = healed;
    result.changed = healed != hp;
    result.applied = healed - hp;
    result.note = "Healed " + std::to_string(result.applied);
    return result;
}

void syncSummons(OrderedJson& entity, const FormulaInputs& inputs) {
    const auto summons = entity.find("summons");
    if (summons == entity.end() || !summons->is_array()) return;
    const auto templates = templatesOf(entity);
    const auto ws = entity.find("wildShapeState");
    const bool inForm = ws != entity.end() && ws->is_object() && flagMember(*ws, "active", false);
    OrderedJson kept = OrderedJson::array();
    for (auto s : *summons) {
        const auto t = templates.find(textMember(s, "featureId"));
        if (t == templates.end()) continue;   // its feature is gone: so is the summon
        if (inForm) {
            kept.push_back(s);
            continue;
        }   // the scores now are the form's, not the owner's: the numbers wait
        const int hpMax = hpMaxOf(*t->second, inputs);
        s["hpMax"] = hpMax;
        s["hp"] = std::min(hpMax, intMember(s, "hp", hpMax));   // a lower maximum lowers it; a higher one does not heal
        kept.push_back(s);
    }
    if (kept.empty()) entity.erase("summons");
    else entity["summons"] = kept;
}

} // namespace grimoire
