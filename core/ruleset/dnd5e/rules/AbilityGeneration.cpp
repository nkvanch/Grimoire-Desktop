#include "core/ruleset/dnd5e/rules/AbilityGeneration.h"

#include <algorithm>

namespace grimoire {

int rollAbilityScore(Rng& rng) {
    int dice[4];
    for (int& d : dice) d = roll(parseDice("1d6"), rng);
    std::sort(std::begin(dice), std::end(dice));
    return dice[1] + dice[2] + dice[3];   // the lowest, dice[0], is dropped
}

std::vector<int> rollAbilityScoreSet(Rng& rng) {
    std::vector<int> out;
    for (int i = 0; i < 6; ++i) out.push_back(rollAbilityScore(rng));
    return out;
}

bool rolledScoresMatch(const std::map<std::string, int>& scores, const std::vector<int>& rolled) {
    if (rolled.size() != 6 || scores.size() != 6) return false;
    for (const char* ability : {"str", "dex", "con", "int", "wis", "cha"}) {
        if (!scores.count(ability)) return false;
    }
    std::vector<int> have;
    for (const auto& [ability, value] : scores) have.push_back(value);
    std::vector<int> want = rolled;
    std::sort(have.begin(), have.end());
    std::sort(want.begin(), want.end());
    return have == want;
}

} // namespace grimoire
