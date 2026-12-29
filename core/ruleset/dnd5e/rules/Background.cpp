#include "core/ruleset/dnd5e/rules/Background.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/OriginPicks.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/rules/ToolsAndLanguages.h"

#include <algorithm>
#include <set>

namespace grimoire {

namespace {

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

const std::string kPrefix = "background_choice_";
const std::string kToolInstead = kPrefix + "tool_instead_";

std::string definitionId(const OrderedJson& choice) { return isObjectAt(choice, "definition") ? textMember(choice["definition"], "id") : std::string(); }
bool startsWith(const std::string& text, const std::string& start) { return text.rfind(start, 0) == 0; }
bool contains(const std::vector<std::string>& list, const std::string& value) { return std::find(list.begin(), list.end(), value) != list.end(); }

// the list without the records `drop` names
template <typename Drop> void removeFrom(OrderedJson& owner, const char* key, Drop drop) {
    if (!isArray(owner, key)) return;
    OrderedJson kept = OrderedJson::array();
    for (const auto& record : owner[key]) {
        if (!drop(record)) kept.push_back(record);
    }
    owner[key] = std::move(kept);
}

bool isOfBackground(const OrderedJson& feature) { return isObjectAt(feature, "source") && textMember(feature["source"], "kind") == "background"; }

std::vector<std::string> toolsIn(const OrderedJson& feature, const dnd5e::Vocabulary& vocabulary) {
    std::vector<std::string> out;
    for (const auto& effect : arrayOrEmpty(feature, "effects")) {
        for (const auto& tool : toolsOf(effect, vocabulary)) out.push_back(tool);
    }
    return out;
}

// the tools the character has from their background's features, or from every other feature
std::vector<std::string> toolsHeld(const OrderedJson& entity, bool fromBackground, const dnd5e::Vocabulary& vocabulary) {
    std::vector<std::string> out;
    for (const auto& feature : arrayOrEmpty(entity, "features")) {
        if (isOfBackground(feature) != fromBackground) continue;
        for (const auto& tool : toolsIn(feature, vocabulary)) out.push_back(tool);
    }
    return out;
}

void grantLanguages(OrderedJson& entity, const std::vector<std::string>& ids, const GrantSource& source, const ItemCatalog& catalog) {
    if (ids.empty()) return;
    applyGrant(entity, OrderedJson{{"kind", "proficiency"}, {"value", OrderedJson{{"languages", ids}}}}, 0, "", &source, &catalog);
}

// every skill a feature grants via a grant_proficiency "add" effect targeting "skill:<id>"
void collectGrantedSkills(const OrderedJson& feature, std::set<std::string>& out) {
    for (const auto& effect : arrayOrEmpty(feature, "effects")) {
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
    for (const auto& r : arrayOrEmpty(*feat, "resources")) {
        applyGrant(entity, OrderedJson{{"kind", "resource"}, {"value", r}}, 0, "", &source, &catalog);
    }
    for (const auto& choice : arrayOrEmpty(*feat, "pendingChoices")) {
        OrderedJson copy = choice;
        copy["id"] = "background_choice_origin_" + featId + "_" + textMember(choice, "id");
        queue(entity, copy, 0, &source);
    }
}

} // namespace

void applyBackgroundGrants(OrderedJson& entity, const OrderedJson& background, const OrderedJson* originFeat, const std::vector<std::string>& flexAsiPicks,
                           std::optional<int> maxAbilityScore, const ItemCatalog& catalog) {
    const std::string bgId = textMember(background, "id");
    const GrantSource backgroundSource{"background", bgId, ""};
    for (const auto& choice : arrayOrEmpty(background, "pendingChoices")) {
        const std::string id = textMember(choice, "id");
        const auto answeredBefore = [&](const OrderedJson& c) { return flagMember(c, "resolved", false) && definitionId(c) == id; };
        const OrderedJson& asked = arrayOrEmpty(entity, "choices");
        // the kit was handed out when they had this background before
        if (textMember(choice, "kind") == "equipment" && std::any_of(asked.begin(), asked.end(), answeredBefore)) continue;
        removeFrom(entity, "choices", answeredBefore);
        queue(entity, choice, 0, &backgroundSource);
    }
    for (const auto& feature : arrayOrEmpty(background, "features")) {
        applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", active(feature)}}, 0, "", nullptr, &catalog);
    }
    grantLanguages(entity, spokenLanguageIds(backgroundLanguages(background), vocabularyFor(&catalog)), backgroundSource, catalog);
    applyOriginFeat(entity, background, originFeat, catalog);
    offerToolsInstead(entity, catalog);
    if (const auto asked = flexibleBonusOf(background); asked && isWholeAnswer(*asked, flexAsiPicks)) {
        applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", flexibleBonusFeature(entity, "background", bgId, *asked, flexAsiPicks, maxAbilityScore)}},
                   0, "", nullptr, &catalog);
    }
    for (const auto& feature : arrayOrEmpty(background, "features")) {
        std::set<std::string> skills;
        collectGrantedSkills(feature, skills);
        for (const auto& skill : skills) {
            if (entity["skills"]["skills"].contains(skill)) entity["skills"]["skills"][skill]["trained"] = true;
        }
    }
}

void offerToolsInstead(OrderedJson& entity, const ItemCatalog& catalog) {
    const dnd5e::Vocabulary vocabulary = vocabularyFor(&catalog);
    std::vector<std::string> elsewhere = toolsHeld(entity, false, vocabulary);
    for (const auto& e : arrayOrEmpty(entity, "entitlements")) {
        if (textMember(e, "kind") == "tool_proficiency" && textMember(e, "sourceKind") != "manual")
            elsewhere.push_back(toolKey(textMember(e, "key"), vocabulary));
    }
    std::vector<std::string> twice;
    if (!dnd5e::editionRule(textMember(entity, "rulesetId"), "noOtherToolForOneHadTwice")) {
        for (const auto& tool : toolsHeld(entity, true, vocabulary)) {
            if (contains(elsewhere, tool)) twice.push_back(tool);
        }
    }
    std::vector<std::string> asked, over;   // the tools asked about, and the ids of the questions that are no longer due
    for (const auto& choice : arrayOrEmpty(entity, "choices")) {
        const std::string id = definitionId(choice);
        if (!startsWith(id, kToolInstead)) continue;
        const std::string tool = id.substr(kToolInstead.size());
        if (contains(twice, tool)) asked.push_back(tool);
        else over.push_back(textMember(choice, "id"));
    }
    if (!over.empty()) {
        removeFrom(entity, "entitlements", [&](const OrderedJson& e) { return contains(over, textMember(e, "choiceId")); });
        removeFrom(entity, "choices", [&](const OrderedJson& c) { return contains(over, textMember(c, "id")); });
    }
    const GrantSource source{"background", isObjectAt(entity, "identity") ? textMember(entity["identity"], "backgroundId") : std::string(), ""};
    for (const auto& tool : twice) {
        if (contains(asked, tool)) continue;
        queue(entity,
              OrderedJson{{"id", kToolInstead + tool},
                          {"kind", "tool"},
                          {"count", 1},
                          {"pool", "all"},
                          {"grants", OrderedJson::array()},
                          {"required", true},
                          {"resolved", false},
                          {"prompt", "Your background gives " + toolName(tool, vocabulary) + ", which you already have. Choose another tool instead."}},
              0, &source);
    }
}

namespace {

// what a background gives now and the character does not have, never having been asked
struct Misses {
    std::vector<OrderedJson> features, picks;
    std::vector<std::string> tools, languages;   // ids
};

Misses missesOf(const OrderedJson& entity, const OrderedJson& background, const dnd5e::Vocabulary& vocabulary) {
    Misses out;
    const OrderedJson& choices = arrayOrEmpty(entity, "choices");
    const auto wasAsked = [&](const std::string& id) {
        return std::any_of(choices.begin(), choices.end(), [&](const OrderedJson& c) { return definitionId(c) == id; });
    };
    if (wasAsked(kPrefix + "declined_" + textMember(background, "id"))) return out;

    const std::vector<std::string> has = toolsHeld(entity, true, vocabulary);
    std::vector<std::string> byHand;
    for (const auto& e : arrayOrEmpty(entity, "entitlements")) {
        if (textMember(e, "kind") == "tool_proficiency" && textMember(e, "sourceKind") == "manual") byHand.push_back(toolKey(textMember(e, "key"), vocabulary));
    }
    for (const auto& feature : arrayOrEmpty(background, "features")) {
        const std::vector<std::string> tools = toolsIn(feature, vocabulary);
        if (!std::any_of(tools.begin(), tools.end(), [&](const std::string& t) { return !contains(has, t) && !contains(byHand, t); })) continue;
        out.features.push_back(feature);
        for (const auto& tool : tools) {
            if (!contains(has, tool)) out.tools.push_back(tool);
        }
    }
    for (const auto& pick : arrayOrEmpty(background, "pendingChoices")) {
        const std::string kind = textMember(pick, "kind");
        if ((kind == "tool" || kind == "language") && !wasAsked(textMember(pick, "id"))) out.picks.push_back(pick);
    }
    const OrderedJson& spoken = arrayOrEmpty(objectOrEmpty(entity, "proficiencies"), "languages");
    for (const auto& id : spokenLanguageIds(backgroundLanguages(background), vocabulary)) {
        if (std::find(spoken.begin(), spoken.end(), OrderedJson(id)) == spoken.end()) out.languages.push_back(id);
    }
    return out;
}

const OrderedJson* ownBackground(const OrderedJson& entity, const ItemCatalog& catalog) {
    return isObjectAt(entity, "identity") ? catalog.findRecord("background", textMember(entity["identity"], "backgroundId")) : nullptr;
}

}   // namespace

std::vector<std::string> backgroundMisses(const OrderedJson& entity, const ItemCatalog& catalog) {
    std::vector<std::string> lines;
    const OrderedJson* background = ownBackground(entity, catalog);
    if (!background) return lines;
    const dnd5e::Vocabulary vocabulary = vocabularyFor(&catalog);
    const Misses misses = missesOf(entity, *background, vocabulary);
    for (const auto& tool : misses.tools) lines.push_back(toolName(tool, vocabulary));
    for (const auto& id : misses.languages) lines.push_back(languageName(id, vocabulary));
    for (const auto& pick : misses.picks) lines.push_back(textMember(pick, "prompt"));
    return lines;
}

bool giveBackgroundMisses(CharacterDocument& character, const ItemCatalog& catalog) {
    OrderedJson& entity = character.entity();
    const OrderedJson* background = ownBackground(entity, catalog);
    if (!background) return false;
    const Misses misses = missesOf(entity, *background, vocabularyFor(&catalog));
    if (misses.features.empty() && misses.picks.empty() && misses.languages.empty()) return false;
    const GrantSource source{"background", textMember(*background, "id"), ""};
    removeFrom(entity, "features", [&](const OrderedJson& f) {
        return std::any_of(misses.features.begin(), misses.features.end(), [&](const OrderedJson& n) { return textMember(n, "id") == textMember(f, "id"); });
    });
    for (const auto& feature : misses.features) applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", active(feature)}}, 0, "", nullptr, &catalog);
    for (const auto& pick : misses.picks) queue(entity, pick, 0, &source);
    grantLanguages(entity, misses.languages, source, catalog);
    offerToolsInstead(entity, catalog);
    reconcileEntity(character, &catalog);
    return true;
}

bool declineBackgroundMisses(CharacterDocument& character, const ItemCatalog& catalog) {
    OrderedJson& entity = character.entity();
    const OrderedJson* background = ownBackground(entity, catalog);
    if (!background || backgroundMisses(entity, catalog).empty()) return false;
    const std::string bgId = textMember(*background, "id");
    const GrantSource source{"background", bgId, ""};
    queue(entity,
          OrderedJson{{"id", kPrefix + "declined_" + bgId},
                      {"kind", "custom"},
                      {"count", 0},
                      {"pool", OrderedJson::array()},
                      {"grants", OrderedJson::array()},
                      {"required", false},
                      {"resolved", true},
                      {"prompt", "What " + textMember(*background, "name") + " also gives"}},
          0, &source);
    entity["choices"].back()["resolved"] = true;
    return true;
}

std::vector<std::string> backgroundSkillRetrainSuggestions(const OrderedJson& entity) {
    std::set<std::string> fromBackground, fromElsewhere;
    for (const auto& f : arrayOrEmpty(entity, "features")) {
        if (f.contains("isActive") && f["isActive"].is_boolean() && !f["isActive"].get<bool>()) continue;
        const bool isBackground = isObjectAt(f, "source") && textMember(f["source"], "kind") == "background";
        std::set<std::string>& bucket = isBackground ? fromBackground : fromElsewhere;
        collectGrantedSkills(f, bucket);
    }
    // a skill_proficiency/skill_expertise entitlement not sourced to the background also keeps a skill trained
    // independent of any feature -- a class skill pick (core/ruleset/dnd5e/rules/Choices.cpp's resolveChoice "skill" branch grants
    // exactly this entitlement kind, not a bare flag) or a previously-kept retrain override (see swapBackground below)
    for (const auto& e : arrayOrEmpty(entity, "entitlements")) {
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
            for (const auto& e : arrayOrEmpty(entity, "entitlements")) {
                if (textMember(e, "kind") == "skill_proficiency" && textMember(e, "key") == skill) {
                    alreadyGranted = true;
                    break;
                }
            }
            if (!alreadyGranted) entity["entitlements"].push_back(OrderedJson{{"kind", "skill_proficiency"}, {"key", skill}, {"sourceKind", "manual"}});
            if (entity["skills"]["skills"].contains(skill)) entity["skills"]["skills"][skill]["trained"] = true;
        }
    }

    // the picks still waiting go with the old background; the answered ones stay as history, what they gave is taken back
    removeFrom(entity, "choices", [](const OrderedJson& c) { return !flagMember(c, "resolved", false) && startsWith(definitionId(c), kPrefix); });
    if (!oldBackgroundId.empty()) removeFeaturesFromSource(entity, "background", oldBackgroundId);
    entity["identity"]["backgroundId"] = newBackgroundId;
    applyBackgroundGrants(entity, *newBackground, originFeat, flexAsiPicks, maxAbilityScore, catalog);
    reconcileEntity(character, &catalog);

    result.done = true;
    return result;
}

} // namespace grimoire
