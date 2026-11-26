#pragma once

#include "core/io/CharacterDocument.h"

#include <string>

namespace grimoire {

// Modes (the phone app's engine/featureModes.ts): a feature, a character's or an item's, can work in one of several named ways (an item that sometimes
// works the other way round), each with its own effects in `modes: [{id, name, effects}]`. The active mode's effects apply on top of the feature's own;
// the first mode is active until another is chosen. Which mode is active is kept on the character, `featureModes`, keyed by the feature id or, for a
// feature of an owned item, `instanceId/featureId`, so each copy keeps its own.

// The key the active mode is kept under.
std::string modeKey(const std::string& featureId, const std::string& instanceId = std::string());
// Every effect the feature has now: its own, then its active mode's.
OrderedJson effectsInForce(const OrderedJson& feature, const OrderedJson& entity, const std::string& key);
// The id of the mode in force, or "" when the feature has none.
std::string activeModeId(const OrderedJson& feature, const OrderedJson& entity, const std::string& key);
// Makes `modeId` the active mode under `key`; false (nothing changed) when it is already the one in force or is not one of the feature's modes.
bool setFeatureMode(OrderedJson& entity, const OrderedJson& feature, const std::string& key, const std::string& modeId);

} // namespace grimoire
