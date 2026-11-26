#include "core/ruleset/dnd5e/rules/Monster.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/homebrew/Preview.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace grimoire {

namespace {

bool isSpace(unsigned char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }

std::string trimmed(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && isSpace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && isSpace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

bool eqNoCase(const std::string& s, size_t at, const char* word) {
    for (size_t i = 0; word[i]; ++i) {
        if (at + i >= s.size() || std::tolower(static_cast<unsigned char>(s[at + i])) != word[i]) return false;
    }
    return true;
}

// the en dash, UTF-8
bool enDashAt(const std::string& s, size_t i) {
    return i + 2 < s.size() && static_cast<unsigned char>(s[i]) == 0xE2 && static_cast<unsigned char>(s[i + 1]) == 0x80 &&
           static_cast<unsigned char>(s[i + 2]) == 0x93;
}

// "recharge\s+(\d)(?:\s*[-–]\s*6)?" at `at`; returns the end position and the digit, or npos
size_t matchRecharge(const std::string& s, size_t at, int& digit) {
    if (!eqNoCase(s, at, "recharge")) return std::string::npos;
    size_t i = at + 8;
    if (i >= s.size() || !isSpace(static_cast<unsigned char>(s[i]))) return std::string::npos;
    while (i < s.size() && isSpace(static_cast<unsigned char>(s[i]))) ++i;
    if (i >= s.size() || !std::isdigit(static_cast<unsigned char>(s[i]))) return std::string::npos;
    digit = s[i] - '0';
    ++i;
    return i;
}

// the optional "\s*[-–]\s*6" after the digit; returns the position after it, or `from` when it is not there
size_t matchRange(const std::string& s, size_t from) {
    size_t i = from;
    while (i < s.size() && isSpace(static_cast<unsigned char>(s[i]))) ++i;
    if (i < s.size() && s[i] == '-') ++i;
    else if (enDashAt(s, i)) i += 3;
    else return from;
    while (i < s.size() && isSpace(static_cast<unsigned char>(s[i]))) ++i;
    if (i < s.size() && s[i] == '6') return i + 1;
    return from;
}

// extractRechargeTagFromName: "(recharge N[-6])" at the very end of the trimmed name
std::optional<std::string> tagFromName(const std::string& rawName) {
    const std::string name = trimmed(rawName);
    for (size_t at = 0; at < name.size(); ++at) {
        if (name[at] != '(') continue;
        int digit = 0;
        const size_t afterDigit = matchRecharge(name, at + 1, digit);
        if (afterDigit == std::string::npos) continue;
        const size_t withRange = matchRange(name, afterDigit);
        for (size_t end : {withRange, afterDigit}) {
            if (end + 1 == name.size() && name[end] == ')') {
                if (digit < 2 || digit > 6) return std::nullopt;
                return trimmed(name.substr(at + 1, end - at - 1));
            }
        }
    }
    return std::nullopt;
}

// extractRechargeTag: "recharge N[-6]\s*." at the start of the trimmed description
std::optional<std::string> tagFromDescription(const std::string& rawDescription) {
    const std::string text = trimmed(rawDescription);
    int digit = 0;
    const size_t afterDigit = matchRecharge(text, 0, digit);
    if (afterDigit == std::string::npos) return std::nullopt;
    const size_t withRange = matchRange(text, afterDigit);
    for (size_t end : {withRange, afterDigit}) {
        size_t i = end;
        while (i < text.size() && isSpace(static_cast<unsigned char>(text[i]))) ++i;
        if (i < text.size() && text[i] == '.') {
            if (digit < 2 || digit > 6) return std::nullopt;
            return trimmed(text.substr(0, i));
        }
    }
    return std::nullopt;
}

// the name with a trailing "(Recharge N[-6])" taken off
std::string cleanNameOf(const std::string& name) {
    const std::string trimmedName = trimmed(name);
    for (size_t at = 0; at < trimmedName.size(); ++at) {
        if (trimmedName[at] != '(') continue;
        int digit = 0;
        const size_t afterDigit = matchRecharge(trimmedName, at + 1, digit);
        if (afterDigit == std::string::npos) continue;
        const size_t withRange = matchRange(trimmedName, afterDigit);
        for (size_t end : {withRange, afterDigit}) {
            size_t i = end;
            if (i < trimmedName.size() && trimmedName[i] == ')') {
                ++i;
                while (i < trimmedName.size() && isSpace(static_cast<unsigned char>(trimmedName[i]))) ++i;
                if (i == trimmedName.size()) {
                    const std::string clean = trimmed(trimmedName.substr(0, at));
                    return clean.empty() ? name : clean;
                }
            }
        }
    }
    return name;
}

int modifierOf(double score) { return static_cast<int>(std::floor((score - 10) / 2)); }

// engine/combat.ts: the "Recharge N[-6]" clause a feature carries, from its name's "(Recharge N)" suffix or the start of its description, as the short
// tag ("Recharge 5-6"); none when there is no such clause. Kept to this file, the phone app's monster spawning: live/MonsterRecharge has the public one,
// and two public functions of one name broke the Linux link (found by the first CI run, 2026-11-20; MSVC names the return type, so Windows linked).
std::optional<std::string> monsterRechargeTag(const std::string& name, const std::string& description) {
    if (auto fromName = tagFromName(name)) return fromName;
    return tagFromDescription(description);
}

} // namespace

CharacterDocument spawnMonster(const OrderedJson& monster, const ItemCatalog* catalog, const std::string& id) {
    OrderedJson envelope = scratchCharacter();
    OrderedJson& entity = envelope["entity"];
    entity["id"] = id;
    entity["kind"] = "monster";
    entity["identity"]["level"] = 0;

    const double cr = numberMember(monster, "cr");
    const int level = std::max(1, static_cast<int>(std::ceil(cr)));
    const int hp = static_cast<int>(numberMember(monster["hp"], "average"));

    // features, with a Recharge clause turned into a pool and a cost
    OrderedJson features = OrderedJson::array();
    OrderedJson recharge = OrderedJson::array();
    if (monster.contains("features") && monster["features"].is_array()) {
        for (const auto& f : monster["features"]) {
            OrderedJson copy = f;
            copy["isActive"] = true;
            const auto activation = f.find("activation");
            if (activation != f.end() && activation->is_object()) {
                const auto cost = activation->find("resourceCost");
                if (cost != activation->end() && cost->is_null()) {
                    if (const auto tag = monsterRechargeTag(textMember(f, "name"), textMember(f, "description"))) {
                        const std::string resourceId = textMember(f, "id") + "_recharge";
                        recharge.push_back(OrderedJson{
                            {"resourceId", resourceId}, {"name", cleanNameOf(textMember(f, "name")) + " (Recharge)"}, {"maximum", 1}, {"recharge", *tag}});
                        copy["activation"]["resourceCost"] = OrderedJson{{"resourceId", resourceId}, {"quantity", 1}};
                    }
                }
            }
            features.push_back(copy);
        }
    }

    // a printed skill bonus is the whole total: back out the ability modifier so the engine's own arithmetic reproduces it
    const OrderedJson& stats = monster.contains("stats") && monster["stats"].is_object() ? monster["stats"] : OrderedJson::object();
    if (monster.contains("skills") && monster["skills"].is_object()) {
        for (const auto& [name, bonus] : monster["skills"].items()) {
            if (!bonus.is_number() || !entity["skills"]["skills"].contains(name)) continue;
            OrderedJson& entry = entity["skills"]["skills"][name];
            entry["trained"] = false;
            entry["bonus"] = static_cast<int>(bonus.get<double>()) - modifierOf(numberMember(stats, textMember(entry, "ability").c_str(), 10));
        }
    }

    entity["identity"]["name"] = textMember(monster, "name");
    entity["identity"]["level"] = level;
    entity["identity"]["classId"] = textMember(monster, "type");
    entity["identity"]["raceId"] = textMember(monster, "type");
    entity["stats"] = stats;
    OrderedJson saves = monster.contains("savingThrows") && monster["savingThrows"].is_array() ? monster["savingThrows"] : OrderedJson::array();
    entity["proficiencies"]["savingThrows"] = saves;
    entity["resources"]["hp"] = OrderedJson{{"current", hp}, {"maximum", hp}, {"temp", 0}};
    entity["resources"]["speed"] = monster.contains("speed") ? monster["speed"] : OrderedJson(0);
    entity["resources"]["ac"] = numberMember(monster["ac"], "value");
    entity["resources"]["hitDice"] = OrderedJson{{"die", 8}, {"total", level}, {"remaining", level}};
    entity["features"] = features;

    OrderedJson notes = OrderedJson::object();
    notes["cr"] = monster.contains("cr") ? monster["cr"] : OrderedJson(nullptr);
    notes["size"] = monster.contains("size") ? monster["size"] : OrderedJson(nullptr);
    notes["type"] = monster.contains("type") ? monster["type"] : OrderedJson(nullptr);
    notes["alignment"] = monster.contains("alignment") ? monster["alignment"] : OrderedJson(nullptr);
    notes["senses"] = monster.contains("senses") ? monster["senses"] : OrderedJson(nullptr);
    notes["languages"] = monster.contains("languages") ? monster["languages"] : OrderedJson(nullptr);
    notes["acSource"] =
        monster.contains("ac") && monster["ac"].is_object() && monster["ac"].contains("source") ? monster["ac"]["source"] : OrderedJson(nullptr);
    entity["notes"] = notes.dump();

    // limited-use pools the template carries, then the ones a Recharge clause made
    if (monster.contains("resources") && monster["resources"].is_array()) {
        for (const auto& r : monster["resources"]) {
            applyGrant(entity, OrderedJson{{"kind", "resource"}, {"value", r}}, level, "", nullptr, catalog);
        }
    }
    for (const auto& r : recharge) applyGrant(entity, OrderedJson{{"kind", "resource"}, {"value", r}}, level, "", nullptr, catalog);

    CharacterDocument doc = *CharacterDocument::parse(envelope.dump()).document;
    reconcileEntity(doc, catalog);
    return doc;
}

} // namespace grimoire
