#include "core/state/IdSource.h"
#include "core/ruleset/dnd5e/rules/Projection.h"
#include "core/io/JsonMembers.h"

#include <set>

namespace grimoire {

namespace {

std::set<std::string> featureIdsOf(const OrderedJson& entity) {
    std::set<std::string> ids;
    if (entity.contains("features") && entity["features"].is_array())
        for (const auto& f : entity["features"]) ids.insert(textMember(f, "id"));
    return ids;
}

int openChoicesOf(const OrderedJson& entity) {
    int n = 0;
    if (entity.contains("choices") && entity["choices"].is_array())
        for (const auto& c : entity["choices"])
            if (!flagMember(c, "resolved", false)) ++n;
    return n;
}

} // namespace

Projection projectLevels(const CharacterDocument& character, const std::vector<std::string>& classIds, const ItemCatalog& catalog, const LevelRules& rules,
                         const mechanics::OverruleSet& overrule) {
    CountingIds previewIds;   // the plan's characters are thrown away: their ids are never kept
    Projection out;
    if (classIds.empty()) {
        const int level = intMember(character.entity().value("identity", OrderedJson::object()), "level", 0);
        out.note = level >= 20 ? "This character is at level 20, the highest there is." : "Choose a level to plan to.";
        return out;
    }
    LevelRules planRules = rules;
    if (planRules.hpMode == "rolled") planRules.hpMode = "fixed";   // nothing is rolled for a plan: the fixed mode is the average roll
    bool stopped = false;
    const SimulationResult result = simulate(character, &catalog, [&](CharacterDocument& doc) {
        for (const std::string& classId : classIds) {
            const std::set<std::string> had = featureIdsOf(doc.entity());
            const int openBefore = openChoicesOf(doc.entity());
            const LevelUpResult step = levelUpClass(doc, previewIds, classId, catalog, planRules, std::nullopt, overrule);
            if (!step.done) {
                const int level = intMember(doc.entity().value("identity", OrderedJson::object()), "level", 0);
                out.note = "Stops at level " + std::to_string(level) + ": " + step.note;
                stopped = true;
                return;
            }
            ProjectionStep s;
            s.characterLevel = step.characterLevel;
            s.classId = classId;
            s.classLevel = step.classLevel;
            for (const auto& f : doc.entity().value("features", OrderedJson::array())) {
                if (!had.count(textMember(f, "id"))) s.newFeatures.push_back(textMember(f, "name", textMember(f, "id")));
            }
            s.newChoices = std::max(0, openChoicesOf(doc.entity()) - openBefore);
            out.steps.push_back(std::move(s));
        }
    });
    out.ok = !stopped;
    out.rows = buildLevelUpPreviewRows(result, &catalog);
    return out;
}

} // namespace grimoire
