#include "core/ruleset/dnd5e/rules/CustomFeatures.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/Dnd5eFacts.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Rest.h"

#include <algorithm>
#include <set>

namespace grimoire {

namespace {

// a hand-added feature itself (its id is its own source id), not one its trait brought along
bool isCustom(const OrderedJson& feature) {
    return feature.contains("source") && feature["source"].is_object() && textMember(feature["source"], "kind") == "custom" &&
           textMember(feature["source"], "refId") == textMember(feature, "id");
}

} // namespace

namespace {

struct Prepared {
    BuiltTrait built;
    std::string id;
};

// the feature a draft makes, with its id picked against the features already on the character; nullopt for a draft with no name
std::optional<Prepared> prepare(const OrderedJson& entity, const OrderedJson& draftTrait, const std::string& addedBy, int64_t addedAt) {
    auto trimmed = [](std::string text) {
        const char* space = " \t\r\n";
        const auto first = text.find_first_not_of(space);
        if (first == std::string::npos) return std::string();
        return text.substr(first, text.find_last_not_of(space) - first + 1);
    };
    OrderedJson draft = draftTrait;
    const std::string name = trimmed(textMember(draft, "name"));
    if (toId(name).empty()) return std::nullopt;
    draft["name"] = name;
    const bool noDescription =
        trimmed(draft.contains("description") && draft["description"].is_string() ? draft["description"].get<std::string>() : std::string()).empty();

    // the builder picks the id (custom_<name>, then _2, _3 ... against the features already there): the ids of the pool and of the features
    // the trait brings along are made from it, so two features with the same name never share them
    TraitBuildContext context;
    if (entity.contains("features") && entity["features"].is_array())
        for (const auto& f : entity["features"]) context.usedIds.insert(textMember(f, "id"));
    Prepared out{buildTraitFeature(draft, TraitBuildOptions{"custom", "custom", "", std::nullopt}, context), {}};
    if (noDescription) out.built.feature["description"] = "";   // the builder fills an empty description with the name, which the sheet would then show twice
    out.id = textMember(out.built.feature, "id");
    out.built.feature["addedBy"] = addedBy;
    out.built.feature["addedAt"] = addedAt;
    return out;
}

}   // namespace

std::string addCustomFeature(CharacterDocument& character, const OrderedJson& draftTrait, const std::string& addedBy, int64_t addedAt, const ItemCatalog* items,
                             const std::vector<ModeEdits>& modes) {
    OrderedJson& entity = character.entity();
    std::optional<Prepared> prepared = prepare(entity, draftTrait, addedBy, addedAt);
    if (!prepared) return {};
    BuiltTrait& built = prepared->built;
    const std::string id = prepared->id;
    const OrderedJson owner = {{"kind", "custom"}, {"refId", id}};
    built.feature["source"] = owner;
    if (!modes.empty()) built.feature["modes"] = modesJson(modes);

    const GrantSource source{"custom", id, ""};
    const int level = std::max(1, intMember(entity.value("identity", OrderedJson::object()), "level", 1));
    applyGrant(entity, {{"kind", "feature"}, {"value", built.feature}}, level, "", &source, items);
    if (built.resource.is_object()) applyGrant(entity, {{"kind", "resource"}, {"value", built.resource}}, level, "", &source, items);
    if (built.extraFeatures.is_array()) {
        for (OrderedJson f : built.extraFeatures) {
            f["source"] = owner;
            applyGrant(entity, {{"kind", "feature"}, {"value", f}}, level, "", &source, items);
        }
    }
    if (built.extraResources.is_array()) {
        for (const auto& r : built.extraResources) applyGrant(entity, {{"kind", "resource"}, {"value", r}}, level, "", &source, items);
    }
    reconcileEntity(character, items);   // pools that scale (proficiency, level, an ability) and granted spells, as every other grant path does
    return id;
}

std::string addRuling(CharacterDocument& character, const OrderedJson& draftTrait, const RulingDuration& duration, int64_t at, const ItemCatalog* items) {
    if (duration.unit == "permanent") return addCustomFeature(character, draftTrait, "dm", at, items);
    if (duration.unit != "until_rest" && !(duration.unit == "rounds" && duration.remaining >= 1)) return {};
    OrderedJson& entity = character.entity();
    std::optional<Prepared> prepared = prepare(entity, draftTrait, "dm", at);
    if (!prepared) return {};
    BuiltTrait& built = prepared->built;
    const std::string id = prepared->id;
    // the condition puts its features on with its own source, so they end with it and are not listed as hand-added
    OrderedJson features = OrderedJson::array();
    features.push_back(built.feature);
    if (built.extraFeatures.is_array())
        for (const auto& f : built.extraFeatures) features.push_back(f);
    const GrantSource source{"custom", id, ""};
    const int level = std::max(1, intMember(entity.value("identity", OrderedJson::object()), "level", 1));
    if (built.resource.is_object()) applyGrant(entity, {{"kind", "resource"}, {"value", built.resource}}, level, "", &source, items);
    if (built.extraResources.is_array()) {
        for (const auto& r : built.extraResources) applyGrant(entity, {{"kind", "resource"}, {"value", r}}, level, "", &source, items);
    }
    const OrderedJson span =
        duration.unit == "rounds" ? OrderedJson{{"unit", "rounds"}, {"remaining", duration.remaining}} : OrderedJson{{"unit", "until_rest"}, {"remaining", 0}};
    applyConditionTo(entity, id, "manual", features, span);
    reconcileEntity(character, items);
    return id;
}

std::vector<std::pair<std::string, std::string>> languagesToAdd(const CharacterDocument& character, const ItemCatalog* items) {
    const NativeDerived native = recomputeDerived(character, items);
    std::set<std::string> spoken;
    for (const auto& l : native.languages)
        if (l.is_string()) spoken.insert(l.get<std::string>());
    const dnd5e::Vocabulary vocabulary = items ? dnd5e::dnd5eVocabulary(*items) : dnd5e::bookVocabulary();
    const auto& open = vocabulary.selectableLanguageGroups;
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& entry : vocabulary.languages) {
        if (std::find(open.begin(), open.end(), entry.group) == open.end() || spoken.count(entry.id)) continue;
        out.emplace_back(entry.id, entry.name);
    }
    return out;
}

