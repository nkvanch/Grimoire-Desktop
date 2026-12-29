#include "core/ruleset/dnd5e/rules/RequestChanges.h"

#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/Hitpoints.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

#include <algorithm>
#include <climits>

namespace grimoire {

namespace {

// a number already on the character plus one from the message: added in 64 bits and held to what an int carries, never run over
int sum(int a, int b) { return static_cast<int>(std::clamp<long long>(static_cast<long long>(a) + b, INT_MIN, INT_MAX)); }

} // namespace

void applyRequestedChanges(CharacterDocument& character, const OrderedJson& changes, const ItemCatalog* items, bool deathSavesPersist) {
    if (!changes.is_array()) return;
    OrderedJson& entity = character.entity();

    for (const auto& change : changes) {
        if (!change.is_object()) continue;
        const std::string kind = textMember(change, "kind");

        if (kind == "hp") {
            const int delta = intMember(change, "delta");
            if (delta > 0) {
                applyHealing(character, delta, deathSavesPersist);
            } else if (delta < 0) {
                const int damage = delta == INT_MIN ? INT_MAX : -delta;
                const OrderedJson& form = memberOrNull(entity, "wildShapeState");
                if (form.is_object() && flagMember(form, "active", false)) applyWildShapeDamage(character, damage, {}, false, items, deathSavesPersist);
                else applyDamage(character, damage, {}, items, deathSavesPersist);
            }
        } else if (kind == "max_hp") {
            OrderedJson& hp = entity["resources"]["hp"];
            const int maximum = std::max(1, sum(intMember(hp, "maximum"), intMember(change, "delta")));
            hp["maximum"] = maximum;
            hp["current"] = std::clamp(intMember(hp, "current"), 0, maximum);
        } else if (kind == "temp_hp") {
            OrderedJson& hp = entity["resources"]["hp"];
            hp["temp"] = std::max(intMember(hp, "temp"), intMember(change, "amount"));
        } else if (kind == "ability") {
            const std::string ability = textMember(change, "ability");
            if (!ability.empty() && entity["stats"].contains(ability)) {
                entity["stats"][ability] = std::max(1, sum(intMember(entity["stats"], ability.c_str()), intMember(change, "delta")));
            }
        } else if (kind == "exhaustion") {
            OrderedJson& monitor = entity["conditionMonitor"];
            monitor["exhaustion"] = std::clamp(sum(intMember(monitor, "exhaustion"), intMember(change, "delta")), 0, 6);
        } else if (kind == "condition_add") {
            applyCondition(character, textMember(change, "conditionId"), std::nullopt, items);
        } else if (kind == "condition_remove") {
            removeCondition(character, textMember(change, "conditionId"), items);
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
