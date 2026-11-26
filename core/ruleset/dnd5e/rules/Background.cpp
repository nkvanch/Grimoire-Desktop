#include "core/ruleset/dnd5e/rules/Background.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Rest.h"

#include <algorithm>
#include <set>

namespace grimoire {

namespace {

const OrderedJson& arrayOf(const OrderedJson& o, const char* key) {
    static const OrderedJson empty = OrderedJson::array();
    if (!o.is_object()) return empty;
    const auto it = o.find(key);
    return it != o.end() && it->is_array() ? *it : empty;
}

bool isObjectAt(const OrderedJson& o, const char* key) {
    if (!o.is_object()) return false;
    const auto it = o.find(key);
    return it != o.end() && it->is_object();
}

bool isArray(const OrderedJson& o, const char* key) {
    if (!o.is_object()) return false;
    const auto it = o.find(key);
    return it != o.end() && it->is_array();
}

OrderedJson active(const OrderedJson& feature) {
    OrderedJson copy = feature;
    copy["isActive"] = true;
    return copy;
}

void queue(OrderedJson& entity, const OrderedJson& choice, int atLevel, const GrantSource* source) { queueChoice(entity, choice, atLevel, "", source); }

// every skill a feature grants via a grant_proficiency "add" effect targeting "skill:<id>"
void collectGrantedSkills(const OrderedJson& feature, std::set<std::string>& out) {
    for (const auto& effect : arrayOf(feature, "effects")) {
        if (textMember(effect, "type") != "grant_proficiency" || textMember(effect, "operation") != "add") continue;
        const std::string target = textMember(effect, "target");
        if (target.rfind("skill:", 0) != 0) continue;
        out.insert(target.substr(6));
    }
}

// engine/originFeat.ts applyBackgroundOriginFeat: the feat's feature, pools and picks, all sourced to the background
void applyOriginFeat(OrderedJson& entity, const OrderedJson& background, const OrderedJson* feat, const ItemCatalog& catalog) {
    if (!feat) return;
    const std::string bgId = textMember(background, "id");
    const std::string featId = textMember(*feat, "id");
    OrderedJson feature = isObjectAt(*feat, "feature") ? (*feat)["feature"] : OrderedJson::object();
    feature["id"] = bgId + "_origin_" + featId;
    feature["name"] = textMember(*feat, "name") + " (Origin Feat)";
    feature["source"] = OrderedJson{{"kind", "background"}, {"refId", bgId}};
    feature["level"] = nullptr;
    applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", active(feature)}}, 0, "", nullptr, &catalog);

    const GrantSource source{"background", bgId, ""};
    for (const auto& r : arrayOf(*feat, "resources")) {
        applyGrant(entity, OrderedJson{{"kind", "resource"}, {"value", r}}, 0, "", &source, &catalog);
    }
    for (const auto& choice : arrayOf(*feat, "pendingChoices")) {
        OrderedJson copy = choice;
        copy["id"] = "background_choice_origin_" + featId + "_" + textMember(choice, "id");
        queue(entity, copy, 0, &source);
    }
}

// the only flexibleAsi mode real bundled content exercises: 2 picks -> +2/+1, 3 picks -> +1 each
void applyFlexibleAsi(OrderedJson& entity, const OrderedJson& background, const std::vector<std::string>& picks, std::optional<int> maxAbilityScore,
                      const ItemCatalog& catalog) {
    if (!isObjectAt(background, "flexibleAsi") || picks.empty()) return;
    const OrderedJson& flex = background["flexibleAsi"];
    if (!isObjectAt(flex, "mode") || textMember(flex["mode"], "kind") != "two_one_or_three_one") return;
    if (picks.size() != 2 && picks.size() != 3) return;

    OrderedJson effects = OrderedJson::array();
    for (size_t i = 0; i < picks.size(); ++i) {
        const std::string& ability = picks[i];
        if (!entity["stats"].contains(ability)) continue;
        const int want = picks.size() == 2 ? (i == 0 ? 2 : 1) : 1;
        const int current = intMember(entity["stats"], ability.c_str(), 10);
        const int headroom = maxAbilityScore ? std::max(0, *maxAbilityScore - current) : want;
        const int amount = std::min(want, headroom);
        if (amount > 0)
            effects.push_back(OrderedJson{{"type", "stat_modifier"}, {"target", ability}, {"operation", "add"}, {"value", amount}, {"condition", nullptr}});
    }
    if (effects.empty()) return;

    OrderedJson feature = OrderedJson::object();
    feature["id"] = textMember(background, "id") + "_flexible_asi";
    feature["name"] = "Background Ability Scores";
    feature["source"] = OrderedJson{{"kind", "background"}, {"refId", textMember(background, "id")}};
    feature["level"] = nullptr;
    feature["passive"] = true;
    feature["effects"] = effects;
    feature["actions"] = OrderedJson::array();
    feature["choices"] = OrderedJson::array();
    applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", active(feature)}}, 0, "", nullptr, &catalog);
}

} // namespace

void applyBackgroundGrants(OrderedJson& entity, const OrderedJson& background, const OrderedJson* originFeat, const std::vector<std::string>& flexAsiPicks,
                           std::optional<int> maxAbilityScore, const ItemCatalog& catalog) {
    const std::string bgId = textMember(background, "id");
    const GrantSource backgroundSource{"background", bgId, ""};
    for (const auto& choice : arrayOf(background, "pendingChoices")) queue(entity, choice, 0, &backgroundSource);
    for (const auto& feature : arrayOf(background, "features")) {
        applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", active(feature)}}, 0, "", nullptr, &catalog);
    }
    applyOriginFeat(entity, background, originFeat, catalog);
    applyFlexibleAsi(entity, background, flexAsiPicks, maxAbilityScore, catalog);
    for (const auto& feature : arrayOf(background, "features")) {
        std::set<std::string> skills;
        collectGrantedSkills(feature, skills);
        for (const auto& skill : skills) {
            if (entity["skills"]["skills"].contains(skill)) entity["skills"]["skills"][skill]["trained"] = true;
        }
    }
}

std::vector<std::string> backgroundSkillRetrainSuggestions(const OrderedJson& entity) {
    std::set<std::string> fromBackground, fromElsewhere;
    for (const auto& f : arrayOf(entity, "features")) {
        if (f.contains("isActive") && f["isActive"].is_boolean() && !f["isActive"].get<bool>()) continue;
        const bool isBackground = isObjectAt(f, "source") && textMember(f["source"], "kind") == "background";
        std::set<std::string>& bucket = isBackground ? fromBackground : fromElsewhere;
        collectGrantedSkills(f, bucket);
    }
    // a skill_proficiency/skill_expertise entitlement not sourced to the background also keeps a skill trained
    // independent of any feature -- a class skill pick (core/ruleset/dnd5e/rules/Choices.cpp's resolveChoice "skill" branch grants
    // exactly this entitlement kind, not a bare flag) or a previously-kept retrain override (see swapBackground below)
    for (const auto& e : arrayOf(entity, "entitlements")) {
        const std::string kind = textMember(e, "kind");
        if (kind != "skill_proficiency" && kind != "skill_expertise") continue;
        if (textMember(e, "sourceKind") == "background") continue;
        fromElsewhere.insert(textMember(e, "key"));
    }
    std::vector<std::string> suggestions;
    for (const auto& skill : fromBackground) {
        if (!fromElsewhere.count(skill)) suggestions.push_back(skill);
    }
    return suggestions;
}

BackgroundSwapResult swapBackground(CharacterDocument& character, const std::string& newBackgroundId, const std::vector<std::string>& flexAsiPicks,
                                    const std::map<std::string, bool>& skillRetrainOverrides, std::optional<int> maxAbilityScore, const ItemCatalog& catalog) {
    BackgroundSwapResult result;
    const OrderedJson* newBackground = catalog.findRecord("background", newBackgroundId);
    if (!newBackground) {
        result.note = "The background \"" + newBackgroundId + "\" is not in the installed content.";
        return result;
    }
    const std::string originFeatId = textMember(*newBackground, "originFeat");
    const OrderedJson* originFeat = nullptr;
    if (!originFeatId.empty()) {
        originFeat = catalog.findFeat(originFeatId, textMember(character.entity(), "rulesetId"));
        if (!originFeat) {
            result.note = "The Origin feat \"" + originFeatId + "\" is not in the installed content.";
            return result;
        }
    }

    OrderedJson& entity = character.entity();
    const std::string oldBackgroundId = textMember(entity["identity"], "backgroundId");

    // "trained" is computed fresh by recomputeDerived from entitlements + active features' own grant_proficiency
    // effects (EffectPipeline.cpp) -- it is never read back from the stored flag -- so untraining or keeping a
    // skill durably means adding or removing a skill_proficiency entitlement, the same mechanism resolveChoice's
    // own skill pick uses, not just writing the flag (which recompute would silently overwrite either way).
    const std::vector<std::string> suggestions = backgroundSkillRetrainSuggestions(entity);
    std::set<std::string> candidates(suggestions.begin(), suggestions.end());
    for (const auto& [skill, keep] : skillRetrainOverrides) {
        (void)keep;
        candidates.insert(skill);
    }
    for (const auto& skill : candidates) {
        bool untrain = std::find(suggestions.begin(), suggestions.end(), skill) != suggestions.end();
        const auto override_ = skillRetrainOverrides.find(skill);
        if (override_ != skillRetrainOverrides.end()) untrain = !override_->second;
        if (untrain) {
            if (isArray(entity, "entitlements")) {
                OrderedJson kept = OrderedJson::array();
                for (const auto& e : entity["entitlements"]) {
                    const std::string kind = textMember(e, "kind");
                    const bool matches = (kind == "skill_proficiency" || kind == "skill_expertise") && textMember(e, "key") == skill;
                    if (!matches) kept.push_back(e);
                }
                entity["entitlements"] = kept;
            }
            if (entity["skills"]["skills"].contains(skill)) entity["skills"]["skills"][skill]["trained"] = false;
        } else if (override_ != skillRetrainOverrides.end() && override_->second) {
            bool alreadyGranted = false;
            for (const auto& e : arrayOf(entity, "entitlements")) {
                if (textMember(e, "kind") == "skill_proficiency" && textMember(e, "key") == skill) {
                    alreadyGranted = true;
                    break;
                }
            }
            if (!alreadyGranted) entity["entitlements"].push_back(OrderedJson{{"kind", "skill_proficiency"}, {"key", skill}, {"sourceKind", "manual"}});
            if (entity["skills"]["skills"].contains(skill)) entity["skills"]["skills"][skill]["trained"] = true;
        }
    }

    if (!oldBackgroundId.empty()) removeFeaturesFromSource(entity, "background", oldBackgroundId);
    entity["identity"]["backgroundId"] = newBackgroundId;
    applyBackgroundGrants(entity, *newBackground, originFeat, flexAsiPicks, maxAbilityScore, catalog);
    reconcileEntity(character, &catalog);

    result.done = true;
    return result;
}

} // namespace grimoire
