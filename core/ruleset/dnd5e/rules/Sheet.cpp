#include "core/ruleset/dnd5e/rules/Sheet.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/mechanics/Loadout.h"
#include "core/mechanics/Timed.h"
#include "core/ruleset/dnd5e/ConditionLayout.h"
#include "core/ruleset/dnd5e/Restrictions.h"
#include "core/io/JsonParse.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <map>
#include <set>

namespace grimoire {

namespace {

bool truthyOf(const OrderedJson& o, const char* key) {
    if (!o.is_object()) return false;
    const auto it = o.find(key);
    return it != o.end() && it->is_boolean() && it->get<bool>();
}

// A member that is an object / array, made one when it is missing or the wrong kind.
OrderedJson& objectAt(OrderedJson& parent, const char* key) {
    if (!parent.is_object()) parent = OrderedJson::object();
    if (!parent.contains(key) || !parent[key].is_object()) parent[key] = OrderedJson::object();
    return parent[key];
}

OrderedJson& arrayAt(OrderedJson& parent, const char* key) {
    if (!parent.is_object()) parent = OrderedJson::object();
    if (!parent.contains(key) || !parent[key].is_array()) parent[key] = OrderedJson::array();
    return parent[key];
}

OrderedJson& inventoryOf(OrderedJson& entity) {
    OrderedJson& inv = objectAt(entity, "inventory");
    arrayAt(inv, "equipped");
    arrayAt(inv, "carried");
    return inv;
}

// The row of `list` an operation names: that exact copy by id, or (no id) the first copy of the item. -1 when there is none.
int findIndex(const OrderedJson& list, const std::string& itemId, const std::string& instanceId) {
    for (size_t i = 0; i < list.size(); ++i) {
        if (!instanceId.empty() ? textMember(list[i], "id") == instanceId : textMember(list[i], "itemId") == itemId) return static_cast<int>(i);
    }
    return -1;
}

// itemMechanics.ts hydrateItemInstanceDefinitionFacts: the definition's facts the engine reads from the copy itself.
OrderedJson hydrate(const OrderedJson& instance, const OrderedJson* definition, const ItemCatalog* catalog) {
    if (!definition) return instance;
    OrderedJson out = instance;
    OrderedJson features = OrderedJson::array();
    std::set<std::string> ids;
    if (definition->contains("features") && (*definition)["features"].is_array()) {
        for (const auto& f : (*definition)["features"]) {
            features.push_back(f);
            ids.insert(textMember(f, "id"));
        }
    }
    // the one explicit feature only the copy has: the infusion it carries
    const OrderedJson* infused = instance.is_object() && instance.contains("infusedWith") ? &instance["infusedWith"] : nullptr;
    if (infused && infused->is_string() && !infused->get<std::string>().empty()) {
        const std::string infusionId = "infusion_" + infused->get<std::string>();
        if (instance.contains("features") && instance["features"].is_array()) {
            for (const auto& f : instance["features"]) {
                if (textMember(f, "id") == infusionId && !ids.count(infusionId)) features.push_back(f);
            }
        }
    }
    const ItemEntry entry = itemEntryOf(*definition);
    const std::string chosenBase = textMember(instance, "baseArmor");
    const std::optional<int> chosenBonus = instance.is_object() && instance.contains("magicBonus") && instance["magicBonus"].is_number_integer()
                                               ? std::optional<int>(instance["magicBonus"].get<int>())
                                               : std::nullopt;
    const dnd5e::Vocabulary vocabulary = catalog ? dnd5e::dnd5eVocabulary(*catalog) : dnd5e::bookVocabulary();   // a pack's armor types too
    ArmorWeight weight = armorWeightOf(entry, &vocabulary);
    if (weight == ArmorWeight::None) weight = baseArmorWeight(chosenBase, &vocabulary);   // or that of the base the owner picked
    const bool shield = isShield(entry);
    out["features"] = features;
    out["requiresAttunement"] = itemRequiresAttunement(*definition);
    out["wearsArmorOrShield"] = weight != ArmorWeight::None || shield;
    if (weight == ArmorWeight::None) {
        out.erase("armorWeight");
    } else {
        out["armorWeight"] = weight == ArmorWeight::Light ? "light" : weight == ArmorWeight::Medium ? "medium" : "heavy";
    }
    out["isShield"] = shield;
    // the class an armor states when it has no AC effect of its own, kept like its other facts for when the definition is not installed
    if (const auto stated = statedArmorAc(*definition, chosenBase, chosenBonus, &vocabulary)) {
        out["statedAc"] = *stated;
    } else {
        out.erase("statedAc");
    }
    return out;
}

// Where a worn item goes on the body, for the rule of one suit of armor and one shield at a time. Read from a hydrated copy.
enum class WornPlace {
    None,
    Armor,
    Shield,
};

WornPlace wornPlaceOf(const OrderedJson& hydrated) {
    if (truthyMember(hydrated, "isShield")) return WornPlace::Shield;
    return textMember(hydrated, "armorWeight").empty() ? WornPlace::None : WornPlace::Armor;
}

// itemMechanics.ts isStatefulItem: two copies of this must be able to carry their own state.
bool isStateful(const OrderedJson* definition, const dnd5e::Vocabulary& vocabulary) {
    if (!definition) return false;
    const ItemEntry entry = itemEntryOf(*definition);
    return itemRequiresAttunement(*definition) || isWeapon(entry, &vocabulary) || armorWeightOf(entry, &vocabulary) != ArmorWeight::None || isShield(entry) ||
           (definition->contains("features") && (*definition)["features"].is_array() && !(*definition)["features"].empty());
}

SheetResult finish(CharacterDocument& character, const ItemCatalog* catalog, bool changed, std::string note = {}) {
    reconcileEntity(character, catalog);
    SheetResult r;
    r.changed = changed;
    r.note = std::move(note);
    return r;
}

const OrderedJson* definitionOf(const ItemCatalog* catalog, const std::string& itemId) { return catalog ? catalog->find(itemId) : nullptr; }

} // namespace

// ── the bag ──────────────────────────────────────────────────────────────────────────────────────────────────────────────────

SheetResult equipItem(CharacterDocument& character, IdSource& ids, const std::string& itemId, const std::string& instanceId, const ItemCatalog* catalog) {
    OrderedJson& entity = character.entity();
    OrderedJson& inv = inventoryOf(entity);
    const int index = findIndex(inv["carried"], itemId, instanceId);
    if (index < 0) return finish(character, catalog, false, "That item is not in the bag.");

    const OrderedJson* definition = definitionOf(catalog, itemId);
    OrderedJson hydrated = hydrate(inv["carried"][index], definition, catalog);
    if (textMember(hydrated, "id").empty()) hydrated["id"] = itemInstanceId(ids);

    // one suit of armor and one shield at a time: what already fills the same place goes back to the bag, as it is. The worn copies are judged
    // from their definitions as they are now, not from what was written on them at an older equip
    std::string takenOff;
    OrderedJson displaced = OrderedJson::array();
    if (const WornPlace place = wornPlaceOf(hydrated); place != WornPlace::None) {
        OrderedJson kept = OrderedJson::array();
        for (const auto& worn : inv["equipped"]) {
            const OrderedJson* wornDefinition = definitionOf(catalog, textMember(worn, "itemId"));
            if (wornPlaceOf(hydrate(worn, wornDefinition, catalog)) != place) {
                kept.push_back(worn);
                continue;
            }
            displaced.push_back(worn);
            takenOff += (takenOff.empty() ? "" : ", ") + (wornDefinition ? textMember(*wornDefinition, "name") : textMember(worn, "itemId"));
        }
        inv["equipped"] = std::move(kept);
    }

    // two copies of one item stay two rows: equipping never folds into one that is already worn
    inv["carried"].erase(inv["carried"].begin() + index);
    for (auto& item : displaced) inv["carried"].push_back(std::move(item));
    inv["equipped"].push_back(hydrated);

    // the first time an item that carries its own limited-use pools is worn, each pool is created; a pool that exists keeps what is left
    if (definition && definition->contains("resources") && (*definition)["resources"].is_array()) {
        const int level = intMember(objectAt(entity, "identity"), "level", 1);
        const GrantSource source{"item", itemId, ""};
        for (const auto& r : (*definition)["resources"]) {
            applyGrant(entity, OrderedJson{{"kind", "resource"}, {"value", r}}, level, "", &source, catalog);
        }
    }
    return finish(character, catalog, true, takenOff.empty() ? std::string() : "Taken off: " + takenOff + ".");
}

SheetResult setItemChoices(CharacterDocument& character, IdSource& ids, const std::string& instanceId, const ItemChoices& choices, const ItemCatalog* catalog) {
    OrderedJson& inv = inventoryOf(character.entity());
    OrderedJson* copy = nullptr;
    bool worn = false;
    for (const char* list : {"carried", "equipped"})
        for (auto& i : inv[list])
            if (textMember(i, "id") == instanceId) {
                copy = &i;
                worn = std::string(list) == "equipped";
            }
    if (!copy) return finish(character, catalog, false, "That item is not on this character.");
    const std::string itemId = textMember(*copy, "itemId");
    const OrderedJson* definition = definitionOf(catalog, itemId);
    if (!definition) return finish(character, catalog, false, "That item is not in the installed content packs.");
    auto allowed = [](const std::vector<std::string>& list, const std::string& pick) {
        return pick.empty() || std::find(list.begin(), list.end(), pick) != list.end();
    };
    const dnd5e::Vocabulary vocabulary = catalog ? dnd5e::dnd5eVocabulary(*catalog) : dnd5e::bookVocabulary();
    if (!allowed(baseArmorChoices(*definition, &vocabulary), choices.baseArmor))
        return finish(character, catalog, false, "\"" + choices.baseArmor + "\" is not a base armor this item can have.");
    if (!allowed(baseWeaponChoices(*definition, catalog, textMember(character.entity(), "rulesetId")), choices.baseWeapon))
        return finish(character, catalog, false, "\"" + choices.baseWeapon + "\" is not a weapon this item can be.");
    if (!allowed(ammunitionKindChoices(*definition), choices.ammoKind))
        return finish(character, catalog, false, "\"" + choices.ammoKind + "\" is not a kind this ammunition can be.");
    const auto bonuses = bonusChoices(*definition);
    if (choices.magicBonus && std::find(bonuses.begin(), bonuses.end(), *choices.magicBonus) == bonuses.end())
        return finish(character, catalog, false, "This item does not come with a +" + std::to_string(*choices.magicBonus) + ".");
    for (const auto& [key, value] :
         {std::pair<const char*, const std::string&>{"baseArmor", choices.baseArmor}, {"baseWeapon", choices.baseWeapon}, {"ammoKind", choices.ammoKind}}) {
        if (value.empty()) copy->erase(key);
        else (*copy)[key] = value;
    }
    if (choices.magicBonus) (*copy)["magicBonus"] = *choices.magicBonus;
    else copy->erase("magicBonus");
    if (!worn) return finish(character, catalog, true, "Kept on the item.");
    // a worn copy is put on again, so the rule of one armor and one shield treats it by what it now is
    (void)unequipItem(character, itemId, instanceId, catalog);
    return equipItem(character, ids, itemId, instanceId, catalog);
}

SheetResult unequipItem(CharacterDocument& character, const std::string& itemId, const std::string& instanceId, const ItemCatalog* catalog) {
    OrderedJson& inv = inventoryOf(character.entity());
    const int index = findIndex(inv["equipped"], itemId, instanceId);
    if (index < 0) return finish(character, catalog, false, "That item is not worn.");
    const OrderedJson instance = inv["equipped"][index];
    inv["equipped"].erase(inv["equipped"].begin() + index);
    inv["carried"].push_back(instance);
    return finish(character, catalog, true);
}

SheetResult swapItem(CharacterDocument& character, const std::string& instanceId, const OrderedJson& newDef, const OrderedJson* oldDef,
                     const ItemCatalog* catalog) {
    OrderedJson& entity = character.entity();
    OrderedJson& inv = inventoryOf(entity);
    if (instanceId.empty()) return finish(character, catalog, false, "That item is not on the character.");
    bool worn = true;
    OrderedJson* list = &inv["equipped"];
    int index = findIndex(*list, "", instanceId);
    if (index < 0) {
        worn = false;
        list = &inv["carried"];
        index = findIndex(*list, "", instanceId);
    }
    if (index < 0) return finish(character, catalog, false, "That item is not on the character.");

    const std::string newId = textMember(newDef, "id");
    const std::string oldId = oldDef ? textMember(*oldDef, "id") : std::string();
    OrderedJson swapped = (*list)[index];
    swapped["itemId"] = newId;
    (*list)[index] = hydrate(swapped, &newDef, catalog);

    // the pools the old item gave, by their place in the item: what was spent from each; then taken back (unless another copy of that item still holds them)
    OrderedJson& custom = arrayAt(objectAt(entity, "resources"), "custom");
    std::vector<int> spentAt;   // -1: the character has no such pool
    if (oldDef && oldDef->contains("resources") && (*oldDef)["resources"].is_array()) {
        for (const auto& r : (*oldDef)["resources"]) {
            int spent = -1;
            for (const auto& c : custom) {
                if (textMember(c, "id") == textMember(r, "resourceId")) spent = std::max(0, intMember(c, "maximum") - intMember(c, "current"));
            }
            spentAt.push_back(spent);
        }
    }
    bool sharedByAnotherCopy = false;
    for (const char* which : {"equipped", "carried"}) {
        for (const auto& i : inv[which])
            sharedByAnotherCopy = sharedByAnotherCopy || (textMember(i, "id") != instanceId && !oldId.empty() && textMember(i, "itemId") == oldId);
    }
    const bool hadPools = std::any_of(spentAt.begin(), spentAt.end(), [](int v) { return v >= 0; });
    if (hadPools && !sharedByAnotherCopy) removeFeaturesFromSource(entity, "item", oldId);

    // the new item's pools, each with what was spent from the pool in the same place; one it gains is made only while the copy is worn
    if (newDef.contains("resources") && newDef["resources"].is_array()) {
        const int level = intMember(objectAt(entity, "identity"), "level", 1);
        const GrantSource source{"item", newId, ""};
        size_t place = 0;
        for (const auto& r : newDef["resources"]) {
            const int spent = place < spentAt.size() ? spentAt[place] : -1;
            ++place;
            if (!worn && spent < 0) continue;
            const std::string rid = textMember(r, "resourceId");
            applyGrant(entity, OrderedJson{{"kind", "resource"}, {"value", r}}, level, "", &source, catalog);
            for (auto& c : arrayAt(objectAt(entity, "resources"), "custom")) {
                if (textMember(c, "id") != rid) continue;
                const int maximum = intMember(r, "maximum");
                c["name"] = textMember(r, "name");
                c["recharge"] = textMember(r, "recharge");
                c["maximum"] = maximum;
                c["current"] = std::max(0, maximum - std::max(0, spent));
            }
        }
    }
    return finish(character, catalog, true);
}

SheetResult renameCharacter(CharacterDocument& character, const std::string& name, const ItemCatalog* catalog) {
    const auto notSpace = [](unsigned char c) { return !std::isspace(c); };
    std::string next = name;
    next.erase(next.begin(), std::find_if(next.begin(), next.end(), notSpace));
    next.erase(std::find_if(next.rbegin(), next.rend(), notSpace).base(), next.end());
    if (next.size() > 80) {
        size_t cut = 80;
        while (cut > 0 && (static_cast<unsigned char>(next[cut]) & 0xC0) == 0x80)
            --cut;   // the byte after the cut starts a character, or the cut is backed up to where one starts
        next.resize(cut);
        next.erase(std::find_if(next.rbegin(), next.rend(), notSpace).base(), next.end());
    }
    if (next.empty()) return finish(character, catalog, false, "A character needs a name.");
    if (next == character.name()) return finish(character, catalog, false, "That is already the name.");
    objectAt(character.entity(), "identity")["name"] = next;
    return finish(character, catalog, true);
}

int attunementCap(const OrderedJson& entity, const ItemCatalog* catalog) {
    int cap = std::max(3, catalog ? classTableNumber(entity, "attunedItemsByLevel", *catalog).value_or(0) : 0);
    if (!entity.contains("features") || !entity["features"].is_array()) return cap;
    for (const auto& f : entity["features"]) {
        if (const OrderedJson* effects = arrayMember(f, "effects")) {
            for (const auto& e : *effects) {
                if (textMember(e, "target") != "attunement_slots" || textMember(e, "operation") != "add") continue;
                if (truthyOf(f, "isActive")) cap += intMember(e, "value");
            }
        }
    }
    return cap;
}

int countAttuned(const OrderedJson& entity) {
    int n = 0;
    if (!entity.contains("inventory") || !entity["inventory"].is_object()) return 0;
    for (const char* list : {"equipped", "carried"}) {
        const auto it = entity["inventory"].find(list);
        if (it == entity["inventory"].end() || !it->is_array()) continue;
        for (const auto& i : *it) n += truthyOf(i, "attuned") ? 1 : 0;
    }
    return n;
}

SheetResult toggleAttunement(CharacterDocument& character, const std::string& itemId, const std::string& instanceId, const ItemCatalog* catalog,
                             const mechanics::OverruleSet& overrule) {
    OrderedJson& entity = character.entity();
    OrderedJson& inv = inventoryOf(entity);
    OrderedJson* list = &inv["equipped"];
    int index = findIndex(*list, itemId, instanceId);
    if (index < 0) {
        list = &inv["carried"];
        index = findIndex(*list, itemId, instanceId);
    }
    if (index < 0) return finish(character, catalog, false, "That item is not on the character.");
    OrderedJson& instance = (*list)[index];
    const bool attuned = truthyOf(instance, "attuned");
    mechanics::Gate gate(overrule);
    if (!attuned && countAttuned(entity) >= attunementCap(entity, catalog)) {
        gate.pass({restriction::kAttunementFull,
                   "Attunement is full: a character is attuned to at most " + std::to_string(attunementCap(entity, catalog)) + " items."});
    }
    if (!gate.open()) {
        SheetResult refused = finish(character, catalog, false, gate.reasons());
        refused.blockedBy = gate.blocked();
        return refused;
    }
    instance["attuned"] = !attuned;
    SheetResult done = finish(character, catalog, true);
    done.overruled = gate.overruled();
    return done;
}

SheetResult addItem(CharacterDocument& character, IdSource& ids, const std::string& itemId, const ItemCatalog* catalog) {
    OrderedJson& inv = inventoryOf(character.entity());
    OrderedJson& carried = inv["carried"];
    const dnd5e::Vocabulary vocabulary = catalog ? dnd5e::dnd5eVocabulary(*catalog) : dnd5e::bookVocabulary();   // a pack's weapon types too
    if (!isStateful(definitionOf(catalog, itemId), vocabulary)) {
        const int existing = findIndex(carried, itemId, "");
        if (existing >= 0) {
            carried[existing]["quantity"] = intMember(carried[existing], "quantity", 1) + 1;
            return finish(character, catalog, true);
        }
    }
    OrderedJson instance = OrderedJson::object();
    instance["id"] = itemInstanceId(ids);
    instance["itemId"] = itemId;
    instance["quantity"] = 1;
    instance["attuned"] = false;
    instance["features"] = OrderedJson::array();
    carried.push_back(instance);
    return finish(character, catalog, true);
}

SheetResult addAdditionalItem(CharacterDocument& character, IdSource& ids, const std::string& itemId, const ItemCatalog* catalog) {
    if (!catalog || !catalog->find(itemId)) return finish(character, catalog, false, "That item is not in the installed content.");
    for (const auto& extra : additionalItems(character.entity())) {
        if (extra.itemId == itemId) return finish(character, catalog, false, itemId + " is already added.");
    }
    OrderedJson instance = OrderedJson::object();
    instance["id"] = itemInstanceId(ids);
    instance["itemId"] = itemId;
    instance["quantity"] = 1;
    instance["attuned"] = false;
    instance["features"] = OrderedJson::array();
    instance["additional"] = true;   // marked, and never merged into a row the class gave
    inventoryOf(character.entity())["carried"].push_back(instance);
    return finish(character, catalog, true);
}

std::vector<AdditionalItem> additionalItems(const OrderedJson& entity) {
    std::vector<AdditionalItem> out;
    if (!entity.contains("inventory") || !entity["inventory"].is_object()) return out;
    for (const char* list : {"carried", "equipped"}) {
        if (!entity["inventory"].contains(list) || !entity["inventory"][list].is_array()) continue;
        for (const auto& row : entity["inventory"][list]) {
            if (row.is_object() && row.contains("additional") && row["additional"].is_boolean() && row["additional"].get<bool>())
                out.push_back({textMember(row, "id"), textMember(row, "itemId")});
        }
    }
    return out;
}

SheetResult removeAdditionalItem(CharacterDocument& character, const std::string& instanceId, const ItemCatalog* catalog) {
    bool known = false;
    std::string itemId;
    for (const auto& extra : additionalItems(character.entity())) {
        if (extra.instanceId == instanceId) {
            known = true;
            itemId = extra.itemId;
        }
    }
    if (!known) return finish(character, catalog, false, "That item was not taken as extra gear.");
    return removeItem(character, itemId, instanceId, catalog);
}

SheetResult removeItem(CharacterDocument& character, const std::string& itemId, const std::string& instanceId, const ItemCatalog* catalog) {
    OrderedJson& inv = inventoryOf(character.entity());
    bool changed = false;
    // a copy is in exactly one of the two lists; naming only the item takes one match from each, as the sheet does
    for (const char* list : {"equipped", "carried"}) {
        const int index = findIndex(inv[list], itemId, instanceId);
        if (index < 0) continue;
        inv[list].erase(inv[list].begin() + index);
        changed = true;
    }
    return finish(character, catalog, changed, changed ? std::string() : "That item is not on the character.");
}

namespace {

SheetResult changeQuantity(CharacterDocument& character, const std::string& itemId, const std::string& instanceId, const ItemCatalog* catalog, bool absolute,
                           int amount) {
    OrderedJson& carried = inventoryOf(character.entity())["carried"];
    const int index = findIndex(carried, itemId, instanceId);
    if (index < 0) return finish(character, catalog, false, "That item is not in the bag.");
    const int next = absolute ? amount : intMember(carried[index], "quantity", 1) + amount;
    if (next <= 0) carried.erase(carried.begin() + index);
    else carried[index]["quantity"] = next;
    return finish(character, catalog, true);
}

}   // namespace

SheetResult adjustQuantity(CharacterDocument& character, const std::string& itemId, int delta, const std::string& instanceId, const ItemCatalog* catalog) {
    return changeQuantity(character, itemId, instanceId, catalog, false, delta);
}

SheetResult setQuantity(CharacterDocument& character, const std::string& itemId, int quantity, const std::string& instanceId, const ItemCatalog* catalog) {
    return changeQuantity(character, itemId, instanceId, catalog, true, quantity);
}

SheetResult setCurrency(CharacterDocument& character, const Coins& coins, const ItemCatalog* catalog) {
    OrderedJson& inv = inventoryOf(character.entity());
    // set in place: a member the app does not know of the same record stays
    OrderedJson& currency = objectAt(inv, "currency");
    currency["pp"] = coins.pp;
    currency["gp"] = coins.gp;
    currency["ep"] = coins.ep;
    currency["sp"] = coins.sp;
    currency["cp"] = coins.cp;
    return finish(character, catalog, true);
}

// ── conditions ───────────────────────────────────────────────────────────────────────────────────────────────────────────────

SheetResult applyCondition(CharacterDocument& character, const std::string& conditionId, const std::optional<ConditionDuration>& duration,
                           const ItemCatalog* catalog, const std::string& sourceId) {
    OrderedJson& entity = character.entity();
    OrderedJson features = OrderedJson::array();
    if (catalog) {
        if (const OrderedJson* record = catalog->findCondition(conditionId, textMember(entity, "rulesetId"))) {
            if (record->contains("features") && (*record)["features"].is_array()) features = (*record)["features"];
        }
    }
    OrderedJson timed = nullptr;
    if (duration) timed = OrderedJson{{"unit", duration->unit}, {"remaining", duration->remaining}};

    const OrderedJson before = entity;
    applyConditionTo(entity, conditionId, sourceId, features, timed);
    const bool changed = entity != before;
    return finish(character, catalog, changed, changed ? std::string() : "It is already on the character, or they are immune.");
}

SheetResult removeCondition(CharacterDocument& character, const std::string& conditionId, const ItemCatalog* catalog) {
    OrderedJson& entity = character.entity();
    const OrderedJson before = entity;
    removeConditionFrom(entity, conditionId);
    return finish(character, catalog, entity != before);
}

SheetResult reduceExhaustion(CharacterDocument& character, const ItemCatalog* catalog) {
    OrderedJson& monitor = objectAt(character.entity(), "conditionMonitor");
    const int level = intMember(monitor, "exhaustion", 0);
    monitor["exhaustion"] = std::max(0, level - 1);
    return finish(character, catalog, level > 0);
}

SheetResult tickDurations(CharacterDocument& character, const ItemCatalog* catalog) {
    // one round off every condition that is counted in rounds; one that runs out goes with its features (core/mechanics/Timed.h). Minutes, hours and
    // "until rest" are never counted here, and "permanent" is never counted at all.
    mechanics::countDown(character.entity(), conditionLayout(), "rounds");
    return finish(character, catalog, true);
}

SheetResult setFlag(CharacterDocument& character, const std::string& flag, bool value, const ItemCatalog* catalog) {
    OrderedJson& monitor = objectAt(character.entity(), "conditionMonitor");
    objectAt(monitor, "flags")[flag] = value;
    return finish(character, catalog, true);
}

// ── notes ────────────────────────────────────────────────────────────────────────────────────────────────────────────────────

Notes readNotes(const OrderedJson& entity) {
    Notes out;
    const OrderedJson* raw = entity.is_object() && entity.contains("notes") ? &entity["notes"] : nullptr;
    if (!raw || !raw->is_string()) return out;
    const std::string text = raw->get<std::string>();
    const OrderedJson parsed = tryParseJson(text);
    if (parsed.is_discarded() || !parsed.is_object()) {
        out.backstory = text;
        return out;
    }
    auto read = [&](const char* key, std::string& into, const char* stamp, std::optional<int64_t>& when) {
        into = textMember(parsed, key);
        const auto it = parsed.find(stamp);
        if (it != parsed.end() && it->is_number()) when = static_cast<int64_t>(it->get<double>());
    };
    read("backstory", out.backstory, "backstoryUpdatedAt", out.backstoryUpdatedAt);
    read("sessionNotes", out.sessionNotes, "sessionNotesUpdatedAt", out.sessionNotesUpdatedAt);
    read("personalNotes", out.personalNotes, "personalNotesUpdatedAt", out.personalNotesUpdatedAt);
    return out;
}

SheetResult setNote(CharacterDocument& character, const std::string& field, const std::string& text, int64_t nowMs, const ItemCatalog* catalog) {
    if (field != "backstory" && field != "sessionNotes" && field != "personalNotes") {
        return finish(character, catalog, false, "That is not one of the notes.");
    }
    OrderedJson& entity = character.entity();
    Notes now = readNotes(entity);
    // the same shape the phone app writes: the three notes, then each stamp that exists
    if (field == "backstory") {
        now.backstory = text;
        now.backstoryUpdatedAt = nowMs;
    } else if (field == "sessionNotes") {
        now.sessionNotes = text;
        now.sessionNotesUpdatedAt = nowMs;
    } else {
        now.personalNotes = text;
        now.personalNotesUpdatedAt = nowMs;
    }
    OrderedJson out = OrderedJson::object();
    out["backstory"] = now.backstory;
    out["sessionNotes"] = now.sessionNotes;
    out["personalNotes"] = now.personalNotes;
    if (now.backstoryUpdatedAt) out["backstoryUpdatedAt"] = *now.backstoryUpdatedAt;
    if (now.sessionNotesUpdatedAt) out["sessionNotesUpdatedAt"] = *now.sessionNotesUpdatedAt;
    if (now.personalNotesUpdatedAt) out["personalNotesUpdatedAt"] = *now.personalNotesUpdatedAt;
    entity["notes"] = out.dump();
    return finish(character, catalog, true);
}

// ── prepared spells ──────────────────────────────────────────────────────────────────────────────────────────────────────────

bool isPreparedCaster(const OrderedJson& entity, const ItemCatalog* catalog) {
    if (!catalog || !entity.is_object()) return false;
    std::vector<std::string> classIds;
    const OrderedJson* identity = entity.contains("identity") && entity["identity"].is_object() ? &entity["identity"] : nullptr;
    if (identity && identity->contains("classes") && (*identity)["classes"].is_array() && !(*identity)["classes"].empty()) {
        for (const auto& c : (*identity)["classes"]) classIds.push_back(textMember(c, "classId"));
    } else if (identity) {
        classIds.push_back(textMember(*identity, "classId"));
    }
    for (const auto& id : classIds) {
        if (id.empty()) continue;
        const OrderedJson* def = catalog->findClass(id);
        if (!def) continue;
        const std::string policy = textMember(*def, "spellPreparationPolicy");
        if (policy == "spellbook_prepared" || policy == "full_list_prepared") return true;
    }
    return false;
}

SheetResult togglePrepared(CharacterDocument& character, const std::string& spellId, const ItemCatalog* catalog) {
    OrderedJson& entity = character.entity();
    if (!entity.contains("spellcasting") || !entity["spellcasting"].is_object()) {
        return finish(character, catalog, false, "This character does not cast spells.");
    }
    if (!isPreparedCaster(entity, catalog)) {
        return finish(character, catalog, false, "This character knows their spells instead of preparing them.");
    }
    const OrderedJson* spell = catalog ? catalog->findSpell(spellId, textMember(entity, "rulesetId")) : nullptr;
    if (spell && intMember(*spell, "level", 0) == 0) {
        return finish(character, catalog, false, "A cantrip is always ready; it is not prepared.");
    }
    OrderedJson& prepared = arrayAt(entity["spellcasting"], "prepared");
    for (size_t i = 0; i < prepared.size(); ++i) {
        if (prepared[i].is_string() && prepared[i].get<std::string>() == spellId) {
            prepared.erase(prepared.begin() + i);
            return finish(character, catalog, true, "unprepared");
        }
    }
    prepared.push_back(spellId);
    return finish(character, catalog, true, "prepared");
}

// ── death saves ──────────────────────────────────────────────────────────────────────────────────────────────────────────────

SheetResult recordDeathSave(CharacterDocument& character, bool success, const ItemCatalog* catalog) {
    OrderedJson& resources = objectAt(character.entity(), "resources");
    OrderedJson& saves = objectAt(resources, "deathSaves");
    if (intMember(objectAt(resources, "hp"), "current", 0) != 0) {
        return finish(character, catalog, false, "Death saves are only made at 0 hit points.");
    }
    if (truthyOf(saves, "stable") || intMember(saves, "failures", 0) >= 3) {
        return finish(character, catalog, false, truthyOf(saves, "stable") ? "The character is stable." : "The character has died.");
    }
    if (success) saves["successes"] = std::min(3, intMember(saves, "successes", 0) + 1);
    else saves["failures"] = std::min(3, intMember(saves, "failures", 0) + 1);
    saves["stable"] = intMember(saves, "successes", 0) >= 3;
    return finish(character, catalog, true);
}

SheetResult setDeathSaves(CharacterDocument& character, int successes, int failures, const ItemCatalog* catalog) {
    OrderedJson& resources = objectAt(character.entity(), "resources");
    OrderedJson& saves = objectAt(resources, "deathSaves");
    saves["successes"] = successes;
    saves["failures"] = failures;
    saves["stable"] = successes >= 3;
    return finish(character, catalog, true);
}

// ── loadouts ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {

// Where an instance currently sits: "carried" or "equipped", and its itemId. Empty itemId means it isn't on the character at all.
struct InstanceLocation {
    std::string itemId;
    std::string list;   // "carried" | "equipped" | ""
};

InstanceLocation locate(OrderedJson& inv, const std::string& instanceId) {
    for (const char* list : {"carried", "equipped"}) {
        for (const auto& row : inv[list]) {
            if (textMember(row, "id") == instanceId) return {textMember(row, "itemId"), list};
        }
    }
    return {};
}

}   // namespace

