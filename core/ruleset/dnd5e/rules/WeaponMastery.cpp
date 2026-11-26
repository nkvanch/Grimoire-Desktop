#include "core/ruleset/dnd5e/rules/WeaponMastery.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/EffectPipeline.h"

#include <algorithm>
#include <cctype>
#include <set>

namespace grimoire {

namespace {

// the same id normalisation as masteryEntryFor: lowercase, non-alphanumeric runs collapsed to one underscore, trimmed
std::string normalizeWeaponId(const std::string& idOrName) {
    std::string out;
    for (char c : idOrName) {
        if (std::isalnum(static_cast<unsigned char>(c))) {
            out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        } else if (!out.empty() && out.back() != '_') {
            out += '_';
        }
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}

WeaponMasteryEntry w(const char* name, WeaponCategory category, WeaponKind kind, const char* mastery, std::vector<std::string> properties) {
    WeaponMasteryEntry e;
    e.name = name;
    e.id = normalizeWeaponId(name);
    e.category = category;
    e.kind = kind;
    e.mastery = mastery;
    e.properties = std::move(properties);
    return e;
}

bool isEligibleForMastery(const WeaponMasteryEntry& entry, const std::string& rule) {
    if (rule == "melee") return entry.kind == WeaponKind::Melee;
    if (rule == "finesse_or_light") {
        return entry.category == WeaponCategory::Simple || std::find(entry.properties.begin(), entry.properties.end(), "finesse") != entry.properties.end() ||
               std::find(entry.properties.begin(), entry.properties.end(), "light") != entry.properties.end();
    }
    return true;   // "any"
}

std::string lowered(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// The books' weapon kinds, then each pack weapon type (packWeapons, core/ruleset/dnd5e/content/Items.h) whose item carries a property
// "mastery: <one of the 8>" (the books' 2024 Musket and Pistol carry theirs the same way); its finesse, light and the rest come from the
// item too. The phone app does the same (the phone app).
std::vector<WeaponMasteryEntry> masteryEntries(const CharacterDocument& character, const ItemCatalog* items) {
    std::vector<WeaponMasteryEntry> out = weaponMasteryTable();
    if (!items) return out;
    for (const auto& pack : packWeapons(*items, textMember(character.entity(), "rulesetId"))) {
        const OrderedJson& item = *pack.item;
        if (!item.contains("properties") || !item["properties"].is_array()) continue;
        WeaponMasteryEntry e;
        for (const auto& p : item["properties"]) {
            if (!p.is_string()) continue;
            const std::string property = lowered(p.get<std::string>());
            if (property.rfind("mastery:", 0) == 0) {
                const auto start = property.find_first_not_of(' ', 8);
                e.mastery = start == std::string::npos ? std::string() : property.substr(start);
            } else {
                e.properties.push_back(property);
            }
        }
        if (!masteryRuleText().count(e.mastery)) continue;
        e.id = pack.type.id;
        e.name = pack.type.name;
        e.itemId = textMember(item, "id");
        e.category = pack.type.martial ? WeaponCategory::Martial : WeaponCategory::Simple;
        e.kind = pack.type.ranged ? WeaponKind::Ranged : WeaponKind::Melee;
        out.push_back(e);
    }
    return out;
}

bool truthyJson(const OrderedJson& value) {
    if (value.is_null()) return false;
    if (value.is_boolean()) return value.get<bool>();
    if (value.is_number()) return value.get<double>() != 0;
    if (value.is_string()) return !value.get<std::string>().empty();
    return true;
}

} // namespace

const std::vector<WeaponMasteryEntry>& weaponMasteryTable() {
    using C = WeaponCategory;
    using K = WeaponKind;
    static const std::vector<WeaponMasteryEntry> table = {
        // Simple melee
        w("Club", C::Simple, K::Melee, "slow", {"light"}),
        w("Dagger", C::Simple, K::Melee, "nick", {"finesse", "light", "thrown"}),
        w("Greatclub", C::Simple, K::Melee, "push", {"two-handed"}),
        w("Handaxe", C::Simple, K::Melee, "vex", {"light", "thrown"}),
        w("Javelin", C::Simple, K::Melee, "slow", {"thrown"}),
        w("Light Hammer", C::Simple, K::Melee, "nick", {"light", "thrown"}),
        w("Mace", C::Simple, K::Melee, "sap", {}),
        w("Quarterstaff", C::Simple, K::Melee, "topple", {"versatile"}),
        w("Sickle", C::Simple, K::Melee, "nick", {"light"}),
        w("Spear", C::Simple, K::Melee, "sap", {"thrown", "versatile"}),
        // Simple ranged
        w("Dart", C::Simple, K::Ranged, "vex", {"finesse", "thrown"}),
        w("Light Crossbow", C::Simple, K::Ranged, "slow", {"ammunition", "loading", "two-handed"}),
        w("Shortbow", C::Simple, K::Ranged, "vex", {"ammunition", "two-handed"}),
        w("Sling", C::Simple, K::Ranged, "slow", {"ammunition"}),
        // Martial melee
        w("Battleaxe", C::Martial, K::Melee, "topple", {"versatile"}),
        w("Flail", C::Martial, K::Melee, "sap", {}),
        w("Glaive", C::Martial, K::Melee, "graze", {"heavy", "reach", "two-handed"}),
        w("Greataxe", C::Martial, K::Melee, "cleave", {"heavy", "two-handed"}),
        w("Greatsword", C::Martial, K::Melee, "graze", {"heavy", "two-handed"}),
        w("Halberd", C::Martial, K::Melee, "cleave", {"heavy", "reach", "two-handed"}),
        w("Lance", C::Martial, K::Melee, "topple", {"heavy", "reach", "two-handed"}),
        w("Longsword", C::Martial, K::Melee, "sap", {"versatile"}),
        w("Maul", C::Martial, K::Melee, "topple", {"heavy", "two-handed"}),
        w("Morningstar", C::Martial, K::Melee, "sap", {}),
        w("Pike", C::Martial, K::Melee, "push", {"heavy", "reach", "two-handed"}),
        w("Rapier", C::Martial, K::Melee, "vex", {"finesse"}),
        w("Scimitar", C::Martial, K::Melee, "nick", {"finesse", "light"}),
        w("Shortsword", C::Martial, K::Melee, "vex", {"finesse", "light"}),
        w("Trident", C::Martial, K::Melee, "topple", {"thrown", "versatile"}),
        w("Warhammer", C::Martial, K::Melee, "push", {"versatile"}),
        w("War Pick", C::Martial, K::Melee, "sap", {"versatile"}),
        w("Whip", C::Martial, K::Melee, "slow", {"finesse", "reach"}),
        // Martial ranged
        w("Blowgun", C::Martial, K::Ranged, "vex", {"ammunition", "loading"}),
        w("Hand Crossbow", C::Martial, K::Ranged, "vex", {"ammunition", "light", "loading"}),
        w("Heavy Crossbow", C::Martial, K::Ranged, "push", {"ammunition", "heavy", "loading", "two-handed"}),
        w("Longbow", C::Martial, K::Ranged, "slow", {"ammunition", "heavy", "two-handed"}),
        w("Musket", C::Martial, K::Ranged, "slow", {"ammunition", "loading", "two-handed"}),
        w("Pistol", C::Martial, K::Ranged, "vex", {"ammunition", "loading"}),
    };
    return table;
}

const WeaponMasteryEntry* weaponMasteryEntryFor(const std::string& idOrName) {
    if (idOrName.empty()) return nullptr;
    const std::string normalized = normalizeWeaponId(idOrName);
    for (const auto& e : weaponMasteryTable()) {
        if (e.id == normalized) return &e;
    }
    return nullptr;
}

const std::map<std::string, std::string>& masteryRuleText() {
    static const std::map<std::string, std::string> rules = {
        {"cleave", "If you hit a creature with a melee attack roll using this weapon, you can make a melee attack roll with the "
                   "weapon against a second creature within 5 feet of the first that is also within your reach. On a hit, the "
                   "second creature takes the weapon's damage, but don't add your ability modifier to that damage unless that "
                   "modifier is negative. You can make this extra attack only once per turn."},
        {"graze", "If your attack roll with this weapon misses a creature, you can deal damage to that creature equal to the "
                  "ability modifier you used to make the attack roll. This damage is the same type dealt by the weapon, and the "
                  "damage can be increased only by increasing the ability modifier."},
        {"nick", "When you make the extra attack of the Light property, you can make it as part of the Attack action instead of "
                 "as a Bonus Action. You can make this extra attack only once per turn."},
        {"push", "If you hit a creature with this weapon, you can push the creature up to 10 feet straight away from yourself if "
                 "it is Large or smaller."},
        {"sap", "If you hit a creature with this weapon, that creature has Disadvantage on its next attack roll before the start "
                "of your next turn."},
        {"slow", "If you hit a creature with this weapon and deal damage to it, you can reduce its Speed by 10 feet until the "
                 "start of your next turn. If the creature is hit more than once by weapons that have this property, the Speed "
                 "reduction doesn't exceed 10 feet."},
        {"topple", "If you hit a creature with this weapon, you can force the creature to make a Constitution saving throw (DC 8 "
                   "plus the ability modifier used to make the attack roll and your Proficiency Bonus). On a failed save, the "
                   "creature has the Prone condition."},
        {"vex", "If you hit a creature with this weapon and deal damage to the creature, you have Advantage on your next attack "
                "roll against that creature before the end of your next turn."},
    };
    return rules;
}

int weaponMasteryCapacity(const CharacterDocument& character, const ItemCatalog* items) {
    int total = 0;
    for (const auto& view : activeEffectsOf(character, items)) {
        const OrderedJson& e = view.effect;
        if (textMember(e, "type") == "stat_modifier" && textMember(e, "target") == "weapon_mastery_slots" && textMember(e, "operation") == "add" &&
            e.contains("value") && e["value"].is_number()) {
            total += static_cast<int>(e["value"].get<double>());
        }
    }
    return total;
}

std::vector<std::string> weaponMasteryRules(const CharacterDocument& character, const ItemCatalog* items) {
    static const std::string prefix = "weapon_mastery_rule:";
    std::set<std::string> rules;
    for (const auto& view : activeEffectsOf(character, items)) {
        const OrderedJson& e = view.effect;
        if (textMember(e, "type") != "stat_modifier" || textMember(e, "operation") != "set") continue;
        const std::string target = textMember(e, "target");
        if (target.rfind(prefix, 0) != 0) continue;
        if (e.contains("value") && truthyJson(e["value"])) rules.insert(target.substr(prefix.size()));
    }
    return {rules.begin(), rules.end()};
}

std::vector<WeaponMasteryEntry> eligibleMasteryWeapons(const CharacterDocument& character, const ItemCatalog* items) {
    const auto rules = weaponMasteryRules(character, items);
    std::vector<WeaponMasteryEntry> out;
    if (rules.empty()) return out;
    for (const auto& entry : masteryEntries(character, items)) {
        for (const auto& rule : rules) {
            if (isEligibleForMastery(entry, rule)) {
                out.push_back(entry);
                break;
            }
        }
    }
    return out;
}

std::vector<std::string> masteredWeaponIds(const CharacterDocument& character, const ItemCatalog* items) {
    const int capacity = weaponMasteryCapacity(character, items);
    if (capacity <= 0) return {};
    std::set<std::string> eligibleIds;
    for (const auto& e : eligibleMasteryWeapons(character, items)) eligibleIds.insert(e.id);

    std::vector<std::string> out;
    const OrderedJson& entity = character.entity();
    if (entity.contains("weaponMastery") && entity["weaponMastery"].is_object()) {
        const auto& wm = entity["weaponMastery"];
        if (wm.contains("picks") && wm["picks"].is_array()) {
            for (const auto& p : wm["picks"]) {
                if (!p.is_string()) continue;
                if (static_cast<int>(out.size()) >= capacity) break;
                if (eligibleIds.count(p.get<std::string>())) out.push_back(p.get<std::string>());
            }
        }
    }
    return out;
}

std::string masteryPropertyFor(const CharacterDocument& character, const std::string& itemIdOrName, const ItemCatalog* items) {
    if (itemIdOrName.empty()) return {};
    const std::string normalized = normalizeWeaponId(itemIdOrName);
    const auto mastered = masteredWeaponIds(character, items);
    for (const auto& e : masteryEntries(character, items)) {
        if (e.id != itemIdOrName && e.id != normalized && normalizeWeaponId(e.name) != normalized && (e.itemId.empty() || e.itemId != itemIdOrName)) continue;
        if (std::find(mastered.begin(), mastered.end(), e.id) == mastered.end()) return {};
        return e.mastery;
    }
    return {};
}

void setWeaponMasteryPicks(CharacterDocument& character, const std::vector<std::string>& picks, const ItemCatalog* items) {
    const int capacity = weaponMasteryCapacity(character, items);
    std::set<std::string> eligibleIds;
    for (const auto& e : eligibleMasteryWeapons(character, items)) eligibleIds.insert(e.id);

    std::vector<std::string> clean;
    std::set<std::string> seen;
    for (const auto& p : picks) {
        if (static_cast<int>(clean.size()) >= capacity) break;
        if (!eligibleIds.count(p) || seen.count(p)) continue;
        seen.insert(p);
        clean.push_back(p);
    }
    OrderedJson arr = OrderedJson::array();
    for (const auto& id : clean) arr.push_back(id);
    character.entity()["weaponMastery"] = OrderedJson{{"picks", arr}};
}

} // namespace grimoire
