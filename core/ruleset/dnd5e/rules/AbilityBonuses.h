#pragma once

#include "core/io/JsonMembers.h"

#include <string>
#include <vector>

namespace grimoire {

// The ability scores a species, subrace or background raises, read from its effects and its `flexibleAsi` (a bonus of the player's choice). A port of the
// phone app's content/abilityBonuses.ts: both say the same words.

// "+2 DEX, +1 CHA", "+1 to all", "+2 and +1 of your choice"; empty when it raises none
std::string abilityBonusText(const OrderedJson& record);

// whether all a feature does is raise ability scores: abilityBonusText says that, so a short list leaves the feature out
bool onlyRaisesAbilities(const OrderedJson& feature);

// the names of what a record gives, without those features
std::vector<std::string> otherFeatureNames(const OrderedJson& record);

// every ability the records together can raise, by themselves or by the player's choice (a species and its subraces), as "str", "dex", ...
std::vector<std::string> abilitiesRaised(const std::vector<OrderedJson>& records);

// "Your Dexterity score increases by 2, and your Charisma score increases by 1.", from the effects of one feature
std::string abilityBonusSentence(const OrderedJson& effects);

}   // namespace grimoire
