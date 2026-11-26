#include "core/ruleset/dnd5e/rules/MulticlassRules.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/MulticlassPrerequisites.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"

#include <optional>

namespace grimoire {

namespace {

// a class's requirement: the one its record declares (a homebrew class's, see compileClassFields), else the ruleset table's
std::optional<ClassPrerequisite> requirementOf(const std::string& classId, const OrderedJson* record) {
    if (record && record->contains("multiclassPrerequisites") && (*record)["multiclassPrerequisites"].is_array()) {
        ClassPrerequisite declared;
        for (const auto& option : (*record)["multiclassPrerequisites"]) {
            if (!option.is_array()) continue;
            std::vector<AbilityNeed> needs;
            for (const auto& n : option) {
                if (!n.is_object() || !n.contains("ability") || !n["ability"].is_string()) continue;
                const int minimum = n.contains("minimum") && n["minimum"].is_number() ? n["minimum"].get<int>() : 13;
                needs.push_back({n["ability"].get<std::string>(), minimum});
            }
            if (!needs.empty()) declared.alternatives.push_back(needs);
        }
        if (!declared.alternatives.empty()) return declared;
    }
    if (const ClassPrerequisite* table = dnd5eMulticlassPrerequisite(classId)) return *table;
    return std::nullopt;
}

std::vector<std::string> heldClasses(const OrderedJson& entity) {
    std::vector<std::string> out;
    if (!entity.contains("identity") || !entity["identity"].is_object()) return out;
    const OrderedJson& identity = entity["identity"];
    if (identity.contains("classes") && identity["classes"].is_array() && !identity["classes"].empty()) {
        for (const auto& c : identity["classes"]) {
            if (intMember(c, "level", 0) > 0 && !textMember(c, "classId").empty()) out.push_back(textMember(c, "classId"));
        }
    } else if (!textMember(identity, "classId").empty()) {
        out.push_back(textMember(identity, "classId"));
    }
    return out;
}

} // namespace

std::vector<MulticlassLack> multiclassLacks(const CharacterDocument& character, const std::string& addingClassId, const ItemCatalog& catalog) {
    std::vector<MulticlassLack> out;
    std::vector<std::string> classes = heldClasses(character.entity());
    if (!addingClassId.empty()) {
        bool has = false;
        for (const auto& c : classes) has = has || c == addingClassId;
        if (!has) classes.push_back(addingClassId);
    }
    if (classes.size() < 2) return out;

    const NativeDerived derived = recomputeDerived(character, &catalog);
    auto score = [&](const std::string& ability) {
        return derived.abilityScores.is_object() && derived.abilityScores.contains(ability) && derived.abilityScores[ability].is_number()
                   ? derived.abilityScores[ability].get<int>()
                   : 10;
    };
    for (const auto& classId : classes) {
        const OrderedJson* record = catalog.findClass(classId);
        const std::optional<ClassPrerequisite> need = requirementOf(classId, record);
        if (!need) continue;
        bool met = false;
        for (const auto& option : need->alternatives) {
            bool all = true;
            for (const auto& n : option) all = all && score(n.ability) >= n.minimum;
            met = met || all;
        }
        if (met) continue;
        std::string what;
        for (size_t i = 0; i < need->alternatives.size(); ++i) {
            if (i > 0) what += " or ";
            for (size_t j = 0; j < need->alternatives[i].size(); ++j) {
                if (j > 0) what += " and ";
                what += abilityName(need->alternatives[i][j].ability) + " " + std::to_string(need->alternatives[i][j].minimum);
            }
        }
        const std::string name = record && record->contains("name") && (*record)["name"].is_string() ? (*record)["name"].get<std::string>() : classId;
        out.push_back({classId, name + " needs " + what});
    }
    return out;
}

} // namespace grimoire
