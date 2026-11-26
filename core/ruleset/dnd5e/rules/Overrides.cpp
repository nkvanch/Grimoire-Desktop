#include "core/ruleset/dnd5e/rules/Overrides.h"

#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"   // itemInstanceId: a generic unique id, already used the same way for loadouts
#include "core/ruleset/dnd5e/rules/Rest.h"       // reconcileEntity

#include "core/mechanics/ManualOverrides.h"

namespace grimoire {

namespace {

// the layers (the keys the effect pipeline reads); changing an override means recalculating the sheet
constexpr const char* kCharacterLayer = "characterOverrides";
constexpr const char* kDmLayer = "dmOverrides";

void apply(CharacterDocument& character, IdSource& ids, const char* layer, const OverrideSpec& spec, const ItemCatalog* items) {
    mechanics::applyOverride(character.entity(), layer, spec, [&ids] { return itemInstanceId(ids); });
    reconcileEntity(character, items);
}

bool cancel(CharacterDocument& character, const char* layer, const std::string& overrideId, const ItemCatalog* items) {
    const bool found = mechanics::cancelOverride(character.entity(), layer, overrideId);
    if (found) reconcileEntity(character, items);
    return found;
}

} // namespace

void applyCharacterOverride(CharacterDocument& character, IdSource& ids, const OverrideSpec& spec, const ItemCatalog* items) {
    apply(character, ids, kCharacterLayer, spec, items);
}

void applyDmOverride(CharacterDocument& character, IdSource& ids, const OverrideSpec& spec, const ItemCatalog* items) {
    apply(character, ids, kDmLayer, spec, items);
}

bool freeEditAllowed(const EffectiveRules& rules) { return !rules.lockPlayerFreeEdit; }

OverrideResult applyFreeEdit(CharacterDocument& character, IdSource& ids, const OverrideSpec& spec, const EffectiveRules& rules, const ItemCatalog* items) {
    if (!freeEditAllowed(rules)) return {false, kFreeEditLockedNote};
    applyCharacterOverride(character, ids, spec, items);
    return {true, std::string()};
}

OverrideResult cancelFreeEdit(CharacterDocument& character, const std::string& overrideId, const EffectiveRules& rules, const ItemCatalog* items) {
    if (!freeEditAllowed(rules)) return {false, kFreeEditLockedNote};
    if (!cancelCharacterOverride(character, overrideId, items)) return {false, "That override is no longer active."};
    return {true, std::string()};
}

bool cancelCharacterOverride(CharacterDocument& character, const std::string& overrideId, const ItemCatalog* items) {
    return cancel(character, kCharacterLayer, overrideId, items);
}

bool cancelDmOverride(CharacterDocument& character, const std::string& overrideId, const ItemCatalog* items) {
    return cancel(character, kDmLayer, overrideId, items);
}

std::vector<OrderedJson> activeCharacterOverrides(const OrderedJson& entity) { return mechanics::activeOverrides(entity, kCharacterLayer); }
std::vector<OrderedJson> activeDmOverrides(const OrderedJson& entity) { return mechanics::activeOverrides(entity, kDmLayer); }

} // namespace grimoire
