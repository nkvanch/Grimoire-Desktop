#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/rules/FeatureModes.h"
#include "core/ruleset/dnd5e/rules/Infusions.h"

#include "core/ruleset/dnd5e/rules/RecordOverlay.h"
#include "core/ruleset/dnd5e/rules/Transformation.h"
#include "core/ruleset/dnd5e/rules/ToolsAndLanguages.h"

#include "core/mechanics/Stacking.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <cctype>
#include <regex>
#include <set>

namespace grimoire {

namespace {

constexpr std::array<const char*, 6> kAbilities = {"str", "dex", "con", "int", "wis", "cha"};

// ── small JSON helpers (the document is JSON; missing members behave like JavaScript's undefined) ──────────────────────────

std::optional<double> numberOf(const OrderedJson& obj, const char* key) {
    const OrderedJson* m = anyMember(obj, key);
    if (m && m->is_number()) return m->get<double>();
    return std::nullopt;
}

bool isAbility(const std::string& s) {
    return std::find_if(kAbilities.begin(), kAbilities.end(), [&](const char* a) { return s == a; }) != kAbilities.end();
}

double jsFloor(double v) { return std::floor(v); }

// ── an active effect: the effect object as the feature carries it, plus where it came from ───────────────────────────────

struct Fx {
    OrderedJson effect;
    std::string sourceName;
    std::string sourceId;
    std::string sourceKind;
    std::optional<double> ownClassLevel;   // what a per-level bonus counts for a class's or subclass's feature; without it the character's level
    int appliedAt = 0;

