#include "core/ruleset/dnd5e/rules/BrowseFacts.h"

#include <algorithm>
#include <regex>
#include <set>

namespace grimoire {

namespace {

using Words = std::vector<std::string>;

// the ones of `order` that were found, in that order
Words inOrder(const Words& order, const std::set<std::string>& found) {
    Words out;
    for (const auto& id : order)
        if (found.count(id)) out.push_back(id);
    return out;
}

template <typename Visit> void eachEffect(const OrderedJson& record, Visit visit) {
    for (const auto& f : arrayOrEmpty(record, "features"))
        for (const auto& e : arrayOrEmpty(f, "effects")) visit(e, textMember(e, "type"));
}

}   // namespace

bool givesDarkvision(const OrderedJson& record) {
    bool found = false;
    eachEffect(record, [&](const OrderedJson& e, const std::string& type) { found |= type == "grant_sense" && textMember(e, "senseType") == "darkvision"; });
    return found;
}

Words movementTypesOf(const OrderedJson& record) {
    std::set<std::string> found;
    eachEffect(record, [&](const OrderedJson& e, const std::string& type) {
        if (type == "grant_movement") found.insert(textMember(e, "movementType"));
    });
    return inOrder({"fly", "swim", "climb", "burrow"}, found);
}

Words speciesGives(const std::vector<OrderedJson>& records) {
    std::set<std::string> found;
    const auto effect = [&](const OrderedJson&, const std::string& type) {
        if (type == "grant_resistance" || type == "grant_immunity") found.insert("resistances");
        if (type == "grant_proficiency") found.insert("proficiencies");
        if (type == "grant_spell") found.insert("spells");
    };
    const auto one = [&](const OrderedJson& feature) {
        eachEffect(OrderedJson{{"features", OrderedJson::array({feature})}}, effect);
        for (const auto& does : arrayOrEmpty(feature, "abilityEffects"))   // a trait that casts a spell by itself gives one too
            if (textMember(does, "type") == "cast_spell") found.insert("spells");
    };
    const auto pick = [&](const OrderedJson& choice) {
        const std::string kind = textMember(choice, "kind");
        if (kind == "skill" || kind == "tool") found.insert("proficiencies");
        if (kind == "spell") found.insert("spells");
        for (const auto& option : arrayOrEmpty(choice, "pool")) one(objectOrEmpty(option, "value"));   // a cantrip picked from a list
    };
    for (const auto& record : records) {
        for (const auto& feature : arrayOrEmpty(record, "features")) one(feature);
        for (const auto& c : arrayOrEmpty(record, "pendingChoices")) pick(c);
        for (const auto& option : arrayOrEmpty(objectOrEmpty(record, "ancestryChoice"), "options")) {
            one(objectOrEmpty(option, "feature"));
            for (const auto& feature : arrayOrEmpty(option, "features")) one(feature);
            pick(objectOrEmpty(option, "pendingChoice"));
        }
    }
    return inOrder({"resistances", "proficiencies", "spells"}, found);
}

Words subraceOwnTraits(const OrderedJson& subrace) {
    std::set<std::string> found;
    if (!textMember(subrace, "size").empty()) found.insert("size_override");
    if (objectMember(subrace, "flexibleAsi")) found.insert("asi");
    eachEffect(subrace, [&](const OrderedJson&, const std::string& type) {
        if (type == "grant_movement") found.insert("movement");
        if (type == "grant_sense") found.insert("senses");
        if (type == "stat_modifier") found.insert("asi");
        if (type == "grant_proficiency") found.insert("proficiency");
        if (type == "grant_spell") found.insert("spellcasting");
        if (type == "grant_resistance" || type == "grant_immunity" || type == "condition_immunity") found.insert("defensive");
    });
    return inOrder({"size_override", "movement", "senses", "asi", "proficiency", "spellcasting", "defensive"}, found);
}

Words subclassAdditions(const OrderedJson& subclass) {
    static const std::regex moreSpells("expanded spell list|domain spells|spells always prepared", std::regex::icase);
    std::set<std::string> found;
    for (const auto& entry : arrayOrEmpty(subclass, "entries")) {
        for (const auto& grant : arrayOrEmpty(entry, "grants")) {
            if (textMember(grant, "kind") == "init_spellcasting") found.insert("spellcasting");
            if (textMember(grant, "kind") != "feature") continue;
            const OrderedJson& feature = objectOrEmpty(grant, "value");
            if (std::regex_search(textMember(feature, "description"), moreSpells)) found.insert("expands_spell_list");
            for (const auto& e : arrayOrEmpty(feature, "effects")) {
                const std::string type = textMember(e, "type"), target = textMember(e, "target");
                if (type == "grant_spell") found.insert("spellcasting");
                if (type != "grant_proficiency") continue;
                for (const char* kind : {"armor", "weapon", "skill", "tool"})
                    if (target.rfind(std::string(kind) + ":", 0) == 0) found.insert(std::string(kind) + "_prof");
            }
        }
    }
    return inOrder({"spellcasting", "expands_spell_list", "armor_prof", "weapon_prof", "skill_prof", "tool_prof"}, found);
}

}   // namespace grimoire
