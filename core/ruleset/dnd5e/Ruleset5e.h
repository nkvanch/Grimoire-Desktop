#pragma once

namespace grimoire::Ruleset5e {

// floor((score - 10) / 2), 5e's specific formula. Hardcoded rather than
// dispatched through a generic RulesetDefinition: Phase 1 has exactly one
// ruleset, and MULTI_SYSTEM_VISION.md's own guidance is to extract the
// ruleset-abstraction layer retroactively once a second real ruleset
// exists, not design it in the abstract beforehand.
int modifier(int score);

// 5e's level -> proficiency bonus table (+2 at level 1-4, +3 at 5-8, ...).
int proficiencyBonus(int level);

} // namespace grimoire::Ruleset5e