std::string addExtraLanguage(CharacterDocument& character, const std::string& languageId, int64_t addedAt, const ItemCatalog* items) {
    std::string name;
    for (const auto& [id, label] : languagesToAdd(character, items))
        if (id == languageId) name = label;
    if (name.empty()) return {};
    OrderedJson draft = newDraftTrait("Extra language: " + name, "t1");
    draft["description"] = "You speak, read and write " + name + ".";
    const std::string id = addCustomFeature(character, draft, "player", addedAt, items);
    if (id.empty()) return {};
    OrderedJson& entity = character.entity();
    const GrantSource source{"custom", id, ""};
    const int level = std::max(1, intMember(entity.value("identity", OrderedJson::object()), "level", 1));
    applyGrant(entity, {{"kind", "proficiency"}, {"value", {{"languages", OrderedJson::array({languageId})}}}}, level, "", &source, items);
    reconcileEntity(character, items);
    return id;
}

bool removeCustomFeature(CharacterDocument& character, const std::string& id, const ItemCatalog* items) {
    OrderedJson& entity = character.entity();
    bool found = false;
    for (const auto& f : customFeaturesOf(entity)) found = found || textMember(f, "id") == id;
    if (!found) return false;
    removeFeaturesFromSource(entity, "custom", id);
    reconcileEntity(character, items);
    return true;
}

std::vector<OrderedJson> customFeaturesOf(const OrderedJson& entity) {
    std::vector<OrderedJson> out;
    if (entity.contains("features") && entity["features"].is_array())
        for (const auto& f : entity["features"])
            if (isCustom(f)) out.push_back(f);
    return out;
}

}   // namespace grimoire