void captureLoadout(CharacterDocument& character, IdSource& ids, const std::string& name) {
    OrderedJson& entity = character.entity();
    OrderedJson& inv = inventoryOf(entity);
    mechanics::Group worn{"equippedItemInstanceIds", {}};
    for (const auto& row : inv["equipped"]) worn.members.push_back(textMember(row, "id"));

    mechanics::Group prepared{"preparedSpellIds", {}};
    if (entity.contains("spellcasting") && entity["spellcasting"].is_object() && entity["spellcasting"].contains("prepared") &&
        entity["spellcasting"]["prepared"].is_array()) {
        for (const auto& id : entity["spellcasting"]["prepared"]) {
            if (id.is_string()) prepared.members.push_back(id.get<std::string>());
        }
    }

    const int64_t now =
        static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
    mechanics::captureLoadout(entity, "loadouts", itemInstanceId(ids), name, now, {worn, prepared});
}

SheetResult applyLoadout(CharacterDocument& character, IdSource& ids, const std::string& loadoutId, const ItemCatalog* catalog) {
    OrderedJson& entity = character.entity();
    const OrderedJson* loadout = mechanics::findLoadout(entity, "loadouts", loadoutId);
    if (!loadout) return finish(character, catalog, false, "That loadout no longer exists.");
    const OrderedJson saved = *loadout;   // copy: applying below mutates entity, which would invalidate the pointer

    const std::vector<std::string> wornWanted = mechanics::membersOf(saved, "equippedItemInstanceIds");
    const std::set<std::string> wanted(wornWanted.begin(), wornWanted.end());

    // what is worn now, and which item each instance is: the changes are worked out first, since equipItem/unequipItem mutate the same inventory arrays
    std::vector<std::string> wornNow;
    std::map<std::string, std::string> itemOf;   // instanceId -> itemId
    {
        OrderedJson& inv = inventoryOf(entity);
        for (const auto& row : inv["equipped"]) {
            wornNow.push_back(textMember(row, "id"));
            itemOf[textMember(row, "id")] = textMember(row, "itemId");
        }
    }
    const mechanics::Switches change = mechanics::switchesFor(wornNow, wanted);
    for (const auto& instanceId : change.off) unequipItem(character, itemOf[instanceId], instanceId, catalog);

    // what is wanted and not worn is put on if it is still carried (an item since gone is passed over)
    std::vector<std::pair<std::string, std::string>> toEquip;   // {itemId, instanceId}
    {
        OrderedJson& inv = inventoryOf(entity);
        for (const auto& id : change.on) {
            const InstanceLocation where = locate(inv, id);
            if (where.list == "carried") toEquip.emplace_back(where.itemId, id);
        }
    }
    for (const auto& [itemId, instanceId] : toEquip) equipItem(character, ids, itemId, instanceId, catalog);

    // prepared spells: the loadout's list, minus anything no longer known
    if (entity.contains("spellcasting") && entity["spellcasting"].is_object()) {
        std::set<std::string> known;
        if (entity["spellcasting"].contains("known") && entity["spellcasting"]["known"].is_array()) {
            for (const auto& id : entity["spellcasting"]["known"]) {
                if (id.is_string()) known.insert(id.get<std::string>());
            }
        }
        OrderedJson prepared = OrderedJson::array();
        for (const auto& id : mechanics::membersOf(saved, "preparedSpellIds")) {
            if (known.count(id)) prepared.push_back(id);
        }
        entity["spellcasting"]["prepared"] = prepared;
    }

    return finish(character, catalog, true, "Loadout \"" + textMember(saved, "name") + "\" applied.");
}

bool deleteLoadout(CharacterDocument& character, const std::string& loadoutId) { return mechanics::deleteLoadout(character.entity(), "loadouts", loadoutId); }

}   // namespace grimoire
