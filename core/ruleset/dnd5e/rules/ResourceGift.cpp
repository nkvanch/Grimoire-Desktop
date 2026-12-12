#include "core/ruleset/dnd5e/rules/ResourceGift.h"
#include "core/io/JsonMembers.h"

#include <algorithm>

namespace grimoire {

namespace {

OrderedJson* poolOf(OrderedJson& entity, const std::string& resourceId) {
    if (!entity.contains("resources") || !entity["resources"].is_object()) return nullptr;
    OrderedJson& resources = entity["resources"];
    if (!resources.contains("custom") || !resources["custom"].is_array()) return nullptr;
    for (auto& r : resources["custom"]) {
        if (textMember(r, "id") == resourceId) return &r;
    }
    return nullptr;
}

OrderedJson* giftOf(OrderedJson& entity, const std::string& giftId) {
    const auto it = entity.find("receivedGifts");
    if (it == entity.end() || !it->is_array()) return nullptr;
    for (auto& g : *it) {
        if (textMember(g, "id") == giftId) return &g;
    }
    return nullptr;
}

std::string nameOf(const CharacterDocument& doc) {
    const std::string name = doc.name();
    return name.empty() ? doc.id() : name;
}

} // namespace

bool removeGift(OrderedJson& entity, const std::string& giftId) {
    if (!giftOf(entity, giftId)) return false;
    OrderedJson kept = OrderedJson::array();
    for (const auto& g : entity["receivedGifts"]) {
        if (textMember(g, "id") != giftId) kept.push_back(g);
    }
    if (kept.empty()) entity.erase("receivedGifts");
    else entity["receivedGifts"] = kept;
    return true;
}

GiftResult giveResource(CharacterDocument& giver, CharacterDocument& receiver, const std::string& resourceId, int amount) {
    GiftResult result;
    if (giver.id() == receiver.id()) {
        result.reason = "A character cannot give to themselves.";
        return result;
    }
    OrderedJson* pool = poolOf(giver.entity(), resourceId);
    if (!pool) {
        result.reason = "There is no such resource to give.";
        return result;
    }
    const std::string poolName = textMember(*pool, "name").empty() ? resourceId : textMember(*pool, "name");
    if (!pool->contains("giftable") || !(*pool)["giftable"].is_object()) {
        result.reason = poolName + " cannot be given to another character.";
        return result;
    }
    if (amount < 1) {
        result.reason = "Give at least one.";
        return result;
    }
    const int left = intMember(*pool, "current");
    if (amount > left) {
        result.reason = "Only " + std::to_string(left) + " of " + poolName + " left.";
        return result;
    }

    const OrderedJson& giftable = (*pool)["giftable"];
    const std::string endsOn = textMember(giftable, "endsOn");
    OrderedJson& entity = receiver.entity();
    int n = 0;
    if (entity.contains("receivedGifts") && entity["receivedGifts"].is_array()) {
        for (const auto& g : entity["receivedGifts"]) {
            const std::string id = textMember(g, "id");
            if (id.rfind("gift_", 0) == 0 && id.size() > 5 && id.find_first_not_of("0123456789", 5) == std::string::npos && id.size() < 12) {
                n = std::max(n, std::stoi(id.substr(5)));
            }
        }
    } else {
        entity["receivedGifts"] = OrderedJson::array();
    }
    OrderedJson gift = OrderedJson::object();
    gift["id"] = "gift_" + std::to_string(n + 1);
    gift["label"] = textMember(giftable, "label").empty() ? poolName : textMember(giftable, "label");
    gift["fromId"] = giver.id();
    gift["fromName"] = nameOf(giver);
    gift["resourceId"] = resourceId;
    gift["uses"] = amount;
    gift["endsOn"] = endsOn == "short_rest" || endsOn == "manual" ? endsOn : std::string("long_rest");
    entity["receivedGifts"].push_back(gift);
    (*pool)["current"] = left - amount;
    result.ok = true;
    return result;
}

OrderedJson receivedGiftsOf(const OrderedJson& entity) {
    OrderedJson out = OrderedJson::array();
    const auto it = entity.find("receivedGifts");
    if (it == entity.end() || !it->is_array()) return out;
    for (const auto& g : *it) {
        if (!g.is_object()) continue;
        const std::string endsOn = textMember(g, "endsOn");
        OrderedJson row = OrderedJson::object();
        row["id"] = textMember(g, "id");
        row["label"] = textMember(g, "label");
        row["fromId"] = textMember(g, "fromId");
        row["fromName"] = textMember(g, "fromName");
        row["uses"] = intMember(g, "uses");
        row["endsText"] = endsOn == "short_rest" ? "until a short rest" : endsOn == "manual" ? "until it is used" : "until a long rest";
        out.push_back(row);
    }
    return out;
}

bool useGift(CharacterDocument& receiver, const std::string& giftId) {
    OrderedJson& entity = receiver.entity();
    OrderedJson* gift = giftOf(entity, giftId);
    if (!gift) return false;
    const int uses = intMember(*gift, "uses") - 1;
    if (uses <= 0) removeGift(entity, giftId);
    else (*gift)["uses"] = uses;
    return true;
}

GiftResult returnGift(CharacterDocument& receiver, CharacterDocument& giver, const std::string& giftId) {
    GiftResult result;
    OrderedJson* gift = giftOf(receiver.entity(), giftId);
    if (!gift) {
        result.reason = "There is no such gift.";
        return result;
    }
    if (textMember(*gift, "fromId") != giver.id()) {
        result.reason = "That gift came from someone else.";
        return result;
    }
    OrderedJson* pool = poolOf(giver.entity(), textMember(*gift, "resourceId"));
    if (!pool) {
        result.reason = textMember(*gift, "fromName") + " no longer has that resource.";
        return result;
    }
    const int back = std::min(intMember(*pool, "maximum"), intMember(*pool, "current") + intMember(*gift, "uses"));
    (*pool)["current"] = std::max(intMember(*pool, "current"), back);
    removeGift(receiver.entity(), giftId);
    result.ok = true;
    return result;
}

void endGiftsAtRest(OrderedJson& entity, bool longRest) {
    const auto it = entity.find("receivedGifts");
    if (it == entity.end() || !it->is_array()) return;
    OrderedJson kept = OrderedJson::array();
    for (const auto& g : *it) {
        const std::string endsOn = textMember(g, "endsOn");
        const bool ends = endsOn == "short_rest" || (longRest && endsOn != "manual");
        if (!ends) kept.push_back(g);
    }
    if (kept.size() == it->size()) return;
    if (kept.empty()) entity.erase("receivedGifts");
    else entity["receivedGifts"] = kept;
}

} // namespace grimoire