    std::string type() const { return textMember(effect, "type"); }
    std::string target() const { return textMember(effect, "target"); }
    std::string operation() const { return textMember(effect, "operation"); }
    std::optional<double> value() const { return numberOf(effect, "value"); }
    void setValue(double v) {
        if (v == std::floor(v) && std::fabs(v) < 9e15) effect["value"] = static_cast<long long>(v);
        else effect["value"] = v;
    }
};
using Effects = std::vector<Fx>;

// ── the resolver (src/engine/resolver.ts) ──────────────────────────────────────────────────────────────────────────────

// how effects stack is core/mechanics/Stacking; this says which of them are modifiers, and which values use which rule
std::vector<mechanics::Modifier> modifiersOf(const Effects& effects) {
    std::vector<mechanics::Modifier> out;
    out.reserve(effects.size());
    for (const Fx& ae : effects) out.push_back({ae.operation(), ae.value(), ae.sourceName, ae.appliedAt, truthyMember(ae.effect, "atLeast")});
    return out;
}

double resolveCombine(const Effects& effects) { return mechanics::combine(modifiersOf(effects)); }

double resolveScaleFactor(const Effects& effects) { return mechanics::scaleFactor(modifiersOf(effects)); }

double applyScale(double value, double factor) { return mechanics::scaled(value, factor); }

// resolveEffectsForTarget for the numeric strategies the pipeline asks for
double resolveForTarget(const std::string& target, const Effects& effects) {
    Effects relevant;
    for (const Fx& ae : effects) {
        if (ae.target() == target) relevant.push_back(ae);
    }
    if (target == "temp_hp") return mechanics::highest(modifiersOf(relevant));   // temporary hit points do not add up
    // same-name rule: one value per source name, the highest, ties broken by the later appliedAt
    if (target.rfind("named_bonus.", 0) == 0) return mechanics::bestPerSource(modifiersOf(relevant));
    return resolveCombine(relevant);
}

std::string resolveBinary(const Effects& effects) {
    switch (mechanics::leaning(modifiersOf(effects), "advantage", "disadvantage")) {   // both cancel, however many of each
    case 1: return "advantage";
    case -1: return "disadvantage";
    default: return "straight";
    }
}

// ── pieces of pipeline.ts ──────────────────────────────────────────────────────────────────────────────────────────────

using Stats = std::map<std::string, double>;

Stats statsOf(const OrderedJson& entity) {
    Stats out;
    const OrderedJson& stats = objectOrEmpty(entity, "stats");
    for (const char* a : kAbilities) out[a] = numberOf(stats, a).value_or(10);
    return out;
}

double mod(double score) { return jsFloor((score - 10) / 2.0); }

Stats applyStatModifiers(const Stats& base, const Effects& effects) {
    Stats result = base;
    for (const char* ab : kAbilities) {
        Effects all;
        for (const Fx& ae : effects) {
            if (ae.type() == "stat_modifier" && ae.target() == ab) all.push_back(ae);
        }
        // an ability score that something sets (a belt, a homebrew "your Strength is 30") is that number: 5e's own rule for a set, which is not added to
        result[ab] = mechanics::stat(base.at(ab), modifiersOf(all), true);
    }
    return result;
}

Stats applyAbilitySubstitutions(const Stats& stats, const Effects& effects, const std::string& kind) {
    Stats out = stats;
    for (const Fx& ae : effects) {
        const OrderedJson& fx = ae.effect;
        if (ae.type() != "ability_substitute") continue;
        const std::string from = textMember(fx, "substituteFrom"), to = textMember(fx, "substituteTo");
        if (from.empty() || to.empty() || !isAbility(from) || !isAbility(to)) continue;
        bool forKind = false;
        for (const auto& k : arrayOrEmpty(fx, "substituteFor")) forKind = forKind || (k.is_string() && k.get<std::string>() == kind);
        if (!forKind) continue;
        if (stats.at(to) > out.at(from)) out[from] = stats.at(to);
    }
    return out;
}

struct AcCandidate {
    double base = 0, total = 0;
    std::string label;
    std::vector<std::pair<std::string, double>> abilityParts;   // e.g. {"Dexterity modifier", 2}
};

std::optional<AcCandidate> selectBestAcFormula(const Effects& all, const Stats& stats) {
    Effects formulas;
    for (const Fx& ae : all) {
        if (ae.type() == "base_ac_formula") formulas.push_back(ae);
    }
    if (formulas.empty()) return std::nullopt;
    double dexCapRaise = -INFINITY;
    for (const Fx& ae : all) {
        if (ae.target() == "armor_dex_cap" && ae.operation() == "set" && ae.value()) dexCapRaise = std::max(dexCapRaise, *ae.value());
    }
    std::optional<AcCandidate> best;
    for (const Fx& ae : formulas) {
        const double baseValue = ae.value().value_or(0);
        double abilityBonus = 0;
        std::vector<std::pair<std::string, double>> parts;
        const OrderedJson& caps = objectOrEmpty(ae.effect, "formulaAbilityCap");
        for (const auto& item : arrayOrEmpty(ae.effect, "formulaAbilities")) {
            if (!item.is_string()) continue;
            const std::string ab = item.get<std::string>();
            if (!isAbility(ab)) continue;
            const double rawMod = mod(stats.at(ab));
            std::optional<double> printedCap = numberOf(caps, ab.c_str());
            std::optional<double> cap = printedCap;
            if (printedCap && ab == "dex" && dexCapRaise > *printedCap) cap = dexCapRaise;
            const double used = cap ? std::min(rawMod, *cap) : rawMod;
            abilityBonus += used;
            parts.emplace_back(abilityName(ab) + " modifier", used);
        }
        AcCandidate c{baseValue, baseValue + abilityBonus, ae.sourceName, parts};
        if (!best || c.total > best->total) best = c;
    }
    return best;
}

// What the character is wearing, for effects gated on armour (itemMechanics.ts WornGear).
struct WornGear {
    ArmorWeight armor = ArmorWeight::None;
    bool shield = false;
};

const OrderedJson* resolveItem(const ItemCatalog* catalog, const std::string& id) { return catalog ? catalog->find(id) : nullptr; }

WornGear wornGearOf(const OrderedJson& equipped, const ItemCatalog* catalog) {
    WornGear worn;
    const dnd5e::Vocabulary vocabulary = catalog ? dnd5e::dnd5eVocabulary(*catalog) : dnd5e::bookVocabulary();   // a pack's armor types too
    auto rank = [](ArmorWeight w) { return static_cast<int>(w); };
    for (const auto& inst : equipped) {
        const OrderedJson* def = resolveItem(catalog, textMember(inst, "itemId"));
        ArmorWeight weight = ArmorWeight::None;
        bool shield = false;
        if (def) {
            const ItemEntry entry = itemEntryOf(*def);
            weight = armorWeightOf(entry, &vocabulary);
            shield = isShield(entry);
        } else {
            const std::string w = textMember(inst, "armorWeight");   // the facts hydrated onto the instance when it was equipped
            weight = w == "heavy" ? ArmorWeight::Heavy : w == "medium" ? ArmorWeight::Medium : w == "light" ? ArmorWeight::Light : ArmorWeight::None;
            shield = truthyMember(inst, "isShield");
        }
        if (rank(weight) > rank(worn.armor)) worn.armor = weight;
        if (shield) worn.shield = true;
    }
    return worn;
}

// the "condition" gate of an effect (effectConditionActive)
// Whether the character has a fighting style the attack list applies (Archery, Dueling, Great Weapon Fighting, Two-Weapon Fighting), as the phone
// app's weaponAttackBonuses.ts hasFightingStyle. Matched
// by name: the styles carry no effects, their ids differ across the 2014 and 2024 rules, the 2024 feats and the subclasses that grant one,
// and characters keep their own copy. shortcut: a homebrew class feature named "Archery" counts too; upgrade if one ever means otherwise.
bool hasFightingStyle(const OrderedJson& entity, const std::string& style) {
    static const std::regex prefix(R"(^fighting style:\s*)", std::regex::icase);
    for (const auto& f : arrayOrEmpty(entity, "features")) {
        if (const OrderedJson* active = anyMember(f, "isActive"); active && active->is_boolean() && !active->get<bool>()) continue;
        const std::string kind = textMember(objectOrEmpty(f, "source"), "kind");
        if (kind != "class" && kind != "subclass" && kind != "feat") continue;
        std::string name = std::regex_replace(textMember(f, "name"), prefix, "");
        while (!name.empty() && name.back() == ' ') name.pop_back();
        for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (name == style) return true;
    }
    return false;
}

// a situational effect's question ("Are you wearing armor?") answered: from what the sheet already knows when it can be (it is then never asked, and an
// old stored answer cannot contradict the armour actually worn), otherwise from the answer the person gave
bool situationalHolds(const OrderedJson& situational, const OrderedJson& answers, const WornGear& worn) {
    const std::string id = textMember(situational, "id");
    if (dnd5e::isArmouredDefenceStyle(id)) return worn.armor != ArmorWeight::None;   // Defense: any armor, a shield alone is not armor
    const OrderedJson* answer = anyMember(answers, id.c_str());
    return answer && answer->is_boolean() && answer->get<bool>();
}

bool conditionActive(const std::string& condition, const OrderedJson& entity, const std::set<std::string>& activeConditionIds, const WornGear& worn) {
    const OrderedJson& flags = objectOrEmpty(objectOrEmpty(entity, "conditionMonitor"), "flags");
    if (const OrderedJson* f = anyMember(flags, condition.c_str()); f && f->is_boolean() && f->get<bool>()) return true;
    if (activeConditionIds.count(condition)) return true;
    if (condition.rfind("worn:", 0) == 0) {
        const std::string what = condition.substr(5);
        if (what == "no_armor") return worn.armor == ArmorWeight::None;
        if (what == "not_heavy") return worn.armor != ArmorWeight::Heavy;
        if (what == "no_armor_or_shield") return worn.armor == ArmorWeight::None && !worn.shield;
        if (what == "no_medium_or_heavy") return worn.armor == ArmorWeight::None || worn.armor == ArmorWeight::Light;
        return false;
    }
    static const std::regex re(R"(^resource:([A-Za-z0-9_]+)(<=|>=|==|<|>)(-?\d+)$)");
    std::smatch m;
    if (!std::regex_match(condition, m, re)) return false;
    for (const auto& pool : arrayOrEmpty(objectOrEmpty(entity, "resources"), "custom")) {
        if (textMember(pool, "id") != m[1].str()) continue;
        const double current = numberOf(pool, "current").value_or(0);
        const double n = std::stod(m[3].str());
        const std::string op = m[2].str();
        if (op == "<=") return current <= n;
        if (op == ">=") return current >= n;
        if (op == "<") return current < n;
        if (op == ">") return current > n;
        return current == n;
    }
    return false;
}

bool doesSuppressTarget(const OrderedJson& entity, const std::string& suppressorId, const std::string& target) {
    for (const auto& f : arrayOrEmpty(entity, "features")) {
        if (textMember(f, "id") != suppressorId) continue;
        for (const auto& e : arrayOrEmpty(f, "effects")) {
            if (textMember(e, "type") != "suppress_condition_effects") continue;
            const OrderedJson* v = anyMember(e, "value");
            if (!v || !v->is_array()) continue;
            for (const auto& t : *v) {
                if (t.is_string() && t.get<std::string>() == target) return true;
            }
        }
        return false;   // find() takes the first feature with this id
    }
    return false;
}

bool featureSuspended(const OrderedJson& entity, const std::string& featureId) {
    const double turn = numberOf(entity, "turnCounter").value_or(0);
    for (const auto& s : arrayOrEmpty(entity, "suspensions")) {
        if (textMember(s, "featureId") == featureId && numberOf(s, "until").value_or(0) > turn) return true;
    }
    return false;
}

// resolve one authoritative feature set for an item instance (itemMechanics.ts effectiveItemFeatures)
std::vector<const OrderedJson*> effectiveItemFeatures(const OrderedJson& instance, const OrderedJson* definition) {
    std::vector<const OrderedJson*> out;
    if (!definition) {
        for (const auto& f : arrayOrEmpty(instance, "features")) out.push_back(&f);
        return out;
    }
    std::set<std::string> definitionIds;
    for (const auto& f : arrayOrEmpty(*definition, "features")) {
        out.push_back(&f);
        definitionIds.insert(textMember(f, "id"));
    }
    const std::string infused = textMember(instance, "infusedWith");
    if (!infused.empty()) {
        const std::string infusionId = "infusion_" + infused;
        for (const auto& f : arrayOrEmpty(instance, "features")) {
            if (textMember(f, "id") == infusionId && !definitionIds.count(infusionId)) out.push_back(&f);
        }
    }
    return out;
}

bool itemMechanicallyActive(const OrderedJson& instance, const OrderedJson* definition) {
    const bool needsAttunement = definition ? itemRequiresAttunement(*definition) : truthyMember(instance, "requiresAttunement");
    return !needsAttunement || truthyMember(instance, "attuned");
}

// The levels in the class a feature comes from (Draconic Resilience: per Sorcerer level); nothing for any other feature.
std::optional<double> ownClassLevel(const OrderedJson& entity, const std::string& kind, const std::string& refId) {
    const char* idKey = kind == "class" ? "classId" : kind == "subclass" ? "subclassId" : nullptr;
    if (!idKey) return std::nullopt;
    for (const auto& c : arrayOrEmpty(objectOrEmpty(entity, "identity"), "classes"))
        if (textMember(c, idKey) == refId) return numberOf(c, "level");
    return std::nullopt;
}

// A character made before 2026-12-23 holds copies of these two traits without their hit point per level: the copy gets it as it is read, and
// the character's data stays as it was (the phone's collectEffects does the same).
void addMissingHitPoints(OrderedJson& effects, const std::string& featureId) {
    if (featureId != "dwarven_toughness" && featureId != "draconic_resilience") return;
    for (const auto& e : effects)
        if (textMember(e, "target") == "max_hp") return;
    effects.push_back(
        OrderedJson{{"type", "stat_modifier"}, {"target", "max_hp"}, {"operation", "add"}, {"value", 0}, {"addPerLevel", 1}, {"condition", nullptr}});
}

Effects collectAllEffects(const OrderedJson& entity, std::vector<std::string>& unsupported, const ItemCatalog* catalog) {
    Effects effects;
    const OrderedJson& equippedItems = arrayOrEmpty(objectOrEmpty(entity, "inventory"), "equipped");
    const WornGear worn = wornGearOf(equippedItems, catalog);
    std::set<std::string> activeConditionIds;
    for (const auto& c : arrayOrEmpty(entity, "conditions")) activeConditionIds.insert(textMember(c, "id"));
    const double level = numberOf(objectOrEmpty(entity, "identity"), "level").value_or(1);   // as recomputeDerived, which calls this, reads it
    const OrderedJson& answers = objectOrEmpty(entity, "situationalAnswers");

    for (const auto& fi : arrayOrEmpty(entity, "features")) {
        if (!truthyMember(fi, "isActive")) continue;
        const std::string id = textMember(fi, "id");
        if (featureSuspended(entity, id)) continue;
        const OrderedJson& source = objectOrEmpty(fi, "source");
        const OrderedJson* lvl = anyMember(fi, "level");
        if (textMember(source, "kind") == "race" && lvl && lvl->is_number() && lvl->get<double>() > level) continue;
        const std::optional<double> ownLevel = ownClassLevel(entity, textMember(source, "kind"), textMember(source, "refId"));

        OrderedJson inForce = effectsInForce(fi, entity, id);   // its own, then its active mode's (FeatureModes)
        addMissingHitPoints(inForce, id);
        for (const auto& effect : inForce) {
            if (truthyMember(effect, "minLevel") && ownLevel.value_or(level) < numberOf(effect, "minLevel").value_or(0)) continue;
            const OrderedJson* cond = anyMember(effect, "condition");
            if (cond && !cond->is_null()) {
                if (!cond->is_string() || !conditionActive(cond->get<std::string>(), entity, activeConditionIds, worn)) continue;
            }
            if (const OrderedJson* sit = anyMember(effect, "situational"); sit && !sit->is_null() && truthyMember(effect, "situational")) {
                if (!situationalHolds(*sit, answers, worn)) continue;
            }
            if (textMember(source, "kind") == "condition") {
                const std::string ref = textMember(source, "refId");
                for (const auto& cond2 : arrayOrEmpty(entity, "conditions")) {
                    if (textMember(cond2, "id") != ref) continue;
                    const OrderedJson& suppressedBy = arrayOrEmpty(cond2, "suppressedBy");
                    bool suppressed = false;
                    for (const auto& s : suppressedBy) {
                        if (s.is_string() && doesSuppressTarget(entity, s.get<std::string>(), textMember(effect, "target"))) suppressed = true;
                    }
                    if (suppressed) goto skipEffect;
                    break;
                }
            }
            {
                Fx fx;
                fx.effect = effect;
                fx.sourceName = textMember(fi, "name");
                fx.sourceId = id;
                fx.appliedAt = (lvl && lvl->is_number()) ? static_cast<int>(lvl->get<double>()) : 0;
                fx.sourceKind = textMember(source, "kind");
                fx.ownClassLevel = ownLevel;
                effects.push_back(std::move(fx));
            }
        skipEffect:;
        }
    }

    for (const auto& aura : arrayOrEmpty(entity, "receivedAuras")) {
        for (const auto& effect : arrayOrEmpty(aura, "effects")) {
            const OrderedJson* cond = anyMember(effect, "condition");
            if (cond && !cond->is_null()) {
                if (!cond->is_string() || !conditionActive(cond->get<std::string>(), entity, activeConditionIds, worn)) continue;
            }
            Fx fx;
            fx.effect = effect;
            fx.sourceName = textMember(aura, "label") + " (" + textMember(aura, "sourceName") + ")";
            fx.sourceId = textMember(aura, "sourceEntityId") + ":" + textMember(aura, "featureId");
            fx.sourceKind = "feature";
            effects.push_back(std::move(fx));
        }
    }

    // equipped items: their features fire while worn or wielded (and attuned, when they require it)
    if (!equippedItems.empty() && !catalog) {
        unsupported.push_back("equipped items: no item catalog is loaded, so they are read from the details saved on the character");
    }
    bool anyArmorOrShield = false;
    const dnd5e::Vocabulary vocabulary = catalog ? dnd5e::dnd5eVocabulary(*catalog) : dnd5e::bookVocabulary();   // a pack's armor types too
    for (const auto& inst : equippedItems) {
        const OrderedJson* def = resolveItem(catalog, textMember(inst, "itemId"));
        if (def) {
            const ItemEntry entry = itemEntryOf(*def);
            anyArmorOrShield = anyArmorOrShield || armorWeightOf(entry, &vocabulary) != ArmorWeight::None || isShield(entry);
        } else {
            anyArmorOrShield = anyArmorOrShield || truthyMember(inst, "wearsArmorOrShield");
        }
    }
    for (const auto& inst : equippedItems) {
        const std::string itemId = textMember(inst, "itemId");
        const OrderedJson* def = resolveItem(catalog, itemId);
        auto addArmor = [&](const OrderedJson& effect) {
            Fx fx;
            fx.effect = effect;
            fx.sourceName = def ? textMember(*def, "name") : itemId;
            fx.sourceId = anyMember(inst, "id") && anyMember(inst, "id")->is_string() ? textMember(inst, "id") : itemId;
            fx.sourceKind = "item";
            effects.push_back(std::move(fx));
        };
        if (!itemMechanicallyActive(inst, def)) {   // not attuned: its magic is off, and armor or a shield still counts as a plain one
            const auto plain = def ? statedArmorAc(*def, textMember(inst, "baseArmor"), std::nullopt, &vocabulary, true) : std::nullopt;
            if (plain) addArmor(*plain);
            continue;
        }
        for (const OrderedJson* fi : effectiveItemFeatures(inst, def)) {
            for (const auto& effect : effectsInForce(*fi, entity, modeKey(textMember(*fi, "id"), textMember(inst, "id")))) {   // each owned copy its own mode
                if (!itemEffectReached(effect, *fi, entity, catalog)) continue;
                const OrderedJson* cond = anyMember(effect, "condition");
                if (cond && !cond->is_null()) {
                    if (!cond->is_string() || !conditionActive(cond->get<std::string>(), entity, activeConditionIds, worn)) continue;
                }
                if (truthyMember(effect, "requiresNoArmorOrShield") && anyArmorOrShield) continue;
                if (const OrderedJson* sit = anyMember(effect, "situational"); sit && !sit->is_null() && truthyMember(effect, "situational")) {
                    if (!situationalHolds(*sit, answers, worn)) continue;
                }
                Fx fx;
                fx.effect = effect;
                fx.sourceName = textMember(*fi, "name");
                fx.sourceId = anyMember(inst, "id") && anyMember(inst, "id")->is_string() ? textMember(inst, "id") : itemId;
                fx.sourceKind = "item";
                effects.push_back(std::move(fx));
            }
        }
        // armor or a shield whose data carries no AC effect of its own gives the class it states, or its base armor's (statedArmorAc); without
        // the definition, the one written on the copy when it was equipped. Read from the definition, not from the copy's features: an infusion
        // that adds to AC must not take the armor's own class away
        std::optional<OrderedJson> stated;
        if (def) {
            const OrderedJson* bonus = anyMember(inst, "magicBonus");
            stated = statedArmorAc(*def, textMember(inst, "baseArmor"),
                                   bonus && bonus->is_number_integer() ? std::optional<int>(bonus->get<int>()) : std::nullopt,   // the owner's pick on the copy
                                   &vocabulary);
        } else if (const OrderedJson* kept = anyMember(inst, "statedAc"); kept && kept->is_object()) {
            stated = *kept;
        }
        if (stated) addArmor(*stated);
    }
    // a Wild Shape form's own typed defenses, only while it is worn
    const OrderedJson* ws = anyMember(entity, "wildShapeState");
    if (ws && ws->is_object() && truthyMember(*ws, "active")) {
        const OrderedJson* form = activeFormOf(entity, catalog);
        if (!form) {
            unsupported.push_back("Wild Shape is active in a form that is not in the installed content");
        } else {
            for (const auto& [key, operation] : std::vector<std::pair<const char*, const char*>>{
                     {"damageResistances", "resistance"}, {"damageImmunities", "immunity"}, {"damageVulnerabilities", "vulnerability"}}) {
                for (const auto& t : arrayOrEmpty(*form, key)) {
                    if (!t.is_string()) continue;
                    Fx fx;
                    fx.effect = OrderedJson{
                        {"type", "grant_resistance"}, {"target", t.get<std::string>()}, {"operation", operation}, {"value", nullptr}, {"condition", nullptr}};
                    fx.sourceName = textMember(*form, "name");
                    fx.sourceId = textMember(*form, "id");
                    fx.sourceKind = "condition";
                    effects.push_back(std::move(fx));
                }
            }
        }
    }
    return effects;
}

// the saving throws the class gives proficiency in
std::set<std::string> classSaves(const OrderedJson& entity) {
    std::set<std::string> saves;
    for (const auto& p : arrayOrEmpty(objectOrEmpty(entity, "proficiencies"), "savingThrows"))
        if (p.is_string()) saves.insert(p.get<std::string>());
    return saves;
}

const std::string kSavePrefix = "savingThrows.";

// The bonuses that depend only on the level, folded into each effect's own number. A saving throw takes the proficiency bonus once, however many
// sources give the proficiency (`proficient`: the saves that have it already).
Effects foldKnownBonuses(Effects effects, double level, double pb, std::set<std::string> proficient) {
    for (Fx& ae : effects) {
        bool addPb = truthyMember(ae.effect, "addProficiencyBonus");
        if (addPb && ae.target().rfind(kSavePrefix, 0) == 0) addPb = proficient.insert(ae.target().substr(kSavePrefix.size())).second;
        const double perLevel = numberOf(ae.effect, "addPerLevel").value_or(0);
        if (!truthyMember(ae.effect, "addProficiencyBonus") && perLevel == 0) continue;
        const double base = ae.value().value_or(0);
        ae.setValue(base + (addPb ? pb : 0) + (perLevel != 0 ? perLevel * ae.ownClassLevel.value_or(level) : 0));
    }
    return effects;
}

std::string lowerCase(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

OrderedJson numberJson(double v) {
    if (v == std::floor(v) && std::fabs(v) < 9e15) return OrderedJson(static_cast<long long>(v));
    return OrderedJson(v);
}

}   // namespace

int proficiencyBonusForLevel(int level) {
    // Math.ceil(1 + level / 4)
    return static_cast<int>(std::ceil(1.0 + level / 4.0));
}

int abilityModifier(int score) { return static_cast<int>(mod(score)); }

namespace {

// one recompute's working state, handed from stage to stage (backlog 3/03: one function per stage of recomputeDerived)
struct DerivedRun {
    const OrderedJson& entity;
    const ItemCatalog* items;
    double level;
    double pb;
    Effects all;
    Stats effective;
    const OrderedJson* beastForm = nullptr;
    // character and DM overrides (src/engine/pipeline.ts applies DM overrides LAST, so a DM override beats a character
    // override active on the same stat) — collected into one map, each stage "takes" its own stat out of it as that value is
    // finalized, so whatever's left at the very end of recomputeDerived is genuinely unsupported.
    std::map<std::string, std::pair<std::string, double>> overrideByStat;   // stat -> {operation, value}

