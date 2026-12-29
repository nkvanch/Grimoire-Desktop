#include "core/ruleset/dnd5e/rules/AbilityBonuses.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/OriginPicks.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <iterator>
#include <set>
#include <utility>

namespace grimoire {

namespace {

const std::array<std::string, 6> kAbilities = {"str", "dex", "con", "int", "wis", "cha"};
using Bonuses = std::vector<std::pair<std::string, int>>;

Bonuses bonusesOf(const OrderedJson& effects) {
    Bonuses out;
    for (const auto& e : effects) {
        const std::string target = textMember(e, "target");
        if (textMember(e, "type") == "stat_modifier" && textMember(e, "operation") == "add" && e.contains("value") && e["value"].is_number() &&
            std::find(kAbilities.begin(), kAbilities.end(), target) != kAbilities.end())
            out.emplace_back(target, static_cast<int>(e["value"].get<double>()));
    }
    return out;
}

Bonuses bonusesOfRecord(const OrderedJson& record) {
    Bonuses out;
    for (const auto& f : arrayOrEmpty(record, "features")) {
        const Bonuses more = bonusesOf(arrayOrEmpty(f, "effects"));
        out.insert(out.end(), more.begin(), more.end());
    }
    return out;
}

bool sameForAll(const Bonuses& bonuses) {
    return bonuses.size() == kAbilities.size() && std::all_of(bonuses.begin(), bonuses.end(), [&](const auto& b) { return b.second == bonuses[0].second; });
}

std::string signedText(int n) { return (n < 0 ? "" : "+") + std::to_string(n); }

std::string upper(std::string text) {
    for (char& c : text) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return text;
}

std::string joined(const std::vector<std::string>& parts) {
    std::string out;
    for (const auto& p : parts) out += (out.empty() ? "" : ", ") + p;
    return out;
}

OrderedJson modeOf(const OrderedJson& record) { return objectOrEmpty(objectOrEmpty(record, "flexibleAsi"), "mode"); }

std::string choiceText(const OrderedJson& record, bool raisesOthers) {
    const OrderedJson mode = modeOf(record);
    const std::string kind = textMember(mode, "kind");
    if (kind == "two_distinct_plus_one") return raisesOthers ? "+1 to two others of your choice" : "+1 to two of your choice";
    if (kind == "two_and_one") return "+2 and +1 of your choice";
    if (kind != "two_one_or_three_one") return "";
    std::vector<std::string> from;
    for (const auto& a : arrayOrEmpty(mode, "restrictTo"))
        if (a.is_string()) from.push_back(upper(a.get<std::string>()));
    return "+2 and +1, or +1 to three, " + (from.empty() ? "of your choice" : "from " + joined(from));
}

}   // namespace

std::string abilityBonusText(const OrderedJson& record) {
    const Bonuses fixed = bonusesOfRecord(record);
    std::vector<std::string> parts;
    if (sameForAll(fixed)) parts.push_back(signedText(fixed[0].second) + " to all");
    else
        for (const auto& [ability, amount] : fixed) parts.push_back(signedText(amount) + " " + upper(ability));
    if (const std::string chosen = choiceText(record, !fixed.empty()); !chosen.empty()) parts.push_back(chosen);
    return joined(parts);
}

bool onlyRaisesAbilities(const OrderedJson& feature) {
    const OrderedJson& effects = arrayOrEmpty(feature, "effects");
    return !effects.empty() && bonusesOf(effects).size() == effects.size();
}

std::vector<std::string> otherFeatureNames(const OrderedJson& record) {
    std::vector<std::string> names;
    for (const auto& f : arrayOrEmpty(record, "features"))
        if (const std::string name = textMember(f, "name"); !name.empty() && !onlyRaisesAbilities(f)) names.push_back(name);
    return names;
}

std::vector<std::string> abilitiesRaised(const std::vector<OrderedJson>& records) {
    std::set<std::string> raised;
    for (const auto& record : records) {
        for (const auto& [ability, amount] : bonusesOfRecord(record))
            if (amount > 0) raised.insert(ability);
        if (const auto asked = flexibleBonusOf(record)) raised.insert(asked->abilities.begin(), asked->abilities.end());
    }
    std::vector<std::string> out;
    std::copy_if(kAbilities.begin(), kAbilities.end(), std::back_inserter(out), [&](const std::string& a) { return raised.count(a) > 0; });
    return out;
}

std::string abilityBonusSentence(const OrderedJson& effects) {
    const Bonuses given = bonusesOf(effects);
    if (sameForAll(given)) return "Your ability scores each increase by " + std::to_string(given[0].second) + ".";
    std::string out;
    for (size_t i = 0; i < given.size(); ++i) {
        out += i == 0 ? "Your " : i + 1 == given.size() ? ", and your " : ", your ";
        out += abilityName(given[i].first) + " score increases by " + std::to_string(given[i].second);
    }
    return out + ".";
}

}   // namespace grimoire
