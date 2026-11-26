#include "core/ruleset/dnd5e/MulticlassPrerequisites.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

#include <map>

namespace grimoire {

const ClassPrerequisite* dnd5eMulticlassPrerequisite(const std::string& classId) {
    // built once from the declared needs and never changed after (rule A-19), so the pointer handed out stays valid
    static const std::map<std::string, ClassPrerequisite> table = [] {
        std::map<std::string, ClassPrerequisite> t;
        for (const auto& [id, alternatives] : dnd5e::declaredMulticlassNeeds()) {
            for (const auto& abilities : alternatives) {
                std::vector<AbilityNeed> alternative;
                for (const std::string& a : abilities) alternative.push_back({a, dnd5e::declaredMulticlassMinimum()});
                t[id].alternatives.push_back(alternative);
            }
        }
        return t;
    }();
    const auto it = table.find(dnd5e::baseRecordId(classId));
    return it == table.end() ? nullptr : &it->second;
}

} // namespace grimoire
