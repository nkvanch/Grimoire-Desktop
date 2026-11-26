#include "core/mechanics/Timed.h"
#include "core/io/JsonMembers.h"

#include <algorithm>
#include <set>

namespace grimoire::mechanics {

namespace {

OrderedJson& listAt(OrderedJson& entity, const std::string& pointer) {
    OrderedJson& node = entity[OrderedJson::json_pointer(pointer)];
    if (!node.is_array()) node = OrderedJson::array();
    return node;
}

// the features that effects granted come off
void dropFeaturesOf(OrderedJson& entity, const TimedLayout& layout, const std::set<std::string>& ids) {
    OrderedJson kept = OrderedJson::array();
    for (const auto& f : listAt(entity, "/" + layout.featuresKey)) {
        const OrderedJson* source = f.is_object() && f.contains("source") ? &f["source"] : nullptr;
        if (source && textMember(*source, "kind") == layout.grantKind && ids.count(textMember(*source, "refId"))) continue;
        kept.push_back(f);
    }
    entity[layout.featuresKey] = kept;
}

} // namespace

bool begin(OrderedJson& entity, const TimedLayout& layout, const OrderedJson& record, const OrderedJson& features) {
    const std::string id = textMember(record, "id");
    if (!layout.lists.empty()) {
        for (const auto& r : listAt(entity, layout.lists.front())) {
            if (textMember(r, "id") == id) return false;
        }
    }
    for (const auto& pointer : layout.lists) listAt(entity, pointer).push_back(record);
    OrderedJson all = listAt(entity, "/" + layout.featuresKey);
    for (const auto& f : features) {
        OrderedJson copy = f;
        copy["source"] = OrderedJson{{"kind", layout.grantKind}, {"refId", id}};
        copy["isActive"] = true;
        all.push_back(copy);
    }
    entity[layout.featuresKey] = all;
    return true;
}

void end(OrderedJson& entity, const TimedLayout& layout, const std::string& id) {
    for (const auto& pointer : layout.lists) {
        OrderedJson kept = OrderedJson::array();
        for (const auto& r : listAt(entity, pointer)) {
            if (textMember(r, "id") != id) kept.push_back(r);
        }
        entity[OrderedJson::json_pointer(pointer)] = kept;
    }
    dropFeaturesOf(entity, layout, {id});
}

std::vector<std::string> running(const OrderedJson& entity, const TimedLayout& layout, const std::string& unit) {
    std::vector<std::string> out;
    if (layout.lists.empty()) return out;
    const OrderedJson* list = nullptr;
    try {
        list = &entity.at(OrderedJson::json_pointer(layout.lists.front()));
    } catch (const std::exception&) {
        return out;
    }
    if (!list->is_array()) return out;
    for (const auto& r : *list) {
        const OrderedJson* d = r.is_object() && r.contains("duration") ? &r["duration"] : nullptr;
        if (d && d->is_object() && textMember(*d, "unit") == unit) out.push_back(textMember(r, "id"));
    }
    return out;
}

std::vector<std::string> countDown(OrderedJson& entity, const TimedLayout& layout, const std::string& unit) {
    // one off the count; false when it ran out
    const auto tick = [&](const OrderedJson& r, OrderedJson& out) {
        out = r;
        const OrderedJson* d = r.is_object() && r.contains("duration") ? &r["duration"] : nullptr;
        if (!d || !d->is_object() || textMember(*d, "unit") != unit) return true;
        auto remaining = d->find("remaining");
        const int left = ((remaining != d->end() && remaining->is_number()) ? remaining->get<int>() : 0) - 1;
        if (left <= 0) return false;
        out["duration"]["remaining"] = left;
        return true;
    };

    std::vector<std::string> before;
    std::set<std::string> after;
    for (size_t i = 0; i < layout.lists.size(); ++i) {
        const OrderedJson old = listAt(entity, layout.lists[i]);   // a copy: the list is replaced below
        OrderedJson next = OrderedJson::array();
        for (const auto& r : old) {
            OrderedJson ticked;
            if (tick(r, ticked)) next.push_back(ticked);
        }
        if (i == 0) {
            for (const auto& r : old) before.push_back(textMember(r, "id"));
            for (const auto& r : next) after.insert(textMember(r, "id"));
        }
        entity[OrderedJson::json_pointer(layout.lists[i])] = next;
    }

    std::vector<std::string> ended;
    for (const auto& id : before) {
        if (!after.count(id)) ended.push_back(id);
    }
    if (!ended.empty()) dropFeaturesOf(entity, layout, std::set<std::string>(ended.begin(), ended.end()));
    return ended;
}

} // namespace grimoire::mechanics
