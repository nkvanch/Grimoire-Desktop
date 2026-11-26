#include "core/ruleset/dnd5e/rules/HeroicInspiration.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

namespace grimoire {

bool hasHeroicInspiration(const OrderedJson& entity) {
    const auto it = entity.find("heroicInspiration");
    return it != entity.end() && it->is_boolean() && it->get<bool>();
}

InspirationGain gainHeroicInspiration(CharacterDocument& character) {
    InspirationGain result;
    if (hasHeroicInspiration(character.entity())) {
        result.overflow = true;
        return result;
    }
    character.entity()["heroicInspiration"] = true;
    result.changed = true;
    return result;
}

bool spendHeroicInspiration(CharacterDocument& character) {
    if (!hasHeroicInspiration(character.entity())) return false;
    character.entity()["heroicInspiration"] = false;
    return true;
}

bool showsHeroicInspiration(const OrderedJson& entity) {
    const auto ruleset = entity.find("rulesetId");
    const bool modern = ruleset != entity.end() && ruleset->is_string() && dnd5e::editionRule(ruleset->get<std::string>(), "heroicInspirationForAll");
    return modern || hasHeroicInspiration(entity);
}

bool grantsHeroicInspirationOnLongRest(const OrderedJson& entity) {
    const auto features = entity.find("features");
    if (features == entity.end() || !features->is_array()) return false;
    for (const auto& f : *features) {
        const auto effects = f.find("effects");
        if (effects == f.end() || !effects->is_array()) continue;
        for (const auto& fx : *effects) {
            const bool target = fx.contains("target") && fx["target"].is_string() && fx["target"].get<std::string>() == "heroic_inspiration_on_long_rest";
            const bool set = fx.contains("operation") && fx["operation"].is_string() && fx["operation"].get<std::string>() == "set";
            const auto value = fx.find("value");
            const bool truthy = value != fx.end() && !value->is_null() && !(value->is_boolean() && !value->get<bool>()) &&
                                !(value->is_number() && value->get<double>() == 0) && !(value->is_string() && value->get<std::string>().empty());
            if (target && set && truthy) return true;
        }
    }
    return false;
}

} // namespace grimoire
