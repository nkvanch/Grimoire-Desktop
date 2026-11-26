#include "core/mechanics/Loadout.h"

#include <algorithm>

namespace grimoire::mechanics {

namespace {

OrderedJson& listAt(OrderedJson& entity, const char* key) {
    if (!entity.contains(key) || !entity[key].is_array()) entity[key] = OrderedJson::array();
    return entity[key];
}

} // namespace

void captureLoadout(OrderedJson& entity, const char* listKey, const std::string& id, const std::string& name, int64_t createdAt,
                    const std::vector<Group>& groups) {
    OrderedJson record = OrderedJson::object();
    record["id"] = id;
    record["name"] = name;
    for (const auto& group : groups) {
        OrderedJson members = OrderedJson::array();
        for (const auto& m : group.members) members.push_back(m);
        record[group.key] = members;
    }
    record["createdAt"] = createdAt;
    listAt(entity, listKey).push_back(record);
}

const OrderedJson* findLoadout(const OrderedJson& entity, const char* listKey, const std::string& id) {
    if (!entity.contains(listKey) || !entity[listKey].is_array()) return nullptr;
    for (const auto& record : entity[listKey]) {
        auto it = record.find("id");
        if (it != record.end() && it->is_string() && it->get<std::string>() == id) return &record;
    }
    return nullptr;
}

std::vector<std::string> membersOf(const OrderedJson& loadout, const char* groupKey) {
    std::vector<std::string> out;
    auto it = loadout.find(groupKey);
    if (it == loadout.end() || !it->is_array()) return out;
    for (const auto& m : *it) {
        if (m.is_string()) out.push_back(m.get<std::string>());
    }
    return out;
}

bool deleteLoadout(OrderedJson& entity, const char* listKey, const std::string& id) {
    if (!entity.contains(listKey) || !entity[listKey].is_array()) return false;
    OrderedJson& list = entity[listKey];
    for (size_t i = 0; i < list.size(); ++i) {
        auto it = list[i].find("id");
        if (it != list[i].end() && it->is_string() && it->get<std::string>() == id) {
            list.erase(list.begin() + static_cast<long>(i));
            return true;
        }
    }
    return false;
}

Switches switchesFor(const std::vector<std::string>& on, const std::set<std::string>& wanted) {
    Switches out;
    for (const auto& id : on) {
        if (!wanted.count(id)) out.off.push_back(id);
    }
    for (const auto& id : wanted) {
        if (std::find(on.begin(), on.end(), id) == on.end()) out.on.push_back(id);
    }
    return out;
}

} // namespace grimoire::mechanics
