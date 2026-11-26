#pragma once

#include "core/io/CharacterDocument.h"

#include <string>
#include <vector>

namespace grimoire::mechanics {

// Timed effects, a reusable mechanic (layer 2): things that are on a character for a while and then end (a condition, a curse, a blessing). A running effect is
// a record with an `id` and a `duration` of {unit, remaining} (or none: it lasts until it is ended); it is kept in each of several lists of the entity, the same
// record in each, and may have granted features, which carry a source {kind, refId} naming it and go when it ends. Which units there are and which of them
// are counted down by what happens (a round passing) or end at an event (a rest) is the ruleset's; so are the lists, and what an effect does while it lasts.
struct TimedLayout {
    std::vector<std::string>
        lists;   // JSON pointers of the lists that hold the records ("/conditions", "/conditionMonitor/active"); the first says what is running
    std::string featuresKey;   // the list of features on the entity
    std::string grantKind;   // the kind of source the features an effect granted carry
};

// Starts an effect: the record goes into each list and the features it grants (marked active, with their source) onto the entity. False, and nothing changed,
// when an effect with this id is already running.
bool begin(OrderedJson& entity, const TimedLayout& layout, const OrderedJson& record, const OrderedJson& features);

// Ends the effect with this id: out of each list, and the features it granted off the entity. Ending what is not running changes nothing.
void end(OrderedJson& entity, const TimedLayout& layout, const std::string& id);

// The ids of the running effects whose duration has this unit, in the order they run.
std::vector<std::string> running(const OrderedJson& entity, const TimedLayout& layout, const std::string& unit);

// Counts one off the `remaining` of every effect whose duration has this unit; one that reaches nothing ends, with its features. Durations in another unit, and
// effects with none, are left as they are. Returns the ids that ended, in the order they run.
std::vector<std::string> countDown(OrderedJson& entity, const TimedLayout& layout, const std::string& unit);

}   // namespace grimoire::mechanics
