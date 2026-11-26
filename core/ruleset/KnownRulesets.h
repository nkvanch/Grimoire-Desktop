#pragma once

#include "core/io/CharacterDocument.h"

#include <vector>

namespace grimoire {

// Rulesets a record can be tagged with although this build runs no characters of them: other editions of D&D, Pathfinder, Old-School
// Essentials. Tagging is a claim the person makes about what a piece of homebrew is written for; it is not support (`playable` is false).
std::vector<OrderedJson> taggableRulesetDocuments();

} // namespace grimoire
