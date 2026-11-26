#include "core/ruleset/dnd5e/rules/SampleCharacter.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

#include <algorithm>

namespace grimoire {

namespace {

std::string base36(int64_t n) {
    const char* digits = "0123456789abcdefghijklmnopqrstuvwxyz";
    std::string out;
    uint64_t v = n < 0 ? 0 : static_cast<uint64_t>(n);
    do {
        out.push_back(digits[v % 36]);
        v /= 36;
    } while (v > 0);
    std::reverse(out.begin(), out.end());
    return out;
}

} // namespace

CreationResult buildSampleCharacter(IdSource& ids, const ItemCatalog& catalog, const LevelRules& rules, int64_t nowMs) {
    if (!catalog.findClass("fighter") || catalog.nameOf("race", "human").empty() || catalog.nameOf("background", "acolyte").empty()) {
        return {std::nullopt, "The sample character needs the SRD 5.1 content pack to be installed."};
    }
    CharacterSpec spec;
    spec.id = "demo-" + base36(nowMs);
    spec.name = "Aria Stonewall";
    spec.rulesetId = dnd5e::defaultRulesetId();
    spec.classId = "fighter";
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.level = 3;
    spec.stats = {{"str", 15}, {"dex", 14}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 8}};
    CreationResult made = createCharacter(spec, ids, catalog, rules);
    if (!made.character) return made;
    CharacterDocument& doc = *made.character;
    doc.entity()["identity"]["alignment"] = "Lawful Neutral";

    // skills and gear get the first options, as the phone's sample does; a choice that needs judgement stays open
    std::vector<std::pair<std::string, std::vector<std::string>>> picks;
    for (const auto& c : doc.entity().value("choices", OrderedJson::array())) {
        if (flagMember(c, "resolved", false) || !c.contains("definition")) continue;
        const OrderedJson& def = c["definition"];
        const std::string kind = textMember(def, "kind");
        if ((kind != "skill" && kind != "equipment") || !def.contains("pool") || !def["pool"].is_array()) continue;
        const int count = intMember(def, "count", 1);
        if (count < 1 || static_cast<int>(def["pool"].size()) < count) continue;
        std::vector<std::string> optionIds;
        for (int i = 0; i < count; ++i) optionIds.push_back(textMember(def["pool"][i], "id"));
        picks.emplace_back(textMember(c, "id"), optionIds);
    }
    for (const auto& [id, optionIds] : picks) {
        CharacterDocument attempt = doc;
        if (resolveChoice(attempt, ids, id, optionIds, catalog).done) doc = std::move(attempt);   // a pick that fails leaves the choice open, nothing half-done
    }
    return made;
}

}   // namespace grimoire
