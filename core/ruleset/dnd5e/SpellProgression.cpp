#include "core/ruleset/dnd5e/SpellProgression.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

namespace grimoire {

namespace {

// what a declared column (Dnd5eFacts KnownSpells) adds at a class level; 0 for a column the class does not have
int gained(const std::vector<int>& totals, int level) {
    if (static_cast<int>(totals.size()) < level) return 0;
    return totals[level - 1] - (level > 1 ? totals[level - 2] : 0);
}

// whether the record's entry already has a spell choice of this kind (a cantrip choice, or any other)
bool hasSpellChoice(const OrderedJson& entry, bool cantrip) {
    if (!entry.is_object() || !entry.contains("choices") || !entry["choices"].is_array()) return false;
    for (const auto& c : entry["choices"]) {
        if (!c.is_object() || textMember(c, "kind") != "spell") continue;
        const bool isCantrip = textMember(c, "id").find("cantrip") != std::string::npos;
        if (isCantrip == cantrip) return true;
    }
    return false;
}

OrderedJson choiceOf(const std::string& id, const std::string& prompt, int count) {
    OrderedJson c = OrderedJson::object();
    c["id"] = id;
    c["prompt"] = prompt;
    c["kind"] = "spell";
    c["count"] = count;
    c["pool"] = "all";
    c["grants"] = OrderedJson::array();
    c["required"] = true;
    c["resolved"] = false;
    return c;
}

std::string plural(int n, const std::string& word) { return std::to_string(n) + " " + word + (n == 1 ? "" : "s"); }

} // namespace

OrderedJson dnd5eMissingSpellChoices(const std::string& classId, int classLevel, const OrderedJson& entry) {
    OrderedJson added = OrderedJson::array();
    const dnd5e::KnownSpells* known = dnd5e::declaredKnownSpells(classId);
    if (!known || classLevel < 1 || classLevel > 20) return added;
    const dnd5e::KnownSpells& c = *known;
    const std::string level = std::to_string(classLevel);

    if (const int n = gained(c.cantrips, classLevel); n > 0 && !hasSpellChoice(entry, true)) {
        added.push_back(choiceOf(classId + "_cantrips_" + level,
                                 classLevel == 1 ? "Choose " + plural(n, classId + " cantrip") + "."
                                                 : "Choose " + std::to_string(n) + " more " + classId + " cantrip" + (n == 1 ? "" : "s") + ".",
                                 n));
    }
    if (const int n = gained(c.spells, classLevel); n > 0 && !hasSpellChoice(entry, false)) {
        if (c.spellbook) {
            added.push_back(choiceOf(classId + "_spellbook_" + level,
                                     classLevel == 1 ? "Choose " + plural(n, "1st-level " + classId + " spell") + " for your spellbook."
                                                     : "Choose " + std::to_string(n) + " spells to add to your spellbook.",
                                     n));
        } else {
            added.push_back(choiceOf(classId + "_spells_" + level,
                                     classLevel == 1 ? "Choose " + plural(n, classId + " spell") + " known."
                                                     : "Choose " + std::to_string(n) + " more " + classId + " spell" + (n == 1 ? "" : "s") + " known.",
                                     n));
        }
    }
    return added;
}

} // namespace grimoire
