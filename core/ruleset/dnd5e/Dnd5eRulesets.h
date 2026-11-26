#pragma once

#include "core/io/CharacterDocument.h"

#include <vector>

namespace grimoire {

// The two playable D&D 5e editions as they declare themselves (RulesetDeclaration): their words (the 2014 book says race, the 2024 book species)
// and the creation stages the Builder walks through.
std::vector<OrderedJson> dnd5eRulesetDocuments();

} // namespace grimoire
