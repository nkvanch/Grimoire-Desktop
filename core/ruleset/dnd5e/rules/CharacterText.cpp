#include "core/ruleset/dnd5e/rules/CharacterText.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Exploration.h"
#include "core/ruleset/dnd5e/rules/Infusions.h"
#include "core/ruleset/dnd5e/rules/ToolsAndLanguages.h"
#include "core/ruleset/dnd5e/rules/WeaponMastery.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <set>
#include <sstream>
#include <functional>

namespace grimoire {

namespace {

std::string signedText(int n) { return n >= 0 ? "+" + std::to_string(n) : std::to_string(n); }

struct AbilityRow {
    const char* id;
    const char* label;
};
constexpr std::array<AbilityRow, 6> kAbilities = {
    {{"str", "Strength"}, {"dex", "Dexterity"}, {"con", "Constitution"}, {"int", "Intelligence"}, {"wis", "Wisdom"}, {"cha", "Charisma"}}};

const char* skillAbility(const std::string& id) {
    static const std::pair<const char*, const char*> table[] = {
        {"acrobatics", "dex"},  {"animal_handling", "wis"}, {"arcana", "int"},        {"athletics", "str"},       {"deception", "cha"}, {"history", "int"},
        {"insight", "wis"},     {"intimidation", "cha"},    {"investigation", "int"}, {"medicine", "wis"},        {"nature", "int"},    {"perception", "wis"},
        {"performance", "cha"}, {"persuasion", "cha"},      {"religion", "int"},      {"sleight_of_hand", "dex"}, {"stealth", "dex"},   {"survival", "wis"}};
    for (const auto& [name, ability] : table)
        if (id == name) return ability;
    return "dex";
}

std::string words(const std::string& id) {
    std::string out;
    bool start = true;
    for (char c : id) {
        if (c == '_') {
            out += ' ';
            start = true;
            continue;
        }
        out += start ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c;
        start = false;
    }
    return out;
}

std::string nameOr(const OrderedJson* record, const std::string& id) {
    if (record) {
        const std::string name = textMember(*record, "name");
        if (!name.empty()) return name;
    }
    return id;
}

// a stored flag, whatever the file wrote: true/false or a number (a hand-edited or imported file); anything else is off
bool flagOf(const OrderedJson& o, const char* key) {
    if (!o.is_object()) return false;
    const auto it = o.find(key);
    if (it == o.end()) return false;
    if (it->is_boolean()) return it->get<bool>();
    if (it->is_number()) return it->get<double>() != 0;
    return false;
}

struct PrintedFeature {
    std::string name, text;
};

// The features a printed sheet and a text copy list (the phone's io/printedFeatures.ts). What a class plays from its own action card is left out; what the
// player chose is not, whatever it does: on paper it is the only place that says which maneuvers, infusions or mastered weapons were picked.
std::vector<PrintedFeature> printedFeatures(const CharacterDocument& character, const ItemCatalog& catalog) {
    const OrderedJson& entity = character.entity();
    std::set<std::string> picked;   // the features the picks brought; an option taken for one spell keeps that spell in its id
    for (const auto& c : arrayOrEmpty(entity, "choices")) {
        if (!truthyMember(c, "resolved")) continue;
        const OrderedJson& pool = arrayOrEmpty(objectOrEmpty(c, "definition"), "pool");
        for (const auto& s : arrayOrEmpty(c, "selections")) {
            if (!s.is_string()) continue;
            const std::string selection = s.get<std::string>();
            const size_t target = selection.find("::");
            for (const auto& o : pool) {
                if (textMember(o, "id") != selection.substr(0, target)) continue;
                const std::string id = textMember(objectOrEmpty(o, "value"), "id");
                if (!id.empty()) picked.insert(target == std::string::npos ? id : id + selection.substr(target));
            }
        }
    }
    std::vector<PrintedFeature> out;
    for (const auto& f : arrayOrEmpty(entity, "features")) {
        const std::string name = textMember(f, "name");
        if (name.empty()) continue;
        const bool played = !flagOf(f, "passive") && f.contains("activation") && !f["activation"].is_null();
        if (!played || picked.count(textMember(f, "id"))) out.push_back({name, textMember(f, "description")});
    }
    for (const auto& i : knownInfusions(entity, &catalog))
        out.push_back({"Infusion: " + i.name + (i.itemId.empty() ? std::string() : " (on " + nameOr(catalog.find(i.itemId), i.itemId) + ")"), i.description});
    std::string mastered;
    for (const auto& id : masteredWeaponIds(character, &catalog)) {
        const WeaponMasteryEntry* weapon = weaponMasteryEntryFor(id);
        if (!weapon) continue;
        const auto rule = masteryRuleText().find(weapon->mastery);
        std::string text = rule == masteryRuleText().end() ? std::string() : rule->second;
        if (!text.empty() && text.back() == '.') text.pop_back();
        mastered += (mastered.empty() ? "" : " ") + weapon->name + " (" + words(weapon->mastery) + ": " + text + ").";
    }
    if (!mastered.empty()) out.push_back({"Mastered weapons", mastered});
    return out;
}

std::string upperOf(std::string t) {
    for (auto& c : t) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return t;
}

// a skill as the sheet states it: the engine's own number (every effect, override and substituted ability in it), the stored marks as a fallback
struct SkillView {
    std::string ability;
    int bonus = 0;
    bool trained = false, expert = false;
};
SkillView skillView(const NativeDerived& nd, const OrderedJson& entity, const std::string& id, int pb, const std::function<int(const std::string&)>& modifier) {
    const OrderedJson& check = memberOrNull(nd.skillChecks, id.c_str());
    const OrderedJson& flags = memberOrNull(nd.skillFlags, id.c_str());
    const OrderedJson& own = memberOrNull(memberOrNull(memberOrNull(entity, "skills"), "skills"), id.c_str());
    SkillView v;
    v.trained = flagOf(flags, "trained") || flagOf(own, "trained");
    v.expert = flagOf(flags, "expertise") || flagOf(own, "expertise");
    v.ability = textMember(check, "ability");
    if (v.ability.empty()) v.ability = skillAbility(id);
    const auto b = check.is_object() ? check.find("bonus") : check.end();
    v.bonus = b != check.end() && b->is_number() ? static_cast<int>(b->get<double>()) : modifier(v.ability) + (v.trained ? pb * (v.expert ? 2 : 1) : 0);
    return v;
}

int saveOf(const NativeDerived& nd, const std::string& ability, bool trained, int pb, const std::function<int(const std::string&)>& modifier) {
    const OrderedJson& saves = memberOrNull(nd.derived, "savingThrows");
    const auto it = saves.find(ability);
    if (it != saves.end() && it->is_number()) return static_cast<int>(it->get<double>());
    return modifier(ability) + (trained ? pb : 0);
}

} // namespace

std::string characterMarkdown(const CharacterDocument& character, const ItemCatalog& catalog) {
    const OrderedJson& entity = character.entity();
    const NativeDerived nd = recomputeDerived(character, &catalog);
    const OrderedJson& identity = memberOrNull(entity, "identity");
    const OrderedJson& resources = memberOrNull(entity, "resources");
    std::string ruleset = textMember(entity, "rulesetId");
    if (ruleset.empty()) ruleset = dnd5e::defaultRulesetId();

    const std::string raceName = nameOr(catalog.findRecord("race", textMember(identity, "raceId")), textMember(identity, "raceId"));
    const std::string className = nameOr(catalog.findClass(textMember(identity, "classId")), textMember(identity, "classId"));
    const std::string backgroundName =
        textMember(identity, "backgroundId").empty()
            ? std::string()
            : nameOr(catalog.findRecord("background", textMember(identity, "backgroundId")), textMember(identity, "backgroundId"));
    const int pb = intMember(nd.derived, "proficiencyBonus", 2);
    auto score = [&](const std::string& ability) { return intMember(nd.abilityScores, ability.c_str(), 10); };
    auto modifier = [&](const std::string& ability) { return static_cast<int>(std::floor((score(ability) - 10) / 2.0)); };
    std::set<std::string> savingThrows;
    for (const auto& s : memberOrNull(memberOrNull(entity, "proficiencies"), "savingThrows"))
        if (s.is_string()) savingThrows.insert(s.get<std::string>());

    std::string out;
    auto line = [&](const std::string& text = std::string()) { out += text + "\n"; };
    const std::string name = textMember(identity, "name");
    line("# " + (name.empty() ? std::string("Unnamed") : name));
    line();
    line("*Level " + std::to_string(characterLevel(entity, 1)) + " " + raceName + " " + className +
         (backgroundName.empty() ? "" : " \xE2\x80\x94 " + backgroundName) +
         (textMember(identity, "alignment").empty() ? "" : " \xE2\x80\x94 " + textMember(identity, "alignment")) + "*");
    line();
    const OrderedJson& hp = memberOrNull(resources, "hp");
    line("**AC** " + std::to_string(intMember(nd.derived, "ac")) + "  \xC2\xB7  **HP** " + std::to_string(intMember(hp, "current")) + "/" +
         std::to_string(intMember(hp, "maximum")) + "  \xC2\xB7  **Speed** " + std::to_string(intMember(nd.derived, "speed")) +
         " ft  \xC2\xB7  **Prof. Bonus** " + signedText(pb));
    line();
    line("## Ability Scores");
    line();
    line("| Ability | Score | Mod |");
    line("|---|---|---|");
    for (const auto& a : kAbilities) line(std::string("| ") + a.label + " | " + std::to_string(score(a.id)) + " | " + signedText(modifier(a.id)) + " |");
    line();
    line("## Saving Throws");
    line();
    for (const auto& a : kAbilities) {
        const bool trained = savingThrows.count(a.id) > 0;
        line(std::string("- ") + (trained ? "\xE2\x97\x8F" : "\xE2\x97\x8B") + " **" + a.label + "** " + signedText(saveOf(nd, a.id, trained, pb, modifier)));
    }
    line();
    line("## Skills");
    line();
    for (const auto& [id, s] : memberOrNull(memberOrNull(entity, "skills"), "skills").items()) {
        (void)s;
        const SkillView v = skillView(nd, entity, id, pb, modifier);
        line(std::string("- ") +
             (v.expert    ? "\xE2\x97\x89"
              : v.trained ? "\xE2\x97\x8F"
                          : "\xE2\x97\x8B") +
             " **" + words(id) + "** (" + upperOf(v.ability) + ") " + signedText(v.bonus));
    }
    line();
    line("## Equipment");
    line();
    bool any = false;
    const OrderedJson& inventory = memberOrNull(entity, "inventory");
    for (const char* list : {"equipped", "carried"}) {
        for (const auto& inst : memberOrNull(inventory, list)) {
            const std::string itemId = textMember(inst, "itemId");
            const int quantity = intMember(inst, "quantity", 1);
            line("- " + nameOr(catalog.find(itemId), itemId) + (quantity > 1 ? " \xC3\x97" + std::to_string(quantity) : ""));
            any = true;
        }
    }
    if (!any) line("_None._");
    const OrderedJson& currency = memberOrNull(inventory, "currency");
    if (currency.is_object() && !currency.empty()) {
        line();
        line("**Currency:** " + std::to_string(intMember(currency, "pp")) + "pp " + std::to_string(intMember(currency, "gp")) + "gp " +
             std::to_string(intMember(currency, "ep")) + "ep " + std::to_string(intMember(currency, "sp")) + "sp " + std::to_string(intMember(currency, "cp")) +
             "cp");
    }
    line();
    line("## Features & Traits");
    line();
    const auto printed = printedFeatures(character, catalog);
    for (const auto& f : printed) line("- **" + f.name + ".** " + f.text);
    if (printed.empty()) line("_None._");
    const OrderedJson& spellcasting = memberOrNull(entity, "spellcasting");
    if (spellcasting.is_object() && !spellcasting.empty()) {
        line();
        line("## Spellcasting");
        line();
        for (const auto& id : memberOrNull(spellcasting, "cantrips")) {
            if (id.is_string()) line("- " + nameOr(catalog.findSpell(id.get<std::string>(), ruleset), id.get<std::string>()) + " *(cantrip)*");
        }
        const OrderedJson& known = memberOrNull(spellcasting, "known").empty() ? memberOrNull(spellcasting, "prepared") : memberOrNull(spellcasting, "known");
        for (const auto& id : known) {
            if (id.is_string()) line("- " + nameOr(catalog.findSpell(id.get<std::string>(), ruleset), id.get<std::string>()));
        }
    }
    if (!out.empty() && out.back() == '\n') out.pop_back();
    return out;
}

namespace {

// removes each `mark ... mark` pair on a line, keeping what is between them; a mark with no partner stays
std::string dropPairs(const std::string& line, const std::string& mark) {
    std::string out;
    size_t i = 0;
    while (i < line.size()) {
        if (line.compare(i, mark.size(), mark) == 0) {
            const size_t close = line.find(mark, i + mark.size());
            if (close != std::string::npos) {
                out += line.substr(i + mark.size(), close - i - mark.size());
                i = close + mark.size();
                continue;
            }
        }
        out += line[i++];
    }
    return out;
}

// [label](address) becomes label
std::string dropLinks(const std::string& line) {
    std::string out;
    size_t i = 0;
    while (i < line.size()) {
        if (line[i] == '[') {
            const size_t close = line.find(']', i + 1);
            if (close != std::string::npos && close > i + 1 && close + 1 < line.size() && line[close + 1] == '(') {
                const size_t end = line.find(')', close + 2);
                if (end != std::string::npos && end > close + 2) {
                    out += line.substr(i + 1, close - i - 1);
                    i = end + 1;
                    continue;
                }
            }
        }
        out += line[i++];
    }
    return out;
}

bool startsWith(const std::string& s, size_t at, const char* what) { return s.compare(at, std::char_traits<char>::length(what), what) == 0; }

// a list line: a dash or one of the marks the sheet uses, then the mark of a skill, becomes "- "
std::string listMark(const std::string& line) {
    static const char* const marks[] = {"-", "\xE2\x97\x8F", "\xE2\x97\x8B", "\xE2\x97\x89"};
    for (const char* first : marks) {
        if (!startsWith(line, 0, first)) continue;
        size_t i = std::char_traits<char>::length(first);
        if (i >= line.size() || (line[i] != ' ' && line[i] != '\t')) continue;
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
        for (int k = 1; k < 4; ++k) {
            if (startsWith(line, i, marks[k])) {
                i += std::char_traits<char>::length(marks[k]);
                break;
            }
        }
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
        return "- " + line.substr(i);
    }
    return line;
}

} // namespace

std::string stripMarkdown(const std::string& markdown) {
    std::string out;
    int blanks = 0;
    std::istringstream in(markdown);
    std::string row;
    while (std::getline(in, row)) {
        // a heading is shown in capitals
        size_t hashes = 0;
        while (hashes < row.size() && row[hashes] == '#') ++hashes;
        if (hashes >= 1 && hashes <= 6 && hashes < row.size() && (row[hashes] == ' ' || row[hashes] == '\t')) {
            std::string up = row.substr(hashes);
            up.erase(0, up.find_first_not_of(" \t"));
            row = upperOf(up);
        }
        row = dropPairs(dropPairs(row, "**"), "*");
        if (row.size() >= 3 && row.find_first_not_of('-') == std::string::npos) row.clear();   // a rule line
        if (row.size() >= 2 && row.front() == '|' && row.back() == '|') {
            if (row.find_first_not_of("|-: ") == std::string::npos) continue;   // the line under a table's header
            // cells are trimmed and spaced two apart
            std::string joined;
            std::istringstream cells(row.substr(1, row.size() - 2));
            std::string cell;
            while (std::getline(cells, cell, '|')) {
                const auto first = cell.find_first_not_of(' ');
                const auto last = cell.find_last_not_of(' ');
                joined += (joined.empty() ? "" : "  ") + (first == std::string::npos ? std::string() : cell.substr(first, last - first + 1));
            }
            row = joined;
        }
        row = listMark(dropLinks(row));
        if (row.find_first_not_of(" \t") == std::string::npos) {
            if (++blanks > 1) continue;   // never more than one blank line in a row
            row.clear();
        } else {
            blanks = 0;
        }
        out += row + "\n";
    }
    const auto first = out.find_first_not_of(" \n\t");
    if (first == std::string::npos) return {};
    const auto last = out.find_last_not_of(" \n\t");
    return out.substr(first, last - first + 1);
}

std::string characterText(const CharacterDocument& character, const ItemCatalog& catalog) { return stripMarkdown(characterMarkdown(character, catalog)); }

namespace {

// the spellcasting box: the ability, save DC and attack, and the cantrips and spells by name; null for a character that casts nothing
void addCastingModel(OrderedJson& model, const OrderedJson& entity, const NativeDerived& nd, const ItemCatalog& catalog, const std::string& ruleset) {
    const OrderedJson& spellcasting = memberOrNull(entity, "spellcasting");
    if (spellcasting.is_object() && !spellcasting.empty()) {
        OrderedJson casting = OrderedJson::object();
        casting["ability"] = textMember(spellcasting, "ability");
        casting["dc"] =
            nd.derived.contains("spellSaveDC") && nd.derived["spellSaveDC"].is_number() ? std::to_string(intMember(nd.derived, "spellSaveDC")) : std::string();
        casting["attack"] = nd.derived.contains("spellAttackBonus") && nd.derived["spellAttackBonus"].is_number()
                                ? signedText(intMember(nd.derived, "spellAttackBonus"))
                                : std::string();
        OrderedJson cantrips = OrderedJson::array(), spells = OrderedJson::array();
        for (const auto& id : memberOrNull(spellcasting, "cantrips"))
            if (id.is_string()) cantrips.push_back(nameOr(catalog.findSpell(id.get<std::string>(), ruleset), id.get<std::string>()));
        std::set<std::string> seen;   // known and prepared together, each once
        for (const char* list : {"known", "prepared"}) {
            for (const auto& id : memberOrNull(spellcasting, list)) {
                if (id.is_string() && seen.insert(id.get<std::string>()).second)
                    spells.push_back(nameOr(catalog.findSpell(id.get<std::string>(), ruleset), id.get<std::string>()));
            }
        }
        casting["cantrips"] = cantrips;
        casting["spells"] = spells;
        model["casting"] = casting;
    } else {
        model["casting"] = nullptr;
    }
}

// what was written on the sheet: the notes member (the phone's) and the exploration notes the desktop keeps
void addNotesModel(OrderedJson& model, const OrderedJson& entity) {
    std::string notes = entity.contains("notes") && entity["notes"].is_string() ? entity["notes"].get<std::string>() : std::string();
    const ExplorationNotes written = explorationNotesOf(entity);
    auto addNote = [&](const std::string& label, const std::string& text) {
        if (text.empty()) return;
        notes += (notes.empty() ? "" : "\n") + label + text;
    };
    addNote("", written.scratch);
    for (const auto& [label, list] : std::vector<std::pair<std::string, std::vector<std::string>>>{
             {"Objectives: ", written.objectives}, {"People: ", written.npcs}, {"Clues: ", written.clues}, {"Places: ", written.locations}}) {
        std::string joined;
        for (const auto& item : list) joined += (joined.empty() ? "" : "; ") + item;
        addNote(label, joined);
    }
    model["notes"] = notes;
}

}   // namespace

OrderedJson characterSheetModel(const CharacterDocument& character, const ItemCatalog& catalog) {
    const OrderedJson& entity = character.entity();
    const NativeDerived nd = recomputeDerived(character, &catalog);
    const OrderedJson& identity = memberOrNull(entity, "identity");
    const OrderedJson& resources = memberOrNull(entity, "resources");
    std::string ruleset = textMember(entity, "rulesetId");
    if (ruleset.empty()) ruleset = dnd5e::defaultRulesetId();
    const int pb = intMember(nd.derived, "proficiencyBonus", 2);
    auto score = [&](const std::string& ability) { return intMember(nd.abilityScores, ability.c_str(), 10); };
    auto modifier = [&](const std::string& ability) { return static_cast<int>(std::floor((score(ability) - 10) / 2.0)); };
    auto upper = [](std::string t) {
        for (auto& c : t) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return t;
    };
    std::set<std::string> savingThrows;
    for (const auto& s : memberOrNull(memberOrNull(entity, "proficiencies"), "savingThrows"))
        if (s.is_string()) savingThrows.insert(s.get<std::string>());

    OrderedJson model = OrderedJson::object();
    const std::string raceName = nameOr(catalog.findRecord("race", textMember(identity, "raceId")), textMember(identity, "raceId"));
    const std::string className = nameOr(catalog.findClass(textMember(identity, "classId")), textMember(identity, "classId"));
    const std::string backgroundName =
        textMember(identity, "backgroundId").empty()
            ? std::string()
            : nameOr(catalog.findRecord("background", textMember(identity, "backgroundId")), textMember(identity, "backgroundId"));
    model["name"] = textMember(identity, "name").empty() ? std::string("Unnamed") : textMember(identity, "name");
    model["meta"] = "Level " + std::to_string(characterLevel(entity, 1)) + " " + raceName + " " + className +
                    (backgroundName.empty() ? std::string() : " \xC2\xB7 " + backgroundName) +
                    (textMember(identity, "alignment").empty() ? std::string() : " \xC2\xB7 " + textMember(identity, "alignment"));
    model["prof"] = signedText(pb);
    OrderedJson abilities = OrderedJson::array();
    for (const auto& a : kAbilities) {
        const bool trained = savingThrows.count(a.id) > 0;
        abilities.push_back(OrderedJson{{"key", upper(a.id)},
                                        {"label", a.label},
                                        {"score", score(a.id)},
                                        {"mod", signedText(modifier(a.id))},
                                        {"save", signedText(saveOf(nd, a.id, trained, pb, modifier))},
                                        {"saveProf", trained}});
    }
    model["abilities"] = abilities;
    OrderedJson skills = OrderedJson::array();
    for (const char* id : {"acrobatics", "animal_handling", "arcana", "athletics", "deception", "history", "insight", "intimidation", "investigation",
                           "medicine", "nature", "perception", "performance", "persuasion", "religion", "sleight_of_hand", "stealth", "survival"}) {
        const SkillView v = skillView(nd, entity, id, pb, modifier);
        skills.push_back(
            OrderedJson{{"name", words(id)}, {"ability", upper(v.ability)}, {"mod", signedText(v.bonus)}, {"prof", v.trained}, {"expert", v.expert}});
    }
    model["skills"] = skills;
    model["passive"] = intMember(nd.derived, "passivePerception", 10);
    model["ac"] = intMember(nd.derived, "ac");
    model["initiative"] = signedText(intMember(nd.derived, "initiative"));
    model["speed"] = intMember(nd.derived, "speed");
    model["hpMax"] = intMember(memberOrNull(resources, "hp"), "maximum");
    {
        // the character's own hit dice: one pool, or one per class
        const OrderedJson& hd = memberOrNull(resources, "hitDice");
        const OrderedJson& pools = memberOrNull(hd, "pools");
        std::string dice;
        if (pools.is_array() && !pools.empty()) {
            for (const auto& pool : pools)
                dice += (dice.empty() ? "" : " + ") + std::to_string(intMember(pool, "total")) + "d" + std::to_string(intMember(pool, "die"));
        } else if (intMember(hd, "total") > 0) {
            dice = std::to_string(intMember(hd, "total")) + "d" + std::to_string(intMember(hd, "die"));
        }
        model["hitDice"] = dice;
    }
    OrderedJson attacks = OrderedJson::array();
    for (const auto& a : memberOrNull(nd.derived, "attackBonuses")) {
        const int bonus = intMember(a, "damageBonus");
        const std::string type = textMember(a, "type");
        const std::string kind = type == "ranged" ? "Ranged" : type == "spell" ? "Spell" : "Melee";
        std::string damage = textMember(a, "damageDice") +
                             (bonus != 0 ? std::string(" ") + (bonus > 0 ? "+" : "-") + " " + std::to_string(std::abs(bonus)) : std::string()) + " " +
                             textMember(a, "damageType");
        const auto first = damage.find_first_not_of(' ');
        attacks.push_back(OrderedJson{{"name", textMember(a, "name")},
                                      {"hit", signedText(intMember(a, "bonus"))},
                                      {"damage", first == std::string::npos ? std::string() : damage.substr(first)},
                                      {"kind", kind}});
    }
    model["attacks"] = attacks;
    addCastingModel(model, entity, nd, catalog, ruleset);
    OrderedJson features = OrderedJson::array();
    for (const auto& f : printedFeatures(character, catalog)) features.push_back(OrderedJson{{"name", f.name}, {"text", f.text}});
    model["features"] = features;
    OrderedJson items = OrderedJson::array();
    const OrderedJson& inventory = memberOrNull(entity, "inventory");
    for (const char* list : {"equipped", "carried"}) {
        for (const auto& inst : memberOrNull(inventory, list)) {
            const std::string itemId = textMember(inst, "itemId");
            items.push_back(OrderedJson{{"name", nameOr(catalog.find(itemId), itemId)}, {"qty", intMember(inst, "quantity", 1)}});
        }
    }
    model["items"] = items;
    const OrderedJson& currency = memberOrNull(inventory, "currency");
    model["coins"] = OrderedJson{{"pp", intMember(currency, "pp")},
                                 {"gp", intMember(currency, "gp")},
                                 {"ep", intMember(currency, "ep")},
                                 {"sp", intMember(currency, "sp")},
                                 {"cp", intMember(currency, "cp")}};
    OrderedJson profs = OrderedJson::array();
    const OrderedJson& proficiencies = memberOrNull(entity, "proficiencies");
    const dnd5e::Vocabulary vocabulary = vocabularyFor(&catalog);
    const auto nameOf = [&](const std::string& list, const std::string& id) {
        return list == "tools" ? toolName(id, vocabulary) : list == "languages" ? languageName(id, vocabulary) : words(id);
    };
    for (const auto& [label, key] :
         std::vector<std::pair<const char*, const char*>>{{"Armor", "armor"}, {"Weapons", "weapons"}, {"Tools", "tools"}, {"Languages", "languages"}}) {
        std::string text;
        for (const auto& v : memberOrNull(proficiencies, key))
            if (v.is_string()) text += (text.empty() ? "" : ", ") + nameOf(key, v.get<std::string>());
        if (!text.empty()) profs.push_back(OrderedJson{{"label", label}, {"text", text}});
    }
    model["profs"] = profs;
    addNotesModel(model, entity);
    return model;
}

OrderedJson resourceDescription(const OrderedJson& entity, const std::string& resourceId, const std::string& resourceName) {
    // "Channel Divinity (2/rest)" and "channel divinity" are the same name
    auto bare = [](std::string s) {
        if (const auto open = s.find('('); open != std::string::npos && s.find(')', open) != std::string::npos) s = s.substr(0, open);
        while (!s.empty() && s.back() == ' ') s.pop_back();
        while (!s.empty() && s.front() == ' ') s.erase(s.begin());
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    const OrderedJson none = OrderedJson::array();
    const OrderedJson& features = entity.contains("features") && entity["features"].is_array() ? entity["features"] : none;
    auto collect = [&](auto&& keep) {
        OrderedJson out = OrderedJson::array();
        for (const auto& f : features) {
            const std::string text = textMember(f, "description");
            if (text.find_first_not_of(" \n\t") == std::string::npos || !keep(f)) continue;
            out.push_back(OrderedJson{{"name", textMember(f, "name")}, {"text", text}});
        }
        return out;
    };
    const std::string wanted = bare(resourceName);
    OrderedJson named = collect([&](const OrderedJson& f) { return !wanted.empty() && bare(textMember(f, "name")) == wanted; });
    if (!named.empty()) return named;
    return collect([&](const OrderedJson& f) {
        const OrderedJson* act = f.contains("activation") && f["activation"].is_object() ? &f["activation"] : nullptr;
        return act && act->contains("resourceCost") && (*act)["resourceCost"].is_object() && textMember((*act)["resourceCost"], "resourceId") == resourceId;
    });
}

} // namespace grimoire
