#include "core/ruleset/dnd5e/rules/Simulate.h"
#include "core/io/JsonMembers.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>

namespace grimoire {

namespace {

std::string prettifyWord(std::string s) {
    if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

void addRowIfChanged(std::vector<PreviewRow>& rows, const std::string& label, int before, int after) {
    if (before != after) rows.push_back({label, std::to_string(before), std::to_string(after)});
}

std::string ordinalOf(int n) {
    const char* suffix = n == 1 ? "st" : n == 2 ? "nd" : n == 3 ? "rd" : "th";
    return std::to_string(n) + suffix;
}

// class id -> its level
std::map<std::string, int> classLevelsOf(const OrderedJson& entity) {
    std::map<std::string, int> out;
    const OrderedJson& identity = entity.value("identity", OrderedJson::object());
    if (identity.contains("classes") && identity["classes"].is_array()) {
        for (const auto& c : identity["classes"]) out[textMember(c, "classId")] = intMember(c, "level");
    }
    return out;
}

// hit die size -> how many (a single pool {die, total} or {pools: [...]})
std::map<int, int> hitDiceOf(const OrderedJson& entity) {
    std::map<int, int> out;
    const OrderedJson& dice = entity.value("resources", OrderedJson::object()).value("hitDice", OrderedJson::object());
    if (dice.contains("pools") && dice["pools"].is_array()) {
        for (const auto& p : dice["pools"]) out[intMember(p, "die")] += intMember(p, "total");
    } else if (intMember(dice, "total") > 0) {
        out[intMember(dice, "die")] += intMember(dice, "total");
    }
    return out;
}

// spell tier -> how many slots
std::map<int, int> slotTotalsOf(const OrderedJson& entity) {
    std::map<int, int> out;
    const OrderedJson& casting = entity.value("spellcasting", OrderedJson::object());
    if (casting.is_object() && casting.contains("slots") && casting["slots"].is_object()) {
        for (const auto& [tier, slot] : casting["slots"].items()) {
            const int t = std::atoi(tier.c_str());
            if (t > 0) out[t] = intMember(slot, "total");
        }
    }
    return out;
}

int unresolvedChoicesOf(const OrderedJson& entity) {
    int n = 0;
    if (entity.contains("choices") && entity["choices"].is_array()) {
        for (const auto& c : entity["choices"])
            if (!flagMember(c, "resolved", false)) ++n;
    }
    return n;
}

} // namespace

SimulationResult simulate(const CharacterDocument& character, const ItemCatalog* items, const std::function<void(CharacterDocument&)>& mutator) {
    SimulationResult result;
    result.beforeDocument = character;
    result.afterDocument = character;
    mutator(result.afterDocument);
    result.before = recomputeDerived(result.beforeDocument, items);
    result.after = recomputeDerived(result.afterDocument, items);
    return result;
}

std::vector<PreviewRow> buildRestPreviewRows(const SimulationResult& result) {
    std::vector<PreviewRow> rows;
    const OrderedJson& before = result.beforeDocument.entity();
    const OrderedJson& after = result.afterDocument.entity();

    const OrderedJson& hpBefore = before.value("resources", OrderedJson::object()).value("hp", OrderedJson::object());
    const OrderedJson& hpAfter = after.value("resources", OrderedJson::object()).value("hp", OrderedJson::object());
    addRowIfChanged(rows, "Hit points", intMember(hpBefore, "current"), intMember(hpAfter, "current"));

    const OrderedJson& hdBefore = before.value("resources", OrderedJson::object()).value("hitDice", OrderedJson::object());
    const OrderedJson& hdAfter = after.value("resources", OrderedJson::object()).value("hitDice", OrderedJson::object());
    addRowIfChanged(rows, "Hit dice remaining", intMember(hdBefore, "remaining"), intMember(hdAfter, "remaining"));

    if (before.contains("spellcasting") && before["spellcasting"].is_object() && before["spellcasting"].contains("slots")) {
        for (const auto& [tier, slotBefore] : before["spellcasting"]["slots"].items()) {
            const OrderedJson& slotAfter = after["spellcasting"]["slots"].contains(tier) ? after["spellcasting"]["slots"][tier] : OrderedJson::object();
            const int usedBefore = intMember(slotBefore, "used");
            const int usedAfter = intMember(slotAfter, "used");
            const int totalBefore = intMember(slotBefore, "total");
            addRowIfChanged(rows, "Level " + tier + " slots remaining", totalBefore - usedBefore, intMember(slotAfter, "total") - usedAfter);
        }
    }

    if (before.contains("resources") && before["resources"].contains("custom") && before["resources"]["custom"].is_array()) {
        for (const auto& r : before["resources"]["custom"]) {
            const std::string id = textMember(r, "id");
            const OrderedJson* afterRow = nullptr;
            if (after["resources"].contains("custom") && after["resources"]["custom"].is_array()) {
                for (const auto& ar : after["resources"]["custom"]) {
                    if (textMember(ar, "id") == id) {
                        afterRow = &ar;
                        break;
                    }
                }
            }
            if (afterRow) addRowIfChanged(rows, prettifyWord(textMember(r, "name", id)), intMember(r, "current"), intMember(*afterRow, "current"));
        }
    }

    const int exhaustionBefore = intMember(before.value("conditionMonitor", OrderedJson::object()), "exhaustion");
    const int exhaustionAfter = intMember(after.value("conditionMonitor", OrderedJson::object()), "exhaustion");
    addRowIfChanged(rows, "Exhaustion", exhaustionBefore, exhaustionAfter);

    return rows;
}

std::vector<PreviewRow> buildLevelUpPreviewRows(const SimulationResult& result, const ItemCatalog* items) {
    std::vector<PreviewRow> rows;
    const OrderedJson& before = result.beforeDocument.entity();
    const OrderedJson& after = result.afterDocument.entity();

    addRowIfChanged(rows, "Character level", intMember(before.value("identity", OrderedJson::object()), "level"),
                    intMember(after.value("identity", OrderedJson::object()), "level"));
    const auto classesBefore = classLevelsOf(before);
    for (const auto& [classId, level] : classLevelsOf(after)) {
        const OrderedJson* def = items ? items->findClass(classId) : nullptr;
        const std::string name = def && def->contains("name") && (*def)["name"].is_string() ? (*def)["name"].get<std::string>() : prettifyWord(classId);
        const auto was = classesBefore.find(classId);
        addRowIfChanged(rows, name + " level", was == classesBefore.end() ? 0 : was->second, level);
    }

    const OrderedJson& hpBefore = before.value("resources", OrderedJson::object()).value("hp", OrderedJson::object());
    const OrderedJson& hpAfter = after.value("resources", OrderedJson::object()).value("hp", OrderedJson::object());
    addRowIfChanged(rows, "Max HP", intMember(hpBefore, "maximum"), intMember(hpAfter, "maximum"));

    const auto diceBefore = hitDiceOf(before), diceAfter = hitDiceOf(after);
    std::set<int> dies;
    for (const auto& [die, n] : diceBefore) dies.insert(die);
    for (const auto& [die, n] : diceAfter) dies.insert(die);
    for (const int die : dies) {
        const auto b = diceBefore.find(die), a = diceAfter.find(die);
        addRowIfChanged(rows, "Hit dice (d" + std::to_string(die) + ")", b == diceBefore.end() ? 0 : b->second, a == diceAfter.end() ? 0 : a->second);
    }

    addRowIfChanged(rows, "Proficiency bonus", intMember(result.before.derived, "proficiencyBonus"), intMember(result.after.derived, "proficiencyBonus"));

    const auto slotsBefore = slotTotalsOf(before), slotsAfter = slotTotalsOf(after);
    for (int tier = 1; tier <= 9; ++tier) {
        const auto b = slotsBefore.find(tier), a = slotsAfter.find(tier);
        addRowIfChanged(rows, "Spell slots (" + ordinalOf(tier) + ")", b == slotsBefore.end() ? 0 : b->second, a == slotsAfter.end() ? 0 : a->second);
    }

    // each pool by its maximum: one the level adds starts from 0
    std::map<std::string, int> poolsBefore;
    const OrderedJson& customBefore = before.value("resources", OrderedJson::object()).value("custom", OrderedJson::array());
    if (customBefore.is_array())
        for (const auto& r : customBefore) poolsBefore[textMember(r, "id")] = intMember(r, "maximum");
    const OrderedJson& customAfter = after.value("resources", OrderedJson::object()).value("custom", OrderedJson::array());
    if (customAfter.is_array()) {
        for (const auto& r : customAfter) {
            const std::string id = textMember(r, "id");
            const auto was = poolsBefore.find(id);
            addRowIfChanged(rows, prettifyWord(textMember(r, "name", id)), was == poolsBefore.end() ? 0 : was->second, intMember(r, "maximum"));
        }
    }

    std::set<std::string> featureIds;
    if (before.contains("features") && before["features"].is_array())
        for (const auto& f : before["features"]) featureIds.insert(textMember(f, "id"));
    std::string gained;
    if (after.contains("features") && after["features"].is_array()) {
        for (const auto& f : after["features"]) {
            if (featureIds.count(textMember(f, "id"))) continue;
            gained += (gained.empty() ? "" : ", ") + textMember(f, "name", textMember(f, "id"));
        }
    }
    if (!gained.empty()) rows.push_back({"New features", "", gained});

    addRowIfChanged(rows, "Choices to make", unresolvedChoicesOf(before), unresolvedChoicesOf(after));
    return rows;
}

std::vector<PreviewRow> buildEquipmentPreviewRows(const SimulationResult& result, const ItemCatalog* items) {
    std::vector<PreviewRow> rows;
    // equipping armor or a shield takes off the one already worn there (equipItem): say which
    const OrderedJson& wornBefore = result.beforeDocument.entity()["inventory"]["equipped"];
    const OrderedJson& wornAfter = result.afterDocument.entity()["inventory"]["equipped"];
    std::set<std::string> idsBefore, idsAfter;
    for (const auto& i : wornBefore) idsBefore.insert(textMember(i, "id"));
    for (const auto& i : wornAfter) idsAfter.insert(textMember(i, "id"));
    const bool putOn = std::any_of(idsAfter.begin(), idsAfter.end(), [&](const std::string& id) { return !idsBefore.count(id); });
    std::string takenOff;
    for (const auto& i : wornBefore) {
        if (!putOn || idsAfter.count(textMember(i, "id"))) continue;
        const OrderedJson* definition = items ? items->find(textMember(i, "itemId")) : nullptr;
        takenOff += (takenOff.empty() ? "" : ", ") + (definition ? textMember(*definition, "name") : textMember(i, "itemId"));
    }
    if (!takenOff.empty()) rows.push_back({"Taken off", "", takenOff});
    for (auto& row : buildBackgroundSwapPreviewRows(result)) rows.push_back(std::move(row));   // every number, skill and pool

    // what no number shows: label -> how much of it. The senses are read from the result, where the ones that add to another are added up.
    const auto factsOf = [items](const CharacterDocument& doc, const OrderedJson& derived) {
        std::map<std::string, std::string> facts;
        for (const auto& s : arrayOrEmpty(derived, "senses")) facts[prettifyWord(textMember(s, "type"))] = std::to_string(intMember(s, "range")) + " ft";
        for (const auto& view : activeEffectsOf(doc, items)) {
            const std::string type = textMember(view.effect, "type"), target = prettifyWord(textMember(view.effect, "target"));
            if (type == "grant_resistance") facts.emplace(target + " damage", prettifyWord(textMember(view.effect, "operation")));
            else if (type == "grant_immunity") facts[target + " damage"] = "Immunity";
            else if (type == "condition_immunity") facts[target + " (condition)"] = "Immunity";
        }
        return facts;
    };
    auto before = factsOf(result.beforeDocument, result.before.derived), after = factsOf(result.afterDocument, result.after.derived);
    for (const auto& [label, value] : before) after.emplace(label, "None");
    for (const auto& [label, value] : after) {
        const std::string was = before.emplace(label, "None").first->second;
        if (was != value) rows.push_back({label, was, value});
    }
    return rows;
}

std::vector<PreviewRow> buildBackgroundSwapPreviewRows(const SimulationResult& result) {
    std::vector<PreviewRow> rows;
    static const char* const kAbbr[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    static const char* const kKey[] = {"str", "dex", "con", "int", "wis", "cha"};
    for (int i = 0; i < 6; ++i) {
        addRowIfChanged(rows, kAbbr[i], result.before.abilityScores.value(kKey[i], 10), result.after.abilityScores.value(kKey[i], 10));
    }

    const OrderedJson& db = result.before.derived;
    const OrderedJson& da = result.after.derived;
    addRowIfChanged(rows, "Armor Class", intMember(db, "ac", 10), intMember(da, "ac", 10));
    addRowIfChanged(rows, "Speed", intMember(db, "speed", 30), intMember(da, "speed", 30));
    addRowIfChanged(rows, "Passive Perception", intMember(db, "passivePerception", 10), intMember(da, "passivePerception", 10));
    for (const char* ab : kKey) {
        const std::string label = prettifyWord(ab) + " save";
        addRowIfChanged(rows, label, intMember(db.value("savingThrows", OrderedJson::object()), ab),
                        intMember(da.value("savingThrows", OrderedJson::object()), ab));
    }

    const OrderedJson& before = result.beforeDocument.entity();
    const OrderedJson& after = result.afterDocument.entity();
    const OrderedJson& skillsBefore = before.value("skills", OrderedJson::object()).value("skills", OrderedJson::object());
    const OrderedJson& skillsAfter = after.value("skills", OrderedJson::object()).value("skills", OrderedJson::object());
    for (const auto& [skill, beforeRow] : skillsBefore.items()) {
        if (!skillsAfter.contains(skill)) continue;
        const OrderedJson& afterRow = skillsAfter[skill];
        const bool trainedBefore = flagMember(beforeRow, "trained", false), trainedAfter = flagMember(afterRow, "trained", false);
        if (trainedBefore != trainedAfter) {
            rows.push_back({prettifyWord(skill), trainedBefore ? "Proficient" : "Not proficient", trainedAfter ? "Proficient" : "Not proficient"});
        }
        const bool expertiseBefore = flagMember(beforeRow, "expertise", false), expertiseAfter = flagMember(afterRow, "expertise", false);
        if (expertiseBefore != expertiseAfter) {
            rows.push_back({prettifyWord(skill) + " (expertise)", expertiseBefore ? "Yes" : "No", expertiseAfter ? "Yes" : "No"});
        }
    }

    addRowIfChanged(rows, "Max hit points", intMember(before.value("resources", OrderedJson::object()).value("hp", OrderedJson::object()), "maximum"),
                    intMember(after.value("resources", OrderedJson::object()).value("hp", OrderedJson::object()), "maximum"));

    auto customResourceIds = [](const OrderedJson& entity) {
        std::map<std::string, std::string> byId;   // id -> name
        if (entity.contains("resources") && entity["resources"].contains("custom") && entity["resources"]["custom"].is_array()) {
            for (const auto& r : entity["resources"]["custom"]) byId[textMember(r, "id")] = textMember(r, "name", textMember(r, "id"));
        }
        return byId;
    };
    const auto resourcesBefore = customResourceIds(before);
    const auto resourcesAfter = customResourceIds(after);
    for (const auto& [id, name] : resourcesAfter) {
        if (!resourcesBefore.count(id)) rows.push_back({"New resource", prettifyWord(name), ""});
    }
    for (const auto& [id, name] : resourcesBefore) {
        if (!resourcesAfter.count(id)) rows.push_back({"Resource removed", prettifyWord(name), ""});
    }

    return rows;
}

} // namespace grimoire
