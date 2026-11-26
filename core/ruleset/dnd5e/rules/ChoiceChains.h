#pragma once

#include "core/io/CharacterDocument.h"

#include <string>
#include <vector>

namespace grimoire {

// Dependent choice chains. A choice definition may carry `unlockedBy: [{choiceId, optionId}]`: it is not offered until the character has
// answered the earlier choice `choiceId` (a feature pool's definition id) with `optionId`; any one listed answer opens it.
//
// A choice that is not open waits in the entity's `lockedChoices`, the same records as the waiting list `choices` holds, so nothing that
// reads the waiting list ever sees it. Changing the earlier answer closes it again: a feature pool it had answered gives back its features,
// and a choice that hung from that one closes in turn. A closed choice that was already answered with something that cannot be given back
// (an expertise, tool or language pick) is not closed; the sync names it, and the change that would have needed it is refused.
struct ChainSync {
    std::vector<std::string> stuck;   // prompts of answered choices that cannot be taken back
};

// Opens and closes choices to match the answers now held; repeats until nothing moves (a chain is at most 8 long).
ChainSync syncChoiceChains(OrderedJson& entity);

} // namespace grimoire
