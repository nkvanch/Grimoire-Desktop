#include "core/ruleset/dnd5e/rules/Hitpoints.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"
#include "core/ruleset/dnd5e/rules/Transformation.h"

#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/rules/WildShape.h"

#include <algorithm>
#include <cmath>

namespace grimoire {

namespace {

constexpr int kMaxLogEntries = 40;   // damageLog.ts MAX_ENTRIES
constexpr int kKeepTurns = 8;        // damageLog.ts KEEP_TURNS

void logDamage(OrderedJson& entity, int amount, const std::string& type) {
    if (!(amount > 0)) return;
    const int turn = intMember(entity, "turnCounter", 0);
    OrderedJson kept = OrderedJson::array();
    if (entity.contains("damageLog") && entity["damageLog"].is_array()) {
        for (const auto& entry : entity["damageLog"]) {
            if (intMember(entry, "turn", 0) >= turn - kKeepTurns) kept.push_back(entry);
        }
    }
    OrderedJson entry = OrderedJson::object();
    entry["turn"] = turn;
    entry["amount"] = amount;
    if (!type.empty()) entry["type"] = type;
    kept.push_back(entry);
    while (static_cast<int>(kept.size()) > kMaxLogEntries) kept.erase(kept.begin());
    entity["damageLog"] = kept;
}

// suspendForDamage: a feature that says damage of this type switches it off, for a time
void suspendForDamage(OrderedJson& entity, const std::string& type) {
    if (type.empty() || !entity.contains("features") || !entity["features"].is_array()) return;
    const int turn = intMember(entity, "turnCounter", 0);
    for (const auto& f : entity["features"]) {
        auto s = f.find("suspendOn");
        if (s == f.end() || !s->is_object()) continue;
        if (textMember(*s, "damageType") != type) continue;
        const std::string id = textMember(f, "id");
        const std::string until = textMember(*s, "until");
        const int end = turn + (until == "end_of_this_turn" ? 1 : 2);
        OrderedJson rest = OrderedJson::array();
        int existingUntil = 0;
        bool hasExisting = false;
        if (entity.contains("suspensions") && entity["suspensions"].is_array()) {
            for (const auto& e : entity["suspensions"]) {
                if (textMember(e, "featureId") == id) {
                    if (!hasExisting) {
                        hasExisting = true;
                        existingUntil = intMember(e, "until", 0);
                    }
                } else {
                    rest.push_back(e);
                }
            }
        }
        OrderedJson added = OrderedJson::object();
        added["featureId"] = id;
        added["until"] = (hasExisting && existingUntil > end) ? existingUntil : end;
        added["reason"] = type + " damage";
        rest.push_back(added);
        entity["suspensions"] = rest;
    }
}

// After a hit: someone who still concentrates makes a Constitution save against the damage taken. At 0 hit points the spell ends with no save.
std::string concentrationReminder(const OrderedJson& entity, int taken) {
    const OrderedJson& held = memberOrNull(memberOrNull(entity, "spellcasting"), "concentrating");
    if (taken <= 0 || !held.is_string() || held.get<std::string>().empty()) return {};
    if (!formHasHitPoints(entity) && intMember(memberOrNull(memberOrNull(entity, "resources"), "hp"), "current") == 0)
        return "At 0 hit points concentration ends";
    return "Concentration: Constitution save, DC " + std::to_string(concentrationSaveDc(taken, textMember(entity, "rulesetId")));
}

} // namespace

HpChange applyDamage(CharacterDocument& character, int amount, const std::string& damageType, const ItemCatalog* items, bool deathSavesPersist,
                     bool reductionFirst) {
    HpChange result;
    if (amount <= 0) return result;
    OrderedJson& entity = character.entity();

    int resolved = amount;
    if (!damageType.empty()) {
        const DamageModifiers modifiers = damageModifiersFor(character, damageType, items);
        if (modifiers.response == DamageResponse::Immunity) {
            result.note = "Immune to " + damageType + " damage";
            return result;
        }
        if (reductionFirst && modifiers.flatReduction > 0) resolved = std::max(0, resolved - modifiers.flatReduction);
        if (modifiers.response == DamageResponse::Resistance) resolved = static_cast<int>(std::floor(resolved / 2.0));
        else if (modifiers.response == DamageResponse::Vulnerability) resolved = resolved * 2;
        if (!reductionFirst && modifiers.flatReduction > 0) resolved = std::max(0, resolved - modifiers.flatReduction);
    }

    OrderedJson& hp = entity["resources"]["hp"];
    const int current = intMember(hp, "current");
    const int temp = intMember(hp, "temp");
    const bool wasAtZero = current == 0;
    const int tempAbsorbed = std::min(temp, resolved);
    const int remaining = resolved - tempAbsorbed;
    const int newCurrent = std::max(0, current - remaining);

    OrderedJson& saves = entity["resources"]["deathSaves"];
    if (newCurrent == 0 && !wasAtZero) {
        saves["successes"] = 0;
        if (!deathSavesPersist) saves["failures"] = 0;   // the campaign's house rule decides, handed down by the caller
        saves["stable"] = false;
    } else if (newCurrent == 0 && wasAtZero && remaining > 0) {
        saves["stable"] = false;
        saves["failures"] = std::min(3, intMember(saves, "failures") + 1);
    }

    hp["current"] = newCurrent;
    hp["temp"] = temp - tempAbsorbed;
    logDamage(entity, resolved, damageType);
    if (resolved > 0) suspendForDamage(entity, damageType);

    result.changed = true;
    result.applied = resolved;
    result.note = "Took " + std::to_string(resolved) + (damageType.empty() ? "" : " " + damageType) + " damage";
    if (resolved != amount) result.note += " (from " + std::to_string(amount) + ")";
    if (newCurrent == 0 && !wasAtZero) result.note += ". Down: roll death saves";
    result.reminder = concentrationReminder(entity, resolved);
    return result;
}

int concentrationSaveDc(int damageTaken, const std::string& rulesetId) {
    const int dc = std::max(10, damageTaken / 2);
    return dnd5e::editionRule(rulesetId, "concentrationDcStopsAt30") ? std::min(30, dc) : dc;
}

HpChange applyWildShapeDamage(CharacterDocument& character, int amount, const std::string& damageType, bool nonmagicalAttack, const ItemCatalog* items,
                              bool deathSavesPersist, bool reductionFirst) {
    HpChange result;
    OrderedJson& entity = character.entity();
    const auto ws = entity.find("wildShapeState");
    if (amount <= 0 || ws == entity.end() || !ws->is_object() || !flagMember(*ws, "active", false)) return result;

    if (!formHasHitPoints(entity)) {
        result = applyDamage(character, amount, damageType, items, deathSavesPersist, reductionFirst);
        // nobody holds a form while unconscious
        if (intMember(entity["resources"]["hp"], "current") == 0 && endWildShape(character, items)) result.note += ". The shape ended";
        else reconcileEntity(character, items);
        return result;
    }

    const OrderedJson* form = activeFormOf(entity, items);
    const bool nonmagicalBps = nonmagicalAttack && form && flagMember(*form, "nonmagicalPhysicalResistance", false) &&
                               (damageType == "bludgeoning" || damageType == "piercing" || damageType == "slashing");
    int resolved = amount;
    if (!damageType.empty()) {
        const DamageModifiers modifiers = damageModifiersFor(character, damageType, items);
        if (modifiers.response == DamageResponse::Immunity) {
            result.note = "The form is immune to " + damageType + " damage";
            return result;
        }
        if (reductionFirst && modifiers.flatReduction > 0) resolved = std::max(0, resolved - modifiers.flatReduction);
        // one halving however many reasons there are
        if (modifiers.response == DamageResponse::Resistance || nonmagicalBps) resolved = static_cast<int>(std::floor(resolved / 2.0));
        else if (modifiers.response == DamageResponse::Vulnerability) resolved = resolved * 2;
    }

    OrderedJson& hp = entity["resources"]["hp"];
    const int temp = intMember(hp, "temp");
    const int tempAbsorbed = std::min(temp, resolved);
    const int hpDamage = resolved - tempAbsorbed;
    const int beastHp = intMember(*ws, "beastHp");
    // what the form and the temporary hit points took is logged here; the overflow is logged by applyDamage below.
    // (logging adds a member to the character, so the references above are used before it)
    if (tempAbsorbed > 0) hp["temp"] = temp - tempAbsorbed;
    if (hpDamage < beastHp) (*ws)["beastHp"] = beastHp - hpDamage;
    logDamage(entity, hpDamage < beastHp ? resolved : tempAbsorbed + beastHp, damageType);

    result.changed = true;
    result.applied = resolved;
    if (hpDamage < beastHp) {
        result.note = "The form took " + std::to_string(resolved) + (damageType.empty() ? "" : " " + damageType) + " damage";
        reconcileEntity(character, items);
        result.reminder = concentrationReminder(entity, resolved);
        return result;
    }

    const int overflow = hpDamage - beastHp;
    endWildShape(character, items);
    result.note = "The form fell and the shape ended";
    if (overflow > 0) {
        const HpChange rest = applyDamage(character, overflow, std::string(), items, deathSavesPersist);
        result.note += ". " + rest.note;
        reconcileEntity(character, items);
    }
    result.reminder = concentrationReminder(entity, resolved);   // one save for the whole hit, not for what was left of it
    return result;
}

HpChange applyHealing(CharacterDocument& character, int amount, bool deathSavesPersist) {
    HpChange result;
    if (amount <= 0) return result;
    OrderedJson& entity = character.entity();
    if (formHasHitPoints(entity)) {   // the form is what is hurt, so it is what heals
        OrderedJson& ws = entity["wildShapeState"];
        const int beastHp = intMember(ws, "beastHp");
        ws["beastHp"] = beastHp + std::min(amount, intMember(ws, "beastHpMax") - beastHp);   // in this order the largest amount does not run over
        result.changed = true;
        result.applied = intMember(ws, "beastHp") - beastHp;
        result.note = "The form healed " + std::to_string(result.applied);
        return result;
    }
    OrderedJson& hp = entity["resources"]["hp"];
    const int current = intMember(hp, "current");
    const int maximum = intMember(hp, "maximum");
    const int newCurrent = current + std::min(amount, maximum - current);
    hp["current"] = newCurrent;
    if (newCurrent > 0) {
        OrderedJson& saves = entity["resources"]["deathSaves"];
        saves["successes"] = 0;
        if (!deathSavesPersist) saves["failures"] = 0;
        saves["stable"] = false;
    }
    result.changed = true;
    result.applied = newCurrent - current;
    result.note = "Healed " + std::to_string(result.applied);
    return result;
}

HpChange applyTempHp(CharacterDocument& character, int amount) {
    HpChange result;
    OrderedJson& hp = character.entity()["resources"]["hp"];
    if (amount <= intMember(hp, "temp")) {
        result.note = "You already have more temporary hit points";
        return result;
    }
    hp["temp"] = amount;
    result.changed = true;
    result.applied = amount;
    result.note = "Temporary hit points: " + std::to_string(amount);
    return result;
}

} // namespace grimoire
