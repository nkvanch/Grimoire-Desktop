#include "core/ruleset/dnd5e/rules/Infusions.h"
#include "core/io/JsonMembers.h"
#include "core/mechanics/ChoiceLedger.h"
#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Rest.h"

#include <algorithm>
#include <set>

namespace grimoire {

namespace {

// what an effect is aimed at until the person picks a damage type for it
constexpr const char* kChooseDamageType = "__CHOOSE_DAMAGE_TYPE__";

std::vector<std::string> knownIds(const OrderedJson& entity) {
    std::vector<std::string> out;
    for (const auto& id : arrayOrEmpty(entity, "knownInfusionIds"))
        if (id.is_string()) out.push_back(id.get<std::string>());
    return out;
}

// the words of a text in small letters, each without a final s
std::set<std::string> wordsOf(const std::string& text) {
    std::set<std::string> out;
    std::string word;
    for (const char c : text + " ") {
        const char small = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
        if (small >= 'a' && small <= 'z') {
            word += small;
            continue;
        }
        if (!word.empty() && word.back() == 's') word.pop_back();
        if (!word.empty()) out.insert(word);
        word.clear();
    }
    return out;
}

bool knows(const OrderedJson& entity, const std::string& id) {
    const auto ids = knownIds(entity);
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

void setKnown(OrderedJson& entity, const std::vector<std::string>& ids) { entity["knownInfusionIds"] = ids; }

// a choice that has taught infusions
bool taught(const OrderedJson& choice) { return truthyMember(choice, "resolved") && textMember(objectOrEmpty(choice, "definition"), "kind") == "infusion"; }

// every owned copy, worn first, until `visit` returns true
template <typename Entity, typename Visit> void eachOwned(Entity& entity, Visit visit) {
    if (!entity.contains("inventory") || !entity["inventory"].is_object()) return;
    auto& inventory = entity["inventory"];
    for (const char* list : {"equipped", "carried"}) {
        if (!inventory.contains(list) || !inventory[list].is_array()) continue;
        for (auto& copy : inventory[list])
            if (visit(copy)) return;
    }
}

OrderedJson* ownedCopy(OrderedJson& entity, const std::string& instanceId) {
    OrderedJson* found = nullptr;
    eachOwned(entity, [&](OrderedJson& copy) {
        if (instanceId.empty() || textMember(copy, "id") != instanceId) return false;
        found = &copy;
        return true;
    });
    return found;
}

void takeOff(OrderedJson& copy) {
    const std::string featureId = "infusion_" + textMember(copy, "infusedWith");
    copy["infusedWith"] = nullptr;
    if (!copy.contains("features") || !copy["features"].is_array()) return;
    OrderedJson kept = OrderedJson::array();
    for (const auto& f : copy["features"])
        if (textMember(f, "id") != featureId) kept.push_back(f);
    copy["features"] = kept;
}

void takeOffEverywhere(OrderedJson& entity, const std::string& infusionId) {
    eachOwned(entity, [&](OrderedJson& copy) {
        if (textMember(copy, "infusedWith") == infusionId) takeOff(copy);
        return false;
    });
}

// what a pack's record says of an infusion; known by its id alone when its pack is not installed
KnownInfusion describe(const std::string& id, const ItemCatalog* catalog) {
    KnownInfusion k;
    k.id = k.name = id;
    const OrderedJson* record = catalog ? catalog->findInfusion(id) : nullptr;
    if (!record) return k;
    k.name = textMember(*record, "name", id);
    k.description = textMember(*record, "description");
    k.itemType = textMember(*record, "itemType");
    k.minLevel = intMember(*record, "minLevel");
    const OrderedJson* feature = objectMember(*record, "feature");
    k.applied = feature != nullptr;
    k.homebrew = catalog->isHomebrew(kInfusionRecord, id);
    if (feature)
        for (const auto& e : arrayOrEmpty(*feature, "effects")) k.asksDamageType = k.asksDamageType || textMember(e, "target") == kChooseDamageType;
    return k;
}

bool isOffered(const std::vector<KnownInfusion>& offered, const std::string& id) {
    return std::any_of(offered.begin(), offered.end(), [&](const KnownInfusion& o) { return o.id == id; });
}

std::string nameOfInfusion(const std::string& id, const ItemCatalog* catalog) {
    const OrderedJson* record = catalog ? catalog->findInfusion(id) : nullptr;
    return record ? textMember(*record, "name", id) : id;
}

SheetResult ended(CharacterDocument& character, const ItemCatalog* catalog, bool changed, std::string note = {}) {
    reconcileEntity(character, catalog);
    SheetResult r;
    r.changed = changed;
    r.note = std::move(note);
    return r;
}

} // namespace

int infusionLevel(const OrderedJson& entity, const ItemCatalog* catalog) {
    if (const auto infuser = catalog ? classTableEntry(entity, "infusedItemsByLevel", *catalog) : std::nullopt) return infuser->level;
    return characterLevel(entity);
}

int infusionCapacity(const OrderedJson& entity, const ItemCatalog* catalog) {
    int items = catalog ? classTableNumber(entity, "infusedItemsByLevel", *catalog).value_or(0) : 0;
    for (const auto& a : activeEffectsOfEntity(entity, catalog))
        if (textMember(a.effect, "target") == "infusion_capacity" && textMember(a.effect, "operation") == "add") items += intMember(a.effect, "value");
    return std::max(0, items);
}

int infusedItemCount(const OrderedJson& entity) {
    int count = 0;
    eachOwned(entity, [&](const OrderedJson& copy) {
        if (!textMember(copy, "infusedWith").empty()) ++count;
        return false;
    });
    return count;
}

int infusionLimit(const OrderedJson& entity) {
    int limit = 0;
    for (const auto& c : arrayOrEmpty(entity, "choices"))
        if (taught(c)) limit += intMember(c["definition"], "count");
    return limit;
}

std::vector<KnownInfusion> knownInfusions(const OrderedJson& entity, const ItemCatalog* catalog) {
    std::vector<KnownInfusion> out;
    for (const std::string& id : knownIds(entity)) {
        KnownInfusion k = describe(id, catalog);
        eachOwned(entity, [&](const OrderedJson& copy) {
            if (textMember(copy, "infusedWith") != id) return false;
            k.instanceId = textMember(copy, "id");
            k.itemId = textMember(copy, "itemId");
            return true;
        });
        out.push_back(std::move(k));
    }
    return out;
}

std::vector<KnownInfusion> learnableInfusions(const OrderedJson& entity, const ItemCatalog& catalog) {
    const int level = infusionLevel(entity, &catalog);
    std::vector<KnownInfusion> out;
    for (const OrderedJson* record : catalog.infusions()) {
        KnownInfusion k = describe(textMember(*record, "id"), &catalog);
        if (k.minLevel <= level && !knows(entity, k.id)) out.push_back(std::move(k));
    }
    return out;
}

bool itemEffectReached(const OrderedJson& effect, const OrderedJson& feature, const OrderedJson& entity, const ItemCatalog* catalog) {
    const int from = intMember(effect, "minLevel");
    if (from <= 0) return true;
    const bool ofAnInfusion = textMember(feature, "id").rfind("infusion_", 0) == 0;
    return (ofAnInfusion ? infusionLevel(entity, catalog) : characterLevel(entity)) >= from;
}

bool infusionFits(const std::string& itemType, const OrderedJson* item, const dnd5e::Vocabulary* vocabulary) {
    static const std::set<std::string> kNotAKind = {"wondrou", "item", "suit", "the", "with", "property", "and", "that"};
    const std::set<std::string> said = wordsOf(itemType);
    if (said.empty() || said.count("any")) return true;
    if (!item) return false;
    const ItemEntry entry = itemEntryOf(*item);
    if (armorWeightOf(entry, vocabulary) != ArmorWeight::None) return said.count("armor") > 0;
    if (isShield(entry)) return said.count("shield") > 0;
    if (isWeapon(entry, vocabulary)) {
        const auto has = [&](const std::string& property) {
            return std::any_of(entry.properties.begin(), entry.properties.end(), [&](const std::string& p) { return wordsOf(p).count(property) > 0; });
        };
        return said.count("weapon") && (!said.count("ammunition") || has("ammunition")) && (!said.count("thrown") || has("thrown"));
    }
    const std::set<std::string> named = wordsOf(entry.name);
    return std::any_of(said.begin(), said.end(), [&](const std::string& w) { return w.size() > 2 && !kNotAKind.count(w) && named.count(w); });
}

ChoiceResult applyInfusionChoice(CharacterDocument& character, const std::string& choiceId, const std::vector<std::string>& infusionIds,
                                 const ItemCatalog& catalog) {
    ChoiceResult result;
    OrderedJson& entity = character.entity();
    const OrderedJson* pending = mechanics::findChoice(entity, "choices", choiceId);
    if (!pending || truthyMember(*pending, "resolved")) {
        result.note = "That choice is not pending on this character.";
        return result;
    }
    const auto offered = learnableInfusions(entity, catalog);
    const size_t asked = std::min(static_cast<size_t>(std::max(0, intMember(objectOrEmpty(*pending, "definition"), "count"))), offered.size());
    if (infusionIds.size() != asked) {
        result.note = "Pick " + std::to_string(asked) + (asked == 1 ? " infusion." : " infusions.");
        return result;
    }
    if (std::set<std::string>(infusionIds.begin(), infusionIds.end()).size() != infusionIds.size()) {
        result.note = "The same infusion is picked twice.";
        return result;
    }
    for (const auto& id : infusionIds) {
        if (isOffered(offered, id)) continue;
        result.note = nameOfInfusion(id, &catalog) + " cannot be learned now.";
        return result;
    }
    auto ids = knownIds(entity);
    ids.insert(ids.end(), infusionIds.begin(), infusionIds.end());
    setKnown(entity, ids);
    mechanics::markChoiceMade(entity, "choices", choiceId, infusionIds);
    reconcileEntity(character, &catalog);
    result.done = true;
    return result;
}

SheetResult learnInfusion(CharacterDocument& character, const std::string& infusionId, const ItemCatalog* catalog) {
    OrderedJson& entity = character.entity();
    if (!catalog || !isOffered(learnableInfusions(entity, *catalog), infusionId))
        return ended(character, catalog, false, nameOfInfusion(infusionId, catalog) + " cannot be learned now.");
    auto ids = knownIds(entity);
    ids.push_back(infusionId);
    setKnown(entity, ids);
    if (entity.contains("choices") && entity["choices"].is_array()) {
        for (auto& c : entity["choices"]) {
            if (!taught(c) || static_cast<int>(arrayOrEmpty(c, "selections").size()) >= intMember(c["definition"], "count")) continue;
            c["selections"].push_back(infusionId);
            break;
        }
    }
    return ended(character, catalog, true);
}

SheetResult forgetInfusion(CharacterDocument& character, const std::string& infusionId, const ItemCatalog* catalog) {
    OrderedJson& entity = character.entity();
    if (!knows(entity, infusionId)) return ended(character, catalog, false, "That infusion is not known.");
    takeOffEverywhere(entity, infusionId);
    auto without = [&](const OrderedJson& list) {
        OrderedJson out = OrderedJson::array();
        for (const auto& id : list)
            if (!id.is_string() || id.get<std::string>() != infusionId) out.push_back(id);
        return out;
    };
    entity["knownInfusionIds"] = without(entity["knownInfusionIds"]);
    if (entity.contains("choices") && entity["choices"].is_array())
        for (auto& c : entity["choices"])
            if (taught(c)) c["selections"] = without(arrayOrEmpty(c, "selections"));
    return ended(character, catalog, true);
}

SheetResult swapInfusion(CharacterDocument& character, const std::string& infusionId, const std::string& otherId, const ItemCatalog* catalog) {
    OrderedJson& entity = character.entity();
    if (!knows(entity, infusionId)) return ended(character, catalog, false, "That infusion is not known.");
    if (!catalog || !isOffered(learnableInfusions(entity, *catalog), otherId))
        return ended(character, catalog, false, nameOfInfusion(otherId, catalog) + " cannot be learned now.");
    takeOffEverywhere(entity, infusionId);
    auto swapped = [&](OrderedJson& list) {
        for (auto& id : list)
            if (id.is_string() && id.get<std::string>() == infusionId) id = otherId;
    };
    swapped(entity["knownInfusionIds"]);
    if (entity.contains("choices") && entity["choices"].is_array())
        for (auto& c : entity["choices"])
            if (textMember(objectOrEmpty(c, "definition"), "kind") == "infusion" && c.contains("selections")) swapped(c["selections"]);
    return ended(character, catalog, true);
}

SheetResult infuseItem(CharacterDocument& character, const std::string& instanceId, const std::string& infusionId, const std::string& damageType,
                       const ItemCatalog* catalog) {
    OrderedJson& entity = character.entity();
    auto refuse = [&](std::string why) { return ended(character, catalog, false, std::move(why)); };
    auto itemName = [&](const std::string& itemId) {
        const OrderedJson* item = catalog ? catalog->find(itemId) : nullptr;
        return item ? textMember(*item, "name", itemId) : itemId;
    };
    const OrderedJson* record = catalog ? catalog->findInfusion(infusionId) : nullptr;
    const std::string name = nameOfInfusion(infusionId, catalog);
    if (!record || !knows(entity, infusionId)) return refuse(name + " is not an infusion this character knows.");
    const int from = intMember(*record, "minLevel");
    if (from > infusionLevel(entity, catalog)) return refuse(name + " is for level " + std::to_string(from) + ".");
    std::string place;
    for (const auto& k : knownInfusions(entity, catalog))
        if (k.id == infusionId) place = k.itemId;
    if (!place.empty()) return refuse(name + " is on your " + itemName(place) + ". Take it off there first.");
    OrderedJson* copy = ownedCopy(entity, instanceId);
    if (!copy) return refuse("That item is not in the bag.");
    if (!textMember(*copy, "infusedWith").empty()) return refuse(itemName(textMember(*copy, "itemId")) + " carries an infusion already.");
    if (const int infused = infusedItemCount(entity), most = infusionCapacity(entity, catalog); infused >= most)
        return refuse(most == 0 ? std::string("This character cannot infuse items yet.")
                                : std::to_string(infused) + (infused == 1 ? " item is" : " items are") +
                                      " infused, which is all you can have at once. Take one off first.");
    if (const OrderedJson* feature = objectMember(*record, "feature")) {
        OrderedJson own = *feature;
        own["id"] = "infusion_" + infusionId;   // the id it is taken off by
        if (own.contains("effects") && own["effects"].is_array()) {
            for (auto& e : own["effects"]) {
                if (textMember(e, "target") != kChooseDamageType) continue;
                if (damageType.empty()) return refuse("Pick the damage type " + name + " guards against.");
                e["target"] = damageType;
            }
        }
        if (!copy->contains("features") || !(*copy)["features"].is_array()) (*copy)["features"] = OrderedJson::array();
        (*copy)["features"].push_back(std::move(own));
    }
    (*copy)["infusedWith"] = infusionId;
    return ended(character, catalog, true);
}

SheetResult takeInfusionOff(CharacterDocument& character, const std::string& instanceId, const ItemCatalog* catalog) {
    OrderedJson* copy = ownedCopy(character.entity(), instanceId);
    if (!copy || textMember(*copy, "infusedWith").empty()) return ended(character, catalog, false, "That item carries no infusion.");
    takeOff(*copy);
    return ended(character, catalog, true);
}

} // namespace grimoire
