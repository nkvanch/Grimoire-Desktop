#include "core/ruleset/dnd5e/rules/RecordOverlay.h"
#include "core/io/JsonMembers.h"

#include "core/dice/Dice.h"

#include <algorithm>
#include <cctype>
#include <regex>

namespace grimoire {

namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string trimmed(const std::string& text) {
    const char* space = " \t\r\n";
    const auto first = text.find_first_not_of(space);
    if (first == std::string::npos) return {};
    return text.substr(first, text.find_last_not_of(space) - first + 1);
}

// the value of a change as text (a number or a bool is written as text)
std::string valueText(const OrderedJson& change) {
    const auto it = change.find("value");
    if (it == change.end()) return {};
    if (it->is_string()) return trimmed(it->get<std::string>());
    if (it->is_boolean()) return it->get<bool>() ? "true" : "false";
    if (it->is_number()) return std::to_string(static_cast<long long>(it->get<double>()));
    return {};
}

struct Rule {
    const char* type;
    const char* property;
    std::vector<std::string> ops;
};

const std::vector<Rule>& rules() {
    static const std::vector<Rule> all = {
        {"spell", "range", {"set"}},         {"spell", "duration", {"set"}},    {"spell", "castingTime", {"set"}}, {"spell", "components", {"add", "remove"}},
        {"spell", "concentration", {"set"}}, {"weapon", "damageDice", {"set"}}, {"weapon", "damageType", {"set"}}, {"weapon", "properties", {"add", "remove"}},
        {"weapon", "attackBonus", {"add"}},
    };
    return all;
}

std::string allowedList(const std::string& type) {
    std::string out;
    for (const auto& r : rules()) {
        if (type == r.type) out += (out.empty() ? "" : ", ") + std::string(r.property);
    }
    return out;
}

bool hasProperty(const OrderedJson& record, const std::string& word) {
    const auto it = record.find("properties");
    if (it == record.end() || !it->is_array()) return false;
    for (const auto& p : *it) {
        if (p.is_string() && lower(p.get<std::string>()).find(lower(word)) != std::string::npos) return true;
    }
    return false;
}

} // namespace

static const std::regex& wholeNumberPattern() {
    static const std::regex pattern("-?[0-9]{1,3}");
    return pattern;
}

std::vector<std::string> recordChangeProblems(const OrderedJson& change, const std::string& recordType) {
    std::vector<std::string> problems;
    if (recordType != "spell" && recordType != "weapon") return {"A change is to a spell or a weapon."};
    const std::string property = textMember(change, "property");
    const std::string op = textMember(change, "op");
    const Rule* rule = nullptr;
    for (const auto& r : rules()) {
        if (recordType == r.type && property == r.property) rule = &r;
    }
    if (!rule) return {"A " + recordType + " cannot have \"" + property + "\" changed. It can change: " + allowedList(recordType) + "."};
    if (std::find(rule->ops.begin(), rule->ops.end(), op) == rule->ops.end()) {
        std::string ops;
        for (const auto& o : rule->ops) ops += (ops.empty() ? "" : " or ") + o;
        problems.push_back(property + " can only be changed by " + ops + ".");
    }
    const std::string value = valueText(change);
    if (value.empty()) problems.push_back(property + ": say what it becomes.");
    else if (property == "components" && value != "V" && value != "S" && value != "M") problems.push_back("components: one of V, S or M.");
    else if (property == "concentration" && value != "true" && value != "false") problems.push_back("concentration: true or false.");
    else if (property == "attackBonus" && !std::regex_match(value, wholeNumberPattern())) problems.push_back("attackBonus: a whole number from -999 to 999.");
    else if (property == "properties" && value.find('+') != std::string::npos) problems.push_back("properties: a property word; a bonus is attackBonus.");
    else if (property == "damageDice") {
        try {
            parseDice(value);
        } catch (const std::exception&) {
            problems.push_back("damageDice: dice such as 1d10.");
        }
    }
    return problems;
}

OrderedJson recordChangeVocabulary(const std::string& recordType) {
    OrderedJson out = OrderedJson::array();
    for (const auto& r : rules()) {
        if (recordType != r.type) continue;
        OrderedJson ops = OrderedJson::array();
        for (const auto& o : r.ops) ops.push_back(o);
        out.push_back(OrderedJson{{"property", r.property}, {"ops", ops}});
    }
    return out;
}