    std::optional<std::pair<std::string, double>> takeOverride(const std::string& stat) {
        auto it = overrideByStat.find(stat);
        if (it == overrideByStat.end()) return std::nullopt;
        auto value = it->second;
        overrideByStat.erase(it);
        return value;
    }
    double withOverride(double current, const std::string& stat) {
        const auto o = takeOverride(stat);
        if (!o) return current;
        return o->first == "set" ? o->second : current + o->second;
    }
};

struct SkillEntry {
    std::string ability;
    bool trained;
    bool expertise;
    double bonus;
};
using Skills = std::map<std::string, SkillEntry>;

// the maximum-hit-point bonus the effects add (plus what a hit-die tier is worth), reconciled into hp.maximum by a recompute
void deriveHitDieTier(DerivedRun& r, NativeDerived& out) {
    const OrderedJson& entity = r.entity;
    Effects& all = r.all;
    const int tier = std::max(0, static_cast<int>(std::trunc(resolveForTarget("hit_die_tier", all))));
    double tierBonus = 0;
    if (tier > 0) {
        const OrderedJson& hitDice = objectOrEmpty(objectOrEmpty(entity, "resources"), "hitDice");
        std::vector<std::pair<double, double>> pools;   // die, total
        if (const OrderedJson* p = anyMember(hitDice, "pools"); p && p->is_array()) {
            for (const auto& pool : *p) pools.emplace_back(numberOf(pool, "die").value_or(0), numberOf(pool, "total").value_or(0));
        } else if (numberOf(hitDice, "total").value_or(0) > 0) {
            pools.emplace_back(numberOf(hitDice, "die").value_or(0), numberOf(hitDice, "total").value_or(0));
        }
        for (const auto& [die, total] : pools) {
            double d = die, perLevel = 0;
            for (int i2 = 0; i2 < tier; ++i2) {
                if (d < 12) {
                    d += 2;
                    perLevel += 1;
                } else perLevel += 3;
            }
            tierBonus += perLevel * total;
        }
    }
    out.hitDieTier = tier;
    out.maxHpBonus = static_cast<int>(std::trunc(resolveForTarget("max_hp", all))) + static_cast<int>(tierBonus);
}

// "add your <ability> modifier to ..." folded into each effect's own number; `minModifier` is the least it adds ("minimum bonus of +1")
void foldAbilityModifiers(Effects& effects, const Stats& scores) {
    for (Fx& ae : effects) {
        const std::string ab = textMember(ae.effect, "addAbilityModifier");
        if (ab.empty() || !isAbility(ab)) continue;
        const double modifier = mod(scores.at(ab));
        ae.setValue(ae.value().value_or(0) + std::max(modifier, numberOf(ae.effect, "minModifier").value_or(modifier)));
    }
}

// the scores every later stage reads: the effects' modifiers; in Wild Shape the beast's physical scores (the mental ones stay); then
// the overrides; and "add your <ability> modifier to ..." folded into each effect's value
void settleAbilityScores(DerivedRun& r) {
    const OrderedJson& entity = r.entity;
    const ItemCatalog* items = r.items;
    Effects& all = r.all;
    Stats& effective = r.effective;
    effective = applyStatModifiers(statsOf(entity), all);
    if (const OrderedJson* ws = anyMember(entity, "wildShapeState"); ws && ws->is_object() && truthyMember(*ws, "active"))
        r.beastForm = activeFormOf(entity, items);
    if (r.beastForm) {
        const OrderedJson& bs = objectOrEmpty(*r.beastForm, "stats");
        for (const char* ab : {"str", "dex", "con"}) {
            if (const auto v = numberOf(bs, ab)) effective[ab] = *v;
        }
    }
    auto activeOverrides = [&](const char* key) {
        std::vector<const OrderedJson*> list;
        for (const auto& o : arrayOrEmpty(entity, key)) {
            if (truthyMember(o, "active")) list.push_back(&o);
        }
        return list;
    };
    std::vector<const OrderedJson*> overrides = activeOverrides("characterOverrides");
    for (const auto* o : activeOverrides("dmOverrides")) overrides.push_back(o);
    for (const auto* o : overrides) {
        r.overrideByStat[textMember(*o, "stat")] = {textMember(*o, "operation"), numberOf(*o, "value").value_or(0)};
    }
    for (const char* ab : kAbilities) effective[ab] = r.withOverride(effective[ab], ab);
    foldAbilityModifiers(all, effective);
}

// the skills' proficiency and expertise, and the lists of proficiencies the recompute rebuilds (the weapons are the attacks' too)
struct Proficiencies {
    Skills skills;
    std::vector<std::string> weapons;
};

Proficiencies deriveProficiencies(DerivedRun& r, NativeDerived& out) {
    const OrderedJson& entity = r.entity;
    Effects& all = r.all;
    const dnd5e::Vocabulary vocabulary = vocabularyFor(r.items);
    auto inEffectYet = [&](const OrderedJson& e) {
        const double from = numberOf(e, "minLevel").value_or(0);
        return from == 0 || ownClassLevel(entity, textMember(e, "sourceKind"), textMember(e, "sourceId")).value_or(r.level) >= from;
    };
    std::set<std::string> trained, expertise;
    for (const auto& e : arrayOrEmpty(entity, "entitlements")) {
        if (!inEffectYet(e)) continue;
        const std::string kind = textMember(e, "kind");
        if (kind == "skill_proficiency") trained.insert(textMember(e, "key"));
        else if (kind == "skill_expertise") expertise.insert(textMember(e, "key"));
    }
    auto isExpertiseIfProficient = [](const Fx& ae) {
        const OrderedJson* v = anyMember(ae.effect, "value");
        return v && v->is_string() && v->get<std::string>() == "expertise_if_proficient";
    };
    for (const Fx& ae : all) {
        if (ae.type() != "grant_proficiency") continue;
        const std::string target = ae.target();
        if (target.rfind("skill:", 0) != 0) continue;
        const std::string skill = target.substr(6);
        const std::string op = ae.operation();
        if (op == "add" && !isExpertiseIfProficient(ae)) trained.insert(skill);
        else if (op == "multiply") {
            trained.insert(skill);
            expertise.insert(skill);
        }
    }
    for (const Fx& ae : all) {
        if (ae.type() != "grant_proficiency" || ae.operation() != "add" || !isExpertiseIfProficient(ae)) continue;
        const std::string target = ae.target();
        if (target.rfind("skill:", 0) != 0) continue;
        const std::string skill = target.substr(6);
        if (trained.count(skill) || expertise.count(skill)) expertise.insert(skill);
        trained.insert(skill);
    }

    std::map<std::string, SkillEntry> skills;
    for (const auto& [name, entry] : objectOrEmpty(objectOrEmpty(entity, "skills"), "skills").items()) {
        SkillEntry s;
        s.ability = textMember(entry, "ability");
        s.trained = trained.count(name) || expertise.count(name);
        s.expertise = expertise.count(name) > 0;
        s.bonus = numberOf(entry, "bonus").value_or(0);
        skills[name] = s;
    }
    // a granted skill the character has no entry for yet: a pack's, given its entry here with its ability (the phone app's derivedStats)
    if (r.items) {
        for (const auto& entry : vocabulary.skills) {
            if (skills.count(entry.id) || !(trained.count(entry.id) || expertise.count(entry.id))) continue;
            skills[entry.id] = SkillEntry{entry.ability, true, expertise.count(entry.id) > 0, 0};
        }
    }

    // proficiency lists the recompute rebuilds: entitlements first (exact duplicates dropped), then grant_proficiency effects
    // (case-insensitive duplicates dropped). Languages come from entitlements only.
    auto pushUnique = [](std::vector<std::string>& list, const std::string& value, bool ignoreCase) {
        for (const auto& existing : list) {
            if (ignoreCase ? lowerCase(existing) == lowerCase(value) : existing == value) return;
        }
        list.push_back(value);
    };
    std::vector<std::string> entArmor, entWeapons, entTools, entLanguages, entSpells, entCantrips;
    for (const auto& e : arrayOrEmpty(entity, "entitlements")) {
        if (!inEffectYet(e)) continue;
        const std::string kind = textMember(e, "kind"), key = textMember(e, "key");
        if (kind == "armor_proficiency") pushUnique(entArmor, key, false);
        else if (kind == "weapon_proficiency") pushUnique(entWeapons, key, false);
        else if (kind == "tool_proficiency") pushUnique(entTools, key, false);
        else if (kind == "language") pushUnique(entLanguages, key, false);
        else if (kind == "spell_access") pushUnique(entSpells, key, false);
        else if (kind == "cantrip_access") pushUnique(entCantrips, key, false);
    }
    std::vector<std::string> grantedTools, grantedWeapons, grantedArmor, grantedLanguages;
    for (const auto& t : entTools) pushUnique(grantedTools, toolKey(t, vocabulary), true);
    for (const auto& w : entWeapons) pushUnique(grantedWeapons, w, true);
    for (const auto& a : entArmor) pushUnique(grantedArmor, a, true);
    for (const auto& l : entLanguages) pushUnique(grantedLanguages, l, true);
    for (const Fx& ae : all) {
        if (ae.type() != "grant_proficiency" || ae.operation() != "add") continue;
        const std::string target = ae.target();
        auto named = [&](size_t prefix) {
            std::string n = target.substr(prefix);
            std::replace(n.begin(), n.end(), '_', ' ');
            return n;
        };
        for (const auto& t : toolsOf(ae.effect, vocabulary)) pushUnique(grantedTools, t, true);
        if (target.rfind("weapon:", 0) == 0) pushUnique(grantedWeapons, named(7), true);
        else if (target.rfind("armor:", 0) == 0) pushUnique(grantedArmor, named(6), true);
    }
    auto toJsonArray = [](const std::vector<std::string>& list) {
        OrderedJson a = OrderedJson::array();
        for (const auto& s : list) a.push_back(s);
        return a;
    };
    out.armorProficiencies = toJsonArray(grantedArmor);
    out.weaponProficiencies = toJsonArray(grantedWeapons);
    out.toolProficiencies = toJsonArray(grantedTools);
    out.languages = toJsonArray(grantedLanguages);
    out.grantedSpells = toJsonArray(entSpells);
    out.grantedCantrips = toJsonArray(entCantrips);
    for (const auto& [name, entry] : skills) {
        OrderedJson flags = OrderedJson::object();
        flags["trained"] = entry.trained;
        flags["expertise"] = entry.expertise;
        out.skillFlags[name] = flags;
    }
    return {std::move(skills), std::move(grantedWeapons)};
}

struct HalfBonus {
    int value = 0;
    std::string featureName;
};

// What a feature the editions declare as giving half proficiency (Jack of All Trades, Remarkable Athlete: no effect of their own, so known by id,
// as the phone's HALF_PROFICIENCY, its audit of 2026-12-08, 9) adds to a check with `ability` that uses no proficiency: the largest (they do not
// add up), none without one.
HalfBonus halfProficiency(const OrderedJson& entity, double pb, const std::string& ability, bool initiative) {
    HalfBonus best;
    for (const auto& f : arrayOrEmpty(entity, "features")) {
        const std::string id = textMember(f, "id");
        const auto h = dnd5e::declaredHalfProficiency(id);
        if (!h || !truthyMember(f, "isActive") || featureSuspended(entity, id)) continue;
        if ((initiative && !h->initiative) || (!h->abilities.empty() && std::find(h->abilities.begin(), h->abilities.end(), ability) == h->abilities.end()))
            continue;
        const int value = static_cast<int>(h->roundUp ? std::ceil(pb / 2) : std::floor(pb / 2));
        if (value > best.value) best = {value, textMember(f, "name")};
    }
    return best;
}

// half proficiency on initiative, unless an effect already adds the whole bonus to it
HalfBonus initiativeHalfProficiency(const OrderedJson& entity, double pb, const Effects& all) {
    for (const Fx& ae : all) {
        if (ae.target() == "initiative" && truthyMember(ae.effect, "addProficiencyBonus")) return {};
    }
    return halfProficiency(entity, pb, "dex", true);
}

double skillBonus(const DerivedRun& r, const Skills& skills, const Stats& stats, const std::string& skill) {
    auto it = skills.find(skill);
    if (it == skills.end()) return 0.0;
    const SkillEntry& s = it->second;
    const int multiplier = s.expertise ? 2 : s.trained ? 1 : 0;
    const double half = multiplier == 0 ? halfProficiency(r.entity, r.pb, s.ability, false).value : 0;
    const double base = mod(stats.count(s.ability) ? stats.at(s.ability) : 10) + r.pb * multiplier + half + s.bonus;
    double extra = 0;
    for (const Fx& ae : r.all) {
        if (ae.type() == "stat_modifier" && ae.target() == "skill." + skill && ae.operation() == "add" && ae.value()) extra += *ae.value();
    }
    return base + extra;
}

// armour class, and the explanation of it the sheet shows
double deriveArmorClass(DerivedRun& r, NativeDerived& out) {
    const OrderedJson& entity = r.entity;
    Effects& all = r.all;
    Stats& effective = r.effective;
    const OrderedJson* beastForm = r.beastForm;
    const double dexMod = mod(effective["dex"]);
    const auto formula = beastForm ? std::nullopt : selectBestAcFormula(all, effective);
    const double resourceAc = numberOf(objectOrEmpty(entity, "resources"), "ac").value_or(0);
    const double formAc = beastForm ? numberOf(*beastForm, "ac").value_or(10) : 0;
    const double baseAc = beastForm ? formAc : formula ? formula->total : (resourceAc > 0 ? resourceAc : 10 + dexMod);
    Effects acEffects, acTargets;
    for (const Fx& ae : all) {
        // a form's armor class is flat: only effects marked "also in your wild shapes" add to it
        if (ae.type() != "base_ac_formula" && (!beastForm || truthyMember(ae.effect, "appliesInBeastForm"))) acEffects.push_back(ae);
        if (ae.target() == "ac") acTargets.push_back(ae);
    }
    const double acBonus = resolveForTarget("ac", acEffects);
    const double ac = applyScale(baseAc + acBonus, resolveScaleFactor(acTargets));

    // the explanation: base, ability parts, each added effect, anything else the resolver did, then scaling
    auto note = [&](const std::string& label, double value) {
        if (value != 0 || label.empty()) out.armorClassBreakdown.push_back({label, static_cast<int>(value)});
    };
    if (beastForm) {
        note(textMember(*beastForm, "name"), formAc);
    } else if (formula) {
        note(formula->label.empty() ? "Armor formula" : formula->label, formula->base);
        for (const auto& [label, value] : formula->abilityParts) note(label, value);
    } else if (resourceAc > 0) {
        note("Armor", resourceAc);
    } else {
        note("Base", 10);
        note("Dexterity modifier", dexMod);
    }
    double accounted = 0;
    for (const Fx& ae : acEffects) {
        if (ae.target() == "ac" && ae.operation() == "add" && ae.value()) {
            note(ae.sourceName, *ae.value());
            accounted += *ae.value();
        }
    }
    note("Other adjustments", acBonus - accounted);
    note("Scaling", ac - (baseAc + acBonus));
    return ac;
}

double deriveInitiative(DerivedRun& r) {
    Effects& all = r.all;
    Stats& effective = r.effective;
    Effects initiativeTargets;
    for (const Fx& ae : all) {
        if (ae.target() == "initiative") initiativeTargets.push_back(ae);
    }
    return applyScale(mod(effective["dex"]) + resolveForTarget("initiative", all) + initiativeHalfProficiency(r.entity, r.pb, all).value,
                      resolveScaleFactor(initiativeTargets));
}

struct Speed {
    double final;
    bool zero;   // an effect sets it to 0: no other movement either
};

Speed deriveSpeed(DerivedRun& r) {
    const OrderedJson& entity = r.entity;
    Effects& all = r.all;
    const OrderedJson* beastForm = r.beastForm;
    Effects speedEffects;
    for (const Fx& ae : all) {
        if (ae.target() == "speed") speedEffects.push_back(ae);
    }
    bool hasSetSpeed = false, zeroSpeed = false;
    for (const Fx& ae : speedEffects) {
        if (ae.operation() == "set") {
            hasSetSpeed = true;
            const auto v = ae.value();
            if (v && *v == 0) zeroSpeed = true;
        }
    }
    const double speedResolved = resolveForTarget("speed", all);
    const double baseSpeed = numberOf(objectOrEmpty(entity, "resources"), "speed").value_or(30);
    double beastSpeedBonus = 0;
    if (beastForm) {
        Effects bonuses;
        for (const Fx& ae : all) {
            if (truthyMember(ae.effect, "appliesInBeastForm") && ae.operation() == "add") bonuses.push_back(ae);
        }
        beastSpeedBonus = resolveForTarget("speed", bonuses);
    }
    const double calculatedSpeed = beastForm     ? numberOf(*beastForm, "speed").value_or(0) + beastSpeedBonus
                                   : hasSetSpeed ? speedResolved
                                                 : baseSpeed + speedResolved;
    const bool cumulativeExhaustion = dnd5e::editionRule(textMember(entity, "rulesetId"), "exhaustionCostsSpeed");
    const double exhaustionPenalty =
        cumulativeExhaustion ? 5 * std::max(0.0, numberOf(objectOrEmpty(entity, "conditionMonitor"), "exhaustion").value_or(0)) : 0;
    const double finalSpeed = zeroSpeed ? 0 : std::max(0.0, applyScale(calculatedSpeed, resolveScaleFactor(speedEffects)) - exhaustionPenalty);
    return {finalSpeed, zeroSpeed};
}

// senses: longest range per type, longest first
OrderedJson deriveSenses(DerivedRun& r) {
    Effects& all = r.all;
    const OrderedJson* beastForm = r.beastForm;
    struct Sense {
        std::string type;
        double range;
        OrderedJson note;
    };
    std::vector<Sense> senses;
    std::vector<const Fx*> givesSense;
    for (const Fx& ae : all)
        if (ae.type() == "grant_sense") givesSense.push_back(&ae);
    // `senseExtends`: "if you already have it, its range increases by" that many feet, so these come after the ones that give a range
    const auto extends = [](const Fx& ae) { return numberMember(ae.effect, "senseExtends"); };
    std::stable_partition(givesSense.begin(), givesSense.end(), [&](const Fx* ae) { return extends(*ae) == 0; });
    for (const Fx* given : givesSense) {
        if (beastForm) break;   // the beast's senses replace the character's
        const Fx& ae = *given;
        const std::string t = textMember(ae.effect, "senseType");
        if (t.empty()) continue;
        auto it = std::find_if(senses.begin(), senses.end(), [&](const Sense& s) { return s.type == t; });
        const double range = it != senses.end() && extends(ae) != 0 ? it->range + extends(ae) : numberMember(ae.effect, "senseRange");
        const OrderedJson* senseNote = anyMember(ae.effect, "senseNote");
        Sense s{t, range, senseNote ? *senseNote : OrderedJson()};
        if (it == senses.end()) senses.push_back(s);
        else if (range > it->range) *it = s;
    }
    std::stable_sort(senses.begin(), senses.end(), [](const Sense& a, const Sense& b) { return a.range > b.range; });
    OrderedJson sensesJson = OrderedJson::array();
    if (beastForm) {
        const OrderedJson& own = arrayOrEmpty(*beastForm, "senses");
        for (const auto& s : own) sensesJson.push_back(s);
    }
    for (const Sense& s : senses) {
        OrderedJson o = OrderedJson::object();
        o["type"] = s.type;
        o["range"] = numberJson(s.range);
        if (!s.note.is_null()) o["note"] = s.note;
        sensesJson.push_back(o);
    }
    return sensesJson;
}

// movement: the largest per type
OrderedJson deriveMovement(DerivedRun& r, const Speed& speed) {
    Effects& all = r.all;
    const OrderedJson* beastForm = r.beastForm;
    const double finalSpeed = speed.final;
    const bool zeroSpeed = speed.zero;
    std::vector<std::pair<std::string, double>> movement;
    if (beastForm && !zeroSpeed) {
        for (const char* t : {"flySpeed", "swimSpeed", "climbSpeed"}) {
            const double v = numberOf(*beastForm, t).value_or(0);
            if (v != 0) movement.emplace_back(std::string(t).substr(0, std::string(t).size() - 5), v);
        }
    }
    if (!zeroSpeed && !beastForm) {
        for (const Fx& ae : all) {
            if (ae.type() != "grant_movement") continue;
            const std::string t = textMember(ae.effect, "movementType");
            const double reach = (truthyMember(ae.effect, "movementEqualsSpeed") ? finalSpeed : 0) + numberOf(ae.effect, "movementRange").value_or(0);
            if (t.empty()) continue;
            auto it = std::find_if(movement.begin(), movement.end(), [&](const auto& p) { return p.first == t; });
            if (it == movement.end()) {
                if (0 < reach) movement.emplace_back(t, reach);   // `(movement[t] ?? 0) < reach`
            } else if (it->second < reach) {
                it->second = reach;
            }
        }
    }
    OrderedJson movementJson = OrderedJson::object();
    for (const auto& [t, reach] : movement) movementJson[t] = numberJson(reach);
    return movementJson;
}

// advantage and disadvantage
OrderedJson deriveAdvantageStates(DerivedRun& r) {
    Effects& all = r.all;
    std::vector<std::string> advTargets;
    for (const Fx& ae : all) {
        const std::string op = ae.operation();
        if (op != "advantage" && op != "disadvantage") continue;
        if (std::find(advTargets.begin(), advTargets.end(), ae.target()) == advTargets.end()) advTargets.push_back(ae.target());
    }
    OrderedJson advantageStates = OrderedJson::array();
    for (const std::string& target : advTargets) {
        Effects subset;
        for (const Fx& ae : all) {
            const std::string op = ae.operation();
            if ((op == "advantage" || op == "disadvantage") && ae.target() == target) subset.push_back(ae);
        }
        const std::string state = resolveBinary(subset);
        if (state != "straight") {
            OrderedJson o = OrderedJson::object();
            o["target"] = target;
            o["state"] = state;
            advantageStates.push_back(o);
        }
    }
    return advantageStates;
}

// saving throws
OrderedJson deriveSavingThrows(DerivedRun& r) {
    const OrderedJson& entity = r.entity;
    const double pb = r.pb;
    Effects& all = r.all;
    Stats& effective = r.effective;
    const Stats saveStats = applyAbilitySubstitutions(effective, all, "saving_throws");
    const std::set<std::string> saveProficiencies = classSaves(entity);   // one a feature adds is in that effect's own number
    OrderedJson savingThrows = OrderedJson::object();
    for (const char* ab : kAbilities) {
        const double v = mod(saveStats.at(ab)) + (saveProficiencies.count(ab) ? pb : 0) + resolveForTarget(std::string("savingThrows.") + ab, all);
        savingThrows[ab] = numberJson(r.withOverride(v, std::string("savingThrows.") + ab));
    }
    return savingThrows;
}

// the unarmed strike: a monk's martial arts die and the better of Strength and Dexterity
OrderedJson unarmedStrike(DerivedRun& r, double strMod, double dexModW) {
    const OrderedJson& entity = r.entity;
    const OrderedJson& identity = objectOrEmpty(r.entity, "identity");
    const double level = r.level;
    const double pb = r.pb;
    auto classLevel = [&](const std::string& classId) {
        for (const auto& c : arrayOrEmpty(identity, "classes")) {
            if (dnd5e::baseRecordId(textMember(c, "classId")) == classId) return numberOf(c, "level").value_or(level);   // either edition's class
        }
        return level;
    };
    auto dieSize = [](const std::string& die) { return die.size() > 2 ? std::atoi(die.c_str() + die.find('d') + 1) : 0; };
    // a declared Martial Arts feature's die at its class's level; with two, the larger die
    std::string martialDie;
    for (const auto& f : arrayOrEmpty(entity, "features")) {
        if (const auto m = dnd5e::declaredMartialArts(textMember(f, "id"))) {
            const std::string die = dnd5e::martialArtsDie(*m, static_cast<int>(classLevel(m->classId)));
            if (dieSize(die) > dieSize(martialDie)) martialDie = die;
        }
    }
    std::string unarmedDice = "1";
    std::string unarmedAbility = "str";
    double unarmedMod = strMod;
    if (!martialDie.empty()) {
        unarmedDice = martialDie;
        unarmedAbility = dexModW >= strMod ? "dex" : "str";
        unarmedMod = std::max(strMod, dexModW);
    }
    OrderedJson unarmed = OrderedJson::object();
    unarmed["id"] = "unarmed_strike";
    unarmed["name"] = "Unarmed Strike";
    unarmed["bonus"] = numberJson(pb + unarmedMod);
    unarmed["type"] = "melee";
    unarmed["ability"] = unarmedAbility;
    unarmed["damageBonus"] = numberJson(unarmedMod);
    unarmed["damageDice"] = unarmedDice;
    unarmed["damageType"] = "bludgeoning";
    return unarmed;
}

// how a weapon attack is held, for Great Weapon Fighting, two-weapon fighting and Dueling
struct Held {
    bool twoHanded, versatile, light;
};

// the attack of one equipped weapon, or nothing for an item that makes none
std::optional<std::pair<OrderedJson, Held>> weaponAttackOf(DerivedRun& r, const OrderedJson& inst, const std::set<std::string>& weaponProficiencies,
                                                           double strMod, double dexModW, bool archery) {
    const OrderedJson& entity = r.entity;
    const ItemCatalog* items = r.items;
    const double pb = r.pb;
    const std::string itemId = textMember(inst, "itemId");
    const OrderedJson* catalogDef = items ? items->find(itemId) : nullptr;
    if (!itemMechanicallyActive(inst, catalogDef)) return std::nullopt;
    if (!catalogDef) return std::nullopt;   // an attack needs the catalog definition
    // a feature may change this weapon (core/ruleset/dnd5e/rules/RecordOverlay): the attack reads the changed copy, the catalog is never written
    const OrderedJson overlaid = applyOverlays(*catalogDef, "weapon", entity);
    const OrderedJson* def = &overlaid;

    // the item's own features, plus those of its base weapon when it only describes a special property
    std::vector<const OrderedJson*> feats = effectiveItemFeatures(inst, def);
    auto hasDamage = [](const OrderedJson* f) {
        for (const auto& a : arrayOrEmpty(*f, "abilityEffects")) {
            if (textMember(a, "type") == "damage") return true;
        }
        return false;
    };
    const bool ownDamage = std::any_of(feats.begin(), feats.end(), hasDamage);
    const ItemEntry entry = itemEntryOf(*def);
    // the base weapon the owner picked on this copy, for a magic weapon whose rules leave it open (baseWeaponChoices): its dice, its properties
    // and its proficiency are the attack's (itemMechanics.ts withChosenBaseWeapon)
    const std::string chosenBaseId = textMember(inst, "baseWeapon");
    const OrderedJson* chosenBase = chosenBaseId.empty() ? nullptr : items->find(chosenBaseId);
    // one whose name names a pack weapon ("Katana +1") is that weapon (the phone's baseWeaponIdFromName)
    const auto named = chosenBase ? std::optional<PackWeapon>() : packWeaponInName(textMember(*def, "name"), *items, textMember(entity, "rulesetId"));
    if (!ownDamage && (isWeapon(entry) || chosenBase || named)) {
        const std::string baseId = chosenBase ? chosenBaseId : named ? textMember(*named->item, "id") : baseWeaponIdFromName(textMember(*def, "name"));
        const OrderedJson* base = chosenBase ? chosenBase : (!baseId.empty() && baseId != textMember(*def, "id")) ? items->find(baseId) : nullptr;
        if (base) {
            for (const auto& f : arrayOrEmpty(*base, "features")) {
                if (hasDamage(&f)) feats.push_back(&f);
            }
        }
    }

    // what an infusion adds to the very weapon carrying it: over a bonus the owner chose, never in its place
    double infused = 0;
    for (const auto& f : arrayOrEmpty(inst, "features")) {
        for (const auto& e : arrayOrEmpty(f, "effects"))
            if (textMember(e, "target") == "this_weapon" && itemEffectReached(e, f, entity, items)) infused += numberOf(e, "value").value_or(0);
    }

    std::string dice, damageType, featureName = textMember(*def, "name");
    bool found = false;
    for (const OrderedJson* f : feats) {
        for (const auto& a : arrayOrEmpty(*f, "abilityEffects")) {
            if (textMember(a, "type") != "damage") continue;
            dice = textMember(a, "dice");
            damageType = textMember(a, "damageType");
            featureName = textMember(*f, "name");
            found = true;
            break;
        }
        if (found) break;
    }
    if (!found || dice.empty()) return std::nullopt;
    if (def->contains("overlayDamageDice") && (*def)["overlayDamageDice"].is_string()) dice = (*def)["overlayDamageDice"].get<std::string>();
    if (def->contains("overlayDamageType") && (*def)["overlayDamageType"].is_string()) damageType = (*def)["overlayDamageType"].get<std::string>();
    const double overlayBonus =
        def->contains("overlayAttackBonus") && (*def)["overlayAttackBonus"].is_number() ? (*def)["overlayAttackBonus"].get<double>() : 0.0;

    bool finesse = false, ranged = false, twoHanded = false, versatile = false, light = false;
    std::vector<OrderedJson> properties;
    for (const auto& p : arrayOrEmpty(*def, "properties")) properties.push_back(p);
    if (chosenBase)
        for (const auto& p : arrayOrEmpty(*chosenBase, "properties")) properties.push_back(p);
    for (const auto& p : properties) {
        if (!p.is_string()) continue;
        const std::string lp = lowerCase(p.get<std::string>());
        finesse = finesse || lp.find("finesse") != std::string::npos;
        ranged = ranged || lp.find("ammunition") != std::string::npos;
        twoHanded = twoHanded || lp.find("two-handed") != std::string::npos;
        versatile = versatile || lp.rfind("versatile", 0) == 0;
        light = light || lp == "light";
    }
    double weaponMod = 0;
    std::string ability;
    if (finesse) {
        ability = dexModW >= strMod ? "dex" : "str";
        weaponMod = std::max(strMod, dexModW);
    } else if (ranged) {
        ability = "dex";
        weaponMod = dexModW;
    } else {
        ability = "str";
        weaponMod = strMod;
    }

    // a magic bonus written into the name, the feature name or a property: +1, +2, +3
    std::string hay = textMember(*def, "name") + " " + featureName;
    for (const auto& p : arrayOrEmpty(*def, "properties")) {
        if (p.is_string()) hay += " " + p.get<std::string>();
    }
    double magic = 0;
    static const std::regex plus("\\+(\\d)\\b");
    {
        std::smatch m;
        if (std::regex_search(hay, m, plus)) magic = std::stod(m[1].str());
    }
    // the bonus the owner chose for a record that covers several ("Weapon, +1, +2, or +3")
    if (const OrderedJson* chosen = anyMember(inst, "magicBonus"); chosen && chosen->is_number_integer()) magic = chosen->get<double>();

    const OrderedJson& asWeapon = chosenBase ? *chosenBase : named ? *named->item : *def;   // for proficiency: its base, else itself
    const std::string defName = lowerCase(textMember(asWeapon, "name"));
    const bool isMartial = isMartialWeapon(ItemEntry{textMember(asWeapon, "name"), itemEntryOf(asWeapon).properties, true, ""});
    // the books' weapon its name names ("Longsword +1", no base chosen) counts too, as on the phone (isProficientWithWeapon)
    std::string nameBase = chosenBase || named ? std::string() : baseWeaponIdFromName(textMember(*def, "name"));
    std::replace(nameBase.begin(), nameBase.end(), '_', ' ');
    const bool proficient = weaponProficiencies.count(defName) || weaponProficiencies.count(isMartial ? "martial" : "simple") ||
                            (!nameBase.empty() && weaponProficiencies.count(nameBase));
    // worn magic ammunition of a kind this weapon fires adds its bonus, the best of them (weaponAttackBonuses.ts ammunitionBonus)
    double ammo = 0;
    if (ranged) {
        for (const auto& worn : arrayOrEmpty(objectOrEmpty(entity, "inventory"), "equipped")) {
            const std::string kind = textMember(worn, "ammoKind");
            if (kind.empty()) continue;
            bool fires = false;
            for (const auto& word : ammunitionLaunchers(kind)) fires = fires || defName.find(word) != std::string::npos;
            const OrderedJson* ammoDef = items->find(textMember(worn, "itemId"));
            if (!fires || !itemMechanicallyActive(worn, ammoDef)) continue;
            double b = 0;
            if (const OrderedJson* chosen = anyMember(worn, "magicBonus"); chosen && chosen->is_number_integer()) b = chosen->get<double>();
            else if (ammoDef) {
                const std::string ammoName = textMember(*ammoDef, "name");
                std::smatch m;
                if (std::regex_search(ammoName, m, plus)) b = std::stod(m[1].str());
            }
            ammo = std::max(ammo, b);
        }
    }

    OrderedJson attack = OrderedJson::object();
    attack["id"] = itemId;
    if (const OrderedJson* iid = anyMember(inst, "id"); iid && iid->is_string()) attack["instanceId"] = *iid;
    attack["name"] = chosenBase ? textMember(*def, "name") + " (" + textMember(*chosenBase, "name") + ")" : textMember(*def, "name");
    attack["bonus"] = numberJson((proficient ? pb : 0) + weaponMod + magic + infused + ammo + overlayBonus + (archery && ranged ? 2 : 0));
    attack["type"] = ranged ? "ranged" : "melee";
    attack["ability"] = ability;
    attack["damageBonus"] = numberJson(weaponMod + magic + infused + ammo);
    attack["damageDice"] = dice;
    attack["damageType"] = damageType;
    if (def->contains("changedBy")) attack["changedBy"] = (*def)["changedBy"];   // only when a feature changed this weapon
    return std::make_pair(attack, Held{twoHanded, versatile, light});
}

// the weapons' attacks, then what the fighting styles change about them. The weapons the character is proficient with are re-derived
// on every recompute from its entitlements and from grant_proficiency effects ("weapon:rapier", "weapon:martial"); the stored list is
// replaced, not read.
OrderedJson deriveWeaponAttacks(DerivedRun& r, const std::vector<std::string>& grantedWeapons, double strMod, double dexModW) {
    const OrderedJson& entity = r.entity;
    const ItemCatalog* items = r.items;
    OrderedJson attackBonuses = OrderedJson::array();
    const bool archery = hasFightingStyle(entity, "archery");
    bool loneOneHanded = false;   // for Dueling: set while the first weapon is the only one, and it is melee and not two-handed
    std::vector<Held> held;
    std::set<std::string> weaponProficiencies;
    for (const auto& w : grantedWeapons) weaponProficiencies.insert(lowerCase(w));
    for (const auto& inst : arrayOrEmpty(objectOrEmpty(entity, "inventory"), "equipped")) {
        auto found = weaponAttackOf(r, inst, weaponProficiencies, strMod, dexModW, archery);
        if (!found) continue;
        auto& [attack, how] = *found;
        loneOneHanded = attackBonuses.empty() && textMember(attack, "type") == "melee" && !how.twoHanded;
        attackBonuses.push_back(attack);
        held.push_back(how);
    }
    // Great Weapon Fighting: a melee weapon held in two hands (two-handed, or versatile with no shield and no other weapon) rolls a 1 or 2 on
    // a damage die again once (2014) or counts it as a 3 (2024). The app rolls no dice: the attack carries the rule for its card to state.
    if (hasFightingStyle(entity, "great weapon fighting")) {
        const bool shield = wornGearOf(arrayOrEmpty(objectOrEmpty(entity, "inventory"), "equipped"), items).shield;
        std::string rule = dnd5e::editionRuleText(textMember(entity, "rulesetId"), "greatWeaponFighting");
        if (rule.empty())
            rule = dnd5e::editionRuleText(dnd5e::defaultRulesetId(), "greatWeaponFighting");   // an edition that does not say: the default edition rules
        for (size_t i = 0; i < attackBonuses.size() && !rule.empty(); ++i) {   // neither says: no rule to write
            const bool twoHands = held[i].twoHanded || (held[i].versatile && attackBonuses.size() == 1 && !shield);
            if (textMember(attackBonuses[i], "type") == "melee" && twoHands) attackBonuses[i]["damageDieRule"] = rule;
        }
    }
    // Two-weapon fighting: with two light melee weapons either can make the off-hand attack, which adds no positive ability modifier to its
    // damage unless the character has the Two-Weapon Fighting style
    std::vector<size_t> lights;
    for (size_t i = 0; i < attackBonuses.size(); ++i) {
        if (held[i].light && textMember(attackBonuses[i], "type") == "melee") lights.push_back(i);
    }
    if (lights.size() >= 2) {
        const bool style = hasFightingStyle(entity, "two-weapon fighting");
        for (const size_t i : lights) {
            OrderedJson& attack = attackBonuses[i];
            const double bonus = numberMember(attack, "damageBonus");
            const double abilityMod = textMember(attack, "ability") == "dex" ? dexModW : strMod;
            attack["offHandDamageBonus"] = numberJson(style ? bonus : bonus - std::max(0.0, abilityMod));
        }
    }
    // Dueling: a melee weapon in one hand and no other weapon (a versatile one counts as held in one hand; a shield is fine)
    if (loneOneHanded && attackBonuses.size() == 1 && hasFightingStyle(entity, "dueling"))
        attackBonuses[0]["damageBonus"] = numberJson(attackBonuses[0]["damageBonus"].get<double>() + 2);
    return attackBonuses;
}

// crit range and negated crits, and the extra attacks
struct AttackRules {
    double critRange = 20;
    bool critsNegated = false;
    double extraAttack = 0;
};

AttackRules deriveAttackRules(DerivedRun& r) {
    Effects& all = r.all;
    AttackRules rules;
    bool anyExtra = false;
    double bestExtra = 0;
    for (const Fx& ae : all) {
        if (ae.target() == "critical_hits_against" && ae.operation() == "immunity") rules.critsNegated = true;
        if (ae.target() == "crit_range" && ae.operation() == "set" && ae.value()) rules.critRange = std::min(rules.critRange, std::max(2.0, *ae.value()));
        if (ae.target() == "extra_attack") {
            anyExtra = true;
            bestExtra = std::max(bestExtra, ae.value().value_or(0));
        }
    }
    rules.extraAttack = anyExtra ? std::max(0.0, bestExtra) : 0;
    return rules;
}

struct SpellNumbers {
    OrderedJson spellSaveDC, spellAttackBonus, kiSaveDC, abilityBasedDC;
};

// spell numbers: the save DC and attack bonus of the spellcasting ability, a monk's ki DC, and a DC for each ability
SpellNumbers deriveSpellNumbers(DerivedRun& r) {
    const OrderedJson& entity = r.entity;
    const double pb = r.pb;
    Effects& all = r.all;
    Stats& effective = r.effective;
    const OrderedJson* sc = anyMember(entity, "spellcasting");
    const bool hasSpellcasting = sc && sc->is_object();
    OrderedJson spellSaveDC = nullptr, spellAttackBonus = nullptr, kiSaveDC = nullptr;
    if (hasSpellcasting) {
        const std::string ab = textMember(*sc, "ability");
        const double abMod = isAbility(ab) ? mod(effective.at(ab)) : mod(10);
        spellSaveDC = numberJson(8 + pb + abMod + resolveForTarget("spell_save_dc", all) + resolveForTarget("spellSaveDC", all));
        spellAttackBonus = numberJson(pb + abMod + resolveForTarget("spell_attack_bonus", all) + resolveForTarget("spellAttackBonus", all));
    }
    for (const auto& f : arrayOrEmpty(entity, "features")) {
        if (const auto m = dnd5e::declaredMartialArts(textMember(f, "id")); m && m->kiSaveDC) {
            kiSaveDC = numberJson(8 + pb + mod(effective.at("wis")) + resolveForTarget("ki_save_dc", all));
            break;
        }
    }
    OrderedJson abilityBasedDC = OrderedJson::object();
    for (const char* ab : kAbilities) abilityBasedDC[ab] = numberJson(8 + pb + mod(effective.at(ab)));
    return {spellSaveDC, spellAttackBonus, kiSaveDC, abilityBasedDC};
}

// each skill's check: the bonus, and advantage or disadvantage from the effects (they cancel to a straight roll)
void deriveSkillChecks(const DerivedRun& r, const Skills& skills, const Stats& checkStats, const OrderedJson& advantageStates, NativeDerived& out) {
    for (const auto& [name, entry] : skills) {
        const int bonus = static_cast<int>(skillBonus(r, skills, checkStats, name));
        bool adv = false, dis = false;
        OrderedJson sources = OrderedJson::array();
        for (const auto& a : advantageStates) {
            const std::string target = textMember(a, "target");
            // "ability checks": every check, as the packs write a condition's (Poisoned); attack rows have no advantage state to give it
            if (target != "skill:" + name && target != "ability_check:" + entry.ability && target != "ability checks") continue;
            adv = adv || textMember(a, "state") == "advantage";
            dis = dis || textMember(a, "state") == "disadvantage";
            sources.push_back(target);
        }
        const std::string state = adv && dis ? "straight" : adv ? "advantage" : dis ? "disadvantage" : "straight";
        const std::string dice = state == "advantage" ? "2d20kh1" : state == "disadvantage" ? "2d20kl1" : "1d20";
        OrderedJson check = OrderedJson::object();
        check["ability"] = entry.ability;
        check["bonus"] = bonus;
        check["state"] = state;
        check["expression"] = dice + (bonus >= 0 ? "+" : "") + std::to_string(bonus);
        check["sources"] = sources;
        out.skillChecks[name] = check;
    }
}

}   // namespace

NativeDerived recomputeDerived(const CharacterDocument& character, const ItemCatalog* items) {
    NativeDerived out;
    const OrderedJson& entity = character.entity();
    const double level = numberOf(objectOrEmpty(entity, "identity"), "level").value_or(1);
    const double pb = proficiencyBonusForLevel(static_cast<int>(level));
    DerivedRun r{entity, items, level, pb, foldKnownBonuses(collectAllEffects(entity, out.unsupported, items), level, pb, classSaves(entity)), {}, nullptr, {}};

    // the stages, in the order their overrides are taken and their parts of `out` written
    deriveHitDieTier(r, out);
    settleAbilityScores(r);
    const Proficiencies proficiencies = deriveProficiencies(r, out);
    const double ac = deriveArmorClass(r, out);
    const double initiative = deriveInitiative(r);
    const Speed speed = deriveSpeed(r);
    const OrderedJson sensesJson = deriveSenses(r);
    const OrderedJson movementJson = deriveMovement(r, speed);
    const OrderedJson advantageStates = deriveAdvantageStates(r);
    const OrderedJson savingThrows = deriveSavingThrows(r);

    // passive scores
    const Stats checkStats = applyAbilitySubstitutions(r.effective, r.all, "ability_checks");
    auto passive = [&](const char* skill, const char* target) {
        return 10 + skillBonus(r, proficiencies.skills, checkStats, skill) + resolveForTarget(target, r.all);
    };

    // the attacks (weapon attacks need the item catalog), the unarmed strike last
    const Stats weaponStats = applyAbilitySubstitutions(r.effective, r.all, "weapon_attacks");
    const double strMod = mod(weaponStats.at("str")), dexModW = mod(weaponStats.at("dex"));
    const OrderedJson unarmed = unarmedStrike(r, strMod, dexModW);
    OrderedJson attackBonuses = deriveWeaponAttacks(r, proficiencies.weapons, strMod, dexModW);
    attackBonuses.push_back(unarmed);
    const AttackRules attackRules = deriveAttackRules(r);
    const SpellNumbers spells = deriveSpellNumbers(r);

    for (const char* ab : kAbilities) out.abilityScores[ab] = numberJson(r.effective.at(ab));
    deriveSkillChecks(r, proficiencies.skills, checkStats, advantageStates, out);

    // the block, in the member order the phone app writes it
    OrderedJson& d = out.derived;
    d["proficiencyBonus"] = numberJson(pb);
    d["ac"] = numberJson(r.withOverride(ac, "ac"));
    d["initiative"] = numberJson(r.withOverride(initiative, "initiative"));
    d["speed"] = numberJson(r.withOverride(speed.final, "speed"));
    d["critsNegated"] = attackRules.critsNegated;
    d["critRange"] = numberJson(attackRules.critRange);
    d["passivePerception"] = numberJson(r.withOverride(passive("perception", "passivePerception"), "passivePerception"));
    d["passiveInvestigation"] = numberJson(passive("investigation", "passiveInvestigation"));
    d["passiveInsight"] = numberJson(passive("insight", "passiveInsight"));
    d["senses"] = sensesJson;
    d["movement"] = movementJson;
    d["savingThrows"] = savingThrows;
    d["attackBonuses"] = attackBonuses;
    d["advantageStates"] = advantageStates;
    d["spellSaveDC"] = spells.spellSaveDC;
    d["spellAttackBonus"] = spells.spellAttackBonus;
    d["kiSaveDC"] = spells.kiSaveDC;
    d["abilityBasedDC"] = spells.abilityBasedDC;
    d["attackActionAttacks"] = numberJson(1 + attackRules.extraAttack);

    // any override nobody above knew how to apply (e.g. a skill — mobile's own Free Edit doesn't offer those either).
    // "resource.<id>.current"/".maximum" is a real, working convention too, just not consumed here -- a custom
    // resource isn't one of the stats this function computes into `effective`/`all`, it's finalized directly in
    // core/ruleset/dnd5e/rules/Rest.cpp's reconcileEntity, which rescans entity["characterOverrides"]/["dmOverrides"] on its own
    // right after this function returns. Reporting it unsupported here would be wrong: it IS supported, just by a
    // different, later pass over the very same override records.
    for (const auto& [stat, value] : r.overrideByStat) {
        (void)value;
        if (stat.rfind("resource.", 0) == 0) continue;
        out.unsupported.push_back("an active override of " + stat);
    }

    return out;
}

DamageModifiers damageModifiersFor(const CharacterDocument& character, const std::string& damageType, const ItemCatalog* items) {
    DamageModifiers out;
    const Effects all = collectAllEffects(character.entity(), out.unsupported, items);
    bool immune = false, resist = false, vulnerable = false;
    double flat = 0;
    for (const Fx& ae : all) {
        if (ae.target() == damageType) {
            const std::string op = ae.operation();
            if (op == "immunity") immune = true;
            else if (op == "resistance") resist = true;
            else if (op == "vulnerability") vulnerable = true;
        }
        if (ae.target() == "damage_reduction:" + damageType && ae.operation() == "add" && ae.value()) flat += *ae.value();
    }
    if (immune) out.response = DamageResponse::Immunity;
    else if (resist && vulnerable) out.response = DamageResponse::None;
    else if (resist) out.response = DamageResponse::Resistance;
    else if (vulnerable) out.response = DamageResponse::Vulnerability;
    out.flatReduction = static_cast<int>(flat);
    return out;
}

int characterLevel(const OrderedJson& entity, int whenMissing) {
    if (!entity.is_object() || !entity.contains("identity") || !entity["identity"].is_object()) return whenMissing;
    const OrderedJson& identity = entity["identity"];
    return identity.contains("level") && identity["level"].is_number() ? identity["level"].get<int>() : whenMissing;
}

int sourceLevel(const OrderedJson& entity, const std::string& sourceKind, const std::string& sourceId) {
    return static_cast<int>(ownClassLevel(entity, sourceKind, sourceId).value_or(characterLevel(entity)));
}

std::set<std::string> proficientSaves(const OrderedJson& entity, const ItemCatalog* items) {
    std::set<std::string> saves = classSaves(entity);
    for (const auto& view : activeEffectsOfEntity(entity, items)) {
        const std::string target = textMember(view.effect, "target");
        if (truthyMember(view.effect, "addProficiencyBonus") && target.rfind(kSavePrefix, 0) == 0) saves.insert(target.substr(kSavePrefix.size()));
    }
    return saves;
}

int abilityModifierFromEffects(const CharacterDocument& character, const std::string& ability, const ItemCatalog* items) {
    std::vector<std::string> ignored;
    const Effects all = collectAllEffects(character.entity(), ignored, items);
    const Stats stats = applyStatModifiers(statsOf(character.entity()), all);
    auto it = stats.find(ability);
    return static_cast<int>(mod(it == stats.end() ? 10 : it->second));
}

int hitDieTierOf(const CharacterDocument& character, const ItemCatalog* items) {
    std::vector<std::string> ignored;
    const Effects all = collectAllEffects(character.entity(), ignored, items);
    return std::max(0, static_cast<int>(std::trunc(resolveForTarget("hit_die_tier", all))));
}

std::vector<ActiveEffectView> activeEffectsOf(const CharacterDocument& character, const ItemCatalog* items) {
    return activeEffectsOfEntity(character.entity(), items);
}

std::vector<ActiveEffectView> activeEffectsOfEntity(const OrderedJson& entity, const ItemCatalog* items) {
    std::vector<std::string> unsupported;
    const Effects all = collectAllEffects(entity, unsupported, items);
    std::vector<ActiveEffectView> out;
    out.reserve(all.size());
    for (const Fx& fx : all) out.push_back({fx.effect, fx.sourceName, fx.sourceKind});
    return out;
}

namespace {

// every effect in force with its number worked out (level, proficiency bonus, ability modifier): what an explanation has to be built from
std::vector<ActiveEffectView> effectsInNumbers(const OrderedJson& entity, const ItemCatalog* items) {
    std::vector<std::string> unsupported;
    const double level = characterLevel(entity, 1), pb = proficiencyBonusForLevel(static_cast<int>(level));
    Effects all = foldKnownBonuses(collectAllEffects(entity, unsupported, items), level, pb, classSaves(entity));
    foldAbilityModifiers(all, applyStatModifiers(statsOf(entity), all));
    std::vector<ActiveEffectView> out;
    for (const Fx& fx : all) out.push_back({fx.effect, fx.sourceName, fx.sourceKind});
    return out;
}

}   // namespace

// ── explainability (src/engine/audit.ts) ──────────────────────────────────────────────────────────────────────────────────

std::vector<ValuePart> resolveTargetBreakdown(const std::string& target, const std::vector<ActiveEffectView>& effects) {
    std::vector<ValuePart> parts;
    bool hasSet = false;
    double setValue = 0;
    std::string setLabel;
    double addSum = 0;
    double product = 1;
    bool hasMultiply = false;
    std::vector<std::string> multiplyLabels;

    for (const auto& view : effects) {
        if (textMember(view.effect, "target") != target) continue;
        const auto v = numberOf(view.effect, "value");
        if (!v) continue;
        const std::string op = textMember(view.effect, "operation");
        const std::string label = view.sourceName.empty() ? std::string("Effect") : view.sourceName;
        if (op == "set") {
            if (!hasSet || *v > setValue) {
                setValue = *v;
                setLabel = label;
                hasSet = true;
            }
        } else if (op == "add") {
            addSum += *v;
            if (*v != 0) parts.push_back({label, static_cast<int>(*v)});
        } else if (op == "multiply") {
            product *= *v;
            hasMultiply = true;
            multiplyLabels.push_back(label);
        }
    }

    if (hasSet) parts.insert(parts.begin(), ValuePart{setLabel, static_cast<int>(setValue)});

    if (hasMultiply) {
        // resolveCombine multiplies (base + addSum) as a whole, not each contribution individually — one net adjustment
        // line keeps the parts summing to exactly what resolveCombine(effects) returns.
        const double withAdditive = setValue + addSum;
        const double afterMultiply = withAdditive * product;
        const int delta = static_cast<int>(afterMultiply - withAdditive);
        if (delta != 0) {
            parts.push_back({multiplyLabels.size() == 1 ? multiplyLabels[0] : std::string("Multiplier"), delta});
        }
    }

    return parts;
}

std::string abilityModifierLabel(const std::string& ability) {
    static const std::map<std::string, std::string> names = {
        {"str", "Strength"}, {"dex", "Dexterity"}, {"con", "Constitution"}, {"int", "Intelligence"}, {"wis", "Wisdom"}, {"cha", "Charisma"},
    };
    const auto it = names.find(ability);
    return (it != names.end() ? it->second : ability) + " modifier";
}

std::optional<std::vector<ValuePart>> explainStat(const CharacterDocument& character, const std::string& stat, const ItemCatalog* items) {
    const OrderedJson& entity = character.entity();
    const std::vector<ActiveEffectView> effects = effectsInNumbers(entity, items);
    const int level = characterLevel(entity, 1);
    const int pb = proficiencyBonusForLevel(level);
    auto abilityPart = [&](const std::string& ability) {
        return ValuePart{abilityModifierLabel(ability), abilityModifierFromEffects(character, ability, items)};
    };

    if (isAbility(stat)) {
        std::vector<ValuePart> parts;
        parts.push_back({"Base", static_cast<int>(numberOf(objectOrEmpty(entity, "stats"), stat.c_str()).value_or(10))});
        for (auto& p : resolveTargetBreakdown(stat, effects)) parts.push_back(p);
        return parts;
    }

    if (stat.rfind("save_", 0) == 0) {
        const std::string ability = stat.substr(5);
        if (!isAbility(ability)) return std::nullopt;
        std::vector<ValuePart> parts;
        parts.push_back(abilityPart(ability));
        if (classSaves(entity).count(ability)) parts.push_back({"Proficiency bonus", pb});
        for (auto& p : resolveTargetBreakdown("savingThrows." + ability, effects)) parts.push_back(p);
        return parts;
    }

    if (stat == "initiative") {
        std::vector<ValuePart> parts;
        parts.push_back(abilityPart("dex"));
        for (auto& p : resolveTargetBreakdown("initiative", effects)) parts.push_back(p);
        bool wholeBonus = false;
        for (const auto& e : effects)
            wholeBonus = wholeBonus || (textMember(e.effect, "target") == "initiative" && truthyMember(e.effect, "addProficiencyBonus"));
        if (const HalfBonus half = wholeBonus ? HalfBonus{} : halfProficiency(entity, pb, "dex", true); half.value)
            parts.push_back({half.featureName + " (half proficiency)", half.value});
        return parts;
    }

    static const std::map<std::string, std::string> kPassiveSkill = {
        {"passivePerception", "perception"},
        {"passiveInvestigation", "investigation"},
        {"passiveInsight", "insight"},
    };
    if (const auto passiveIt = kPassiveSkill.find(stat); passiveIt != kPassiveSkill.end()) {
        std::vector<ValuePart> parts;
        parts.push_back({"Base", 10});
        if (const auto skillParts = explainStat(character, passiveIt->second, items)) {
            for (auto& p : *skillParts) parts.push_back(p);
        }
        for (auto& p : resolveTargetBreakdown(stat, effects)) parts.push_back(p);
        return parts;
    }

    if (stat == "spellSaveDC" || stat == "spellAttackBonus") {
        const OrderedJson* sc = anyMember(entity, "spellcasting");
        if (!sc || !sc->is_object()) return std::nullopt;
        const std::string ability = textMember(*sc, "ability");
        std::vector<ValuePart> parts;
        if (stat == "spellSaveDC") parts.push_back({"Base", 8});
        parts.push_back({"Proficiency bonus", pb});
        if (isAbility(ability)) parts.push_back(abilityPart(ability));
        const std::string snakeTarget = stat == "spellSaveDC" ? "spell_save_dc" : "spell_attack_bonus";
        for (auto& p : resolveTargetBreakdown(snakeTarget, effects)) parts.push_back(p);
        for (auto& p : resolveTargetBreakdown(stat, effects)) parts.push_back(p);
        return parts;
    }

    // the armor class: the parts the pipeline already keeps for the sheet, which add up to it
    if (stat == "ac") return recomputeDerived(character, items).armorClassBreakdown;

    // the speed: the base (or what sets it outright), each effect that changes it, and 2024 exhaustion. Whatever else moves the number (a beast
    // form, a halving, a speed of 0, a number set by hand) is one last line, so the parts always add up to what the sheet shows.
    if (stat == "speed") {
        const NativeDerived native = recomputeDerived(character, items);
        const int finalSpeed = static_cast<int>(numberMember(native.derived, "speed"));
        bool setOutright = false;
        for (const auto& e : effects) {
            if (textMember(e.effect, "target") == "speed" && textMember(e.effect, "operation") == "set") setOutright = true;
        }
        std::vector<ValuePart> parts;
        if (!setOutright) parts.push_back({"Base", static_cast<int>(numberOf(objectOrEmpty(entity, "resources"), "speed").value_or(30))});
        for (auto& p : resolveTargetBreakdown("speed", effects)) parts.push_back(p);
        if (dnd5e::editionRule(textMember(entity, "rulesetId"), "exhaustionCostsSpeed")) {
            const int exhaustion = static_cast<int>(numberOf(objectOrEmpty(entity, "conditionMonitor"), "exhaustion").value_or(0));
            if (exhaustion > 0) parts.push_back({"Exhaustion " + std::to_string(exhaustion), -5 * exhaustion});
        }
        int sum = 0;
        for (const auto& p : parts) sum += p.value;
        if (sum != finalSpeed) parts.push_back({"Other (a beast form, a halving, a condition or a number set by hand)", finalSpeed - sum});
        return parts;
    }

    if (stat == "kiSaveDC") {
        bool hasMartialArts = false;
        for (const auto& f : arrayOrEmpty(entity, "features")) {
            if (const auto m = dnd5e::declaredMartialArts(textMember(f, "id")); m && m->kiSaveDC) hasMartialArts = true;
        }
        if (!hasMartialArts) return std::nullopt;
        std::vector<ValuePart> parts;
        parts.push_back({"Base", 8});
        parts.push_back({"Proficiency bonus", pb});
        parts.push_back(abilityPart("wis"));
        for (auto& p : resolveTargetBreakdown("ki_save_dc", effects)) parts.push_back(p);
        return parts;
    }

    // a skill id: read the ability/proficiency facts recomputeDerived already resolved (entitlement-driven; not worth a
    // second, independent implementation here), but rebuild the arithmetic itself from the same effects used everywhere
    // else in this function, so a real drift between the two would show up as the parts not summing to the real bonus.
    const NativeDerived native = recomputeDerived(character, items);
    if (native.skillChecks.contains(stat)) {
        const OrderedJson& check = native.skillChecks[stat];
        const std::string ability = textMember(check, "ability");
        const OrderedJson& flags = native.skillFlags.contains(stat) ? native.skillFlags[stat] : OrderedJson::object();
        const bool expertise = flagMember(flags, "expertise", false);
        const bool trained = flagMember(flags, "trained", false);
        std::vector<ValuePart> parts;
        if (isAbility(ability)) parts.push_back(abilityPart(ability));
        if (expertise) parts.push_back({"Proficiency bonus (expertise)", pb * 2});
        else if (trained) parts.push_back({"Proficiency bonus", pb});
        else if (const HalfBonus half = halfProficiency(entity, pb, ability, false); half.value)
            parts.push_back({half.featureName + " (half proficiency)", half.value});
        for (auto& p : resolveTargetBreakdown("skill." + stat, effects)) parts.push_back(p);
        return parts;
    }

    return std::nullopt;
}

std::string abilityName(const std::string& ab) {
    if (ab == "str") return "Strength";
    if (ab == "dex") return "Dexterity";
    if (ab == "con") return "Constitution";
    if (ab == "int") return "Intelligence";
    if (ab == "wis") return "Wisdom";
    if (ab == "cha") return "Charisma";
    return ab;   // not one of the six: its own id
}

}   // namespace grimoire
