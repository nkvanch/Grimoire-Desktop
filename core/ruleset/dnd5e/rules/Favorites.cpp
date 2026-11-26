#include "core/ruleset/dnd5e/rules/Favorites.h"
#include "core/io/JsonMembers.h"

#include <algorithm>

namespace grimoire {

namespace {

// the features an older save may carry a favoriteTag on: the character's own and those of what it wears
template <typename Entity, typename Visit>   // Entity: OrderedJson, const or not
void eachFeature(Entity& entity, Visit visit) {
    if (entity.contains("features") && entity["features"].is_array())
        for (auto& f : entity["features"]) visit(f);
    if (entity.contains("inventory") && entity["inventory"].is_object() && entity["inventory"].contains("equipped") &&
        entity["inventory"]["equipped"].is_array()) {
        for (auto& inst : entity["inventory"]["equipped"]) {
            if (inst.contains("features") && inst["features"].is_array())
                for (auto& f : inst["features"]) visit(f);
        }
    }
}

bool listed(const OrderedJson& entity, const std::string& id) {
    if (!entity.contains("favoriteActionIds") || !entity["favoriteActionIds"].is_array()) return false;
    const OrderedJson& ids = entity["favoriteActionIds"];
    return std::any_of(ids.begin(), ids.end(), [&](const OrderedJson& v) { return v.is_string() && v.get<std::string>() == id; });
}

} // namespace

std::string favoriteIdentity(const OrderedJson& card) {
    const std::string featureId = textMember(card, "featureId");
    const std::string sourceId = textMember(card, "sourceId");
    return textMember(card, "sourceKind") == "item" && !sourceId.empty() ? "item:" + sourceId + ":" + featureId : featureId;
}

bool isFavoriteCard(const OrderedJson& entity, const OrderedJson& card) {
    const std::string featureId = textMember(card, "featureId");
    const std::string identity = favoriteIdentity(card);
    if (listed(entity, identity) || (identity != featureId && listed(entity, featureId))) return true;
    bool tagged = false;
    eachFeature(entity, [&](const OrderedJson& f) { tagged = tagged || (textMember(f, "id") == featureId && truthyMember(f, "favoriteTag")); });
    return tagged;
}

bool toggleFavoriteCard(OrderedJson& entity, const OrderedJson& card) {
    const std::string featureId = textMember(card, "featureId");
    const std::string identity = favoriteIdentity(card);
    if (!entity.contains("favoriteActionIds") || !entity["favoriteActionIds"].is_array()) entity["favoriteActionIds"] = OrderedJson::array();
    OrderedJson& ids = entity["favoriteActionIds"];
    if (isFavoriteCard(entity, card)) {
        OrderedJson kept = OrderedJson::array();
        for (const auto& v : ids)
            if (!(v.is_string() && (v.get<std::string>() == identity || v.get<std::string>() == featureId))) kept.push_back(v);
        ids = std::move(kept);
        eachFeature(entity, [&](OrderedJson& f) {
            if (textMember(f, "id") == featureId && f.contains("favoriteTag")) f["favoriteTag"] = false;
        });
        return false;
    }
    ids.push_back(identity);
    return true;
}

} // namespace grimoire
