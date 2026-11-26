#include "core/ruleset/dnd5e/live/MonsterRecharge.h"

#include <algorithm>
#include <cctype>

namespace grimoire {

namespace {

// a no-break space (text pasted from a printed stat block has them) is a space, as the phone's \s treats it
std::string plainSpaces(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s.compare(i, 2, "\xC2\xA0") == 0) {
            out += ' ';
            ++i;
        } else out += s[i];
    }
    return out;
}

std::string trimmed(const std::string& raw) {
    const std::string s = plainSpaces(raw);
    const char* space = " \t\r\n";
    const auto first = s.find_first_not_of(space);
    if (first == std::string::npos) return {};
    return s.substr(first, s.find_last_not_of(space) - first + 1);
}

std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

std::optional<int> rechargeThreshold(const std::string& tag) {
    const std::string t = lower(trimmed(tag));
    const std::string word = "recharge";
    if (t.compare(0, word.size(), word) != 0) return std::nullopt;
    size_t i = word.size();
    if (i >= t.size() || (t[i] != ' ' && t[i] != '\t')) return std::nullopt;
    while (i < t.size() && (t[i] == ' ' || t[i] == '\t')) ++i;
    if (i >= t.size() || t[i] < '0' || t[i] > '9') return std::nullopt;
    const int n = t[i] - '0';
    ++i;
    while (i < t.size() && (t[i] == ' ' || t[i] == '\t')) ++i;
    if (i < t.size()) {
        if (t[i] == '-') ++i;
        else if (t.compare(i, 3, "\xE2\x80\x93") == 0) i += 3;   // an en dash
        else return std::nullopt;
        while (i < t.size() && (t[i] == ' ' || t[i] == '\t')) ++i;
        if (i >= t.size() || t[i] != '6') return std::nullopt;
        ++i;
        if (i != t.size()) return std::nullopt;
    }
    if (n < 2 || n > 6) return std::nullopt;
    return n;
}

std::string rechargeTagOf(const std::string& name, const std::string& description) {
    const std::string n = trimmed(name);
    if (!n.empty() && n.back() == ')') {
        const auto open = n.rfind('(');
        if (open != std::string::npos) {
            const std::string inner = trimmed(n.substr(open + 1, n.size() - open - 2));
            if (rechargeThreshold(inner)) return inner;
        }
    }
    const std::string d = trimmed(description);
    if (lower(d).compare(0, 8, "recharge") == 0) {
        const auto dot = d.find('.');
        if (dot != std::string::npos) {
            const std::string lead = trimmed(d.substr(0, dot));
            if (rechargeThreshold(lead)) return lead;
        }
    }
    return {};
}

std::vector<RechargeAbility> rechargeAbilitiesOf(const OrderedJson& monster) {
    std::vector<RechargeAbility> out;
    if (!monster.is_object() || !monster.contains("features") || !monster["features"].is_array()) return out;
    for (const auto& f : monster["features"]) {
        if (!f.is_object()) continue;
        const std::string name = f.contains("name") && f["name"].is_string() ? f["name"].get<std::string>() : std::string();
        const std::string description = f.contains("description") && f["description"].is_string() ? f["description"].get<std::string>() : std::string();
        const std::string tag = rechargeTagOf(name, description);
        if (name.empty() || tag.empty()) continue;
        out.push_back({name, tag, *rechargeThreshold(tag)});
    }
    return out;
}

RechargeRoll rollRecharge(int threshold, Rng& rng) {
    std::uniform_int_distribution<int> d6(1, 6);
    RechargeRoll r;
    r.roll = d6(rng);
    r.recharged = r.roll >= threshold;
    return r;
}

} // namespace grimoire
