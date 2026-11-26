#include "core/ruleset/dnd5e/rules/ChoiceChains.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <set>

namespace grimoire {

namespace {

const OrderedJson* arrayOf(const OrderedJson& o, const char* key) {
    if (!o.is_object()) return nullptr;
    const auto it = o.find(key);
    return it != o.end() && it->is_array() ? &*it : nullptr;
}

bool chained(const OrderedJson& definition) {
    const OrderedJson* list = arrayOf(definition, "unlockedBy");
    return list && !list->empty();
}

// the option part of a selection: a repeatable option is "optionId::targetId"
std::string optionOf(const std::string& selection) {
    const size_t i = selection.find("::");
    return i == std::string::npos ? selection : selection.substr(0, i);
}

bool answered(const OrderedJson& entity, const std::string& choiceId, const std::string& optionId) {
    const OrderedJson* list = arrayOf(entity, "choices");
    if (!list) return false;
    for (const auto& record : *list) {
        if (!record.is_object() || !flagMember(record, "resolved", false)) continue;
        if (textMember(record["definition"], "id") != choiceId) continue;
        const OrderedJson* selections = arrayOf(record, "selections");
        if (!selections) continue;
        for (const auto& s : *selections) {
            if (s.is_string() && optionOf(s.get<std::string>()) == optionId) return true;
        }
    }
    return false;
}

bool open(const OrderedJson& entity, const OrderedJson& definition) {
    const OrderedJson* list = arrayOf(definition, "unlockedBy");
    if (!list || list->empty()) return true;
    for (const auto& u : *list) {
        if (answered(entity, textMember(u, "choiceId"), textMember(u, "optionId"))) return true;
    }
    return false;
}

// the features an answered feature pool gave, by id
std::vector<std::string> featuresGivenBy(const OrderedJson& record) {
    std::vector<std::string> ids;
    const OrderedJson& definition = record["definition"];
    const OrderedJson* pool = arrayOf(definition, "pool");
    const OrderedJson* selections = arrayOf(record, "selections");
    if (!pool || !selections) return ids;
    for (const auto& s : *selections) {
        if (!s.is_string()) continue;
        const std::string selection = s.get<std::string>();
        const std::string option = optionOf(selection);
        const std::string target = selection.size() > option.size() + 2 ? selection.substr(option.size() + 2) : std::string();
        for (const auto& o : *pool) {
            if (textMember(o, "id") != option || !o.contains("value") || !o["value"].is_object()) continue;
            const std::string featureId = textMember(o["value"], "id");
            if (featureId.empty()) continue;
            if (target.empty()) {
                ids.push_back(featureId);
            } else {
                // an option taken for a target (a repeatable one) is granted as <id>::<target>, with an origin feat's own feature beside it
                ids.push_back(featureId + "::" + target);
                ids.push_back(featureId + "::" + target + "::feat");
            }
        }
    }
    return ids;
}

} // namespace

ChainSync syncChoiceChains(OrderedJson& entity) {
    ChainSync result;
    for (int round = 0; round < 9; ++round) {
        bool moved = false;

        // open what the answers now allow
        if (OrderedJson* locked = entity.contains("lockedChoices") && entity["lockedChoices"].is_array() ? &entity["lockedChoices"] : nullptr) {
            OrderedJson stillLocked = OrderedJson::array();
            for (auto& record : *locked) {
                if (open(entity, record["definition"])) {
                    record["resolved"] = false;
                    record["selections"] = OrderedJson::array();
                    if (!entity.contains("choices") || !entity["choices"].is_array()) entity["choices"] = OrderedJson::array();
                    entity["choices"].push_back(record);
                    moved = true;
                } else {
                    stillLocked.push_back(record);
                }
            }
            if (moved) {
                if (stillLocked.empty()) entity.erase("lockedChoices");
                else entity["lockedChoices"] = stillLocked;
            }
        }

        // close what the answers no longer allow
        if (entity.contains("choices") && entity["choices"].is_array()) {
            OrderedJson keep = OrderedJson::array();
            std::vector<OrderedJson> closing;
            result.stuck.clear();
            for (const auto& record : entity["choices"]) {
                const bool shut = record.is_object() && record.contains("definition") && chained(record["definition"]) && !open(entity, record["definition"]);
                if (!shut) {
                    keep.push_back(record);
                    continue;
                }
                const bool taken = flagMember(record, "resolved", false);
                const bool pool = textMember(record["definition"], "kind") == "feature_pool";
                if (taken && !pool) {
                    result.stuck.push_back(textMember(record["definition"], "prompt").empty() ? textMember(record["definition"], "id")
                                                                                              : textMember(record["definition"], "prompt"));
                    keep.push_back(record);
                    continue;
                }
                closing.push_back(record);
            }
            if (!closing.empty()) {
                entity["choices"] = keep;
                for (auto& record : closing) {
                    for (const auto& id : featuresGivenBy(record)) removeFeature(entity, id);
                    record["resolved"] = false;
                    record["selections"] = OrderedJson::array();
                    if (!entity.contains("lockedChoices") || !entity["lockedChoices"].is_array()) entity["lockedChoices"] = OrderedJson::array();
                    entity["lockedChoices"].push_back(record);
                }
                moved = true;
            }
        }
        if (!moved) break;
    }
    return result;
}

} // namespace grimoire
