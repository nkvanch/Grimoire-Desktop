#pragma once

#include "core/io/JsonMembers.h"

#include <optional>
#include <string>
#include <vector>

namespace grimoire {

// What a species, a subrace or a background asks while a character is made: ability scores of the player's choice (its `flexibleAsi`) and an ancestry
// (its `ancestryChoice`). The same answers as the phone app's engine/flexibleAsi.ts and engine/levelingSpecies.ts.

struct FlexibleBonus {
    std::string prompt;
    std::vector<std::string> abilities;   // the ones that may be picked: "str", "dex", ...
    std::vector<std::vector<int>> ways;   // what the picks get, in the order they are made: {2, 1} or {1, 1, 1}. No two ways take as many picks.
};

// empty when the record lets the player raise nothing
std::optional<FlexibleBonus> flexibleBonusOf(const OrderedJson& record);

// whether the picks are one whole answer: different abilities it offers, as many as one of its ways takes
bool isWholeAnswer(const FlexibleBonus& asked, const std::vector<std::string>& picks);

// The feature that raises the abilities picked (a whole answer), each no further than `cap` allows from its score with the features the character has.
OrderedJson flexibleBonusFeature(const OrderedJson& entity, const std::string& sourceKind, const std::string& sourceId, const FlexibleBonus& asked,
                                 const std::vector<std::string>& picks, std::optional<int> cap);

// The record whose `question` ("flexibleAsi" | "ancestryChoice") counts: a subrace's own stands in for its species', the two never add up. The species when
// neither asks.
const OrderedJson& speciesAsking(const OrderedJson& species, const OrderedJson* subrace, const char* question);

// The species' own traits this subrace leaves in place (`replacesBaseFeatureIds`). A trait that is replaced takes its later spells with it, traits of
// their own whose id is "<trait id>_<spell id>".
std::vector<OrderedJson> speciesTraitsLeft(const OrderedJson& species, const OrderedJson* subrace);

}   // namespace grimoire
