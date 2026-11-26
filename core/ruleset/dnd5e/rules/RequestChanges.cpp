#include "core/ruleset/dnd5e/rules/RequestChanges.h"

#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

#include <algorithm>

namespace grimoire {

namespace {

std::string text(const OrderedJson& j) { return j.is_string() ? j.get<std::string>() : std::string(); }
int intOf(const OrderedJson& j, int fallback = 0) { return j.is_number() ? j.get<int>() : fallback; }

} // namespace

void applyRequestedChanges(CharacterDocument& character, const OrderedJson& changes, const ItemCatalog* items) {
    if (!changes.is_array()) return;
    OrderedJson& entity = character.entity();

    for (const auto& change : changes) {
        if (!change.is_object()) continue;
        const std::string kind = text(change.value("kind", OrderedJson()));

        if (kind == "hp") {
            OrderedJson& hp = entity["resources"]["hp"];
            const int maximum = intOf(hp["maximum"], 1);
            hp["current"] = std::clamp(intOf(hp["current"]) + intOf(change["delta"]), 0, maximum);
        } else if (kind == "max_hp") {
            OrderedJson& hp = entity["resources"]["hp"];
            const int maximum = std::max(1, intOf(hp["maximum"]) + intOf(change["delta"]));
            hp["maximum"] = maximum;
            hp["current"] = std::clamp(intOf(hp["current"]), 0, maximum);
        } else if (kind == "temp_hp") {
            OrderedJson& hp = entity["resources"]["hp"];
            hp["temp"] = std::max(intOf(hp["temp"]), intOf(change["amount"]));
        } else if (kind == "ability") {
            const std::string ability = text(change.value("ability", OrderedJson()));
            if (!ability.empty() && entity["stats"].contains(ability)) {
                entity["stats"][ability] = std::max(1, intOf(entity["stats"][ability]) + intOf(change["delta"]));
            }
        } else if (kind == "exhaustion") {
            OrderedJson& monitor = entity["conditionMonitor"];
            monitor["exhaustion"] = std::clamp(intOf(monitor["exhaustion"]) + intOf(change["delta"]), 0, 6);
        } else if (kind == "condition_add") {
            applyCondition(character, text(change.value("conditionId", OrderedJson())), std::nullopt, items);
        } else if (kind == "condition_remove") {
            removeCondition(character, text(change.value("conditionId", OrderedJson())), items);
        } else if (kind == "concentration_break") {
            endConcentration(character, items);
        } else if (kind == "stabilize") {
            OrderedJson& saves = entity["resources"]["deathSaves"];
            saves["successes"] = 0;
            saves["failures"] = 0;
            saves["stable"] = true;
        } else if (kind == "heroic_inspiration") {
            entity["heroicInspiration"] = true;
        }
    }

    reconcileEntity(character, items);
}

} // namespace grimoire
