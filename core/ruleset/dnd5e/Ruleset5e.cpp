#include "core/ruleset/dnd5e/Ruleset5e.h"

#include <cmath>

namespace grimoire::Ruleset5e {

int modifier(int score) { return static_cast<int>(std::floor((score - 10) / 2.0)); }

int proficiencyBonus(int level) {
    if (level < 5) return 2;
    if (level < 9) return 3;
    if (level < 13) return 4;
    if (level < 17) return 5;
    return 6;
}

} // namespace grimoire::Ruleset5e
