#pragma once
// The progression planner: what a character gains level by level up to a chosen level, run on a copy through the real level-up (simulate),
// changing nothing.
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/mechanics/Overrule.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Simulate.h"

#include <string>
#include <vector>

namespace grimoire {

struct ProjectionStep {
    int characterLevel = 0;
    std::string classId;
    int classLevel = 0;
    std::vector<std::string> newFeatures;   // names
    int newChoices = 0;                     // choices this level adds that are left to make
};

struct Projection {
    bool ok = false;
    std::string note;                       // why it stopped, when it did
    std::vector<ProjectionStep> steps;      // the levels taken, even when it stopped early
    std::vector<PreviewRow> rows;           // now against after the last level taken
};

// levels the character up once per entry of classIds, in order, on a copy; stops at the first refusal (ok=false, the note names the level and
// why). Choices are left unmade. A rolled-HP table uses the average roll.
Projection projectLevels(const CharacterDocument& character, const std::vector<std::string>& classIds, const ItemCatalog& catalog, const LevelRules& rules,
                         const mechanics::OverruleSet& overrule = {});

} // namespace grimoire