bool recordMatches(const OrderedJson& match, const OrderedJson& record, const std::string& recordType) {
    if (!match.is_object()) return false;
    if (flagMember(match, "all", false)) return true;
    const std::string id = trimmed(textMember(match, "id"));
    if (!id.empty()) return id == textMember(record, "id") || lower(id) == lower(textMember(record, "name"));   // its id, or its name as a person writes it
    if (recordType == "spell") {
        const std::string school = textMember(match, "school");
        return !school.empty() && lower(school) == lower(textMember(record, "school"));
    }
    const std::string property = textMember(match, "property");
    return !property.empty() && hasProperty(record, property);
}

// a feature counts only when its own effects would (EffectPipeline's collectAllEffects): switched on, not suspended for now, and a species
// feature only from its level
static bool featureCounts(const OrderedJson& f, const OrderedJson& entity) {
    if (!f.is_object() || !f.contains("isActive") || !f["isActive"].is_boolean() || !f["isActive"].get<bool>()) return false;
    const std::string id = textMember(f, "id");
    const double turn = entity.contains("turnCounter") && entity["turnCounter"].is_number() ? entity["turnCounter"].get<double>() : 0;
    if (entity.contains("suspensions") && entity["suspensions"].is_array()) {
        for (const auto& s : entity["suspensions"]) {
            if (textMember(s, "featureId") == id && s.contains("until") && s["until"].is_number() && s["until"].get<double>() > turn) return false;
        }
    }
    const OrderedJson source = f.contains("source") && f["source"].is_object() ? f["source"] : OrderedJson::object();
    const int level =
        entity.contains("identity") && entity["identity"].is_object() && entity["identity"].contains("level") && entity["identity"]["level"].is_number()
            ? static_cast<int>(entity["identity"]["level"].get<double>())
            : 1;
    if (textMember(source, "kind") == "race" && f.contains("level") && f["level"].is_number() && f["level"].get<double>() > level) return false;
    return true;
}

OrderedJson applyOverlays(const OrderedJson& record, const std::string& recordType, const OrderedJson& entity) {
    const auto features = entity.find("features");
    if (features == entity.end() || !features->is_array()) return record;
    // nearly every character has no such feature: no copy is worth making then
    bool anyChanges = false;
    for (const auto& f : *features) anyChanges = anyChanges || (f.is_object() && f.contains("recordChanges"));
    if (!anyChanges) return record;
    OrderedJson out = record;
    OrderedJson changedBy = OrderedJson::array();
    int attackBonus = 0;
    bool any = false;
    for (const auto& f : *features) {
        if (!featureCounts(f, entity)) continue;
        const auto changes = f.find("recordChanges");
        if (changes == f.end() || !changes->is_array()) continue;
        bool byThis = false;
        for (const auto& entry : *changes) {
            if (textMember(entry, "recordType") != recordType || !recordMatches(entry.value("match", OrderedJson::object()), record, recordType)) continue;
            const auto list = entry.find("changes");
            if (list == entry.end() || !list->is_array()) continue;
            for (const auto& change : *list) {
                if (!recordChangeProblems(change, recordType).empty()) continue;   // never applied unless it is one the list allows
                const std::string property = textMember(change, "property");
                const std::string op = textMember(change, "op");
                const std::string value = valueText(change);
                if (recordType == "spell") {
                    if (property == "concentration") out["concentration"] = value == "true";
                    else if (property == "components") {
                        OrderedJson letters = out.contains("components") && out["components"].is_array() ? out["components"] : OrderedJson::array();
                        OrderedJson next = OrderedJson::array();
                        for (const auto& c : letters)
                            if (!(c.is_string() && c.get<std::string>() == value)) next.push_back(c);
                        if (op == "add") next.push_back(value);
                        out["components"] = next;
                    } else {
                        out[property] = value;
                    }
                } else {
                    if (property == "damageDice") out["overlayDamageDice"] = value;
                    else if (property == "damageType") out["overlayDamageType"] = lower(value);
                    else if (property == "attackBonus") attackBonus += std::stoi(value);
                    else if (property == "properties") {
                        OrderedJson props = out.contains("properties") && out["properties"].is_array() ? out["properties"] : OrderedJson::array();
                        OrderedJson next = OrderedJson::array();
                        for (const auto& p : props)
                            if (!(p.is_string() && lower(p.get<std::string>()) == lower(value))) next.push_back(p);
                        if (op == "add") next.push_back(lower(value));
                        out["properties"] = next;
                    }
                }
                byThis = true;
            }
        }
        if (byThis) {
            any = true;
            changedBy.push_back(textMember(f, "name"));
        }
    }
    if (recordType == "weapon" && attackBonus != 0) out["overlayAttackBonus"] = attackBonus;
    if (any) out["changedBy"] = changedBy;
    return out;
}

} // namespace grimoire
