#include "core/ruleset/dnd5e/live/CharacterVitals.h"

#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"

#include <algorithm>
#include <set>
#include <string>

namespace grimoire {

namespace {

// A room refuses a whole report over one list or text that is too long, so they are cut to what it takes. Letters are counted as the phone counts
// them (JavaScript's string length).
constexpr size_t kRows = 64;
constexpr size_t kLetters = 80;

std::string cut(const std::string& text) {
    size_t letters = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        const auto byte = static_cast<unsigned char>(text[i]);
        if ((byte & 0xC0) == 0x80) continue;   // inside a letter
        letters += byte >= 0xF0 ? 2 : 1;
        if (letters > kLetters) return text.substr(0, i);
    }
    return text;
}

void add(OrderedJson& rows, OrderedJson row) {
    if (rows.size() < kRows) rows.push_back(std::move(row));
}

OrderedJson defensesOf(const OrderedJson& entity, const OrderedJson& derived, const ItemCatalog* items) {
    std::set<std::string> resistances, immunities, vulnerabilities, conditionImmunities;
    for (const auto& view : activeEffectsOfEntity(entity, items)) {
        const std::string type = textMember(view.effect, "type"), operation = textMember(view.effect, "operation"), target = textMember(view.effect, "target");
        if (type == "condition_immunity") conditionImmunities.insert(target);
        if (type == "grant_immunity" && operation == "immunity" && target != "critical_hits_against" && target != "sleep_magic") immunities.insert(target);
        if (type == "grant_resistance" && operation == "resistance") resistances.insert(target);
        if (type == "grant_resistance" && operation == "vulnerability") vulnerabilities.insert(target);
    }
    for (const auto& type : immunities) resistances.erase(type);
    return OrderedJson{{"resistances", resistances},
                       {"immunities", immunities},
                       {"vulnerabilities", vulnerabilities},
                       {"conditionImmunities", conditionImmunities},
                       {"critsNegated", flagMember(derived, "critsNegated", false)}};
}

OrderedJson runningEffectsOf(const OrderedJson& entity) {
    OrderedJson out = OrderedJson::array();
    if (const OrderedJson* flags = objectMember(memberOrNull(entity, "conditionMonitor"), "flags")) {
        for (const auto& [key, on] : flags->items()) {
            if (key == "concentrating" || !on.is_boolean() || !on.get<bool>()) continue;
            std::string name = key;
            constexpr std::string_view kSuffix = "_active";
            if (name.size() >= kSuffix.size() && name.compare(name.size() - kSuffix.size(), kSuffix.size(), kSuffix) == 0)
                name.resize(name.size() - kSuffix.size());
            std::replace(name.begin(), name.end(), '_', ' ');
            add(out, cut(name));
        }
    }
    for (const auto& mark : arrayOrEmpty(entity, "trackedEffects")) {
        const std::string target = textMember(mark, "targetName");
        add(out, cut(textMember(mark, "name") + (target.empty() ? "" : " on " + target)));
    }
    for (const auto& aura : arrayOrEmpty(entity, "receivedAuras")) add(out, cut(textMember(aura, "label")));
    return out;
}

}   // namespace

OrderedJson characterVitals(const OrderedJson& entity, const OrderedJson& derived, const ItemCatalog* items) {
    const OrderedJson& resources = memberOrNull(entity, "resources");
    const OrderedJson& monitor = memberOrNull(entity, "conditionMonitor");
    const OrderedJson* casting = objectMember(entity, "spellcasting");
    const OrderedJson& saves = memberOrNull(resources, "deathSaves");

    OrderedJson conditions = OrderedJson::array(), pools = OrderedJson::array(), slots = nullptr;
    for (const auto& c : arrayOrEmpty(monitor, "active")) add(conditions, textMember(c, "id"));
    for (const auto& r : arrayOrEmpty(resources, "custom"))
        add(pools, {{"id", textMember(r, "id")}, {"name", textMember(r, "name")}, {"current", intMember(r, "current")}, {"maximum", intMember(r, "maximum")}});
    if (casting) {
        slots = OrderedJson::object();
        for (const auto& [tier, slot] : memberOrNull(*casting, "slots").items())
            if (intMember(slot, "total") > 0) slots[tier] = slot;
    }
    const std::string spell = casting ? textMember(*casting, "concentrating") : std::string();
    return OrderedJson{
        {"tempHp", intMember(memberOrNull(resources, "hp"), "temp")},
        {"speed", intMember(derived, "speed")},
        {"exhaustion", intMember(monitor, "exhaustion")},
        {"conditions", conditions},
        {"concentration", spell.empty() ? OrderedJson(nullptr) : OrderedJson(spell)},
        {"deathSaves",
         {{"successes", intMember(saves, "successes")}, {"failures", intMember(saves, "failures")}, {"stable", flagMember(saves, "stable", false)}}},
        {"resources", pools},
        {"spellSlots", slots},
        {"passives",
         {{"perception", intMember(derived, "passivePerception")},
          {"investigation", intMember(derived, "passiveInvestigation")},
          {"insight", intMember(derived, "passiveInsight")}}},
        {"defenses", defensesOf(entity, derived, items)},
        {"effects", runningEffectsOf(entity)}};
}

}   // namespace grimoire
