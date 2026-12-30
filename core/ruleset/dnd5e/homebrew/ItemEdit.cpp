#include "core/ruleset/dnd5e/homebrew/ItemEdit.h"

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <regex>
#include <set>
#include <string>
#include <vector>

namespace grimoire {

namespace {

using Strings = std::vector<std::string>;

const Strings kRarities = {"common", "uncommon", "rare", "very rare", "legendary", "artifact"};
const Strings kWeaponProperties = {"finesse", "light", "heavy", "two-handed", "versatile", "thrown", "reach", "ammunition", "loading", "special"};
const Strings kArmorCategories = {"light armor", "medium armor", "heavy armor", "shield"};

std::string trimmed(const std::string& s) {
    const auto space = [](unsigned char c) { return std::isspace(c) != 0; };
    const auto from = std::find_if_not(s.begin(), s.end(), space);
    return std::string(from, std::find_if_not(s.rbegin(), std::make_reverse_iterator(from), space).base());
}
std::string lowered(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string upper(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
std::string joined(const Strings& parts, const char* between) {
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i) out += (i ? between : "") + parts[i];
    return out;
}
Strings splitAtCommas(const std::string& text) {
    Strings out{""};
    for (const char c : text) {
        if (c == ',') out.emplace_back();
        else out.back() += c;
    }
    return out;
}
Strings stringsOf(const OrderedJson& list) {
    Strings out;
    for (const auto& x : list)
        if (x.is_string()) out.push_back(x.get<std::string>());
    return out;
}
bool contains(const Strings& list, const std::string& x) { return std::find(list.begin(), list.end(), x) != list.end(); }
// a number as JavaScript writes it
std::string numberText(double v) { return v == std::floor(v) && std::fabs(v) < 9e15 ? std::to_string(static_cast<long long>(v)) : OrderedJson(v).dump(); }
// whatever the order of the members: the other app may keep them in another one
bool same(const OrderedJson& a, const OrderedJson& b) { return nlohmann::json(a) == nlohmann::json(b); }

OrderedJson damageOf(const OrderedJson& feature) {
    OrderedJson out = OrderedJson::array();
    for (const auto& e : arrayOrEmpty(feature, "abilityEffects"))
        if (textMember(e, "type") == "damage") out.push_back(e);
    return out;
}
bool isArmorClass(const OrderedJson& effect) { return textMember(effect, "type") == "base_ac_formula" && !truthyMember(effect, "condition"); }
const OrderedJson* armorClassOf(const OrderedJson& feature) {
    for (const auto& e : arrayOrEmpty(feature, "effects"))
        if (isArmorClass(e)) return &e;
    return nullptr;
}
// Whether a feature is a name and a text only.
bool onlyText(const OrderedJson& feature) {
    static const std::set<std::string> said = {"id", "name", "description", "source", "level", "passive"};
    for (const auto& [key, value] : feature.items())
        if (!said.count(key) && !value.is_null() && !(value.is_array() && value.empty())) return false;
    return true;
}

// ── what a feature does, in words (src/content/featureMechanics.ts) ────────────────────────────────────

std::string spaced(std::string s) {
    std::replace(s.begin(), s.end(), '_', ' ');
    return s;
}
std::string describeEffect(const OrderedJson& e) {
    const std::string type = textMember(e, "type"), target = textMember(e, "target"), operation = textMember(e, "operation");
    if (type == "stat_modifier") {
        if (operation == "advantage") return "Advantage: " + target;
        if (operation == "disadvantage") return "Disadvantage: " + target;
        const OrderedJson& value = memberOrNull(e, "value");
        if (!value.is_number()) return {};
        const std::string stat = target.size() <= 3 ? upper(target) : spaced(target), number = numberText(value.get<double>());
        if (operation == "set") return stat + " = " + number;
        if (operation == "scale") return stat + " ×" + number;
        if (operation == "multiply") return stat + " ×" + number + " (bonus)";
        return stat + " " + (value.get<double>() >= 0 ? "+" : "") + number;
    }
    if (type == "base_ac_formula") {
        std::string out = "AC = " + numberText(numberMember(e, "value", 10));
        for (const auto& a : stringsOf(arrayOrEmpty(e, "formulaAbilities"))) out += " + " + upper(a);
        return out;
    }
    if (type == "grant_proficiency") {
        static const std::regex kind("^(skill|tool|weapon|armor):");
        return (operation == "multiply" ? "Expertise: " : "Proficiency: ") + spaced(std::regex_replace(target, kind, ""));
    }
    if (type == "grant_resistance") return (operation == "vulnerability" ? "Vulnerable to " : "Resist ") + target;
    if (type == "grant_immunity") return "Immune to " + target;
    if (type == "condition_immunity") return "Immune to being " + target;
    if (type == "suppress_condition_effects") return "Ignores " + target + " effects";
    if (type == "grant_sense") {
        const double more = numberMember(e, "senseExtends");
        return textMember(e, "senseType", "sense") + " " + numberText(numberMember(e, "senseRange")) + " ft" +
               (more != 0 ? ", or " + numberText(more) + " ft more than you have" : "");
    }
    if (type == "grant_movement") return textMember(e, "movementType", "move") + " " + numberText(numberMember(e, "movementRange")) + " ft";
    if (type == "grant_spell") return "Grants spells";
    return {};
}
Strings describeMechanics(const OrderedJson& f) {
    Strings out;
    for (const auto& e : arrayOrEmpty(f, "effects")) {
        const std::string said = describeEffect(e);
        if (!said.empty()) out.push_back(said);
    }
    if (const OrderedJson* use = objectMember(f, "activation")) {
        out.push_back(spaced(textMember(*use, "actionType")) + " ability" + (truthyMember(*use, "resourceCost") ? ", uses a resource" : ""));
        if (truthyMember(*use, "alsoCosts")) out.push_back("also uses your " + spaced(textMember(*use, "alsoCosts")));
    }
    for (const auto& a : arrayOrEmpty(f, "abilityEffects")) {
        const std::string type = textMember(a, "type");
        if (type == "temp_hp") out.push_back("temp HP " + textMember(a, "dice"));
        else if (type == "heal_from_damage_taken") out.push_back("heals from damage taken");
        else if (type == "track_effect") out.push_back("puts " + textMember(a, "name") + " on a target");
    }
    Strings riders;
    for (const auto& r : arrayOrEmpty(f, "riders")) riders.push_back(textMember(r, "name"));
    if (!riders.empty()) out.push_back("riders: " + joined(riders, ", "));
    if (const OrderedJson* off = objectMember(f, "suspendOn")) out.push_back("switches off on " + textMember(*off, "damageType") + " damage");
    if (const OrderedJson* aura = objectMember(f, "aura")) out.push_back("aura: " + textMember(*aura, "label", textMember(f, "name")));
    return out;
}

// ── the parts of an edit ────────────────────────────────────────────────────────

// The feature the builder made: the whole item when it made the item, only the added effect when a pack did.
std::string ownIdOf(const OrderedJson& item) { return textMember(objectOrEmpty(item, "homebrewDraft"), "editorFeatureId", textMember(item, "id") + "_feat"); }

// The words, besides the form's own, by which a record says its type.
bool saysType(const std::string& category, const std::string& property) {
    static const std::regex weapon("^(magic )?weapon\\b", std::regex::icase), armor("^armor\\b", std::regex::icase);
    return (category == "weapon" && std::regex_search(property, weapon)) || (category == "armor" && std::regex_search(property, armor));
}
// With a new type the words of the old one go: a ring is no "magic weapon".
OrderedJson retyped(const OrderedJson& opened, OrderedJson draft) {
    const std::string was = textMember(opened, "category");
    if (textMember(draft, "category") == was) return draft;
    Strings words = splitAtCommas(textMember(draft, "extraProps"));
    const size_t before = words.size();
    words.erase(std::remove_if(words.begin(), words.end(), [&](const std::string& p) { return saysType(was, trimmed(p)); }), words.end());
    if (words.size() < before) draft["extraProps"] = trimmed(joined(words, ","));
    return draft;
}

// The record's own properties, without those the form took out and with those it added.
OrderedJson editedProperties(const OrderedJson& original, const OrderedJson& before, const OrderedJson& after) {
    if (same(original, before)) return after;
    const Strings was = stringsOf(before), now = stringsOf(after);
    const auto partsOf = [](const std::string& property) {   // one property can list several things
        Strings parts = splitAtCommas(lowered(property));
        for (auto& p : parts) p = trimmed(p);
        return parts;
    };
    OrderedJson out = OrderedJson::array();
    std::set<std::string> had, has;
    for (const auto& property : stringsOf(original)) {
        const Strings parts = partsOf(property);
        had.insert(parts.begin(), parts.end());
        if (!std::all_of(parts.begin(), parts.end(), [&](const std::string& x) { return contains(now, x) || !contains(was, x); })) continue;
        has.insert(parts.begin(), parts.end());
        out.push_back(property);
    }
    for (const auto& p : now)
        if (!has.count(p) && (had.count(p) || !contains(was, p))) out.push_back(p);
    return out;
}

// What a draft compiles to: the builder's one feature, and which of its effects are the armor class and which the added effect.
struct Compiled {
    OrderedJson feature, armor, added;
};
Compiled compiled(const OrderedJson& draft, const std::string& id) {
    const auto featureOf = [&](const OrderedJson& d) { return compileItemFields(d, id)["features"][0]; };
    OrderedJson noEffect = draft, gear = draft;
    noEffect["trait"] = newDraftTrait("", "");
    gear["category"] = "gear";
    return {featureOf(draft), featureOf(noEffect)["effects"], featureOf(gear)["effects"]};
}

}   // namespace

std::string mechanicsKept(const OrderedJson& feature) {
    const Strings said = describeMechanics(feature);
    return said.empty() ? std::string() : "Mechanics kept: " + joined(said, " · ");
}

OrderedJson itemDraftOf(const OrderedJson& item, const dnd5e::Vocabulary& vocabulary) {
    const Strings properties = stringsOf(arrayOrEmpty(item, "properties"));
    Strings props = properties;
    for (auto& p : props) p = lowered(p);
    const auto first = [&](const Strings& of) {
        const auto it = std::find_if(of.begin(), of.end(), [&](const std::string& p) { return contains(props, p); });
        return it == of.end() ? std::string() : *it;
    };
    const auto orNull = [](const std::string& s) { return s.empty() ? OrderedJson(nullptr) : OrderedJson(s); };
    const std::string rarity = first(kRarities), armor = first(kArmorCategories);
    const OrderedJson& features = arrayOrEmpty(item, "features");
    const OrderedJson* armorClass = nullptr;
    OrderedJson damage = OrderedJson::array();
    Strings kept;
    for (const auto& f : features) {
        if (!armor.empty() && !armorClass) armorClass = armorClassOf(f);
        const OrderedJson dealt = damageOf(f);
        if (damage.empty())
            for (const auto& d : dealt) damage.push_back(OrderedJson{{"dice", memberOrNull(d, "dice")}, {"damageType", memberOrNull(d, "damageType")}});
        if (dealt.empty())
            for (const auto& said : describeMechanics(f)) kept.push_back(said);
    }
    std::string category = first({"potion", "scroll", "ring", "wand", "staff", "rod", "tool"});
    if (isWeapon(itemEntryOf(item), &vocabulary)) category = "weapon";
    else if (!armor.empty()) category = "armor";
    else if (contains(props, "wondrous item")) category = "wondrous";
    else if (category.empty()) category = rarity.empty() ? "gear" : "other";

    OrderedJson read = OrderedJson::object();
    read["name"] = textMember(item, "name");
    for (const char* key : {"origin", "imageUri", "rulesetId"})
        if (const OrderedJson* member = anyMember(item, key)) read[key] = *member;
    const std::string cost = textMember(item, "cost");
    read["cost"] = cost == "-" ? std::string() : cost;
    const double weight = numberMember(item, "weight");
    read["weight"] = weight == 0 ? std::string() : numberText(weight);
    read["description"] = features.empty() ? std::string() : textMember(features[0], "description");
    read["category"] = category;
    read["rarity"] = orNull(rarity);
    read["armorCategory"] = armor.empty() ? kArmorCategories[0] : armor;
    read["weaponProps"] = OrderedJson::array();
    for (const auto& p : kWeaponProperties)
        if (contains(props, p)) read["weaponProps"].push_back(p);
    read["extraProps"] = "";
    read["weaponClass"] = orNull(first({"simple", "martial"}));
    read["weaponRangeSel"] = orNull(first({"melee", "ranged"}));
    read["weaponDamage"] = damage.empty() ? OrderedJson::array({OrderedJson{{"dice", ""}, {"damageType", "slashing"}}}) : damage;
    const OrderedJson* value = armorClass ? anyMember(*armorClass, "value") : nullptr;
    read["acValue"] = value && value->is_number() ? numberText(value->get<double>()) : std::string();
    read["acAddsDex"] = armorClass && contains(stringsOf(arrayOrEmpty(*armorClass, "formulaAbilities")), "dex");
    read["trait"] = newDraftTrait("Effect", "t_item");
    if (!kept.empty()) read["trait"]["mechanicsSummary"] = "Mechanics kept: " + joined(kept, " · ");
    const Strings said = stringsOf(compileItemFields(read, "")["properties"]);
    Strings extra;
    for (const auto& p : properties)
        if (!contains(said, lowered(p))) extra.push_back(p);
    read["extraProps"] = joined(extra, ", ");

    if (std::any_of(features.begin(), features.end(), [own = ownIdOf(item)](const OrderedJson& f) { return textMember(f, "id") == own; }))
        for (const auto& [key, saved] : objectOrEmpty(item, "homebrewDraft").items()) read[key] = saved;
    return read;
}

OrderedJson editItemFields(const OrderedJson& original, const OrderedJson& edited, const dnd5e::Vocabulary& vocabulary) {
    const std::string id = textMember(original, "id"), oldName = textMember(original, "name"), ownId = ownIdOf(original);
    const OrderedJson opened = itemDraftOf(original, vocabulary), draft = retyped(opened, edited);
    const Compiled was = compiled(opened, id), now = compiled(draft, id);
    const std::string newText = textMember(now.feature, "description");

    // where each part of the form lives; what has no place yet goes into the builder's own feature
    std::vector<OrderedJson> all(arrayOrEmpty(original, "features").begin(), arrayOrEmpty(original, "features").end());
    const auto indexOf = [&](auto&& wanted, size_t otherwise) {
        const auto it = std::find_if(all.begin(), all.end(), wanted);
        return it == all.end() ? otherwise : static_cast<size_t>(it - all.begin());
    };
    const size_t own = indexOf([&](const OrderedJson& f) { return textMember(f, "id") == ownId; }, all.size());
    const bool ownIsNew = own == all.size();
    const size_t attack = indexOf([](const OrderedJson& f) { return !damageOf(f).empty(); }, own);
    const size_t worn = was.armor.empty() ? own : indexOf([](const OrderedJson& f) { return armorClassOf(f) != nullptr; }, own);
    std::set<size_t> texts;
    for (size_t i = 0; i < all.size(); ++i)
        if (trimmed(textMember(all[i], "description")) == textMember(was.feature, "description")) texts.insert(i);
    if (texts.empty() && trimmed(textMember(draft, "description")) != trimmed(textMember(opened, "description"))) texts.insert(0);
    if (ownIsNew) {
        OrderedJson added = now.feature;
        added["effects"] = OrderedJson::array();
        added.erase("abilityEffects");
        added.erase("activation");
        all.push_back(added);
    }

    OrderedJson features = OrderedJson::array();
    for (size_t i = 0; i < all.size(); ++i) {
        const OrderedJson& f = all[i];
        OrderedJson next = f;
        const std::string name = textMember(f, "name");
        if (!trimmed(textMember(draft, "name")).empty() && name.rfind(oldName, 0) == 0)
            next["name"] = textMember(now.feature, "name") + name.substr(oldName.size());
        bool emptied = i == own && ownIsNew;
        if (i == attack && !same(memberOrNull(was.feature, "abilityEffects"), memberOrNull(now.feature, "abilityEffects"))) {
            OrderedJson effects = OrderedJson::array();
            for (const auto& e : arrayOrEmpty(f, "abilityEffects"))
                if (textMember(e, "type") != "damage") effects.push_back(e);
            for (const auto& e : arrayOrEmpty(now.feature, "abilityEffects")) effects.push_back(e);
            emptied = effects.empty();
            if (emptied) {
                next.erase("abilityEffects");
                next.erase("activation");
            } else {
                next["abilityEffects"] = effects;
                if (memberOrNull(f, "activation").is_null() && now.feature.contains("activation")) next["activation"] = now.feature["activation"];
            }
        }
        if (i == worn && !same(was.armor, now.armor)) {
            const OrderedJson* before = was.armor.empty() ? nullptr : armorClassOf(f);
            OrderedJson effects = before ? OrderedJson::array() : now.armor;
            for (const auto& e : arrayOrEmpty(f, "effects")) {
                if (&e != before) effects.push_back(e);
                else
                    for (const auto& a : now.armor) effects.push_back(a);
            }
            next["effects"] = effects;
        }
        if (i == own && !same(was.added, now.added)) {
            OrderedJson effects = OrderedJson::array();
            for (const auto& e : arrayOrEmpty(next, "effects"))
                if (std::none_of(was.added.begin(), was.added.end(), [&](const OrderedJson& a) { return same(a, e); })) effects.push_back(e);
            for (const auto& a : now.added) effects.push_back(a);
            next["effects"] = effects;
            emptied = now.added.empty();
        }
        if (texts.count(i)) {
            next["description"] = newText;
        } else if (i == own && (i > 0 || ownIsNew)) {
            const std::string typed = trimmed(textMember(objectOrEmpty(draft, "trait"), "description"));
            OrderedJson passive = next;
            passive.erase("activation");
            next["description"] = typed.empty() ? joined(describeMechanics(passive), " · ") : typed;
        }
        if (!(emptied && !texts.count(i) && onlyText(next))) features.push_back(next);
    }

    const OrderedJson fields = compileItemFields(draft, id);
    OrderedJson saved = original;
    for (const char* key : {"origin", "imageUri", "rulesetId", "homebrewDraft"}) saved.erase(key);   // absent from the compile means taken out
    for (const auto& [key, value] : fields.items())
        if (key != "homebrewDraft") saved[key] = value;
    if (memberOrNull(draft, "cost") == memberOrNull(opened, "cost")) saved["cost"] = memberOrNull(original, "cost");
    saved["properties"] = editedProperties(arrayOrEmpty(original, "properties"), compileItemFields(opened, id)["properties"], fields["properties"]);
    saved["features"] = features;
    if (std::any_of(features.begin(), features.end(), [&](const OrderedJson& f) { return textMember(f, "id") == ownId; })) {
        OrderedJson stored = objectOrEmpty(original, "homebrewDraft");
        for (const auto& [key, value] : fields["homebrewDraft"].items()) stored[key] = value;
        stored["editorFeatureId"] = ownId;
        saved["homebrewDraft"] = stored;
    }
    // whether it is a weapon is what the person picked, whatever its name sounds like
    const bool weapon = textMember(draft, "category") == "weapon";
    if (textMember(draft, "category") != textMember(opened, "category") && isWeapon(itemEntryOf(saved), &vocabulary) != weapon)
        saved["properties"].push_back(weapon ? "weapon" : "gear");
    return saved;
}

} // namespace grimoire
