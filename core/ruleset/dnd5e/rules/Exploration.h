#pragma once
// The Exploration view's data (D2), in the phone app's shapes (src/components/sheet/TabExploration.tsx): senses and speeds the player sets by hand
// (one feature each, "manual_senses" / "manual_movement"), a star on a feature ("explorationTag"), and the exploration notes (the entity's
// "explorationNotes", a JSON string).
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"

#include <string>
#include <vector>

namespace grimoire {

struct ManualSense {
    std::string type;
    int range = 0;
    std::string note;
};
struct ManualMove {
    std::string type;
    int range = 0;
};
struct ExplorationNotes {
    std::string scratch;
    std::vector<std::string> objectives, npcs, clues, locations;
};

std::vector<ManualSense> manualSensesOf(const OrderedJson& entity);
std::vector<ManualMove> manualMovementOf(const OrderedJson& entity);
// replace the player-set senses / speeds; an empty list removes the feature
void setManualSenses(CharacterDocument& character, const std::vector<ManualSense>& senses, const ItemCatalog* items);
void setManualMovement(CharacterDocument& character, const std::vector<ManualMove>& moves, const ItemCatalog* items);
bool toggleExplorationTag(CharacterDocument& character, const std::string& featureId);   // false: no such feature
ExplorationNotes explorationNotesOf(const OrderedJson& entity);                            // absent: all empty; not JSON: the text as scratch
void setExplorationNotes(CharacterDocument& character, const ExplorationNotes& notes);

} // namespace grimoire
