#include "core/ruleset/dnd5e/rules/Companion.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Rest.h"

#include <algorithm>

namespace grimoire {

namespace {

bool activeOf(const OrderedJson& entity) {
    const auto it = entity.find("companionState");
    return it != entity.end() && it->is_object() && flagMember(*it, "active", false);
}

} // namespace

const std::vector<CompanionTemplate>& companionTemplates() {
    static const std::vector<CompanionTemplate> templates = {
        // none: the companions the app knows come from classes outside the SRD
    };
    return templates;
}

const CompanionTemplate* eligibleCompanionTemplate(const OrderedJson& entity) {
    if (!entity.contains("features") || !entity["features"].is_array()) return nullptr;
    for (const auto& f : entity["features"]) {
        const std::string fid = textMember(f, "id");
        for (const auto& t : companionTemplates()) {
            if (t.grantFeatureId == fid) return &t;
        }
    }
    return nullptr;
}

bool summonCompanion(CharacterDocument& character, const ItemCatalog* items) {
    OrderedJson& entity = character.entity();
    if (activeOf(entity)) return false;
    const CompanionTemplate* tmpl = eligibleCompanionTemplate(entity);
    if (!tmpl) return false;
    const int ownerLevel = character.level();
    const int hpMax = std::max(1, tmpl->hpBase + tmpl->hpPerOwnerLevel * ownerLevel);
    entity["companionState"] = OrderedJson{{"active", true}, {"templateId", tmpl->id}, {"hp", hpMax}, {"hpMax", hpMax}};
    reconcileEntity(character, items);
    return true;
}

bool dismissCompanion(CharacterDocument& character, const ItemCatalog* items) {
    OrderedJson& entity = character.entity();
    if (!activeOf(entity)) return false;
    entity["companionState"] = nullptr;
    reconcileEntity(character, items);
    return true;
}

void syncCompanionFromOwner(OrderedJson& entity, int ownerLevel) {
    const auto it = entity.find("companionState");
    if (it == entity.end() || !it->is_object() || !flagMember(*it, "active", false)) return;
    const std::string templateId = textMember(*it, "templateId");
    const CompanionTemplate* tmpl = nullptr;
    for (const auto& t : companionTemplates()) {
        if (t.id == templateId) {
            tmpl = &t;
            break;
        }
    }
    if (!tmpl) return;   // a companion state naming content this build doesn't know: left untouched, not discarded

    const int hpMax = std::max(1, tmpl->hpBase + tmpl->hpPerOwnerLevel * ownerLevel);
    const int prevMax = intMember(*it, "hpMax");
    const int current = intMember(*it, "hp");
    OrderedJson& state = entity["companionState"];
    state["hpMax"] = hpMax;
    // rescale down if the max shrank, never free-heal if it grew (companion.ts:61-90)
    state["hp"] = prevMax > 0 ? std::min(hpMax, current) : hpMax;
}

HpChange applyCompanionDamage(CharacterDocument& character, int amount, const std::string& damageType, const ItemCatalog* items) {
    HpChange result;
    OrderedJson& entity = character.entity();
    const auto it = entity.find("companionState");
    if (amount <= 0 || it == entity.end() || !it->is_object() || !flagMember(*it, "active", false)) return result;

    const std::string templateId = textMember(*it, "templateId");
    const CompanionTemplate* tmpl = nullptr;
    for (const auto& t : companionTemplates()) {
        if (t.id == templateId) {
            tmpl = &t;
            break;
        }
    }
    if (tmpl && !damageType.empty()) {
        for (const auto& immune : tmpl->immunities) {
            if (immune == damageType) {
                result.note = tmpl->name + " is immune to " + damageType + " damage";
                return result;
            }
        }
    }

    const int hp = intMember(*it, "hp");
    const int applied = std::min(hp, amount);
    const int remaining = hp - applied;
    result.changed = true;
    result.applied = applied;

    if (remaining > 0) {
        entity["companionState"]["hp"] = remaining;
        result.note =
            (tmpl ? tmpl->name : std::string("The companion")) + " took " + std::to_string(applied) + (damageType.empty() ? "" : " " + damageType) + " damage";
        reconcileEntity(character, items);
    } else {
        entity["companionState"] = nullptr;
        result.note = (tmpl ? tmpl->name : std::string("The companion")) + " fell";
        reconcileEntity(character, items);
    }
    return result;
}

HpChange healCompanion(CharacterDocument& character, int amount) {
    HpChange result;
    OrderedJson& entity = character.entity();
    const auto it = entity.find("companionState");
    if (amount <= 0 || it == entity.end() || !it->is_object() || !flagMember(*it, "active", false)) return result;

    const int hp = intMember(*it, "hp");
    const int hpMax = intMember(*it, "hpMax");
    const int healed = std::min(hpMax, hp + amount);
    entity["companionState"]["hp"] = healed;
    result.changed = true;
    result.applied = healed - hp;
    result.note = "Healed " + std::to_string(result.applied);
    return result;
}

} // namespace grimoire
