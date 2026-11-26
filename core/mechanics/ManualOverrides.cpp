#include "core/mechanics/ManualOverrides.h"
#include "core/io/JsonMembers.h"

#include <algorithm>
#include <chrono>

namespace grimoire::mechanics {

namespace {

int64_t nowMs() {
    return static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
}

OrderedJson& listAt(OrderedJson& entity, const char* key) {
    if (!entity.contains(key) || !entity[key].is_array()) entity[key] = OrderedJson::array();
    return entity[key];
}

} // namespace

void applyOverride(OrderedJson& entity, const char* listKey, const OverrideSpec& spec, const MakeId& newId) {
    OrderedJson& list = listAt(entity, listKey);
    for (auto& o : list) {
        if (textMember(o, "stat") == spec.stat && flagMember(o, "active", false)) {
            o["active"] = false;
            o["cancelledAt"] = nowMs();
        }
    }
    OrderedJson record = OrderedJson::object();
    record["id"] = newId();
    record["entityId"] = textMember(entity, "id");
    record["stat"] = spec.stat;
    record["operation"] = spec.operation;
    record["value"] = spec.value;
    record["label"] = spec.label;
    record["active"] = true;
    record["appliedAt"] = nowMs();
    record["cancelledAt"] = nullptr;
    list.push_back(record);
}

bool cancelOverride(OrderedJson& entity, const char* listKey, const std::string& overrideId) {
    if (!entity.contains(listKey) || !entity[listKey].is_array()) return false;
    bool found = false;
    for (auto& o : entity[listKey]) {
        if (textMember(o, "id") == overrideId && flagMember(o, "active", false)) {
            o["active"] = false;
            o["cancelledAt"] = nowMs();
            found = true;
        }
    }
    return found;
}

std::vector<OrderedJson> activeOverrides(const OrderedJson& entity, const char* listKey) {
    std::vector<OrderedJson> out;
    if (entity.contains(listKey) && entity[listKey].is_array()) {
        for (const auto& o : entity[listKey]) {
            if (flagMember(o, "active", false)) out.push_back(o);
        }
    }
    std::reverse(out.begin(), out.end());   // newest first
    return out;
}

} // namespace grimoire::mechanics
