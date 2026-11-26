#pragma once

#include "core/io/CharacterDocument.h"

#include <functional>
#include <string>
#include <vector>

namespace grimoire::mechanics {

// Manual overrides, a reusable mechanic (layer 2): a correction layered on top of a calculation, kept as its own labeled, cancelable record
// instead of silently editing the data underneath. A layer is a list under a key of the entity (one for the players, one for the game master);
// within a layer at most one override per stat is active. The mechanic keeps the records; recalculating what they change is the caller's, once
// it has changed them. Which stats exist and what "set" and "add" mean to them is the ruleset's.
struct OverrideSpec {
    std::string stat;
    std::string operation;   // "set" | "add"
    double value = 0;
    std::string label;
};

// Where a new record's id comes from (the ruleset's id format).
using MakeId = std::function<std::string()>;

// Adds an override to the layer `listKey`, setting aside any active one on the same stat first.
void applyOverride(OrderedJson& entity, const char* listKey, const OverrideSpec& spec, const MakeId& newId);

// Ends the active override with this id; false when the layer has no active override with it.
bool cancelOverride(OrderedJson& entity, const char* listKey, const std::string& overrideId);

// The active overrides of a layer, newest first.
std::vector<OrderedJson> activeOverrides(const OrderedJson& entity, const char* listKey);

} // namespace grimoire::mechanics
