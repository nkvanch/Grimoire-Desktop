#pragma once

#include "core/mechanics/Timed.h"

namespace grimoire {

// Where this ruleset keeps what is running on a character, for the timed-effects mechanic (core/mechanics/Timed.h): each condition is listed twice, in the
// condition monitor's `active` (the list that says what is running) and in `conditions`; the features a condition grants carry the source kind "condition".
inline const mechanics::TimedLayout& conditionLayout() {
    static const mechanics::TimedLayout layout{{"/conditionMonitor/active", "/conditions"}, "features", "condition"};
    return layout;
}

} // namespace grimoire
