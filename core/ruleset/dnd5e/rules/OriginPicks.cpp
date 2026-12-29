#include "core/ruleset/dnd5e/rules/OriginPicks.h"

#include <algorithm>
#include <set>

namespace grimoire {

std::optional<FlexibleBonus> flexibleBonusOf(const OrderedJson& record) {
    const OrderedJson asi = objectOrEmpty(record, "flexibleAsi");
    const OrderedJson mode = objectOrEmpty(asi, "mode");
    const std::string kind = textMember(mode, "kind");
    FlexibleBonus out;
    if (kind == "two_distinct_plus_one") out.ways = {{1, 1}};
    else if (kind == "two_and_one") out.ways = {{2, 1}};
    else if (kind == "two_one_or_three_one") out.ways = {{2, 1}, {1, 1, 1}};
    else return std::nullopt;
    out.prompt = textMember(asi, "prompt");
    const OrderedJson& only = arrayOrEmpty(mode, "restrictTo");
    const OrderedJson& never = arrayOrEmpty(mode, "exclude");
    for (const char* ability : {"str", "dex", "con", "int", "wis", "cha"}) {
        const auto named = [&](const OrderedJson& list) { return std::find(list.begin(), list.end(), OrderedJson(ability)) != list.end(); };
        if ((only.empty() || named(only)) && !named(never)) out.abilities.emplace_back(ability);
    }
    return out;
}

bool isWholeAnswer(const FlexibleBonus& asked, const std::vector<std::string>& picks) {
    const bool offered = std::all_of(picks.begin(), picks.end(), [&](const std::string& p) {
        return std::find(asked.abilities.begin(), asked.abilities.end(), p) != asked.abilities.end();
    });
    return offered && std::set<std::string>(picks.begin(), picks.end()).size() == picks.size() &&
           std::any_of(asked.ways.begin(), asked.ways.end(), [&](const auto& way) { return way.size() == picks.size(); });
}

OrderedJson flexibleBonusFeature(const OrderedJson& entity, const std::string& sourceKind, const std::string& sourceId, const FlexibleBonus& asked,
                                 const std::vector<std::string>& picks, std::optional<int> cap) {
    const auto way = std::find_if(asked.ways.begin(), asked.ways.end(), [&](const auto& w) { return w.size() == picks.size(); });
    OrderedJson effects = OrderedJson::array();
    for (size_t i = 0; way != asked.ways.end() && i < picks.size(); ++i) {
        int score = intMember(entity["stats"], picks[i].c_str(), 10);
        for (const auto& feature : arrayOrEmpty(entity, "features")) {
            for (const auto& e : arrayOrEmpty(feature, "effects")) {
                if (textMember(e, "type") == "stat_modifier" && textMember(e, "operation") == "add" && textMember(e, "target") == picks[i])
                    score += intMember(e, "value");
            }
        }
        const int amount = cap ? std::min((*way)[i], std::max(0, *cap - score)) : (*way)[i];
        effects.push_back(OrderedJson{{"type", "stat_modifier"}, {"target", picks[i]}, {"operation", "add"}, {"value", amount}, {"condition", nullptr}});
    }
    return OrderedJson{{"id", sourceId + "_flexible_asi"},
                       {"name", "Ability Score Increase"},
                       {"description", asked.prompt},
                       {"source", OrderedJson{{"kind", sourceKind}, {"refId", sourceId}}},
                       {"level", nullptr},
                       {"actions", OrderedJson::array()},
                       {"choices", OrderedJson::array()},
                       {"passive", true},
                       {"effects", effects},
                       {"isActive", true}};
}

const OrderedJson& speciesAsking(const OrderedJson& species, const OrderedJson* subrace, const char* question) {
    return subrace && subrace->contains(question) && (*subrace)[question].is_object() ? *subrace : species;
}

std::vector<OrderedJson> speciesTraitsLeft(const OrderedJson& species, const OrderedJson* subrace) {
    const auto replaced = [&](const std::string& trait) {
        if (!subrace) return false;
        for (const auto& id : arrayOrEmpty(*subrace, "replacesBaseFeatureIds"))
            if (id.is_string() && (trait == id.get<std::string>() || trait.rfind(id.get<std::string>() + "_", 0) == 0)) return true;
        return false;
    };
    std::vector<OrderedJson> left;
    for (const auto& trait : arrayOrEmpty(species, "features"))
        if (!replaced(textMember(trait, "id"))) left.push_back(trait);
    return left;
}

}   // namespace grimoire
