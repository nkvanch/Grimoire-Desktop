#include "core/ruleset/dnd5e/rules/FeatureModes.h"
#include "core/io/JsonMembers.h"

namespace grimoire {

namespace {

const OrderedJson* modeIn(const OrderedJson& feature, const std::string& id) {
    if (!feature.contains("modes") || !feature["modes"].is_array()) return nullptr;
    for (const auto& m : feature["modes"])
        if (m.is_object() && textMember(m, "id") == id) return &m;
    return nullptr;
}

const OrderedJson* activeMode(const OrderedJson& feature, const OrderedJson& entity, const std::string& key) {
    if (!feature.contains("modes") || !feature["modes"].is_array() || feature["modes"].empty() || !feature["modes"][0].is_object()) return nullptr;
    const OrderedJson* chosen = nullptr;
    if (entity.contains("featureModes") && entity["featureModes"].is_object()) {
        const OrderedJson& modes = entity["featureModes"];
        if (modes.contains(key) && modes[key].is_string()) chosen = modeIn(feature, modes[key].get<std::string>());
    }
    return chosen ? chosen : &feature["modes"][0];
}

} // namespace

std::string modeKey(const std::string& featureId, const std::string& instanceId) { return instanceId.empty() ? featureId : instanceId + "/" + featureId; }

OrderedJson effectsInForce(const OrderedJson& feature, const OrderedJson& entity, const std::string& key) {
    OrderedJson out = feature.contains("effects") && feature["effects"].is_array() ? feature["effects"] : OrderedJson::array();
    if (const OrderedJson* mode = activeMode(feature, entity, key); mode && mode->contains("effects") && (*mode)["effects"].is_array())
        for (const auto& e : (*mode)["effects"]) out.push_back(e);
    return out;
}

std::string activeModeId(const OrderedJson& feature, const OrderedJson& entity, const std::string& key) {
    const OrderedJson* mode = activeMode(feature, entity, key);
    return mode ? mode->value("id", std::string()) : std::string();
}

bool setFeatureMode(OrderedJson& entity, const OrderedJson& feature, const std::string& key, const std::string& modeId) {
    if (!modeIn(feature, modeId) || activeModeId(feature, entity, key) == modeId) return false;
    if (!entity.contains("featureModes") || !entity["featureModes"].is_object()) entity["featureModes"] = OrderedJson::object();
    entity["featureModes"][key] = modeId;
    return true;
}

} // namespace grimoire
