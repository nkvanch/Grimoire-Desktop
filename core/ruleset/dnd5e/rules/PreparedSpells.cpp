#include "core/ruleset/dnd5e/rules/PreparedSpells.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

#include <algorithm>
#include <optional>
#include <set>

namespace grimoire {

namespace {

// A class's own Prepared Spells column at this class level (its record's preparedSpellsByLevel, as the phone app's levelingSpells.ts): the 2024
// classes carry one, each its own (the wizard's runs ahead of the cleric's from the 14th level). None for a class that states no column.
std::optional<int> preparedColumnAt(const OrderedJson& classRecord, int level) {
    if (!classRecord.contains("preparedSpellsByLevel") || !classRecord["preparedSpellsByLevel"].is_array()) return std::nullopt;
    const OrderedJson& column = classRecord["preparedSpellsByLevel"];
    if (level < 1 || static_cast<size_t>(level) > column.size() || !column[level - 1].is_number_integer()) return std::nullopt;
    return column[level - 1].get<int>();
}

std::string baseClassId(const std::string& id) { return dnd5e::baseRecordId(id); }

} // namespace

std::vector<PreparedAllowance> preparedAllowances(const CharacterDocument& character, const ItemCatalog& catalog) {
    std::vector<PreparedAllowance> out;
    const OrderedJson& entity = character.entity();
    if (!entity.contains("identity") || !entity["identity"].is_object()) return out;
    const OrderedJson& identity = entity["identity"];
    std::vector<std::pair<std::string, int>> classes;
    if (identity.contains("classes") && identity["classes"].is_array() && !identity["classes"].empty()) {
        for (const auto& c : identity["classes"]) classes.push_back({textMember(c, "classId"), intMember(c, "level", 0)});
    } else if (!textMember(identity, "classId").empty()) {
        classes.push_back({textMember(identity, "classId"), characterLevel(entity)});
    }
    if (classes.empty()) return out;

    NativeDerived derived;
    bool haveDerived = false;
    for (const auto& [classId, level] : classes) {
        const OrderedJson* record = catalog.findClass(classId);
        if (!record || level < 1) continue;
        const std::string policy = record->value("spellPreparationPolicy", std::string());
        if (policy != "full_list_prepared" && policy != "spellbook_prepared") continue;

        PreparedAllowance a;
        a.classId = classId;
        a.policy = policy;
        a.classLevel = level;
        if (const auto column = preparedColumnAt(*record, level)) {
            a.limit = *column;
        } else {
            if (!haveDerived) {
                derived = recomputeDerived(character, &catalog);
                haveDerived = true;
            }
            const std::string ability = record->value("spellcastingAbility", std::string("int"));
            const int score = derived.abilityScores.is_object() && derived.abilityScores.contains(ability) && derived.abilityScores[ability].is_number()
                                  ? derived.abilityScores[ability].get<int>()
                                  : 10;
            const bool half = dnd5e::preparesAsHalfCaster(classId);
            if (half && level < 2) {
                a.limit = 0;   // it does not cast before the second level
            } else {
                a.limit = std::max(1, abilityModifier(score) + (half ? level / 2 : level));
            }
        }
        out.push_back(a);
    }
    return out;
}

PreparedStatus preparedStatus(const CharacterDocument& character, const ItemCatalog& catalog) {
    PreparedStatus status;
    for (const auto& a : preparedAllowances(character, catalog)) {
        status.applies = true;
        status.limit += a.limit;
    }
    if (!status.applies) return status;
    const OrderedJson& entity = character.entity();
    if (!entity.contains("spellcasting") || !entity["spellcasting"].is_object() || !entity["spellcasting"].contains("prepared") ||
        !entity["spellcasting"]["prepared"].is_array())
        return status;
    std::set<std::string> always;   // what a subclass always prepares
    if (entity.contains("entitlements") && entity["entitlements"].is_array()) {
        for (const auto& e : entity["entitlements"]) {
            if (textMember(e, "kind") == "spell_access" && textMember(e, "sourceKind") == "subclass") always.insert(textMember(e, "key"));
        }
    }
    const std::string ruleset = textMember(entity, "rulesetId", dnd5e::defaultRulesetId());
    for (const auto& id : entity["spellcasting"]["prepared"]) {
        if (!id.is_string() || always.count(id.get<std::string>())) continue;
        const OrderedJson* spell = catalog.findSpell(id.get<std::string>(), ruleset);
        if (spell && spell->value("level", 0) == 0) continue;   // a cantrip is not prepared
        ++status.prepared;
    }
    return status;
}

} // namespace grimoire
