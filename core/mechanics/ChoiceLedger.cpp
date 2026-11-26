#include "core/mechanics/ChoiceLedger.h"
#include "core/io/JsonMembers.h"

namespace grimoire::mechanics {

namespace {} // namespace

void queueChoice(OrderedJson& entity, const char* listKey, const OrderedJson& definition, int stage, const std::string& originId, const Origin* source) {
    const std::string base = textMember(definition, "id") + "_" + std::to_string(stage);
    OrderedJson record = OrderedJson::object();
    record["id"] = originId.empty() ? base : originId + ":" + base;
    record["definition"] = definition;
    record["grantedAt"] = stage;
    record["resolved"] = false;
    record["selections"] = OrderedJson::array();
    if (source && !source->kind.empty()) record["sourceKind"] = source->kind;
    if (source && !source->id.empty()) record["sourceId"] = source->id;
    if (!entity.contains(listKey) || !entity[listKey].is_array()) entity[listKey] = OrderedJson::array();
    entity[listKey].push_back(record);
}

OrderedJson* findChoice(OrderedJson& entity, const char* listKey, const std::string& id) {
    if (!entity.contains(listKey) || !entity[listKey].is_array()) return nullptr;
    for (auto& record : entity[listKey]) {
        if (textMember(record, "id") == id) return &record;
    }
    return nullptr;
}

const OrderedJson* findChoice(const OrderedJson& entity, const char* listKey, const std::string& id) {
    if (!entity.contains(listKey) || !entity[listKey].is_array()) return nullptr;
    for (const auto& record : entity[listKey]) {
        if (textMember(record, "id") == id) return &record;
    }
    return nullptr;
}

bool markChoiceMade(OrderedJson& entity, const char* listKey, const std::string& id, const OrderedJson& selections) {
    OrderedJson* record = findChoice(entity, listKey, id);
    if (!record) return false;
    (*record)["resolved"] = true;
    (*record)["selections"] = selections;
    return true;
}

} // namespace grimoire::mechanics
