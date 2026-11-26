#pragma once

#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"

#include <functional>
#include <string>
#include <vector>

namespace grimoire {

// A generic "what would happen if" preview (src/engine/simulate.ts): run `mutator` on a disposable copy of the character and
// recompute both the untouched original and the mutated copy, so a caller can show a before/after without ever touching the
// live document. This is the one primitive; everything else (which fields to show, how to label them) is a thin row-builder
// on top, mirroring mobile's own split between simulate() and each preview modal's buildXSummaryRows().
struct SimulationResult {
    CharacterDocument beforeDocument;
    CharacterDocument afterDocument;
    NativeDerived before;
    NativeDerived after;
};

SimulationResult simulate(const CharacterDocument& character, const ItemCatalog* items, const std::function<void(CharacterDocument&)>& mutator);

// One line of a before/after preview: unchanged values are omitted by the row-builders below, so a dialog only shows what the
// action would actually change.
struct PreviewRow {
    std::string label;
    std::string before;
    std::string after;
};

// Rest preview (src/components/sheet/RestPreviewModal.tsx's buildRestSummaryRows): HP, hit dice, spell/pact slots, custom
// resources, exhaustion. `mutator` should call takeRest/takeDawn on the copy it's given.
std::vector<PreviewRow> buildRestPreviewRows(const SimulationResult& result);

// Equipment preview (EquipmentPreviewModal.tsx's buildEquipmentSummaryRows): AC and speed from `derived`, plus any resistance/
// immunity/vulnerability that changed (walked via activeEffectsOf, the same primitive explainStat already uses).
std::vector<PreviewRow> buildEquipmentPreviewRows(const SimulationResult& result, const ItemCatalog* items);

// Background-swap preview (src/components/sheet/featureGrantRows.ts's buildFeatureGrantRows, a narrower native
// subset — see the Phase 8 plan for what's deferred): the 6 ability scores, AC/speed/passives/saves from `derived`,
// each skill's trained/expertise flip, max HP, and any custom resource added or removed. Does NOT diff the full
// effect set (resistances/senses/movement/advantage states/gear & language proficiencies) — deferred, matching
// buildEquipmentPreviewRows's own already-accepted narrower (resistances-only) scope.
std::vector<PreviewRow> buildBackgroundSwapPreviewRows(const SimulationResult& result);

// Level-up preview (src/components/sheet/LevelUpPreviewModal.tsx's buildLevelUpSummaryRows): `mutator` raises a class by one level (or
// several, for a projection). Rows, only for what changes: "Character level", "<Class> level" for each class, "Max HP", "Hit dice (d<N>)"
// for each die, "Proficiency bonus", "Spell slots (<1st..9th>)" for each tier, each resource pool by name (its maximum), "New features"
// (their names, joined by ", "), and "Choices to make" (unresolved choices). Pact magic slots are not listed.
std::vector<PreviewRow> buildLevelUpPreviewRows(const SimulationResult& result, const ItemCatalog* items);

} // namespace grimoire
