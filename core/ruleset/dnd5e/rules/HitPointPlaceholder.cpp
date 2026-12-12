#include "core/ruleset/dnd5e/rules/HitPointPlaceholder.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Rest.h"

#include <algorithm>

namespace grimoire {

namespace {

constexpr int kPlaceholder = 10;

bool isObject(const OrderedJson& j, const char* key) { return j.is_object() && j.contains(key) && j[key].is_object(); }
bool isArray(const OrderedJson& j, const char* key) { return j.is_object() && j.contains(key) && j[key].is_array(); }

// the hit die of one class level, from the class's own progression, else the class's die
int dieAt(const OrderedJson& classRecord, int classLevel) {
    const OrderedJson progression = classProgression(classRecord);
    if (isArray(progression, "entries")) {
        for (const auto& entry : progression["entries"]) {
            if (intMember(entry, "level", 0) == classLevel && intMember(entry, "hpDie", 0) > 0) return entry["hpDie"].get<int>();
        }
    }
    return intMember(classRecord, "hitDie", 0);
}

// what the levels give: the whole die at the first level the character ever took, then the table's average or maximum, each with the Constitution modifier
int hitPointsFromLevels(const CharacterDocument& character, const ItemCatalog& catalog, const LevelRules& rules, bool& known) {
    known = false;
    const OrderedJson& entity = character.entity();
    if (!entity.contains("identity") || !entity["identity"].is_object()) return 0;
    const OrderedJson& identity = entity["identity"];

    std::vector<std::pair<std::string, int>> classes;
    if (isArray(identity, "classes") && !identity["classes"].empty()) {
        for (const auto& c : identity["classes"]) classes.push_back({textMember(c, "classId"), intMember(c, "level", 0)});
    } else if (!textMember(identity, "classId").empty()) {
        classes.push_back({textMember(identity, "classId"), characterLevel(entity)});
    }
    if (classes.empty()) return 0;

    const int modifier = ownConModifier(character, &catalog);   // the character's own: never a beast form's, as with the maximum itself (followConModifier)

    int total = 0;
    bool first = true;
    for (const auto& [classId, level] : classes) {
        const OrderedJson* record = catalog.findClass(classId);
        if (!record) return 0;
        for (int l = 1; l <= level; ++l) {
            const int die = dieAt(*record, l);
            if (die <= 0) return 0;
            total += hitPointGain(die, modifier, first, rules);
            first = false;
        }
    }
    known = true;
    return total;
}

} // namespace

int hitPointPlaceholderExcess(const CharacterDocument& character, const ItemCatalog& catalog, const LevelRules& rules) {
    const OrderedJson& entity = character.entity();
    if (entity.contains("hpPlaceholderReviewed") && entity["hpPlaceholderReviewed"].is_boolean() && entity["hpPlaceholderReviewed"].get<bool>()) return 0;
    if (rules.hpMode != "fixed" && rules.hpMode != "max") return 0;   // what was rolled cannot be known
    if (!isObject(entity["resources"], "hp")) return 0;
    const OrderedJson& hp = entity["resources"]["hp"];
    if (!hp.contains("maximum") || !hp["maximum"].is_number()) return 0;

    bool known = false;
    const int expected = hitPointsFromLevels(character, catalog, rules, known);
    if (!known) return 0;
    const int base = hp["maximum"].get<int>() - intMember(hp, "bonusApplied", 0);
    return base == expected + kPlaceholder ? kPlaceholder : 0;
}

HitPointFix removeHitPointPlaceholder(CharacterDocument& character, const ItemCatalog& catalog, const LevelRules& rules) {
    HitPointFix out;
    if (hitPointPlaceholderExcess(character, catalog, rules) != kPlaceholder) {
        out.note = "This character does not have ten hit points too many.";
        return out;
    }
    OrderedJson& hp = character.entity()["resources"]["hp"];
    const int maximum = hp["maximum"].get<int>() - kPlaceholder;
    hp["maximum"] = maximum;
    hp["current"] = std::min(intMember(hp, "current", maximum), maximum);
    character.entity()["hpPlaceholderReviewed"] = true;
    out.done = true;
    return out;
}

HitPointCheck checkHitPoints(const CharacterDocument& character, const ItemCatalog& catalog, const LevelRules& rules) {
    HitPointCheck out;
    const OrderedJson& entity = character.entity();
    if (rules.hpMode != "fixed" && rules.hpMode != "max") {
        out.note = "This table rolls its hit points, and what was rolled cannot be known from the levels.";
        return out;
    }
    if (!isObject(entity["resources"], "hp") || !entity["resources"]["hp"].contains("maximum") || !entity["resources"]["hp"]["maximum"].is_number()) {
        out.note = "This character has no hit point maximum to compare.";
        return out;
    }
    bool known = false;
    out.fromLevels = hitPointsFromLevels(character, catalog, rules, known);
    if (!known) {
        out.note = "The levels cannot be worked out: a class of this character is not installed, or has no hit die.";
        return out;
    }
    const OrderedJson& hp = entity["resources"]["hp"];
    out.current = hp["maximum"].get<int>() - intMember(hp, "bonusApplied", 0);
    out.difference = out.current - out.fromLevels;
    out.known = true;
    return out;
}

HitPointFix recalculateHitPoints(CharacterDocument& character, const ItemCatalog& catalog, const LevelRules& rules) {
    HitPointFix out;
    const HitPointCheck check = checkHitPoints(character, catalog, rules);
    if (!check.known) {
        out.note = check.note;
        return out;
    }
    if (check.difference == 0) {
        out.note = "The maximum is already what the levels give.";
        return out;
    }
    OrderedJson& hp = character.entity()["resources"]["hp"];
    const int oldMaximum = hp["maximum"].get<int>();
    const int maximum = check.fromLevels + intMember(hp, "bonusApplied", 0);
    const bool wasFull = intMember(hp, "current", oldMaximum) >= oldMaximum;
    hp["maximum"] = maximum;
    hp["current"] = wasFull ? maximum : std::min(intMember(hp, "current", maximum), maximum);
    character.entity()["hpPlaceholderReviewed"] = true;
    out.done = true;
    return out;
}

HitPointFix keepHitPoints(CharacterDocument& character) {
    character.entity()["hpPlaceholderReviewed"] = true;
    HitPointFix out;
    out.done = true;
    return out;
}

} // namespace grimoire
