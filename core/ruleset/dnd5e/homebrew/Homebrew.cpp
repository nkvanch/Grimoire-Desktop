#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/Dnd5eFacts.h"
#include "core/ruleset/dnd5e/rules/AbilityBonuses.h"
#include "core/ruleset/dnd5e/rules/FormulaScope.h"
#include "core/ruleset/dnd5e/rules/RecordOverlay.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <functional>
#include <regex>
#include <set>
#include <sstream>

namespace grimoire {

namespace {

// ── JavaScript-flavoured readers (the drafts hold what a person typed) ─────────────────────────────────────────────────────

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// parseInt(text, 10): the leading integer, or nothing (NaN)
std::optional<long long> jsParseInt(const std::string& text) {
    size_t i = 0;
    while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
    bool negative = false;
    if (i < text.size() && (text[i] == '+' || text[i] == '-')) {
        negative = text[i] == '-';
        ++i;
    }
    const size_t start = i;
    long long value = 0;
    while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) {
        if (value < 100000000000000LL) value = value * 10 + (text[i] - '0');
        ++i;
    }
    if (i == start) return std::nullopt;
    return negative ? -value : value;
}

// parseFloat(text): the leading decimal number, or nothing (NaN)
std::optional<double> jsParseFloat(const std::string& text) {
    size_t i = 0;
    while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
    const size_t begin = i;
    if (i < text.size() && (text[i] == '+' || text[i] == '-')) ++i;
    size_t digits = 0;
    while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) {
        ++i;
        ++digits;
    }
    if (i < text.size() && text[i] == '.') {
        ++i;
        while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) {
            ++i;
            ++digits;
        }
    }
    if (digits == 0) return std::nullopt;
    if (i < text.size() && (text[i] == 'e' || text[i] == 'E')) {
        size_t j = i + 1;
        if (j < text.size() && (text[j] == '+' || text[j] == '-')) ++j;
        size_t expDigits = 0;
        while (j < text.size() && std::isdigit(static_cast<unsigned char>(text[j]))) {
            ++j;
            ++expDigits;
        }
        if (expDigits > 0) i = j;
    }
    return std::strtod(text.substr(begin, i - begin).c_str(), nullptr);
}

// a draft member as text ("" when missing); a number typed into a text field reads as its digits
std::string S(const OrderedJson& o, const char* key) {
    auto it = o.find(key);
    if (it == o.end() || it->is_null()) return std::string();
    if (it->is_string()) return it->get<std::string>();
    if (it->is_number() || it->is_boolean()) return it->dump();
    return std::string();
}

// a draft's list of texts; an entry of another kind, from a damaged or hand-made pack, is not one
OrderedJson texts(const OrderedJson& o, const char* key) {
    OrderedJson out = OrderedJson::array();
    for (const auto& x : arrayOrEmpty(o, key))
        if (x.is_string()) out.push_back(x);
    return out;
}

bool has(const OrderedJson& o, const char* key) {
    auto it = o.find(key);
    return it != o.end() && !it->is_null();
}

bool B(const OrderedJson& o, const char* key) {
    auto it = o.find(key);
    if (it == o.end() || it->is_null()) return false;
    if (it->is_boolean()) return it->get<bool>();
    if (it->is_number()) return it->get<double>() != 0;
    if (it->is_string()) return !it->get<std::string>().empty();
    return true;
}

OrderedJson numberJson(double value) {
    if (std::isfinite(value) && value == std::floor(value) && std::fabs(value) < 9e15) return static_cast<long long>(value);
    return value;
}

std::string replaceWhitespaceRuns(const std::string& s, char with) {
    std::string out;
    bool inRun = false;
    for (char c : s) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!inRun) out.push_back(with);
            inRun = true;
        } else {
            out.push_back(c);
            inRun = false;
        }
    }
    return out;
}

OrderedJson effect(const char* type, const std::string& target, const char* operation, const OrderedJson& value) {
    OrderedJson e = OrderedJson::object();
    e["type"] = type;
    e["target"] = target;
    e["operation"] = operation;
    e["value"] = value;
    e["condition"] = nullptr;
    return e;
}

const char* const kAbilities[6] = {"str", "dex", "con", "int", "wis", "cha"};

struct StatSpec {
    const char* key;
    const char* effectTarget;
    std::vector<std::string> ops;
};

const std::vector<StatSpec>& statSpecs() {
    static const std::vector<StatSpec> specs = {
        {"speed", "speed", {"add", "set", "scale"}},
        {"initiative", "initiative", {"add", "scale"}},
        {"extra_attack", "extra_attack", {"add"}},
        {"spell_save_dc", "spell_save_dc", {"add"}},
        {"spell_attack_bonus", "spell_attack_bonus", {"add"}},
        {"passive_perception", "passivePerception", {"add"}},
        {"passive_investigation", "passiveInvestigation", {"add"}},
        {"passive_insight", "passiveInsight", {"add"}},
        {"saving_throw", "savingThrows", {"add"}},
        {"this_weapon", "this_weapon", {"add"}},   // only an infusion's: the item it is on
    };
    return specs;
}

// ── traits ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────

// "other" compiles to the untracked "free" action (D&D's own "free action" concept, no inherent limit) exactly as
// before. "custom_slot" is new (Phase 8): the action economy used to recognise only "action"/"bonus_action"/
// "reaction", with no way for a homebrew trait to claim its own once-per-turn slot (Ainz's Staff acting on its own,
// a legendary-action-style ability); the author-typed name is slugified with the same toId() every other
// author-facing name-to-id convention in this file already uses, and becomes the REAL, tracked actionType that
// core/ruleset/dnd5e/rules/Cards.cpp's resourceAndEconomyLegal/useActionCard key their turnState.custom bookkeeping off of. A
// blank name falls back to "free" rather than compiling an empty, meaningless actionType.
std::string resolveActionType(const OrderedJson& t) {
    const std::string raw = S(t, "actionType");
    if (raw == "other") return "free";
    if (raw == "custom_slot") {
        const std::string slot = toId(trim(S(t, "actionTypeCustomSlot")));
        return slot.empty() ? std::string("free") : slot;
    }
    return raw;
}

std::string resolveRecharge(const std::string& recharge, const std::string& other) {
    // "manual" is the new, single name for what used to be three separate hardcoded choices ("monthly"/"yearly"/
    // "other"), all of which meant "no engine automation, described in the author's own words" -- it needs the
    // exact same free-text substitution "other" already had, or an author's actual description (e.g. "every 7
    // days") would compile away into the bare, uninformative literal string "manual" instead of reaching the
    // compiled resource at all.
    if (recharge != "other" && recharge != "manual") return recharge;
    const std::string text = trim(other);
    if (lower(text) == "dawn") return "dawn";
    return text.empty() ? recharge : text;
}

std::string disambiguateId(const std::string& base, TraitBuildContext& ctx) {
    std::string candidate = base;
    int n = 2;
    while (ctx.usedIds.count(candidate)) {
        candidate = base + "_" + std::to_string(n);
        ++n;
    }
    ctx.usedIds.insert(candidate);
    return candidate;
}

OrderedJson buildRequiresSave(const OrderedJson& t) {
    if (!B(t, "saveEnabled")) return nullptr;
    const std::string ability = has(t, "saveAbility") ? S(t, "saveAbility") : std::string("wis");
    const std::string mode = has(t, "saveDcMode") ? S(t, "saveDcMode") : std::string("ability");
    OrderedJson r = OrderedJson::object();
    r["ability"] = ability;
    if (mode == "spell") {
        r["dc"] = "spell_save_dc";
    } else if (mode == "fixed") {
        const auto n = jsParseInt(S(t, "saveDcFixed"));
        r["dc"] = (n && *n > 0) ? *n : 10;
    } else {
        r["dc"] = OrderedJson{{"ability", has(t, "saveDcAbility") ? S(t, "saveDcAbility") : std::string("cha")}};
    }
    return r;
}

struct Spent {
    std::string resourceId;
    long long quantity = 1;
};

std::optional<Spent> spentResource(const OrderedJson& t, const TraitBuildContext& ctx) {
    const std::string raw = trim(S(t, "spendsResourceId"));
    if (raw.empty()) return std::nullopt;
    std::string resourceId;
    if (raw.rfind("local:", 0) == 0) {
        auto it = ctx.localResources.find(raw.substr(6));
        if (it == ctx.localResources.end()) return std::nullopt;
        resourceId = it->second;
    } else {
        resourceId = raw;
    }
    if (resourceId.empty()) return std::nullopt;
    const std::string q = has(t, "spendsQuantity") ? S(t, "spendsQuantity") : std::string("1");
    long long quantity = jsParseInt(q).value_or(0);
    if (quantity == 0) quantity = 1;
    return Spent{resourceId, std::max<long long>(1, quantity)};
}

OrderedJson scaledPool(OrderedJson pool, const OrderedJson& t) {
    const std::string scaling = S(t, "usesScaling");
    if (scaling == "proficiency") {
        pool["perProficiencyBonus"] = true;
    } else if (scaling == "ability") {
        if (!S(t, "usesScalingAbility").empty()) pool["perAbilityModifier"] = S(t, "usesScalingAbility");
    } else if (scaling == "level") {
        const auto n = jsParseInt(S(t, "usesPerLevel"));
        if (n && *n > 0) pool["perLevel"] = *n;
    }
    // a formula for the maximum (engine gaps, Task 1); one that does not read as a number is left out, and the editor says why
    if (scaling == "formula") {
        const std::string formula = trim(S(t, "usesFormula"));
        if (!formula.empty() && checkFormulaText(formula, false).empty()) pool["maxFormula"] = formula;
    }
    // uses of this pool can be given to another character (engine gaps, Task 5)
    if (B(t, "canGive")) {
        const std::string endsOn = S(t, "giftEndsOn");
        pool["giftable"] =
            OrderedJson{{"label", trim(S(t, "giftLabel"))}, {"endsOn", endsOn == "short_rest" || endsOn == "manual" ? endsOn : std::string("long_rest")}};
    }
    return pool;
}

OrderedJson baseFeature(const OrderedJson& t, const TraitBuildOptions& opts, const std::string& id) {
    OrderedJson f = OrderedJson::object();
    f["id"] = id;
    f["name"] = S(t, "name");
    const std::string description = trim(S(t, "description"));
    f["description"] = description.empty() ? S(t, "name") : description;
    f["source"] = OrderedJson{{"kind", opts.sourceKind}, {"refId", opts.sourceRefId}};
    f["level"] = opts.level ? OrderedJson(*opts.level) : OrderedJson(nullptr);
    f["actions"] = OrderedJson::array();
    f["choices"] = OrderedJson::array();
    f["passive"] = true;
    return f;
}

struct Core {
    OrderedJson feature;
    OrderedJson resource = nullptr;
    OrderedJson extraFeatures = nullptr;
    OrderedJson extraResources = nullptr;
};

// what every kind of trait builds on: the feature's base and the rest of the result; done() finishes it with the trait's effects
struct CoreBuild {
    const OrderedJson& t;
    const TraitBuildOptions& opts;
    TraitBuildContext& ctx;
    std::string name;
    std::string fid;
    OrderedJson base;
    Core out;
    Core done(OrderedJson effects) {
        base["effects"] = std::move(effects);
        out.feature = base;
        return out;
    }
};

// ability scores and armour class
std::optional<Core> buildAbilityAndArmor(CoreBuild& b, const std::string& kind) {
    const OrderedJson& t = b.t;
    const OrderedJson none = OrderedJson::array();
    const auto done = [&b](OrderedJson effects) { return b.done(std::move(effects)); };
    if (kind == "ability_score") {
        const long long amount = jsParseInt(S(t, "abilityAmount")).value_or(0);
        OrderedJson fx = OrderedJson::array();
        if (amount != 0) fx.push_back(effect("stat_modifier", S(t, "abilityTarget"), "add", amount));
        return done(fx);
    }
    if (kind == "unarmored_defense") {
        const auto base10 = jsParseInt(S(t, "unarmoredBase"));
        std::vector<std::string> abilities;
        for (const auto& a : texts(t, "unarmoredAbilities")) abilities.push_back(a.get<std::string>());
        if (abilities.empty() || !base10) return done(none);
        OrderedJson caps = OrderedJson::object();
        const OrderedJson capsIn = t.contains("unarmoredCaps") && t["unarmoredCaps"].is_object() ? t["unarmoredCaps"] : OrderedJson::object();
        for (const auto& a : abilities) {
            if (!capsIn.contains(a)) continue;
            const auto cap = jsParseInt(capsIn[a].is_string() ? capsIn[a].get<std::string>() : capsIn[a].dump());
            if (cap) caps[a] = *cap;
        }
        OrderedJson e = effect("base_ac_formula", "ac", "set", *base10);
        OrderedJson list = OrderedJson::array();
        for (const auto& a : abilities) list.push_back(a);
        e["formulaAbilities"] = list;
        if (!caps.empty()) e["formulaAbilityCap"] = caps;
        return done(OrderedJson::array({e}));
    }
    if (kind == "ac_bonus") {
        const auto amount = jsParseInt(S(t, "acBonusAmount"));
        OrderedJson fx = OrderedJson::array();
        if (amount && *amount != 0) fx.push_back(effect("stat_modifier", "ac", "add", *amount));
        return done(fx);
    }
    return std::nullopt;
}

// a form the character can take, and a companion it can summon
std::optional<Core> buildFormsAndCompanions(CoreBuild& b, const std::string& kind) {
    const OrderedJson& t = b.t;
    OrderedJson& base = b.base;
    const OrderedJson none = OrderedJson::array();
    const auto done = [&b](OrderedJson effects) { return b.done(std::move(effects)); };
    if (kind == "transformation") {
        // a way to take a monster's form (core/ruleset/dnd5e/rules/Transformation)
        OrderedJson tmpl = OrderedJson::object();
        const std::string label = trim(S(t, "transformName"));
        tmpl["name"] = label.empty() ? trim(S(t, "name")) : label;
        OrderedJson forms = OrderedJson::object();
        OrderedJson ids = OrderedJson::array();
        std::stringstream list(S(t, "transformForms"));
        for (std::string part; std::getline(list, part, ',');) {
            const std::string one = trim(part);
            if (!one.empty()) ids.push_back(one);
        }
        if (!ids.empty()) {
            forms["ids"] = ids;
        } else {
            OrderedJson filter = OrderedJson::object();
            const std::string type = lower(trim(S(t, "transformType")));
            if (!type.empty()) filter["creatureType"] = type;
            const std::string maxCr = trim(S(t, "transformMaxCr"));
            if (const auto f = jsParseFloat(maxCr); f && !maxCr.empty() && maxCr.find_first_not_of("0123456789.") == std::string::npos) filter["maxCr"] = *f;
            // "1/4", as the books write it, is a formula (0.25): a plain number stops at the "/" and would read it as 1
            else if (!maxCr.empty() && checkFormulaText(maxCr, false).empty()) filter["maxCr"] = maxCr;
            if (!filter.empty()) forms["filter"] = filter;
        }
        tmpl["forms"] = forms;
        const std::string pool = trim(S(t, "transformCostPool"));
        if (!pool.empty())
            tmpl["cost"] = OrderedJson{{"resourceId", pool}, {"amount", std::max<long long>(1, jsParseInt(S(t, "transformCostAmount")).value_or(1))}};
        const std::string hours = trim(S(t, "transformHours"));
        if (const auto n = jsParseInt(hours); n && std::to_string(*n) == hours) tmpl["durationHours"] = std::max<long long>(1, *n);
        else if (!hours.empty() && checkFormulaText(hours, false).empty()) tmpl["durationHours"] = hours;
        if (B(t, "transformBonusAction")) tmpl["bonusAction"] = true;
        base["transformation"] = tmpl;
        return done(none);
    }
    if (kind == "companion") {
        // a creature the character can summon (core/ruleset/dnd5e/rules/Summons)
        OrderedJson tmpl = OrderedJson::object();
        const std::string companionName = trim(S(t, "companionName"));
        tmpl["name"] = companionName.empty() ? trim(S(t, "name")) : companionName;
        tmpl["ac"] = jsParseInt(S(t, "companionAc")).value_or(10);
        const std::string hp = trim(S(t, "companionHp"));
        if (const auto n = jsParseInt(hp); n && std::to_string(*n) == hp) tmpl["hp"] = std::max<long long>(1, *n);
        else if (!hp.empty() && checkFormulaText(hp, false).empty()) tmpl["hpFormula"] = hp;
        else tmpl["hp"] = 1;
        tmpl["speed"] = jsParseInt(S(t, "companionSpeed")).value_or(30);
        OrderedJson immunities = OrderedJson::array();
        std::stringstream list(S(t, "companionImmunities"));
        for (std::string part; std::getline(list, part, ',');) {
            const std::string type = lower(trim(part));
            if (!type.empty()) immunities.push_back(type);
        }
        tmpl["immunities"] = immunities;
        OrderedJson attacks = OrderedJson::array();
        if (t.contains("companionAttacks") && t["companionAttacks"].is_array()) {
            for (const auto& a : t["companionAttacks"]) {
                const std::string attackName = trim(S(a, "name"));
                if (attackName.empty()) continue;
                attacks.push_back(OrderedJson{{"name", attackName}, {"damageDice", trim(S(a, "damageDice"))}, {"damageType", lower(trim(S(a, "damageType")))}});
            }
        }
        tmpl["attacks"] = attacks;
        const std::string capName = trim(S(t, "capacityName"));
        const std::string capMax = trim(S(t, "capacityMax"));
        if (!capName.empty() || !capMax.empty()) {
            OrderedJson capacity = OrderedJson::object();
            if (!capName.empty()) capacity["name"] = capName;
            if (lower(capMax) == "unlimited") capacity["max"] = "unlimited";
            else if (const auto n = jsParseInt(capMax); n && std::to_string(*n) == capMax) capacity["max"] = std::max<long long>(0, *n);
            else if (!capMax.empty() && checkFormulaText(capMax, false).empty()) capacity["max"] = capMax;
            else capacity["max"] = 1;
            tmpl["capacity"] = capacity;
        }
        if (const auto w = jsParseInt(S(t, "summonWeight")); w && *w > 1) tmpl["weight"] = *w;
        base["companionTemplate"] = tmpl;
        return done(none);
    }
    return std::nullopt;
}

// a change to a record the character holds, and a bonus to a number
std::optional<Core> buildChangesAndBonuses(CoreBuild& b, const std::string& kind) {
    const OrderedJson& t = b.t;
    OrderedJson& base = b.base;
    const OrderedJson none = OrderedJson::array();
    const auto done = [&b](OrderedJson effects) { return b.done(std::move(effects)); };
    if (kind == "modify_record") {
        // changes laid over an existing spell or weapon while the character has this feature (core/ruleset/dnd5e/rules/RecordOverlay); a change outside the
        // allowed list is left out (the editor says why)
        const std::string type = S(t, "recordType") == "weapon" ? "weapon" : "spell";
        const OrderedJson rawMatch = t.contains("recordMatch") && t["recordMatch"].is_object() ? t["recordMatch"] : OrderedJson::object();
        OrderedJson match = OrderedJson::object();
        if (flagMember(rawMatch, "all", false)) match["all"] = true;
        for (const char* key : {"id", "school", "property"}) {
            const std::string v = trim(S(rawMatch, key));
            if (!v.empty() && match.empty()) match[key] = v;
        }
        OrderedJson kept = OrderedJson::array();
        if (t.contains("recordChanges") && t["recordChanges"].is_array()) {
            for (const auto& c : t["recordChanges"]) {
                if (!c.is_object() || !recordChangeProblems(c, type).empty()) continue;
                kept.push_back(OrderedJson{{"property", S(c, "property")}, {"op", S(c, "op")}, {"value", c.contains("value") ? c["value"] : OrderedJson("")}});
            }
        }
        if (!match.empty() && !kept.empty())
            base["recordChanges"] = OrderedJson::array({OrderedJson{{"recordType", type}, {"match", match}, {"changes", kept}}});
        return done(none);
    }
    if (kind == "stat_bonus") {
        const std::string wanted = has(t, "statTarget") ? S(t, "statTarget") : std::string("speed");
        const StatSpec* spec = &statSpecs()[0];
        for (const auto& s : statSpecs()) {
            if (wanted == s.key) {
                spec = &s;
                break;
            }
        }
        const std::string requested = has(t, "statOperation") ? S(t, "statOperation") : std::string("add");
        const std::string op = std::find(spec->ops.begin(), spec->ops.end(), requested) != spec->ops.end() ? requested : std::string("add");
        double amount = 0;
        bool finite = false;
        if (op == "scale") {
            const auto v = jsParseFloat(S(t, "statAmount"));
            if (v) {
                amount = *v;
                finite = std::isfinite(amount);
            }
        } else {
            const auto v = jsParseInt(S(t, "statAmount"));
            if (v) {
                amount = static_cast<double>(*v);
                finite = true;
            }
        }
        const bool meaningful = finite && (op == "set" || (op == "scale" ? (amount > 0 && amount != 1) : amount != 0));
        if (!meaningful) return done(none);
        std::vector<std::string> targets;
        if (std::string(spec->key) == "saving_throw") {
            const std::string which = has(t, "statSaveAbility") ? S(t, "statSaveAbility") : std::string("all");
            if (which == "all") {
                for (const char* a : kAbilities) targets.push_back(std::string("savingThrows.") + a);
            } else {
                targets.push_back("savingThrows." + which);
            }
        } else {
            targets.push_back(spec->effectTarget);
        }
        OrderedJson fx = OrderedJson::array();
        for (const auto& target : targets) fx.push_back(effect("stat_modifier", target, op.c_str(), numberJson(amount)));
        return done(fx);
    }
    return std::nullopt;
}

// proficiencies, immunities, senses, movement and damage defences
std::optional<Core> buildTraits(CoreBuild& b, const std::string& kind) {
    const OrderedJson& t = b.t;
    OrderedJson& base = b.base;
    const OrderedJson none = OrderedJson::array();
    const auto done = [&b](OrderedJson effects) { return b.done(std::move(effects)); };
    if (kind == "gear_proficiency") {
        const std::string gear = replaceWhitespaceRuns(lower(trim(S(t, "gearName"))), '_');
        if (gear.empty()) return done(none);
        const std::string gearKind = S(t, "gearKind") == "weapon" ? "weapon" : "armor";
        return done(OrderedJson::array({effect("grant_proficiency", gearKind + ":" + gear, "add", nullptr)}));
    }
    if (kind == "condition_immunity") {
        const std::string target = lower(trim(S(t, "conditionImmunityTarget")));
        if (target.empty()) return done(none);
        OrderedJson e = effect("condition_immunity", target, "immunity", nullptr);
        return done(OrderedJson::array({e}));
    }
    if (kind == "skill_proficiency") {
        return done(OrderedJson::array({effect("grant_proficiency", "skill:" + S(t, "skillTarget"), B(t, "skillExpertise") ? "multiply" : "add", nullptr)}));
    }
    if (kind == "tool_proficiency") {
        const std::string tool = trim(S(t, "toolName"));
        if (tool.empty()) return done(none);
        return done(OrderedJson::array({effect("grant_proficiency", "tool:" + replaceWhitespaceRuns(lower(tool), '_'), "add", nullptr)}));
    }
    if (kind == "advantage_disadvantage") {
        const std::string desc = trim(S(t, "advTarget"));
        if (desc.empty()) return done(none);
        const std::string direction = S(t, "advDirection");
        return done(OrderedJson::array({effect("stat_modifier", desc, direction.c_str(), nullptr)}));
    }
    if (kind == "sense") {
        const long long range = jsParseInt(S(t, "senseRange")).value_or(0);
        OrderedJson fx = OrderedJson::array();
        if (range > 0) {
            OrderedJson e = effect("grant_sense", "senses", "add", nullptr);
            e["senseType"] = S(t, "senseType");
            e["senseRange"] = range;
            fx.push_back(e);
        }
        return done(fx);
    }
    if (kind == "movement") {
        const long long range = jsParseInt(S(t, "moveRange")).value_or(0);
        OrderedJson fx = OrderedJson::array();
        if (range > 0) {
            OrderedJson e = effect("grant_movement", "movement", "add", nullptr);
            e["movementType"] = S(t, "moveType");
            e["movementRange"] = range;
            fx.push_back(e);
        }
        return done(fx);
    }
    if (kind == "movement_condition") {
        OrderedJson fx = OrderedJson::array();
        for (const auto& c : texts(t, "moveCondTargets"))
            fx.push_back(effect("suppress_condition_effects", c.get<std::string>(), "suppress", OrderedJson::array({"speed"})));
        const std::string flavor = trim(S(t, "moveCondFlavor"));
        if (!flavor.empty()) {
            const std::string d = base["description"].get<std::string>();
            base["description"] = d + (!d.empty() && d.back() == '.' ? "" : ".") + " " + flavor;
        }
        return done(fx);
    }
    if (kind == "damage_resistance" || kind == "damage_immunity" || kind == "damage_vulnerability") {
        const std::string damageType = lower(trim(S(t, "damageType")));
        if (damageType.empty()) return done(none);
        const char* type = kind == "damage_immunity" ? "grant_immunity" : "grant_resistance";
        const char* op = kind == "damage_resistance" ? "resistance" : kind == "damage_immunity" ? "immunity" : "vulnerability";
        return done(OrderedJson::array({effect(type, damageType, op, nullptr)}));
    }
    return std::nullopt;
}

// spells the trait grants
std::optional<Core> buildSpellGrant(CoreBuild& b, const std::string& kind) {
    const OrderedJson& t = b.t;
    const std::string& name = b.name;
    const std::string& fid = b.fid;
    OrderedJson& base = b.base;
    Core& out = b.out;
    if (kind == "spell_grant") {
        OrderedJson fx = OrderedJson::array();
        if (!S(t, "spellGrantCantripId").empty()) {
            OrderedJson e = effect("grant_spell", "", "add", nullptr);
            e["cantripIds"] = OrderedJson::array({S(t, "spellGrantCantripId")});
            e["spellcastingAbility"] = S(t, "spellGrantAbility");
            fx.push_back(e);
        }
        OrderedJson extraFeatures = OrderedJson::array(), extraResources = OrderedJson::array();
        if (t.contains("spellGrants") && t["spellGrants"].is_array()) {
            for (const auto& g : t["spellGrants"]) {
                const std::string spellId = S(g, "spellId");
                if (spellId.empty()) continue;
                const std::string grantFid = fid + "_grant_" + spellId;
                long long level = jsParseInt(S(g, "unlockLevel")).value_or(0);
                if (level == 0) level = 1;
                OrderedJson cost = OrderedJson::object();
                if (S(g, "mode") == "slot") {
                    long long tier = jsParseInt(S(g, "minSlotLevel")).value_or(0);
                    if (tier == 0) tier = 1;
                    cost["resourceId"] = "spell_slots";
                    cost["quantity"] = 1;
                    cost["spellSlotTier"] = std::min<long long>(9, std::max<long long>(1, tier));
                } else {
                    const std::string poolId = grantFid + "_pool";
                    long long uses = jsParseInt(S(g, "uses")).value_or(0);
                    if (uses == 0) uses = 1;
                    const std::string spellName = S(g, "spellName");
                    OrderedJson pool = OrderedJson::object();
                    pool["resourceId"] = poolId;
                    pool["name"] = name + ": " + (spellName.empty() ? spellId : spellName);
                    pool["maximum"] = std::max<long long>(1, uses);
                    pool["recharge"] = resolveRecharge(S(g, "recharge"), S(g, "rechargeOther"));
                    extraResources.push_back(pool);
                    cost["resourceId"] = poolId;
                    cost["quantity"] = 1;
                }
                OrderedJson f = OrderedJson::object();
                f["id"] = grantFid;
                f["name"] = S(g, "spellName").empty() ? name : S(g, "spellName");
                f["description"] = "Granted by " + name + ".";
                f["source"] = base["source"];
                f["level"] = level;
                f["actions"] = OrderedJson::array();
                f["choices"] = OrderedJson::array();
                f["passive"] = false;
                f["effects"] = OrderedJson::array();
                OrderedJson activation = OrderedJson::object();
                activation["actionType"] = S(g, "actionType");
                activation["resourceCost"] = cost;
                activation["range"] = "self";
                activation["target"] = "single";
                activation["requiresSave"] = nullptr;
                f["activation"] = activation;
                f["abilityEffects"] = OrderedJson::array({OrderedJson{{"type", "cast_spell"}, {"spellId", spellId}}});
                extraFeatures.push_back(f);
            }
        }
        base["effects"] = fx;
        out.feature = base;
        if (!extraFeatures.empty()) out.extraFeatures = extraFeatures;
        if (!extraResources.empty()) out.extraResources = extraResources;
        return out;
    }
    return std::nullopt;
}

// an ability with its own resource
std::optional<Core> buildResourceAbility(CoreBuild& b, const std::string& kind) {
    const OrderedJson& t = b.t;
    TraitBuildContext& ctx = b.ctx;
    const std::string& name = b.name;
    const std::string& fid = b.fid;
    OrderedJson& base = b.base;
    Core& out = b.out;
    if (kind == "resource_ability") {
        const auto spent = spentResource(t, ctx);
        const std::string resourceId = spent ? spent->resourceId : fid + "_pool";
        long long uses = jsParseInt(S(t, "uses")).value_or(0);
        if (uses == 0) uses = 1;
        const long long maxUses = std::max<long long>(1, uses);
        const std::string recharge = resolveRecharge(S(t, "recharge"), S(t, "rechargeOther"));
        if (!spent) {
            OrderedJson pool = OrderedJson::object();
            pool["resourceId"] = resourceId;
            pool["name"] = name;
            pool["maximum"] = maxUses;
            pool["recharge"] = recharge;
            out.resource = scaledPool(pool, t);
            if (ctx.trackLocalResources) ctx.localResources[S(t, "localId")] = resourceId;
        }
        const std::string rawAction = S(t, "actionType");
        const std::string actionType = resolveActionType(t);
        const std::string other = trim(S(t, "actionTypeOther"));
        const std::string prefix = (rawAction == "other" && !other.empty()) ? other + " \xE2\x80\x94 " : std::string();
        base["description"] = prefix + base["description"].get<std::string>();
        base["effects"] = OrderedJson::array();
        base["passive"] = false;
        const OrderedJson save = buildRequiresSave(t);
        OrderedJson activation = OrderedJson::object();
        activation["actionType"] = actionType;
        activation["resourceCost"] = OrderedJson{{"resourceId", resourceId}, {"quantity", spent ? spent->quantity : 1}};
        activation["range"] = "self";
        activation["target"] = save.is_null() ? "self" : "single";
        activation["requiresSave"] = save;
        base["activation"] = activation;
        const std::string heal = trim(S(t, "healDice"));
        base["abilityEffects"] = heal.empty() ? OrderedJson::array() : OrderedJson::array({OrderedJson{{"type", "heal"}, {"dice", heal}}});
        out.feature = base;
        return out;
    }
    return std::nullopt;
}

Core buildCore(const OrderedJson& t, const TraitBuildOptions& opts, TraitBuildContext& ctx) {
    const std::string name = S(t, "name");
    const std::string fid = disambiguateId(opts.idPrefix + "_" + toId(name), ctx);
    CoreBuild b{t, opts, ctx, name, fid, baseFeature(t, opts, fid), {}};
    const std::string kind = S(t, "effectKind");
    // each group answers for its own kinds and leaves the rest
    for (const auto group : {buildAbilityAndArmor, buildFormsAndCompanions, buildChangesAndBonuses, buildTraits, buildSpellGrant, buildResourceAbility}) {
        if (std::optional<Core> built = group(b, kind)) return *built;
    }
    return b.done(OrderedJson::array());   // flavour only
}

// limited use, at will, or spending an existing pool, on top of any effect kind
Core buildBase(const OrderedJson& t, const TraitBuildOptions& opts, TraitBuildContext& ctx) {
    Core result = buildCore(t, opts, ctx);
    const std::string kind = S(t, "effectKind");
    if (kind == "resource_ability" || kind == "spell_grant") return result;
    const auto spent = spentResource(t, ctx);
    if (!B(t, "limitedUse") && !B(t, "atWill") && !spent) return result;
    const std::string actionType = resolveActionType(t);
    const OrderedJson save = buildRequiresSave(t);
    auto activation = [&](const OrderedJson& cost) {
        OrderedJson a = OrderedJson::object();
        a["actionType"] = actionType;
        a["resourceCost"] = cost;
        a["range"] = "self";
        a["target"] = save.is_null() ? "self" : "single";
        a["requiresSave"] = save;
        return a;
    };
    if (spent) {
        result.feature["passive"] = false;
        result.feature["activation"] = activation(OrderedJson{{"resourceId", spent->resourceId}, {"quantity", spent->quantity}});
        return result;
    }
    if (!B(t, "limitedUse")) {
        result.feature["passive"] = false;
        result.feature["activation"] = activation(nullptr);
        return result;
    }
    const std::string resourceId = result.feature["id"].get<std::string>() + "_pool";
    long long uses = jsParseInt(S(t, "uses")).value_or(0);
    if (uses == 0) uses = 1;
    OrderedJson pool = OrderedJson::object();
    pool["resourceId"] = resourceId;
    pool["name"] = S(t, "name") + " (Uses)";
    pool["maximum"] = std::max<long long>(1, uses);
    pool["recharge"] = resolveRecharge(S(t, "recharge"), S(t, "rechargeOther"));
    if (ctx.trackLocalResources) ctx.localResources[S(t, "localId")] = resourceId;
    result.feature["passive"] = false;
    result.feature["activation"] = activation(OrderedJson{{"resourceId", resourceId}, {"quantity", 1}});
    result.resource = scaledPool(pool, t);
    return result;
}

bool hasAdvancedFields(const OrderedJson& t) {
    auto nonEmptyList = [&](const char* key) { return t.contains(key) && t[key].is_array() && !t[key].empty(); };
    auto positive = [&](const char* key) {
        const auto v = jsParseInt(S(t, key));
        return v && *v > 0;
    };
    const std::string from = S(t, "substituteFrom"), to = S(t, "substituteTo");
    const std::string outcome = S(t, "outcomeOn");
    return nonEmptyList("riders") || !trim(S(t, "suspendDamageType")).empty() || B(t, "alsoCosts") || !trim(S(t, "tempHpDice")).empty() ||
           !trim(S(t, "healFromDamageFraction")).empty() || !trim(S(t, "trackEffectName")).empty() || B(t, "auraEnabled") || B(t, "armorDexCap") ||
           B(t, "critImmune") || !trim(S(t, "critRange")).empty() || B(t, "appliesInBeastForm") ||
           (!from.empty() && !to.empty() && from != to && nonEmptyList("substituteFor")) || (!S(t, "grantSpeedType").empty() && positive("grantSpeedAmount")) ||
           (!outcome.empty() && outcome != "none" && positive("outcomeRegain")) || positive("infusionBonus") || B(t, "hpThresholdEnabled");
}

OrderedJson auraEffectsFor(const OrderedJson& t) {
    const auto amount = jsParseInt(S(t, "auraAmount"));
    const long long flat = amount ? *amount : 0;
    const std::string addAbility = S(t, "auraAddAbility");
    auto stat = [&](const std::string& target) {
        OrderedJson e = effect("stat_modifier", target, "add", flat);
        if (!addAbility.empty()) e["addAbilityModifier"] = addAbility;
        return e;
    };
    const std::string which = has(t, "auraStat") ? S(t, "auraStat") : std::string("ac");
    OrderedJson out = OrderedJson::array();
    if (which == "saves") {
        for (const char* a : kAbilities) out.push_back(stat(std::string("savingThrows.") + a));
    } else if (which == "speed") {
        out.push_back(stat("speed"));
    } else if (which == "initiative") {
        out.push_back(stat("initiative"));
    } else if (which == "resistance") {
        const std::string type = lower(trim(S(t, "auraResistType")));
        if (!type.empty()) out.push_back(effect("grant_resistance", type, "resistance", nullptr));
    } else {
        out.push_back(stat("ac"));
    }
    return out;
}

// the trait's riders: what each adds when it triggers (damage or a note), how often, what it needs or clears, and its cost from the trait's pool
OrderedJson ridersOf(Core& r, const OrderedJson& t) {
    OrderedJson riders = OrderedJson::array();
    if (t.contains("riders") && t["riders"].is_array()) {
        size_t i = 0;
        for (const auto& d : t["riders"]) {
            const size_t index = i++;
            const std::string riderName = trim(S(d, "name"));
            if (riderName.empty()) continue;
            OrderedJson rider = OrderedJson::object();
            rider["id"] = toId(S(d, "name")) + "_" + std::to_string(index);
            rider["name"] = riderName;
            rider["on"] = S(d, "on");
            const std::string dice = trim(S(d, "dice"));
            if (!dice.empty()) {
                const std::string type = S(d, "damageType").empty() ? std::string("untyped") : S(d, "damageType");
                rider["damage"] = OrderedJson{{"dice", dice}, {"damageType", lower(trim(type))}};
            }
            if (!trim(S(d, "note")).empty()) rider["note"] = trim(S(d, "note"));
            rider["limit"] = S(d, "limit");
            if (!trim(S(d, "requires")).empty()) rider["requires"] = trim(S(d, "requires"));
            if (!trim(S(d, "clears")).empty()) rider["clears"] = trim(S(d, "clears"));
            if (B(d, "usesPool") && !r.resource.is_null()) {
                rider["cost"] = OrderedJson{{"resourceId", r.resource["resourceId"]}, {"quantity", 1}};
            } else if (B(d, "usesPool") && r.feature.contains("activation") && r.feature["activation"].is_object() &&
                       r.feature["activation"].contains("resourceCost") && r.feature["activation"]["resourceCost"].is_object()) {
                rider["cost"] = r.feature["activation"]["resourceCost"];
            }
            riders.push_back(rider);
        }
    }
    return riders;
}

Core layerAdvanced(Core r, const OrderedJson& t) {
    if (!hasAdvancedFields(t)) return r;
    OrderedJson f = r.feature;
    OrderedJson effects = f["effects"];

    if (B(t, "armorDexCap")) effects.push_back(effect("stat_modifier", "armor_dex_cap", "set", 99));
    if (B(t, "critImmune")) effects.push_back(effect("grant_immunity", "critical_hits_against", "immunity", nullptr));
    const auto range = jsParseInt(S(t, "critRange"));
    if (range && *range >= 2 && *range <= 19) effects.push_back(effect("stat_modifier", "crit_range", "set", *range));
    const std::string from = S(t, "substituteFrom"), to = S(t, "substituteTo");
    if (!from.empty() && !to.empty() && from != to && t.contains("substituteFor") && t["substituteFor"].is_array() && !t["substituteFor"].empty()) {
        OrderedJson e = effect("ability_substitute", "", "set", nullptr);
        e["substituteFrom"] = from;
        e["substituteTo"] = to;
        e["substituteFor"] = t["substituteFor"];
        effects.push_back(e);
    }
    const auto infusion = jsParseInt(S(t, "infusionBonus"));
    if (infusion && *infusion > 0) effects.push_back(effect("stat_modifier", "infusion_capacity", "add", *infusion));
    if (B(t, "appliesInBeastForm")) {
        for (auto& e : effects) {
            const std::string target = S(e, "target");
            if (S(e, "type") == "stat_modifier" && (target == "ac" || target == "speed") && S(e, "operation") == "add") e["appliesInBeastForm"] = true;
        }
    }
    f["effects"] = effects;

    const std::string suspend = lower(trim(S(t, "suspendDamageType")));
    if (!suspend.empty()) {
        f["suspendOn"] = OrderedJson{{"damageType", suspend}, {"until", has(t, "suspendUntil") ? S(t, "suspendUntil") : std::string("end_of_next_turn")}};
    }

    OrderedJson fx = f.contains("abilityEffects") && f["abilityEffects"].is_array() ? f["abilityEffects"] : OrderedJson::array();
    const size_t before = fx.size();
    if (!trim(S(t, "tempHpDice")).empty()) fx.push_back(OrderedJson{{"type", "temp_hp"}, {"dice", trim(S(t, "tempHpDice"))}});
    const auto fraction = jsParseFloat(S(t, "healFromDamageFraction"));
    if (fraction && std::isfinite(*fraction) && *fraction > 0) {
        const std::string turns = has(t, "healFromDamageTurnsBack") ? S(t, "healFromDamageTurnsBack") : std::string("1");
        fx.push_back(OrderedJson{
            {"type", "heal_from_damage_taken"}, {"fraction", numberJson(*fraction)}, {"turnsBack", std::max<long long>(0, jsParseInt(turns).value_or(0))}});
    }
    if (!trim(S(t, "trackEffectName")).empty()) {
        OrderedJson e = OrderedJson::object();
        e["type"] = "track_effect";
        e["name"] = trim(S(t, "trackEffectName"));
        e["visibility"] = "party";
        if (B(t, "trackRecords")) e["records"] = true;
        const std::string until = S(t, "trackUntil");
        // a turn end is `until`, as the phone reads it; a rest end is `endsOn`, which the phone does not know and ignores
        if (until == "short_rest" || until == "long_rest") e["endsOn"] = until;
        else if (!until.empty() && until != "none") e["until"] = until;
        const std::string recordUntil = S(t, "trackRecordUntil");
        if (B(t, "trackRecords") && !recordUntil.empty() && recordUntil != "none") e["recordUntil"] = recordUntil;
        fx.push_back(e);
    }
    const auto speed = jsParseInt(S(t, "grantSpeedAmount"));
    if (!S(t, "grantSpeedType").empty() && speed && *speed > 0) {
        long long remaining = jsParseInt(has(t, "grantSpeedFor") ? S(t, "grantSpeedFor") : std::string("1")).value_or(0);
        if (remaining == 0) remaining = 1;
        OrderedJson e = OrderedJson::object();
        e["type"] = "grant_speed";
        e["speedType"] = S(t, "grantSpeedType");
        e["amount"] = *speed;
        e["duration"] =
            OrderedJson{{"unit", has(t, "grantSpeedUnit") ? S(t, "grantSpeedUnit") : std::string("rounds")}, {"remaining", std::max<long long>(1, remaining)}};
        fx.push_back(e);
    }
    const bool addedCard = fx.size() > before;
    if (addedCard || B(t, "alsoCosts")) {
        f["passive"] = false;
        f["abilityEffects"] = fx;
        if (!f.contains("activation") || f["activation"].is_null()) {
            OrderedJson a = OrderedJson::object();
            a["actionType"] = resolveActionType(t);
            a["resourceCost"] = r.resource.is_null() ? OrderedJson(nullptr) : OrderedJson{{"resourceId", r.resource["resourceId"]}, {"quantity", 1}};
            a["range"] = "self";
            a["target"] = "self";
            a["requiresSave"] = nullptr;
            f["activation"] = a;
        }
        if (B(t, "alsoCosts")) f["activation"]["alsoCosts"] = S(t, "alsoCosts");
    }

    const auto regain = jsParseInt(S(t, "outcomeRegain"));
    const std::string outcomeOn = S(t, "outcomeOn");
    if (!outcomeOn.empty() && outcomeOn != "none" && regain && *regain > 0 && !r.resource.is_null() && f.contains("activation")) {
        OrderedJson outcomes = f.contains("outcomes") && f["outcomes"].is_object() ? f["outcomes"] : OrderedJson::object();
        OrderedJson entry = OrderedJson::object();
        entry["description"] = "Regain " + std::to_string(*regain) + " use" + (*regain == 1 ? "" : "s") + ".";
        entry["effects"] = OrderedJson::array({OrderedJson{{"type", "restore_resource"}, {"resourceId", r.resource["resourceId"]}, {"amount", *regain}}});
        outcomes[outcomeOn] = entry;
        f["outcomes"] = outcomes;
    }

    const OrderedJson riders = ridersOf(r, t);
    if (!riders.empty()) f["riders"] = riders;

    // HP-threshold activation: not an ordinary effect (HP isn't visible to EffectPipeline at all), so this is a
    // standalone declarative field on the feature, read directly by Rest.cpp's reconcileEntity -- see the matching
    // comment there for why that's the right (and only precedented) place to resolve it.
    if (B(t, "hpThresholdEnabled")) {
        const auto percent = jsParseInt(S(t, "hpThresholdPercent"));
        const std::string conditionId = trim(S(t, "hpThresholdConditionId"));
        if (percent && *percent >= 0 && *percent <= 100 && !conditionId.empty()) {
            OrderedJson th = OrderedJson::object();
            th["percent"] = *percent;
            th["direction"] = S(t, "hpThresholdDirection") == "at_or_above" ? std::string("at_or_above") : std::string("at_or_below");
            th["conditionId"] = conditionId;
            f["activationHpThreshold"] = th;
        }
    }

    if (B(t, "auraEnabled")) {
        const OrderedJson aura = auraEffectsFor(t);
        if (!aura.empty()) {
            OrderedJson a = OrderedJson::object();
            const std::string label = trim(S(t, "auraLabel"));
            a["label"] = label.empty() ? S(t, "name") : label;
            const std::string auraRange = trim(S(t, "auraRange"));
            if (!auraRange.empty()) a["range"] = auraRange;
            a["affects"] = has(t, "auraAffects") ? S(t, "auraAffects") : std::string("allies");
            a["effects"] = aura;
            f["aura"] = a;
        }
    }
    r.feature = f;
    return r;
}

}   // namespace

OrderedJson newDraftTrait(const std::string& name, const std::string& localId) {
    OrderedJson t = OrderedJson::object();
    t["localId"] = localId;
    t["name"] = name;
    t["description"] = "";
    t["effectKind"] = "none";
    t["abilityTarget"] = "str";
    t["abilityAmount"] = "1";
    t["unarmoredBase"] = "10";
    t["unarmoredAbilities"] = OrderedJson::array({"dex"});
    t["unarmoredCaps"] = OrderedJson::object();
    t["acBonusAmount"] = "1";
    t["skillTarget"] = "history";
    t["skillExpertise"] = false;
    t["toolName"] = "";
    t["advDirection"] = "advantage";
    t["advTarget"] = "";
    t["senseType"] = "darkvision";
    t["senseRange"] = "60";
    t["moveType"] = "fly";
    t["moveRange"] = "30";
    t["moveCondTargets"] = OrderedJson::array();
    t["moveCondFlavor"] = "";
    t["damageType"] = "fire";
    t["spellGrantCantripId"] = "";
    t["spellGrantAbility"] = "cha";
    t["spellGrants"] = OrderedJson::array();
    t["actionType"] = "bonus_action";
    t["actionTypeOther"] = "";
    t["actionTypeCustomSlot"] = "";
    t["recharge"] = "short_rest";
    t["rechargeOther"] = "";
    t["uses"] = "1";
    t["healDice"] = "1d8";
    t["limitedUse"] = false;
    t["statTarget"] = "speed";
    t["statSaveAbility"] = "all";
    t["statOperation"] = "add";
    t["statAmount"] = "10";
    t["gearKind"] = "armor";
    t["gearName"] = "heavy";
    t["conditionImmunityTarget"] = dnd5e::blankTraitConditionImmunity();   // the editions declare it (rule A-18)
    t["saveEnabled"] = false;
    t["saveAbility"] = "wis";
    t["saveDcMode"] = "ability";
    t["saveDcAbility"] = "cha";
    t["saveDcFixed"] = "13";
    t["hpThresholdEnabled"] = false;
    t["hpThresholdPercent"] = "";
    t["hpThresholdDirection"] = "at_or_below";
    t["hpThresholdConditionId"] = "";
    return t;
}

BuiltTrait buildTraitFeature(const OrderedJson& draftTrait, const TraitBuildOptions& options, TraitBuildContext& context) {
    Core built = layerAdvanced(buildBase(draftTrait, options, context), draftTrait);
    BuiltTrait out;
    out.feature = built.feature;
    out.resource = built.resource;
    out.extraFeatures = built.extraFeatures;
    out.extraResources = built.extraResources;

    // the resource upgrade a class or subclass feature asks for at its own level
    const std::string raw = trim(S(draftTrait, "raiseResourceId"));
    std::string id;
    if (raw.rfind("local:", 0) == 0) {
        auto it = context.localResources.find(raw.substr(6));
        if (it != context.localResources.end()) id = it->second;
    } else {
        id = raw;
    }
    const auto to = jsParseInt(S(draftTrait, "raiseResourceTo"));
    if (!id.empty() && to && *to >= 1) {
        out.resourceUpgrades = OrderedJson::array({OrderedJson{{"resourceId", id}, {"newMaximum", *to}}});
    }
    return out;
}

// ── feats, spells, items ───────────────────────────────────────────────────────────────────────────────────────────────────

namespace {

// cleanOrigin: trimmed, or nothing to record
OrderedJson cleanOrigin(const std::string& rawName, const std::string& rawLink, bool present) {
    if (!present) return nullptr;
    const std::string name = trim(rawName), link = trim(rawLink);
    if (name.empty() && link.empty()) return nullptr;
    OrderedJson o = OrderedJson::object();
    o["name"] = name.empty() ? link : name;
    if (!name.empty() && !link.empty()) o["link"] = link;
    return o;
}

void putIf(OrderedJson& obj, const char* key, const OrderedJson& value) {
    if (!value.is_null()) obj[key] = value;
}

}   // namespace

OrderedJson compileFeatFields(const OrderedJson& draft, const std::string& id, const OrderedJson* feature, const dnd5e::Vocabulary& vocabulary) {
    OrderedJson compiled;
    if (feature) {
        compiled = *feature;
    } else {
        TraitBuildContext ctx;
        const TraitBuildOptions opts{id, "feat", id, std::nullopt};
        compiled = buildTraitFeature(draft.contains("trait") ? draft["trait"] : OrderedJson::object(), opts, ctx).feature;
    }
    const std::string source = trim(S(draft, "source"));
    const std::string description = trim(S(draft, "description"));
    OrderedJson out = OrderedJson::object();
    out["id"] = id;
    out["name"] = trim(S(draft, "name"));
    const std::string prerequisite = trim(S(draft, "prerequisite"));
    out["prerequisite"] = prerequisite.empty() ? OrderedJson(nullptr) : OrderedJson(prerequisite);
    out["description"] = description;
    out["source"] = source.empty() ? std::string("Homebrew") : source;
    const bool hasOrigin = (!source.empty() && source != "Homebrew") || !trim(S(draft, "sourceLink")).empty();
    putIf(out, "origin", cleanOrigin(source == "Homebrew" ? std::string() : source, S(draft, "sourceLink"), hasOrigin));
    compiled["id"] = "feat_" + id;
    compiled["description"] = description;
    out["feature"] = compiled;
    if (draft.contains("abilityChoice") && draft["abilityChoice"].is_object()) {
        const OrderedJson& a = draft["abilityChoice"];
        long long amount = jsParseInt(S(a, "amount")).value_or(0);
        if (amount == 0) amount = 1;
        OrderedJson choice = OrderedJson::object();
        choice["options"] = a.contains("options") ? a["options"] : OrderedJson::array();
        choice["amount"] = amount;
        choice["grantsSaveProficiency"] = B(a, "grantsSaveProficiency");
        out["abilityChoice"] = choice;
    }
    if (draft.contains("skillPicks") && draft["skillPicks"].is_array() && !draft["skillPicks"].empty()) {
        out["skillChoice"] = OrderedJson{{"picks", draft["skillPicks"]}};
    }
    {
        const OrderedJson pending = compileChoiceDefinitions(draft.contains("pendingChoices") ? draft["pendingChoices"] : OrderedJson::array(), "feat_choice_",
                                                             ChoiceOwner{"feat", id, ""}, vocabulary);
        if (!pending.is_null()) out["pendingChoices"] = pending;
    }
    if (!S(draft, "rulesetId").empty()) out["rulesetId"] = S(draft, "rulesetId");
    return out;
}

namespace {

// tiersFromDraft: any character level 1 to 20, any dice ("2d10", "3d6+2") or beam count; a later row for a level replaces an earlier
OrderedJson tiersFromDraft(const OrderedJson& rows) {
    std::map<long long, OrderedJson> byLevel;
    static const std::regex diceRe("^[0-9]+d[0-9]+([+-][0-9]+)?$");
    if (rows.is_array()) {
        for (const auto& r : rows) {
            const auto level = jsParseInt(S(r, "level"));
            if (!level || *level < 1 || *level > 20) continue;
            std::string dice;
            for (char c : lower(trim(S(r, "dice")))) {
                if (c != ' ') dice.push_back(c);
            }
            const auto count = jsParseInt(S(r, "count"));
            const bool okDice = std::regex_match(dice, diceRe);
            const bool okCount = count && *count >= 1;
            if (!okDice && !okCount) continue;
            OrderedJson tier = OrderedJson::object();
            tier["level"] = *level;
            if (okDice) tier["dice"] = dice;
            if (okCount) tier["count"] = *count;
            byLevel[*level] = tier;
        }
    }
    OrderedJson out = OrderedJson::array();
    for (const auto& [level, tier] : byLevel) {
        (void)level;
        out.push_back(tier);
    }
    return out;
}

}   // namespace

OrderedJson compileSpellFields(const OrderedJson& draft, const std::string& id) {
    const int level = draft.contains("level") && draft["level"].is_number() ? static_cast<int>(draft["level"].get<double>()) : 0;
    OrderedJson out = OrderedJson::object();
    out["id"] = id;
    out["name"] = trim(S(draft, "name"));
    if (draft.contains("origin") && draft["origin"].is_object()) {
        putIf(out, "origin", cleanOrigin(S(draft["origin"], "name"), S(draft["origin"], "link"), true));
    }
    out["level"] = draft.contains("level") ? draft["level"] : OrderedJson(0);
    out["school"] = trim(S(draft, "school"));
    out["castingTime"] = trim(S(draft, "castingTime"));
    out["range"] = trim(S(draft, "range"));
    out["components"] = draft.contains("components") && draft["components"].is_array() ? draft["components"] : OrderedJson::array();
    out["duration"] = trim(S(draft, "duration"));
    out["description"] = trim(S(draft, "description"));
    const std::string upcast = trim(S(draft, "upcast"));
    out["upcast"] = upcast.empty() ? OrderedJson(nullptr) : OrderedJson(upcast);
    if (level == 0) {
        const OrderedJson tiers = tiersFromDraft(draft.contains("tiers") ? draft["tiers"] : OrderedJson::array());
        if (!tiers.empty()) out["cantripScaling"] = tiers;
    }
    out["ritual"] = B(draft, "ritual");
    out["concentration"] = B(draft, "concentration");
    if (draft.contains("spellTypes") && draft["spellTypes"].is_array() && !draft["spellTypes"].empty()) out["spellType"] = draft["spellTypes"];
    if (!S(draft, "rulesetId").empty()) out["rulesetId"] = S(draft, "rulesetId");
    return out;
}

OrderedJson compileItemFields(const OrderedJson& draft, const std::string& id) {
    const std::string category = S(draft, "category");
    const std::string trimmedName = trim(S(draft, "name"));
    const OrderedJson traitDraft = draft.contains("trait") && draft["trait"].is_object() ? draft["trait"] : OrderedJson::object();

    // the feature
    OrderedJson feature = OrderedJson::object();
    feature["id"] = id + "_feat";
    feature["name"] = trimmedName.empty() ? std::string("Item") : trimmedName;
    const std::string description = trim(S(draft, "description"));
    feature["description"] = description.empty() ? trimmedName : description;
    feature["source"] = OrderedJson{{"kind", "item"}, {"refId", id}};
    feature["level"] = nullptr;
    feature["actions"] = OrderedJson::array();
    feature["choices"] = OrderedJson::array();
    feature["passive"] = true;

    OrderedJson weaponEffects = OrderedJson::array();
    if (category == "weapon" && draft.contains("weaponDamage") && draft["weaponDamage"].is_array()) {
        for (const auto& d : draft["weaponDamage"]) {
            if (trim(S(d, "dice")).empty()) continue;
            weaponEffects.push_back(OrderedJson{{"type", "damage"}, {"dice", trim(S(d, "dice"))}, {"damageType", S(d, "damageType")}});
        }
    }
    OrderedJson effects = OrderedJson::array();
    if (category == "armor") {
        const auto base10 = jsParseInt(S(draft, "acValue"));
        if (base10) {
            OrderedJson e = effect("base_ac_formula", "ac", "set", *base10);
            e["formulaAbilities"] = B(draft, "acAddsDex") ? OrderedJson::array({"dex"}) : OrderedJson::array();
            if (B(draft, "acAddsDex") && S(draft, "armorCategory") == "medium armor") e["formulaAbilityCap"] = OrderedJson{{"dex", 2}};
            effects.push_back(e);
        }
    }
    TraitBuildContext ctx;
    const BuiltTrait built = buildTraitFeature(traitDraft, TraitBuildOptions{id, "item", id, std::nullopt}, ctx);
    for (const auto& e : built.feature["effects"]) effects.push_back(e);
    feature["effects"] = effects;
    if (!weaponEffects.empty()) {
        feature["abilityEffects"] = weaponEffects;
        feature["activation"] =
            OrderedJson{{"actionType", "action"}, {"resourceCost", nullptr}, {"range", "5 feet"}, {"target", "single"}, {"requiresSave", nullptr}};
    }

    // properties
    std::vector<std::string> props;
    auto add = [&](const std::string& p) {
        if (std::find(props.begin(), props.end(), p) == props.end()) props.push_back(p);
    };
    if (category == "weapon") {
        for (const auto& p : texts(draft, "weaponProps")) add(p.get<std::string>());
        if (!S(draft, "weaponClass").empty()) add(S(draft, "weaponClass"));
        if (!S(draft, "weaponRangeSel").empty()) add(S(draft, "weaponRangeSel"));
    }
    if (category == "armor") add(S(draft, "armorCategory"));
    if (category == "wondrous") {
        add("wondrous item");
        add("magic item");
    }
    if (category == "potion") add("potion");
    if (category == "scroll") add("scroll");
    if (category == "ring") {
        add("ring");
        add("magic item");
    }
    if (category == "wand") {
        add("wand");
        add("magic item");
    }
    if (category == "staff") {
        add("staff");
        add("magic item");
    }
    if (category == "rod") {
        add("rod");
        add("magic item");
    }
    if (category == "tool") add("tool");
    if (!S(draft, "rarity").empty()) {
        add(S(draft, "rarity"));
        add("magic item");
    }
    const std::string extra = trim(S(draft, "extraProps"));
    if (!extra.empty()) {
        size_t start = 0;
        while (start <= extra.size()) {
            const size_t comma = extra.find(',', start);
            const std::string piece = lower(trim(extra.substr(start, comma == std::string::npos ? std::string::npos : comma - start)));
            if (!piece.empty()) add(piece);
            if (comma == std::string::npos) break;
            start = comma + 1;
        }
    }

    OrderedJson item = OrderedJson::object();
    item["id"] = id;
    item["name"] = trimmedName;
    if (draft.contains("origin") && draft["origin"].is_object()) {
        putIf(item, "origin", cleanOrigin(S(draft["origin"], "name"), S(draft["origin"], "link"), true));
    }
    const auto weight = jsParseFloat(S(draft, "weight"));
    item["weight"] = weight && std::isfinite(*weight) && *weight != 0 ? numberJson(*weight) : OrderedJson(0);
    const std::string cost = trim(S(draft, "cost"));
    item["cost"] = cost.empty() ? std::string("-") : cost;
    OrderedJson properties = OrderedJson::array();
    for (const auto& p : props) properties.push_back(p);
    item["properties"] = properties;
    item["features"] = OrderedJson::array({feature});
    if (!S(draft, "imageUri").empty()) item["imageUri"] = S(draft, "imageUri");
    if (!S(draft, "rulesetId").empty()) item["rulesetId"] = S(draft, "rulesetId");

    OrderedJson stored = OrderedJson::object();
    for (const char* key : {"description", "category", "rarity", "armorCategory", "weaponProps", "extraProps", "weaponDamage", "weaponClass", "weaponRangeSel",
                            "acValue", "acAddsDex", "trait"}) {
        stored[key] = draft.contains(key) ? draft[key] : OrderedJson(nullptr);
    }
    stored["editorFeatureId"] = feature["id"];
    item["homebrewDraft"] = stored;
    return item;
}

// ── classes and subclasses ─────────────────────────────────────────────────────────────────────────────────────────────────────

OrderedJson compileClassFields(const OrderedJson& draft, const std::string& id, const dnd5e::Vocabulary& vocabulary) {
    auto strings = [&](const char* key) { return draft.contains(key) && draft[key].is_array() ? draft[key] : OrderedJson::array(); };
    const bool isCaster = B(draft, "isCaster");
    const OrderedJson abilities = strings("spellAbilities");
    OrderedJson out = OrderedJson::object();
    out["id"] = id;
    out["name"] = trim(S(draft, "name"));
    if (draft.contains("origin") && draft["origin"].is_object()) {
        putIf(out, "origin", cleanOrigin(S(draft["origin"], "name"), S(draft["origin"], "link"), true));
    }
    out["hitDie"] = draft.contains("hitDie") ? draft["hitDie"] : OrderedJson(nullptr);
    if (!trim(S(draft, "description")).empty()) out["description"] = trim(S(draft, "description"));
    for (const char* key : {"savingThrows", "armorProfs", "weaponProfs", "toolProfs", "startingEquipment"}) {
        if (!strings(key).empty()) out[key] = strings(key);
    }
    if (!trim(S(draft, "equipmentNotes")).empty()) out["equipmentNotes"] = trim(S(draft, "equipmentNotes"));
    // what taking the class as a second class grants (the reduced table of the multiclassing rules)
    {
        OrderedJson multiclass = OrderedJson::object();
        for (const auto& [key, field] :
             std::vector<std::pair<const char*, const char*>>{{"armor", "multiclassArmor"}, {"weapons", "multiclassWeapons"}, {"tools", "multiclassTools"}}) {
            if (!strings(field).empty()) multiclass[key] = strings(field);
        }
        if (!multiclass.empty()) out["multiclassProficiencies"] = multiclass;
    }
    // the abilities a character needs to take the class (or to leave it for another): any one of them suffices, or all. Not in the phone app's compiler, so a draft
    // without them compiles exactly as it did; see core/ruleset/dnd5e/rules/MulticlassRules.
    {
        const long long asked = draft.contains("multiclassNeedsMinimum") && draft["multiclassNeedsMinimum"].is_number()
                                    ? static_cast<long long>(draft["multiclassNeedsMinimum"].get<double>())
                                    : 13;
        const int minimum = asked >= 1 && asked <= 30 ? static_cast<int>(asked) : 13;
        std::vector<std::string> named;
        for (const auto& a : strings("multiclassNeeds")) {
            if (!a.is_string()) continue;
            const std::string ability = a.get<std::string>();
            if ((ability == "str" || ability == "dex" || ability == "con" || ability == "int" || ability == "wis" || ability == "cha") &&
                std::find(named.begin(), named.end(), ability) == named.end())
                named.push_back(ability);
        }
        if (!named.empty()) {
            OrderedJson alternatives = OrderedJson::array();
            if (B(draft, "multiclassNeedsAny")) {
                for (const auto& ability : named) alternatives.push_back(OrderedJson::array({OrderedJson{{"ability", ability}, {"minimum", minimum}}}));
            } else {
                OrderedJson all = OrderedJson::array();
                for (const auto& ability : named) all.push_back(OrderedJson{{"ability", ability}, {"minimum", minimum}});
                alternatives.push_back(all);
            }
            out["multiclassPrerequisites"] = alternatives;
        }
    }
    const std::string hpAbility = has(draft, "hpAbility") ? S(draft, "hpAbility") : std::string("con");
    if (hpAbility != "con") out["hpAbility"] = hpAbility;
    if (isCaster && abilities.size() == 1) out["spellcastingAbility"] = abilities[0];
    if (isCaster && abilities.size() >= 2) out["spellcastingAbilityOptions"] = abilities;
    if (isCaster && !S(draft, "spellStyle").empty()) out["spellcastingStyle"] = S(draft, "spellStyle");
    if (isCaster && S(draft, "spellPrepPolicy") != "known" && !S(draft, "spellPrepPolicy").empty()) out["spellPreparationPolicy"] = S(draft, "spellPrepPolicy");
    const auto startLevel = jsParseInt(S(draft, "spellStartLevel"));
    if (isCaster && startLevel && *startLevel > 1) out["spellcastingStartLevel"] = *startLevel;
    const std::string source = S(draft, "spellSource");
    if (isCaster && source.rfind("list:", 0) == 0) out["spellListSource"] = OrderedJson{{"kind", "list"}, {"listId", source.substr(5)}};
    else if (isCaster && source.rfind("class:", 0) == 0) out["spellListSource"] = OrderedJson{{"kind", "class"}, {"classId", source.substr(6)}};
    const OrderedJson defaultAsi = OrderedJson::array({4, 8, 12, 16, 19});
    const OrderedJson asi = draft.contains("asiLevels") ? draft["asiLevels"] : defaultAsi;
    if (asi != defaultAsi) out["asiLevels"] = asi;
    if (!strings("levelFeatures").empty()) out["levelFeatures"] = strings("levelFeatures");
    {
        const OrderedJson leveled = compileLeveledChoices(strings("levelChoices"), id, ChoiceOwner{"class", id, id}, vocabulary);
        if (!leveled.is_null()) out["levelChoices"] = leveled;
    }
    if (!S(draft, "rulesetId").empty()) out["rulesetId"] = S(draft, "rulesetId");
    return out;
}

namespace {

// what a built trait grants at its level: its feature, its resource, the extra ones and the upgrades, in that order (classes and subclasses alike)
void addGrantsOf(const BuiltTrait& built, OrderedJson& grants) {
    grants.push_back(OrderedJson{{"kind", "feature"}, {"value", built.feature}});
    if (!built.resource.is_null()) grants.push_back(OrderedJson{{"kind", "resource"}, {"value", built.resource}});
    if (built.extraFeatures.is_array())
        for (const auto& ef : built.extraFeatures) grants.push_back(OrderedJson{{"kind", "feature"}, {"value", ef}});
    if (built.extraResources.is_array())
        for (const auto& er : built.extraResources) grants.push_back(OrderedJson{{"kind", "resource"}, {"value", er}});
    if (built.resourceUpgrades.is_array())
        for (const auto& up : built.resourceUpgrades) grants.push_back(OrderedJson{{"kind", "resource_upgrade"}, {"value", up}});
}

// a species' (or a subrace's) authored traits, each compiled on its own (no id shared between them, as the phone app does): their features and
// resources added, and which trait owns which, for the builder to open again
OrderedJson addSpeciesTraits(const OrderedJson& draft, const std::string& id, OrderedJson& features, OrderedJson& resources) {
    OrderedJson owners = OrderedJson::array();
    for (const auto& t : arrayOrEmpty(draft, "traits")) {
        TraitBuildContext ctx;
        ctx.trackLocalResources = false;
        const BuiltTrait built = buildTraitFeature(t, TraitBuildOptions{id, "race", id, std::nullopt}, ctx);
        OrderedJson featureIds = OrderedJson::array(), resourceIds = OrderedJson::array();
        features.push_back(built.feature);
        featureIds.push_back(built.feature["id"]);
        if (built.extraFeatures.is_array())
            for (const auto& ef : built.extraFeatures) {
                features.push_back(ef);
                featureIds.push_back(ef["id"]);
            }
        if (!built.resource.is_null()) {
            resources.push_back(built.resource);
            resourceIds.push_back(built.resource["resourceId"]);
        }
        if (built.extraResources.is_array())
            for (const auto& er : built.extraResources) {
                resources.push_back(er);
                resourceIds.push_back(er["resourceId"]);
            }
        owners.push_back(OrderedJson{{"localId", S(t, "localId")}, {"featureIds", featureIds}, {"resourceIds", resourceIds}});
    }
    return owners;
}

}   // namespace

OrderedJson buildProgressionFromClass(const OrderedJson& cls) {
    if (cls.contains("rawProgression") && cls["rawProgression"].is_object()) {
        // a level that names no hit die (or 0) has the class's own
        OrderedJson progression = cls["rawProgression"];
        if (progression.contains("entries") && progression["entries"].is_array())
            for (auto& entry : progression["entries"])
                if (entry.is_object() && intMember(entry, "hpDie") == 0) entry["hpDie"] = intMember(cls, "hitDie");
        return progression;
    }

    const std::string classId = S(cls, "id");
    auto list = [&](const char* key) { return cls.contains(key) && cls[key].is_array() ? cls[key] : OrderedJson::array(); };
    std::set<long long> asiLevels;
    if (cls.contains("asiLevels") && cls["asiLevels"].is_array()) {
        for (const auto& l : cls["asiLevels"]) {
            if (l.is_number()) asiLevels.insert(static_cast<long long>(l.get<double>()));
        }
    } else {
        asiLevels = {4, 8, 12, 16, 19};
    }
    const OrderedJson abilityOptions = texts(cls, "spellcastingAbilityOptions");
    const bool hasSpellcasting = !S(cls, "spellcastingAbility").empty() || !abilityOptions.empty();
    OrderedJson slotTable = nullptr;
    if (hasSpellcasting && !S(cls, "spellcastingStyle").empty()) slotTable = slotsTableForStyle(S(cls, "spellcastingStyle"));
    const long long spellStartLevel = cls.contains("spellcastingStartLevel") && cls["spellcastingStartLevel"].is_number()
                                          ? static_cast<long long>(cls["spellcastingStartLevel"].get<double>())
                                          : 1;
    const bool multiAbility = abilityOptions.size() >= 2;
    std::string singleAbility;
    if (!multiAbility) singleAbility = !abilityOptions.empty() ? abilityOptions[0].get<std::string>() : S(cls, "spellcastingAbility");

    std::map<std::string, std::string> localResources;
    OrderedJson entries = OrderedJson::array();
    for (int level = 1; level <= 20; ++level) {
        OrderedJson grants = OrderedJson::array();
        OrderedJson levelChoices = OrderedJson::array();
        for (const auto& entry : list("levelChoices")) {
            if (entry.contains("level") && entry["level"].is_number() && static_cast<int>(entry["level"].get<double>()) == level && entry.contains("choices") &&
                entry["choices"].is_array()) {
                for (const auto& c : entry["choices"]) levelChoices.push_back(c);
            }
        }
        if (level == 1 && (!list("armorProfs").empty() || !list("weaponProfs").empty() || !list("toolProfs").empty())) {
            OrderedJson value = OrderedJson::object();
            value["armor"] = list("armorProfs");
            value["weapons"] = list("weaponProfs");
            value["tools"] = list("toolProfs");
            grants.push_back(OrderedJson{{"kind", "proficiency"}, {"value", value}});
        }
        if (level == 1) {
            for (const auto& item : list("startingEquipment")) grants.push_back(OrderedJson{{"kind", "starting_item"}, {"value", item}});
            for (const auto& f : list("features")) grants.push_back(OrderedJson{{"kind", "feature"}, {"value", f}});
        }

        TraitBuildContext ctx;
        ctx.localResources = localResources;
        if (level == 1) {
            for (const auto& f : list("features")) ctx.usedIds.insert(S(f, "id"));
        }
        for (const auto& f : list("levelFeatures")) {
            if (!f.contains("level") || !f["level"].is_number() || static_cast<int>(f["level"].get<double>()) != level) continue;
            OrderedJson draft = f;
            if (!has(draft, "effectKind")) draft["effectKind"] = "none";
            const TraitBuildOptions opts{classId + "_l" + std::to_string(level), "class", classId, level};
            addGrantsOf(buildTraitFeature(draft, opts, ctx), grants);
        }
        localResources = ctx.localResources;

        if (!singleAbility.empty()) {
            if (level == spellStartLevel) grants.push_back(OrderedJson{{"kind", "init_spellcasting"}, {"value", OrderedJson{{"ability", singleAbility}}}});
            if (!slotTable.is_null() && level >= spellStartLevel) {
                grants.push_back(OrderedJson{{"kind", "spell_slots"}, {"value", OrderedJson{{"level", level}, {"slotsTable", slotTable}}}});
            }
        } else if (multiAbility) {
            if (level == spellStartLevel) {
                std::string prompt = "Choose your spellcasting ability: ";
                OrderedJson pool = OrderedJson::array();
                for (size_t i = 0; i < abilityOptions.size(); ++i) {
                    std::string upper = abilityOptions[i].get<std::string>();
                    for (auto& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                    prompt += (i ? ", " : "") + upper;
                    pool.push_back(OrderedJson{{"id", abilityOptions[i]}, {"label", upper}, {"value", abilityOptions[i]}});
                }
                prompt += ".";
                OrderedJson choice = OrderedJson::object();
                choice["id"] = classId + "_spellcasting_ability";
                choice["prompt"] = prompt;
                choice["kind"] = "spellcasting_ability";
                choice["count"] = 1;
                choice["pool"] = pool;
                choice["grants"] = OrderedJson::array();
                choice["required"] = true;
                choice["resolved"] = false;
                levelChoices.push_back(choice);
            }
            if (!slotTable.is_null() && level >= spellStartLevel) {
                grants.push_back(OrderedJson{{"kind", "spell_slots"}, {"value", OrderedJson{{"level", level}, {"slotsTable", slotTable}}}});
            }
        }

        OrderedJson choices = levelChoices;
        if (asiLevels.count(level)) {
            OrderedJson asi = OrderedJson::object();
            asi["id"] = classId + "_asi_" + std::to_string(level);
            asi["prompt"] = "Choose an Ability Score Increase (+2 to one or +1 to two) or a Feat.";
            asi["kind"] = "asi";
            asi["count"] = 1;
            asi["pool"] = "all";
            asi["grants"] = OrderedJson::array();
            asi["required"] = true;
            asi["resolved"] = false;
            choices.push_back(asi);
        }
        OrderedJson entry = OrderedJson::object();
        entry["level"] = level;
        entry["hpDie"] = cls.contains("hitDie") ? cls["hitDie"] : OrderedJson(nullptr);
        entry["choices"] = choices;
        entry["grants"] = grants;
        entries.push_back(entry);
    }
    OrderedJson out = OrderedJson::object();
    out["classId"] = classId;
    out["entries"] = entries;
    if (!S(cls, "hpAbility").empty()) out["hpAbility"] = S(cls, "hpAbility");
    return out;
}

OrderedJson simpleCustomItem(const std::string& name, const std::string& propertiesText, const std::string& description, int64_t stamp) {
    auto trim = [](std::string s) {
        const auto notSpace = [](unsigned char ch) { return !std::isspace(ch); };
        s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
        s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
        return s;
    };
    const std::string slug = toId(name);
    std::string stampText;
    for (uint64_t v = stamp > 0 ? static_cast<uint64_t>(stamp) : 0; v > 0; v /= 36)
        stampText.insert(stampText.begin(), "0123456789abcdefghijklmnopqrstuvwxyz"[v % 36]);
    if (stampText.empty()) stampText = "0";
    const std::string id = "hb_" + slug + "_" + stampText;

    OrderedJson properties = OrderedJson::array();
    std::string piece;
    std::istringstream in(propertiesText);
    while (std::getline(in, piece, ',')) {
        std::string p = trim(piece);
        std::transform(p.begin(), p.end(), p.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        if (!p.empty()) properties.push_back(p);
    }
    const std::string text = trim(description);
    OrderedJson feature = OrderedJson::object();
    feature["id"] = id + "_desc";
    feature["name"] = name;
    feature["description"] = text.empty() ? name : text;
    feature["source"] = OrderedJson{{"kind", "item"}, {"refId", id}};
    feature["level"] = nullptr;
    feature["effects"] = OrderedJson::array();
    feature["actions"] = OrderedJson::array();
    feature["choices"] = OrderedJson::array();
    feature["passive"] = true;

    OrderedJson item = OrderedJson::object();
    item["id"] = id;
    item["name"] = name;
    item["weight"] = 0;
    item["cost"] = "\xE2\x80\x94";   // an em dash: it has no price
    item["properties"] = properties;
    item["features"] = OrderedJson::array({feature});
    return item;
}

OrderedJson classProgression(const OrderedJson& cls) { return buildProgressionFromClass(cls); }

std::vector<ResourceChoice> classResourceChoices(const OrderedJson& cls) {
    std::vector<ResourceChoice> out;
    std::set<std::string> seen;
    const OrderedJson progression = classProgression(cls);
    if (!progression.contains("entries") || !progression["entries"].is_array()) return out;
    for (const auto& entry : progression["entries"]) {
        if (!entry.is_object() || !entry.contains("grants") || !entry["grants"].is_array()) continue;
        for (const auto& grant : entry["grants"]) {
            if (!grant.is_object() || S(grant, "kind") != "resource") continue;
            const OrderedJson& r = grant.contains("value") ? grant["value"] : OrderedJson::object();
            const std::string id = S(r, "resourceId");
            if (id.empty() || seen.count(id)) continue;
            seen.insert(id);
            out.push_back({id, S(r, "name").empty() ? id : S(r, "name")});
        }
    }
    return out;
}

OrderedJson decompileSubclassLevelFeatures(const OrderedJson& compiledSubclass) {
    OrderedJson out = OrderedJson::array();
    if (!compiledSubclass.contains("entries") || !compiledSubclass["entries"].is_array()) return out;
    for (const auto& entry : compiledSubclass["entries"]) {
        if (!entry.is_object() || !entry.contains("level") || !entry["level"].is_number()) continue;
        const int level = static_cast<int>(entry["level"].get<double>());
        const OrderedJson grants = entry.value("grants", OrderedJson::array());
        const OrderedJson choices = entry.value("choices", OrderedJson::array());
        for (const auto& grant : grants) {
            if (!grant.is_object() || S(grant, "kind") != "feature") continue;
            const OrderedJson feature = grant.value("value", OrderedJson::object());
            OrderedJson row = OrderedJson::object();
            row["level"] = level;
            row["name"] = S(feature, "name");
            row["description"] = S(feature, "description");
            row["effectKind"] = "none";
            row["originalLevelGrants"] = grants;
            row["originalLevelChoices"] = choices;
            out.push_back(row);
        }
    }
    return out;
}

OrderedJson decompileSubclassKeptLevels(const OrderedJson& compiledSubclass) {
    OrderedJson out = OrderedJson::array();
    for (const auto& entry : arrayOrEmpty(compiledSubclass, "entries")) {
        const OrderedJson& grants = arrayOrEmpty(entry, "grants");
        const OrderedJson& choices = arrayOrEmpty(entry, "choices");
        const bool feature = std::any_of(grants.begin(), grants.end(), [](const OrderedJson& g) { return S(g, "kind") == "feature"; });
        if (feature || !memberOrNull(entry, "level").is_number() || (grants.empty() && choices.empty())) continue;
        out.push_back(OrderedJson{{"level", intMember(entry, "level")}, {"grants", grants}, {"choices", choices}});
    }
    return out;
}

OrderedJson compileSubclassFields(const OrderedJson& draft, const std::string& id, int parentHitDie, const dnd5e::Vocabulary& vocabulary) {
    OrderedJson entries = OrderedJson::array();
    std::map<std::string, std::string> localResources;
    const std::string classId = S(draft, "classId");
    const OrderedJson choiceGroups = draft.contains("levelChoices") && draft["levelChoices"].is_array()
                                         ? compileLeveledChoices(draft["levelChoices"], id, ChoiceOwner{"subclass", id, classId}, vocabulary)
                                         : OrderedJson(nullptr);
    for (int level = 1; level <= 20; ++level) {
        TraitBuildContext ctx;
        ctx.localResources = localResources;
        OrderedJson grants = OrderedJson::array();
        bool any = false;
        OrderedJson passthroughChoices = OrderedJson::array();
        if (draft.contains("levelFeatures") && draft["levelFeatures"].is_array()) {
            OrderedJson rows = OrderedJson::array();
            for (const auto& f : draft["levelFeatures"]) {
                if (!f.contains("level") || !f["level"].is_number() || static_cast<int>(f["level"].get<double>()) != level) continue;
                rows.push_back(f);
            }

            // an untouched passthrough level (G18 follow-up: editing an imported subclass with no homebrewDraft):
            // every row at this level is still a bare decompiled placeholder, nothing added or removed -- reuse
            // the whole level's original grants/choices verbatim rather than recompiling (which would drop
            // anything a feature granted alongside itself, like a resource pool), only overlaying each row's
            // current name/description onto its positionally-matching original feature grant
            bool passthrough = !rows.empty();
            for (const auto& row : rows) {
                if (S(row, "effectKind") != "none" || !row.contains("originalLevelGrants") || !row["originalLevelGrants"].is_array()) {
                    passthrough = false;
                    break;
                }
            }
            if (passthrough) {
                const OrderedJson& original = rows[0]["originalLevelGrants"];
                for (const auto& row : rows) {
                    if (row["originalLevelGrants"] != original) {
                        passthrough = false;
                        break;
                    }
                }
                if (passthrough) {
                    int featureCount = 0;
                    for (const auto& g : original) {
                        if (g.is_object() && S(g, "kind") == "feature") ++featureCount;
                    }
                    if (featureCount != static_cast<int>(rows.size())) passthrough = false;
                }
            }

            if (passthrough) {
                OrderedJson result = rows[0]["originalLevelGrants"];
                size_t featureIndex = 0;
                for (const auto& row : rows) {
                    while (featureIndex < result.size() && !(result[featureIndex].is_object() && S(result[featureIndex], "kind") == "feature")) ++featureIndex;
                    if (featureIndex >= result.size()) break;
                    result[featureIndex]["value"]["name"] = S(row, "name");
                    result[featureIndex]["value"]["description"] = S(row, "description");
                    ++featureIndex;
                }
                grants = result;
                passthroughChoices = rows[0].value("originalLevelChoices", OrderedJson::array());
                any = true;
            } else {
                for (const auto& f : rows) {
                    any = true;
                    const TraitBuildOptions opts{id + "_l" + std::to_string(level), "subclass", id, level};
                    addGrantsOf(buildTraitFeature(f, opts, ctx), grants);
                }
            }
        }
        localResources = ctx.localResources;

        // a level the editor shows no row for (decompileSubclassKeptLevels): what it granted and offered comes first, as it came
        OrderedJson levelChoicesOut = OrderedJson::array();
        for (const auto& kept : arrayOrEmpty(draft, "keptLevels")) {
            if (intMember(kept, "level") != level) continue;
            OrderedJson keptGrants = arrayOrEmpty(kept, "grants");
            keptGrants.insert(keptGrants.end(), grants.begin(), grants.end());
            grants = std::move(keptGrants);
            levelChoicesOut = arrayOrEmpty(kept, "choices");
            any = any || !grants.empty();
        }
        levelChoicesOut.insert(levelChoicesOut.end(), passthroughChoices.begin(), passthroughChoices.end());
        if (!choiceGroups.is_null()) {
            for (const auto& group : choiceGroups) {
                if (group.contains("level") && group["level"].is_number() && static_cast<int>(group["level"].get<double>()) == level &&
                    group.contains("choices") && group["choices"].is_array()) {
                    for (const auto& c : group["choices"]) levelChoicesOut.push_back(c);
                }
            }
        }
        if (!levelChoicesOut.empty()) any = true;
        if (!any) continue;
        OrderedJson entry = OrderedJson::object();
        entry["level"] = level;
        entry["choices"] = levelChoicesOut;
        entry["grants"] = grants;
        entry["hpDie"] = parentHitDie;
        entries.push_back(entry);
    }
    OrderedJson out = OrderedJson::object();
    out["id"] = id;
    out["name"] = trim(S(draft, "name"));
    if (draft.contains("origin") && draft["origin"].is_object()) {
        putIf(out, "origin", cleanOrigin(S(draft["origin"], "name"), S(draft["origin"], "link"), true));
    }
    out["classId"] = S(draft, "classId");
    out["entries"] = entries;
    if (!S(draft, "rulesetId").empty()) out["rulesetId"] = S(draft, "rulesetId");
    return out;
}

// ── races and backgrounds ──────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {

const char* const kAbilityKeys[6] = {"str", "dex", "con", "int", "wis", "cha"};

OrderedJson plainFeature(const std::string& id, const std::string& name, const std::string& description, const std::string& sourceKind,
                         const std::string& sourceRef, OrderedJson effects) {
    OrderedJson f = OrderedJson::object();
    f["id"] = id;
    f["name"] = name;
    f["description"] = description;
    f["source"] = OrderedJson{{"kind", sourceKind}, {"refId", sourceRef}};
    f["level"] = nullptr;
    f["actions"] = OrderedJson::array();
    f["choices"] = OrderedJson::array();
    f["passive"] = true;
    f["effects"] = std::move(effects);
    return f;
}

std::string senseLabel(const std::string& type) {
    if (type == "darkvision") return "Darkvision";
    if (type == "blindsight") return "Blindsight";
    if (type == "tremorsense") return "Tremorsense";
    if (type == "truesight") return "Truesight";
    return type;
}

std::string moveLabel(const std::string& type) {
    if (type == "fly") return "Fly";
    if (type == "swim") return "Swim";
    if (type == "climb") return "Climb";
    if (type == "burrow") return "Burrow";
    return type;
}

// the ability bonuses of a draft (strings the person typed): the effects of the ones above zero
OrderedJson abilityBonusEffects(const OrderedJson& bonuses) {
    OrderedJson out = OrderedJson::array();
    if (!bonuses.is_object()) return out;
    for (const char* a : kAbilityKeys) {
        if (!bonuses.contains(a)) continue;
        const auto v = jsParseInt(bonuses[a].is_string() ? bonuses[a].get<std::string>() : bonuses[a].dump());
        if (v && *v > 0) out.push_back(effect("stat_modifier", a, "add", *v));
    }
    return out;
}

// the generated feature of a species or subrace that raises abilities, saying which
OrderedJson abilityBonusFeature(const std::string& ownerId, const OrderedJson& effects) {
    return plainFeature(ownerId + "_asi", "Ability Score Increase", abilityBonusSentence(effects), "race", ownerId, effects);
}

OrderedJson slugFeature(const OrderedJson& d, const std::string& id) {
    const std::string name = S(d, "name");
    std::string slug = toId(name);
    const std::string description = trim(S(d, "description"));
    return plainFeature(id + "_" + slug, name, description.empty() ? name : description, "background", id, OrderedJson::array());
}

}   // namespace

OrderedJson buildSubrace(const OrderedJson& draft, const std::string& parentId) {
    const std::string srId = parentId + "_" + toId(S(draft, "name"));
    OrderedJson features = OrderedJson::array();
    OrderedJson resources = OrderedJson::array();
    const OrderedJson asi = abilityBonusEffects(draft.contains("abiBonuses") ? draft["abiBonuses"] : OrderedJson::object());
    if (!asi.empty()) features.push_back(abilityBonusFeature(srId, asi));
    TraitBuildContext ctx;
    ctx.trackLocalResources = false;
    for (const auto& f : features) ctx.usedIds.insert(S(f, "id"));
    if (draft.contains("traits") && draft["traits"].is_array()) {
        for (const auto& t : draft["traits"]) {
            const BuiltTrait built = buildTraitFeature(t, TraitBuildOptions{srId, "race", srId, std::nullopt}, ctx);
            features.push_back(built.feature);
            if (built.extraFeatures.is_array())
                for (const auto& ef : built.extraFeatures) features.push_back(ef);
            if (!built.resource.is_null()) resources.push_back(built.resource);
            if (built.extraResources.is_array())
                for (const auto& er : built.extraResources) resources.push_back(er);
        }
    }
    OrderedJson out = OrderedJson::object();
    out["id"] = srId;
    out["name"] = S(draft, "name");
    out["parentId"] = parentId;
    out["features"] = features;
    if (!resources.empty()) out["resources"] = resources;
    out["homebrewDraft"] = OrderedJson{{"abiBonuses", draft.contains("abiBonuses") ? draft["abiBonuses"] : OrderedJson::object()},
                                       {"traits", draft.contains("traits") ? draft["traits"] : OrderedJson::array()}};
    return out;
}

OrderedJson compileRaceFields(const OrderedJson& draft, const std::string& id, const dnd5e::Vocabulary& vocabulary) {
    OrderedJson features = OrderedJson::array();
    OrderedJson resources = OrderedJson::array();

    const OrderedJson asi = abilityBonusEffects(draft.contains("abiBonuses") ? draft["abiBonuses"] : OrderedJson::object());
    if (!asi.empty()) features.push_back(abilityBonusFeature(id, asi));
    long long speed = jsParseInt(S(draft, "speed")).value_or(0);
    if (speed == 0) speed = 30;
    if (speed != 30) {
        features.push_back(plainFeature(id + "_speed", "Speed", "Your base walking speed is " + std::to_string(speed) + " feet.", "race", id,
                                        OrderedJson::array({effect("stat_modifier", "speed", "set", speed)})));
    }
    if (draft.contains("senses") && draft["senses"].is_array() && !draft["senses"].empty()) {
        std::string description;
        OrderedJson fx = OrderedJson::array();
        for (const auto& s : draft["senses"]) {
            const std::string type = S(s, "type");
            const std::string range =
                s.contains("range") && s["range"].is_number() ? std::to_string(static_cast<long long>(s["range"].get<double>())) : S(s, "range");
            const std::string note = S(s, "note");
            description += (description.empty() ? "" : "; ") + senseLabel(type) + " " + range + " ft" + (note.empty() ? "" : " (" + note + ")");
            OrderedJson e = effect("grant_sense", "senses", "add", nullptr);
            e["senseType"] = type;
            e["senseRange"] = s.contains("range") ? s["range"] : OrderedJson(nullptr);
            if (!note.empty()) e["senseNote"] = note;
            fx.push_back(e);
        }
        features.push_back(plainFeature(id + "_senses", "Senses", description, "race", id, fx));
    }
    if (draft.contains("movement") && draft["movement"].is_object()) {
        std::string description;
        OrderedJson fx = OrderedJson::array();
        for (const auto& [type, v] : draft["movement"].items()) {
            if (!v.is_number() || v.get<double>() <= 0) continue;
            const long long range = static_cast<long long>(v.get<double>());
            description += (description.empty() ? "" : "; ") + moveLabel(type) + " " + std::to_string(range) + " ft";
            OrderedJson e = effect("grant_movement", "movement", "add", nullptr);
            e["movementType"] = type;
            e["movementRange"] = range;
            fx.push_back(e);
        }
        if (!fx.empty()) features.push_back(plainFeature(id + "_movement", "Movement", description, "race", id, fx));
    }

    // the authored traits
    const OrderedJson owners = addSpeciesTraits(draft, id, features, resources);

    OrderedJson subraces = OrderedJson::array();
    if (draft.contains("subraces") && draft["subraces"].is_array()) {
        for (const auto& sr : draft["subraces"]) subraces.push_back(buildSubrace(sr, id));
    }

    OrderedJson out = OrderedJson::object();
    out["id"] = id;
    out["name"] = trim(S(draft, "name"));
    if (draft.contains("origin") && draft["origin"].is_object()) {
        putIf(out, "origin", cleanOrigin(S(draft["origin"], "name"), S(draft["origin"], "link"), true));
    }
    out["features"] = features;
    if (!resources.empty()) out["resources"] = resources;
    if (!subraces.empty()) out["subraces"] = subraces;
    if (!trim(S(draft, "age")).empty()) out["age"] = trim(S(draft, "age"));
    if (!S(draft, "size").empty()) out["size"] = S(draft, "size");
    if (!trim(S(draft, "languages")).empty()) {
        OrderedJson languages = OrderedJson::array();
        const std::string raw = S(draft, "languages");
        size_t start = 0;
        while (start <= raw.size()) {
            const size_t comma = raw.find(',', start);
            const std::string piece = trim(raw.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
            if (!piece.empty()) languages.push_back(piece);
            if (comma == std::string::npos) break;
            start = comma + 1;
        }
        out["languages"] = languages;
    }
    {
        const OrderedJson pending = compileChoiceDefinitions(draft.contains("pendingChoices") ? draft["pendingChoices"] : OrderedJson::array(), "race_choice_",
                                                             ChoiceOwner{"race", id, ""}, vocabulary);
        if (!pending.is_null()) out["pendingChoices"] = pending;
    }
    if (!S(draft, "rulesetId").empty()) out["rulesetId"] = S(draft, "rulesetId");
    OrderedJson stored = OrderedJson::object();
    stored["speed"] = draft.contains("speed") ? draft["speed"] : OrderedJson("30");
    stored["description"] = draft.contains("description") ? draft["description"] : OrderedJson("");
    stored["abiBonuses"] = draft.contains("abiBonuses") ? draft["abiBonuses"] : OrderedJson::object();
    stored["senses"] = draft.contains("senses") ? draft["senses"] : OrderedJson::array();
    stored["movement"] = draft.contains("movement") ? draft["movement"] : OrderedJson::object();
    stored["traits"] = draft.contains("traits") ? draft["traits"] : OrderedJson::array();
    stored["subraces"] = draft.contains("subraces") ? draft["subraces"] : OrderedJson::array();
    stored["pendingChoices"] = draft.contains("pendingChoices") ? draft["pendingChoices"] : OrderedJson::array();
    stored["traitOwners"] = owners;
    out["homebrewDraft"] = stored;
    return out;
}

OrderedJson compileSubraceFields(const OrderedJson& draft, const std::string& parentId, const dnd5e::Vocabulary& vocabulary) {
    const std::string name = trim(S(draft, "name"));
    const std::string id = parentId + "_" + toId(name);
    OrderedJson features = OrderedJson::array();
    OrderedJson resources = OrderedJson::array();
    const OrderedJson asi = abilityBonusEffects(draft.contains("abiBonuses") ? draft["abiBonuses"] : OrderedJson::object());
    if (!asi.empty()) features.push_back(abilityBonusFeature(id, asi));

    // each authored trait compiled on its own, as the species builder does
    const OrderedJson owners = addSpeciesTraits(draft, id, features, resources);

    OrderedJson out = OrderedJson::object();
    out["id"] = id;
    out["name"] = name;
    out["parentId"] = parentId;
    out["features"] = features;
    if (!resources.empty()) out["resources"] = resources;
    if (!S(draft, "rulesetId").empty()) out["rulesetId"] = S(draft, "rulesetId");
    if (draft.contains("origin") && draft["origin"].is_object()) {
        putIf(out, "origin", cleanOrigin(S(draft["origin"], "name"), S(draft["origin"], "link"), true));
    }
    {
        const OrderedJson pending = compileChoiceDefinitions(draft.contains("pendingChoices") ? draft["pendingChoices"] : OrderedJson::array(), "race_choice_",
                                                             ChoiceOwner{"race", id, ""}, vocabulary);
        if (!pending.is_null()) out["pendingChoices"] = pending;
    }
    OrderedJson stored = OrderedJson::object();
    stored["abiBonuses"] = draft.contains("abiBonuses") ? draft["abiBonuses"] : OrderedJson::object();
    stored["traits"] = draft.contains("traits") ? draft["traits"] : OrderedJson::array();
    stored["pendingChoices"] = draft.contains("pendingChoices") ? draft["pendingChoices"] : OrderedJson::array();
    stored["traitOwners"] = owners;
    out["homebrewDraft"] = stored;
    return out;
}

OrderedJson compileConditionFields(const OrderedJson& draft, const std::string& id, const OrderedJson* kept) {
    OrderedJson features = OrderedJson::array();
    if (kept && kept->is_array()) {
        features = *kept;
    } else if (draft.contains("traits") && draft["traits"].is_array()) {
        TraitBuildContext ctx;
        for (const auto& t : draft["traits"]) {
            const BuiltTrait built = buildTraitFeature(t, TraitBuildOptions{id, "condition", id, std::nullopt}, ctx);
            features.push_back(built.feature);
            if (built.extraFeatures.is_array())
                for (const auto& ef : built.extraFeatures) features.push_back(ef);
            ctx.usedIds.insert(S(built.feature, "id"));
        }
    }
    OrderedJson out = OrderedJson::object();
    out["id"] = id;
    out["name"] = trim(S(draft, "name"));
    if (draft.contains("origin") && draft["origin"].is_object()) {
        putIf(out, "origin", cleanOrigin(S(draft["origin"], "name"), S(draft["origin"], "link"), true));
    }
    out["description"] = trim(S(draft, "description"));
    out["features"] = features;
    if (!S(draft, "rulesetId").empty()) out["rulesetId"] = S(draft, "rulesetId");
    return out;
}

namespace {

// JavaScript's parseInt(text, 10): leading white space, a sign, then digits; nothing parsed is "not a number"
std::optional<long long> jsParseInt(const OrderedJson& value) {
    if (value.is_number()) return static_cast<long long>(value.get<double>());
    if (!value.is_string()) return std::nullopt;
    const std::string text = value.get<std::string>();
    size_t i = 0;
    while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
    bool negative = false;
    if (i < text.size() && (text[i] == '+' || text[i] == '-')) {
        negative = text[i] == '-';
        ++i;
    }
    if (i >= text.size() || !std::isdigit(static_cast<unsigned char>(text[i]))) return std::nullopt;
    long long n = 0;
    while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) {
        n = n * 10 + (text[i] - '0');
        ++i;
        if (n > 1000000000000LL) break;
    }
    return negative ? -n : n;
}

// `parseInt(text) || fallback`: a zero reads as the fallback too
long long intOr(const OrderedJson& draft, const char* key, long long fallback) {
    const auto it = draft.find(key);
    if (it == draft.end()) return fallback;
    const auto n = jsParseInt(*it);
    return n && *n != 0 ? *n : fallback;
}

OrderedJson commaList(const std::string& text) {
    OrderedJson out = OrderedJson::array();
    if (trim(text).empty()) return out;
    size_t start = 0;
    while (start <= text.size()) {
        const size_t comma = text.find(',', start);
        const std::string piece = trim(text.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
        if (!piece.empty()) out.push_back(piece);
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return out;
}

}   // namespace

OrderedJson compileMonsterFields(const OrderedJson& draft, const std::string& id, const FeatureForTrait& featureFor, const OrderedJson* keptResources,
                                 const OrderedJson* keptSkills) {
    OrderedJson features = OrderedJson::array();
    OrderedJson resources = OrderedJson::array();
    if (draft.contains("traits") && draft["traits"].is_array()) {
        TraitBuildContext ctx;
        for (const auto& t : draft["traits"]) {
            if (const OrderedJson known = featureFor ? featureFor(t, ctx.usedIds) : OrderedJson(); known.is_object()) {
                ctx.usedIds.insert(S(known, "id"));
                features.push_back(known);
                continue;
            }
            const BuiltTrait built = buildTraitFeature(t, TraitBuildOptions{id, "campaign", id, std::nullopt}, ctx);
            features.push_back(built.feature);
            if (built.extraFeatures.is_array())
                for (const auto& ef : built.extraFeatures) features.push_back(ef);
            if (!built.resource.is_null()) resources.push_back(built.resource);
            if (built.extraResources.is_array())
                for (const auto& er : built.extraResources) resources.push_back(er);
        }
    }
    OrderedJson out = OrderedJson::object();
    out["id"] = id;
    out["name"] = trim(S(draft, "name"));
    if (draft.contains("origin") && draft["origin"].is_object()) {
        putIf(out, "origin", cleanOrigin(S(draft["origin"], "name"), S(draft["origin"], "link"), true));
    }
    out["cr"] = draft.contains("cr") ? draft["cr"] : OrderedJson(0);
    out["size"] = draft.contains("size") ? draft["size"] : OrderedJson("medium");
    out["type"] = trim(S(draft, "type"));
    out["alignment"] = trim(S(draft, "alignment"));
    const OrderedJson& st = draft.contains("stats") && draft["stats"].is_object() ? draft["stats"] : OrderedJson::object();
    OrderedJson stats = OrderedJson::object();
    for (const char* a : {"str", "dex", "con", "int", "wis", "cha"}) stats[a] = intOr(st, a, 10);
    out["stats"] = stats;
    out["hp"] = OrderedJson{{"dice", trim(S(draft, "hpDice"))}, {"average", intOr(draft, "hpAverage", 1)}};
    out["ac"] = OrderedJson{{"value", intOr(draft, "acValue", 10)}, {"source", trim(S(draft, "acSource"))}};
    {
        const auto n = draft.contains("speed") ? jsParseInt(draft["speed"]) : std::nullopt;
        out["speed"] = n ? *n : 0;
    }
    out["features"] = features;
    out["savingThrows"] = draft.contains("savingThrows") && draft["savingThrows"].is_array() ? draft["savingThrows"] : OrderedJson::array();
    out["skills"] = keptSkills && keptSkills->is_object() ? *keptSkills : OrderedJson::object();
    out["senses"] = commaList(S(draft, "senses"));
    out["languages"] = commaList(S(draft, "languages"));
    if (!trim(S(draft, "legendaryActions")).empty()) {
        const auto n = jsParseInt(draft["legendaryActions"]);
        out["legendaryActions"] = n ? OrderedJson(*n) : OrderedJson(nullptr);   // JSON.stringify(NaN) is null
    }
    OrderedJson pools = OrderedJson::array();
    if (keptResources && keptResources->is_array())
        std::copy_if(keptResources->begin(), keptResources->end(), std::back_inserter(pools), [&](const OrderedJson& had) {
            return std::none_of(resources.begin(), resources.end(), [&](const OrderedJson& r) { return S(r, "resourceId") == S(had, "resourceId"); });
        });
    pools.insert(pools.end(), resources.begin(), resources.end());
    if (!pools.empty()) out["resources"] = pools;
    if (!S(draft, "rulesetId").empty()) out["rulesetId"] = S(draft, "rulesetId");
    return out;
}

OrderedJson compileSpellListFields(const OrderedJson& draft, const std::string& id) {
    OrderedJson out = OrderedJson::object();
    out["id"] = id;
    out["name"] = trim(S(draft, "name"));
    const std::string description = trim(S(draft, "description"));
    if (!description.empty()) out["description"] = description;
    if (draft.contains("classId") && draft["classId"].is_string()) out["classId"] = draft["classId"];
    out["spellIds"] = draft.contains("spellIds") && draft["spellIds"].is_array() ? draft["spellIds"] : OrderedJson::array();
    if (!S(draft, "rulesetId").empty()) out["rulesetId"] = S(draft, "rulesetId");
    return out;
}

OrderedJson compileBackgroundFields(const OrderedJson& draft, const std::string& id, const dnd5e::Vocabulary& vocabulary) {
    OrderedJson features = OrderedJson::array();
    OrderedJson generatedIds = OrderedJson::array();
    auto add = [&](OrderedJson f) {
        generatedIds.push_back(f["id"]);
        features.push_back(std::move(f));
    };
    const OrderedJson skills = texts(draft, "skills");
    const OrderedJson tools = texts(draft, "toolProfs");
    if (!skills.empty()) {
        static const std::map<std::string, std::string> labels = {{"athletics", "Athletics"},
                                                                  {"acrobatics", "Acrobatics"},
                                                                  {"sleight_of_hand", "Sleight of Hand"},
                                                                  {"stealth", "Stealth"},
                                                                  {"arcana", "Arcana"},
                                                                  {"history", "History"},
                                                                  {"investigation", "Investigation"},
                                                                  {"nature", "Nature"},
                                                                  {"religion", "Religion"},
                                                                  {"animal_handling", "Animal Handling"},
                                                                  {"insight", "Insight"},
                                                                  {"medicine", "Medicine"},
                                                                  {"perception", "Perception"},
                                                                  {"survival", "Survival"},
                                                                  {"deception", "Deception"},
                                                                  {"intimidation", "Intimidation"},
                                                                  {"performance", "Performance"},
                                                                  {"persuasion", "Persuasion"}};
        std::string joined;
        OrderedJson fx = OrderedJson::array();
        for (const auto& s : skills) {
            const std::string key = s.get<std::string>();
            auto it = labels.find(key);
            joined += (joined.empty() ? "" : " and ") + (it != labels.end() ? it->second : key);
            fx.push_back(effect("grant_proficiency", "skill:" + key, "add", nullptr));
        }
        add(plainFeature(id + "_skills", "Skill Proficiencies", "You are proficient in " + joined + ".", "background", id, fx));
    }
    if (!tools.empty()) {
        std::string joined;
        for (const auto& t : tools) joined += (joined.empty() ? "" : ", ") + t.get<std::string>();
        add(plainFeature(id + "_tools", "Tool Proficiencies", "You are proficient with " + joined + ".", "background", id,
                         OrderedJson::array({effect("grant_proficiency", "tools", "add", tools)})));
    }
    if (!trim(S(draft, "languages")).empty()) {
        add(plainFeature(id + "_languages", "Languages", "You know " + trim(S(draft, "languages")) + ".", "background", id, OrderedJson::array()));
    }
    if (!trim(S(draft, "equipmentNote")).empty()) {
        add(plainFeature(id + "_equipment", "Equipment", trim(S(draft, "equipmentNote")), "background", id, OrderedJson::array()));
    }
    OrderedJson owners = OrderedJson::array();
    if (draft.contains("features") && draft["features"].is_array()) {
        for (const auto& d : draft["features"]) {
            const OrderedJson f = slugFeature(d, id);
            features.push_back(f);
            owners.push_back(OrderedJson{{"localId", S(d, "localId")}, {"featureIds", OrderedJson::array({f["id"]})}, {"resourceIds", OrderedJson::array()}});
        }
    }
    OrderedJson out = OrderedJson::object();
    out["id"] = id;
    out["name"] = trim(S(draft, "name"));
    if (draft.contains("origin") && draft["origin"].is_object()) {
        putIf(out, "origin", cleanOrigin(S(draft["origin"], "name"), S(draft["origin"], "link"), true));
    }
    out["features"] = features;
    if (const OrderedJson languages = commaList(S(draft, "languages")); !languages.empty()) out["languages"] = languages;
    {
        const OrderedJson pending = compileChoiceDefinitions(draft.contains("pendingChoices") ? draft["pendingChoices"] : OrderedJson::array(),
                                                             "background_choice_", ChoiceOwner{"background", id, ""}, vocabulary);
        if (!pending.is_null()) out["pendingChoices"] = pending;
    }
    if (!S(draft, "rulesetId").empty()) out["rulesetId"] = S(draft, "rulesetId");
    OrderedJson stored = OrderedJson::object();
    stored["skills"] = skills;
    stored["toolProfs"] = tools;
    stored["languages"] = draft.contains("languages") ? draft["languages"] : OrderedJson("");
    stored["equipmentNote"] = draft.contains("equipmentNote") ? draft["equipmentNote"] : OrderedJson("");
    stored["features"] = draft.contains("features") ? draft["features"] : OrderedJson::array();
    stored["pendingChoices"] = draft.contains("pendingChoices") ? draft["pendingChoices"] : OrderedJson::array();
    stored["traitOwners"] = owners;
    out["homebrewDraft"] = stored;
    return out;
}

// ── choices a thing asks of the player ──────────────────────────────────────────────────────────────────────────────────────────

namespace {

// the entries a pool of this kind may name, from the vocabulary the caller gives (the books' and the installed packs')
const std::vector<dnd5e::VocabularyEntry>& registryFor(const std::string& kind, const dnd5e::Vocabulary& vocabulary) {
    if (kind == "tool") return vocabulary.tools;
    if (kind == "language") return vocabulary.languages;
    return vocabulary.skills;
}

std::vector<std::string> categoryOrderFor(const std::string& kind, const dnd5e::Vocabulary& vocabulary) {
    if (kind == "tool") return vocabulary.toolGroups;
    if (kind == "language") return vocabulary.languageGroups;
    return {};
}

std::vector<std::string> idsForCategories(const std::string& kind, const std::vector<std::string>& categories, const dnd5e::Vocabulary& vocabulary) {
    std::vector<std::string> out;
    if (categories.empty()) return out;
    for (const auto& e : registryFor(kind, vocabulary)) {
        if (!e.group.empty() && std::find(categories.begin(), categories.end(), e.group) != categories.end()) out.push_back(e.id);
    }
    return out;
}

std::vector<std::string> stringArray(const OrderedJson& obj, const char* key) {
    std::vector<std::string> out;
    if (obj.contains(key) && obj[key].is_array()) {
        for (const auto& x : obj[key]) out.push_back(x.is_string() ? x.get<std::string>() : x.dump());
    }
    return out;
}

OrderedJson optionFor(const std::string& kind, const std::string& id, const dnd5e::Vocabulary& vocabulary) {
    std::string label = id;
    for (const auto& e : registryFor(kind, vocabulary)) {
        if (e.id == id) {
            label = e.name;
            break;
        }
    }
    return OrderedJson{{"id", id}, {"label", label}, {"value", id}};
}

std::string defaultChoicePrompt(const std::string& kind, long long count) {
    const std::string n = count == 1 ? "one" : std::to_string(count);
    if (kind == "expertise") return "Choose " + n + " skill" + (count == 1 ? "" : "s") + " to gain Expertise in.";
    if (kind == "tool") return "Choose " + n + " tool proficienc" + (count == 1 ? "y" : "ies") + ".";
    if (kind == "spell") return "Choose " + n + " spell" + (count == 1 ? "" : "s") + ".";
    return "Choose " + n + " language" + (count == 1 ? "" : "s") + ".";
}

// if a literal pool is exactly the union of whole categories, the categories (so reopening shows Category mode again)
std::optional<std::vector<std::string>> detectExactCategoryUnion(const std::string& kind, const std::vector<std::string>& ids,
                                                                 const dnd5e::Vocabulary& vocabulary) {
    const std::vector<std::string> order = categoryOrderFor(kind, vocabulary);
    if (order.empty()) return std::nullopt;
    const std::set<std::string> idSet(ids.begin(), ids.end());
    if (idSet.empty()) return std::nullopt;
    const size_t n = order.size();
    for (unsigned mask = 1; mask < (1u << n); ++mask) {
        std::vector<std::string> chosen;
        for (size_t i = 0; i < n; ++i) {
            if (mask & (1u << i)) chosen.push_back(order[i]);
        }
        const std::vector<std::string> unionIds = idsForCategories(kind, chosen, vocabulary);
        if (unionIds.size() != idSet.size()) continue;
        bool all = true;
        for (const auto& id : unionIds) all = all && idSet.count(id);
        if (all) return chosen;
    }
    return std::nullopt;
}

bool flagOf(const OrderedJson& o, const char* key) {
    auto it = o.find(key);
    return it != o.end() && it->is_boolean() && it->get<bool>();
}

std::string lowerAscii(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string defaultPoolPrompt(long long count) {
    return "Choose " + (count == 1 ? std::string("one") : std::to_string(count)) + " option" + (count == 1 ? "" : "s") + ".";
}

std::string defaultReplaceRule(const std::string& timing) {
    if (timing == "level_up") return "Whenever you gain a level.";
    if (timing == "rest") return "Whenever you finish a rest.";
    return "Whenever you finish a long rest.";
}

const OrderedJson& optionDrafts(const OrderedJson& draft) {
    static const OrderedJson none = OrderedJson::array();
    auto it = draft.find("options");
    return it != draft.end() && it->is_array() ? *it : none;
}

// what a named option cannot be: it is one feature, without uses of its own or spells
void poolOptionErrors(std::vector<std::string>& errors, const std::string& name, const OrderedJson& trait, const std::string& minLevel,
                      const std::string& what) {
    const std::string effect = S(trait, "effectKind");
    if (effect == "resource_ability" || effect == "spell_grant") {
        errors.push_back(name + ": " + what + " cannot be a limited-use ability or grant spells of its own.");
    } else if (flagOf(trait, "limitedUse") && trim(S(trait, "spendsResourceId")).empty()) {
        errors.push_back(name + ": " + what + " cannot keep its own use counter; spend from an existing pool or leave limited use off.");
    }
    const std::string min = trim(minLevel);
    if (min.empty()) return;
    bool digits = min.size() <= 2;
    for (const char c : min) digits = digits && c >= '0' && c <= '9';
    const int n = digits ? std::stoi(min) : -1;
    if (n < 1 || n > 20) errors.push_back(name + ": the minimum level must be a whole number from 1 to 20.");
}

std::vector<std::string> validateFeaturePool(const OrderedJson& draft) {
    std::vector<std::string> errors;
    const auto parsed = jsParseInt(S(draft, "count"));
    const bool finite = parsed.has_value();
    const long long count = parsed.value_or(0);
    if (!finite || count < 1) errors.push_back("Count must be a whole number of at least 1.");
    const OrderedJson& options = optionDrafts(draft);
    if (options.empty()) {
        errors.push_back("Add at least one option.");
    } else if (finite && count > 0 && static_cast<long long>(options.size()) < count) {
        errors.push_back("Count (" + std::to_string(count) + ") exceeds the number of options (" + std::to_string(options.size()) + ").");
    }
    // Collected up front (not inside the main loop below) so a "requires another option" check can validate
    // against every option's name regardless of authoring order -- an option earlier in the list may legitimately
    // require one defined later.
    std::set<std::string> allNames;
    for (const auto& o : options) {
        const OrderedJson trait = o.contains("trait") && o["trait"].is_object() ? o["trait"] : OrderedJson::object();
        const std::string name = trim(S(trait, "name"));
        if (!name.empty()) allNames.insert(lowerAscii(name));
    }
    std::set<std::string> seen;
    for (size_t i = 0; i < options.size(); ++i) {
        const OrderedJson& o = options[i];
        const OrderedJson trait = o.contains("trait") && o["trait"].is_object() ? o["trait"] : OrderedJson::object();
        const std::string name = trim(S(trait, "name"));
        if (name.empty()) {
            errors.push_back("Option " + std::to_string(i + 1) + " needs a name.");
            continue;
        }
        const std::string key = lowerAscii(name);
        if (seen.count(key)) errors.push_back("Two options are named " + name + ".");
        seen.insert(key);
        poolOptionErrors(errors, name, trait, S(o, "minLevel"), "a pool option");
        const std::string requiresName = trim(S(o, "requiresOptionName"));
        if (!requiresName.empty()) {
            if (lowerAscii(requiresName) == key) errors.push_back(name + ": cannot require itself.");
            else if (!allNames.count(lowerAscii(requiresName)))
                errors.push_back(name + ": requires an option named \"" + requiresName + "\", but no option has that name.");
        }
    }
    return errors;
}

OrderedJson featurePoolToDefinition(const OrderedJson& draft, const std::string& idPrefix, const ChoiceOwner& owner) {
    long long count = jsParseInt(S(draft, "count")).value_or(0);
    count = std::max<long long>(1, count);
    const std::string choiceId = idPrefix + S(draft, "localId");
    TraitBuildContext ctx;
    OrderedJson pool = OrderedJson::array();
    OrderedJson authored = OrderedJson::array();

    // Two passes, not one: a "requires another option" prerequisite (requiresOptionName) can reference an
    // option defined earlier OR later in this same list, so every option has to be built once -- to learn its
    // real compiled id -- before any has_option requirement referencing it can be resolved. The engine's own
    // prerequisite mechanism (core/ruleset/dnd5e/rules/Choices.cpp's checkPrerequisites/dependentsOf, {kind:"has_option",
    // optionId, label}) already supports this; it was simply never populated from the authoring UI before.
    struct BuiltOption {
        OrderedJson trait;
        BuiltTrait built;
        std::string minLevel;
        std::string requiresOptionName;
    };
    std::vector<BuiltOption> builtOptions;
    std::map<std::string, std::pair<std::string, std::string>> idAndLabelByName;   // lowercased option name -> {id, label}
    for (const auto& o : optionDrafts(draft)) {
        const OrderedJson trait = o.contains("trait") && o["trait"].is_object() ? o["trait"] : OrderedJson::object();
        BuiltTrait built = buildTraitFeature(trait, TraitBuildOptions{choiceId, owner.sourceKind, owner.sourceRefId, std::nullopt}, ctx);
        const std::string label = trim(S(trait, "name"));
        const std::string id = textMember(built.feature, "id");
        idAndLabelByName[lowerAscii(label)] = {id, label};
        builtOptions.push_back(BuiltOption{trait, std::move(built), S(o, "minLevel"), trim(S(o, "requiresOptionName"))});
    }
    for (const auto& b : builtOptions) {
        OrderedJson option = OrderedJson::object();
        option["id"] = textMember(b.built.feature, "id");
        option["label"] = trim(S(b.trait, "name"));
        option["value"] = b.built.feature;
        OrderedJson requiresArr = OrderedJson::array();
        const auto min = jsParseInt(b.minLevel);
        if (min && *min > 1) {
            OrderedJson req = OrderedJson::object();
            req["kind"] = "level";
            req["min"] = *min;
            if (!owner.classId.empty()) req["classId"] = owner.classId;
            requiresArr.push_back(req);
        }
        if (!b.requiresOptionName.empty()) {
            const auto found = idAndLabelByName.find(lowerAscii(b.requiresOptionName));
            if (found != idAndLabelByName.end()) {
                OrderedJson req = OrderedJson::object();
                req["kind"] = "has_option";
                req["optionId"] = found->second.first;
                req["label"] = found->second.second;
                requiresArr.push_back(req);
            }
        }
        if (!requiresArr.empty()) option["requires"] = requiresArr;
        pool.push_back(option);
        // requiresOptionName is a field the phone app's own compiler has never heard of, so it's added to
        // authoredOptions only when actually used -- keeping every existing (phone-app-authored) pool's
        // round-trip output byte-for-byte identical to before, which the parity suite checks directly.
        OrderedJson authoredOption = OrderedJson{{"trait", b.trait}, {"minLevel", b.minLevel}};
        if (!b.requiresOptionName.empty()) authoredOption["requiresOptionName"] = b.requiresOptionName;
        authored.push_back(authoredOption);
    }
    const std::string prompt = trim(S(draft, "prompt"));
    OrderedJson def = OrderedJson::object();
    def["id"] = choiceId;
    def["prompt"] = prompt.empty() ? defaultPoolPrompt(count) : prompt;
    def["kind"] = "feature_pool";
    def["count"] = count;
    def["pool"] = pool;
    def["grants"] = OrderedJson::array();
    def["required"] = true;
    def["resolved"] = false;
    const std::string timing = S(draft, "replaceTiming");
    if (!timing.empty()) {
        const std::string rule = trim(S(draft, "replaceRule"));
        def["replace"] = OrderedJson{{"timing", timing}, {"rule", rule.empty() ? defaultReplaceRule(timing) : rule}};
    }
    def["authoredOptions"] = authored;
    return def;
}

std::optional<OrderedJson> definitionToFeaturePool(const OrderedJson& def, const std::string& idPrefix) {
    if (!def.contains("authoredOptions") || !def["authoredOptions"].is_array()) return std::nullopt;
    const std::string id = S(def, "id");
    OrderedJson draft = OrderedJson::object();
    draft["localId"] = id.rfind(idPrefix, 0) == 0 ? id.substr(idPrefix.size()) : id;
    draft["kind"] = "feature_pool";
    draft["count"] = def.contains("count") && def["count"].is_number() ? std::to_string(static_cast<long long>(def["count"].get<double>())) : std::string();
    draft["prompt"] = S(def, "prompt");
    OrderedJson options = OrderedJson::array();
    for (const auto& o : def["authoredOptions"]) {
        OrderedJson option = OrderedJson{{"trait", o.contains("trait") ? o["trait"] : OrderedJson::object()}, {"minLevel", S(o, "minLevel")}};
        // Only added back when the compiled record actually carries it -- an older (or phone-app-authored)
        // pool has no such field at all, and re-adding it here as an always-present empty string would make
        // reopening it produce a draft that doesn't match what was originally compiled (see the parity suite).
        if (o.contains("requiresOptionName")) option["requiresOptionName"] = S(o, "requiresOptionName");
        options.push_back(option);
    }
    draft["options"] = options;
    const OrderedJson replace = def.contains("replace") && def["replace"].is_object() ? def["replace"] : OrderedJson::object();
    draft["replaceTiming"] = S(replace, "timing");
    draft["replaceRule"] = S(replace, "rule");
    return draft;
}

// ── a point budget (engine gaps, Task 4) ────────────────────────────────────────────────────────────────────────────────────────
// A draft {localId, kind: "point_budget", prompt, budget, costPerStep, spendAll, options: [{trait, maxSteps}], replaceTiming, replaceRule} compiles to
// an "allocate" definition: {kind, budget, costPerStep, spendAll, pool: [{id, label, max, value: <feature>, resource?: <pool grant>}], replace?}.
// In a formula of an entry's own trait, the bare name `points` stands for the steps bought on that entry.

// the word `points` on its own (not points.x.y, not mypoints) replaced
std::string replacePointsWord(const std::string& text, const std::string& with) {
    std::string out;
    size_t i = 0;
    while (i < text.size()) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (std::isalnum(c) || c == '_' || c == '.') {
            size_t j = i;
            while (j < text.size() && (std::isalnum(static_cast<unsigned char>(text[j])) || text[j] == '_' || text[j] == '.')) ++j;
            const std::string word = text.substr(i, j - i);
            out += word == "points" ? with : word;
            i = j;
        } else {
            out += text[i++];
        }
    }
    return out;
}

bool mentionsPoints(const std::string& text) { return replacePointsWord(text, "\x01") != text; }

std::optional<long long> wholeNumber(const std::string& text) {
    const std::string t = trim(text);
    if (t.empty() || t.size() > 6 || t.find_first_not_of("0123456789") != std::string::npos) return std::nullopt;
    return std::stoll(t);
}

std::vector<std::string> validatePointBudget(const OrderedJson& draft) {
    std::vector<std::string> errors;
    const auto budget = wholeNumber(S(draft, "budget"));
    if (!budget || *budget < 1) errors.push_back("The budget must be a whole number of points, at least 1.");
    const std::string costText = trim(S(draft, "costPerStep"));
    const auto cost = costText.empty() ? std::optional<long long>(1) : wholeNumber(costText);
    if (!cost || *cost < 1) errors.push_back("Each step must cost a whole number of points, at least 1.");
    const OrderedJson& options = optionDrafts(draft);
    if (options.empty()) errors.push_back("Add at least one entry.");
    std::set<std::string> seen;
    long long reachable = 0;
    for (size_t i = 0; i < options.size(); ++i) {
        const OrderedJson trait = options[i].contains("trait") && options[i]["trait"].is_object() ? options[i]["trait"] : OrderedJson::object();
        const std::string name = trim(S(trait, "name"));
        if (name.empty()) {
            errors.push_back("Entry " + std::to_string(i + 1) + " needs a name.");
            continue;
        }
        if (!seen.insert(lowerAscii(name)).second) errors.push_back("Two entries are named " + name + ".");
        const std::string stepsText = trim(S(options[i], "maxSteps"));
        const auto steps = stepsText.empty() ? std::optional<long long>(1) : wholeNumber(stepsText);
        if (!steps || *steps < 1 || *steps > 100) errors.push_back(name + ": the most steps must be a whole number from 1 to 100.");
        else reachable += *steps;
        if (S(trait, "effectKind") == "spell_grant") errors.push_back(name + ": an entry cannot grant spells of its own.");
        const std::string formula = trim(S(trait, "usesFormula"));
        if (!formula.empty() && S(trait, "usesScaling") == "formula") {
            const std::string problem = checkFormulaText(replacePointsWord(formula, "points.x.y"), false);
            if (!problem.empty()) errors.push_back(name + ": " + problem);
        }
    }
    if (budget && cost && flagOf(draft, "spendAll") && reachable * *cost < *budget) {
        errors.push_back("The entries can take at most " + std::to_string(reachable * *cost) + " points, fewer than the budget that has to be spent.");
    }
    return errors;
}

OrderedJson pointBudgetToDefinition(const OrderedJson& draft, const std::string& idPrefix, const ChoiceOwner& owner) {
    const std::string choiceId = idPrefix + S(draft, "localId");
    TraitBuildContext ctx;
    OrderedJson pool = OrderedJson::array();
    OrderedJson authored = OrderedJson::array();
    for (const auto& o : optionDrafts(draft)) {
        OrderedJson trait = o.contains("trait") && o["trait"].is_object() ? o["trait"] : OrderedJson::object();
        const TraitBuildOptions opts{choiceId, owner.sourceKind, owner.sourceRefId, std::nullopt};
        OrderedJson written = trait;   // as the person wrote it, for reopening
        TraitBuildContext probe = ctx;
        const std::string entryId = textMember(buildTraitFeature(trait, opts, probe).feature, "id");
        const std::string formula = S(trait, "usesFormula");
        if (!formula.empty() && mentionsPoints(formula)) trait["usesFormula"] = replacePointsWord(formula, "points." + choiceId + "." + entryId);
        const BuiltTrait built = buildTraitFeature(trait, opts, ctx);
        const auto steps = wholeNumber(S(o, "maxSteps"));
        OrderedJson entry = OrderedJson::object();
        entry["id"] = textMember(built.feature, "id");
        entry["label"] = trim(S(trait, "name"));
        entry["max"] = steps && *steps >= 1 ? *steps : 1;
        entry["value"] = built.feature;
        if (!built.resource.is_null()) entry["resource"] = built.resource;
        pool.push_back(entry);
        authored.push_back(OrderedJson{{"trait", written}, {"maxSteps", S(o, "maxSteps")}});
    }
    const long long budget = wholeNumber(S(draft, "budget")).value_or(1);
    const std::string prompt = trim(S(draft, "prompt"));
    OrderedJson def = OrderedJson::object();
    def["id"] = choiceId;
    def["prompt"] = prompt.empty() ? "Spend " + std::to_string(budget) + (budget == 1 ? " point." : " points.") : prompt;
    def["kind"] = "allocate";
    def["budget"] = budget;
    def["costPerStep"] = std::max<long long>(1, wholeNumber(S(draft, "costPerStep")).value_or(1));
    def["spendAll"] = flagOf(draft, "spendAll");
    def["pool"] = pool;
    def["grants"] = OrderedJson::array();
    def["required"] = true;
    def["resolved"] = false;
    const std::string timing = S(draft, "replaceTiming");
    if (!timing.empty()) {
        const std::string rule = trim(S(draft, "replaceRule"));
        def["replace"] = OrderedJson{{"timing", timing}, {"rule", rule.empty() ? defaultReplaceRule(timing) : rule}};
    }
    def["authoredOptions"] = authored;
    return def;
}

std::optional<OrderedJson> definitionToPointBudget(const OrderedJson& def, const std::string& idPrefix) {
    if (!def.contains("authoredOptions") || !def["authoredOptions"].is_array()) return std::nullopt;
    const std::string id = S(def, "id");
    OrderedJson draft = OrderedJson::object();
    draft["localId"] = id.rfind(idPrefix, 0) == 0 ? id.substr(idPrefix.size()) : id;
    draft["kind"] = "point_budget";
    draft["prompt"] = S(def, "prompt");
    draft["budget"] = def.contains("budget") && def["budget"].is_number() ? std::to_string(static_cast<long long>(def["budget"].get<double>())) : std::string();
    draft["costPerStep"] = def.contains("costPerStep") && def["costPerStep"].is_number()
                               ? std::to_string(static_cast<long long>(def["costPerStep"].get<double>()))
                               : std::string("1");
    draft["spendAll"] = flagMember(def, "spendAll", false);
    OrderedJson options = OrderedJson::array();
    for (const auto& o : def["authoredOptions"])
        options.push_back(OrderedJson{{"trait", o.contains("trait") ? o["trait"] : OrderedJson::object()}, {"maxSteps", S(o, "maxSteps")}});
    draft["options"] = options;
    const OrderedJson replace = def.contains("replace") && def["replace"].is_object() ? def["replace"] : OrderedJson::object();
    draft["replaceTiming"] = S(replace, "timing");
    draft["replaceRule"] = S(replace, "rule");
    return draft;
}

// A draft choice and the definition it compiled to, to join the ones that wait on an earlier answer (engine gaps, Task 2).
struct CompiledChoice {
    const OrderedJson* draft;
    OrderedJson* definition;
};

void linkChains(std::vector<CompiledChoice>& all) {
    for (auto& c : all) {
        const std::string byChoice = trim(S(*c.draft, "unlockedByChoice"));
        const std::string byOption = trim(S(*c.draft, "unlockedByOption"));
        if (byChoice.empty() || byOption.empty()) continue;
        for (auto& t : all) {
            if (&t == &c || S(*t.draft, "localId") != byChoice || S(*t.draft, "kind") != "feature_pool") continue;
            if (!t.definition->contains("pool") || !(*t.definition)["pool"].is_array()) continue;
            for (const auto& o : (*t.definition)["pool"]) {
                if (lowerAscii(S(o, "label")) != lowerAscii(byOption)) continue;
                (*c.definition)["unlockedBy"] = OrderedJson::array({OrderedJson{{"choiceId", S(*t.definition, "id")}, {"optionId", S(o, "id")}}});
                // the names as they were written, so the choice reopens in the editor as it was
                (*c.definition)["authoredUnlock"] = OrderedJson{{"choice", byChoice}, {"option", byOption}};
                break;
            }
        }
    }
}

}   // namespace

std::vector<std::string> validateChoiceChains(const OrderedJson& drafts) {
    std::vector<std::string> errors;
    if (!drafts.is_array()) return errors;
    auto find = [&](const std::string& localId) -> const OrderedJson* {
        for (const auto& d : drafts)
            if (S(d, "localId") == localId) return &d;
        return nullptr;
    };
    auto name = [](const OrderedJson& d) { return S(d, "prompt").empty() ? S(d, "localId") : S(d, "prompt"); };
    for (const auto& d : drafts) {
        const std::string byChoice = trim(S(d, "unlockedByChoice"));
        if (byChoice.empty()) continue;
        const std::string label = name(d);
        const std::string byOption = trim(S(d, "unlockedByOption"));
        const OrderedJson* target = find(byChoice);
        if (byOption.empty()) {
            errors.push_back(label + ": say which answer opens it.");
            continue;
        }
        if (!target) {
            errors.push_back(label + ": waits for a choice that is not in this list.");
            continue;
        }
        if (byChoice == S(d, "localId")) {
            errors.push_back(label + ": cannot wait for itself.");
            continue;
        }
        if (S(*target, "kind") != "feature_pool") {
            errors.push_back(label + ": only a feature pool can open another choice.");
            continue;
        }
        bool found = false;
        if (target->contains("options") && (*target)["options"].is_array()) {
            for (const auto& o : (*target)["options"]) {
                const OrderedJson trait = o.contains("trait") && o["trait"].is_object() ? o["trait"] : OrderedJson::object();
                found = found || lowerAscii(trim(S(trait, "name"))) == lowerAscii(byOption);
            }
        }
        if (!found) {
            errors.push_back(label + ": " + name(*target) + " has no option named \"" + byOption + "\".");
            continue;
        }
        // follow the chain up: a circle, or too long
        std::set<std::string> seen = {S(d, "localId")};
        const OrderedJson* at = target;
        int links = 1;
        while (at) {
            if (!seen.insert(S(*at, "localId")).second) {
                errors.push_back(label + ": the chain of choices waits in a circle.");
                break;
            }
            if (++links > 8) {
                errors.push_back(label + ": the chain of choices is longer than 8.");
                break;
            }
            const std::string next = trim(S(*at, "unlockedByChoice"));
            at = next.empty() ? nullptr : find(next);
        }
    }
    return errors;
}

std::vector<std::string> validateDraftChoice(const OrderedJson& draft, const dnd5e::Vocabulary& vocabulary) {
    if (S(draft, "kind") == "feature_pool") return validateFeaturePool(draft);
    if (S(draft, "kind") == "point_budget") return validatePointBudget(draft);
    std::vector<std::string> errors;
    const std::string kind = S(draft, "kind");
    if (kind == "spell") {
        if (draft.contains("spellLevels") && draft["spellLevels"].is_array()) {
            for (const auto& l : draft["spellLevels"]) {
                // a level comes from QML as a number that may be a double (6.0): a whole number from 0 to 9
                if (!l.is_number() || l.get<double>() != std::floor(l.get<double>()) || l.get<double>() < 0 || l.get<double>() > 9) {
                    errors.push_back("A spell level is from 0 (cantrip) to 9.");
                    break;
                }
            }
        }
        for (const auto& id : stringArray(draft, "spellLists")) {
            if (trim(id).empty()) {
                errors.push_back("A spell list has no name.");
                break;
            }
        }
    }
    const auto parsed = jsParseInt(S(draft, "count"));
    const bool finite = parsed.has_value();
    const long long count = parsed.value_or(0);
    if (!finite || count < 1) errors.push_back("Count must be a whole number of at least 1.");
    const std::string mode = S(draft, "poolMode");
    if (mode == "restricted") {
        const std::vector<std::string> ids = stringArray(draft, "restrictedIds");
        if (ids.empty()) errors.push_back("Restricted pool is empty \xE2\x80\x94 pick at least one option.");
        if (std::set<std::string>(ids.begin(), ids.end()).size() != ids.size()) errors.push_back("Restricted pool has duplicate options.");
        std::string unknown;
        for (const auto& id : ids) {
            bool known = false;
            for (const auto& e : registryFor(kind, vocabulary)) known = known || e.id == id;
            if (!known) unknown += (unknown.empty() ? "" : ", ") + id;
        }
        if (!unknown.empty()) errors.push_back("Unknown ids in restricted pool: " + unknown + ".");
        if (finite && count > 0 && static_cast<long long>(ids.size()) < count) {
            errors.push_back("Count (" + std::to_string(count) + ") exceeds the restricted pool size (" + std::to_string(ids.size()) + ").");
        }
    }
    if (mode == "category") {
        const std::vector<std::string> categories = stringArray(draft, "categories");
        if (categories.empty()) errors.push_back("Select at least one category.");
        const size_t size = idsForCategories(kind, categories, vocabulary).size();
        if (finite && count > 0 && static_cast<long long>(size) < count) {
            errors.push_back("Count (" + std::to_string(count) + ") exceeds the number of options in the selected categories (" + std::to_string(size) + ").");
        }
    }
    return errors;
}

OrderedJson draftChoiceToDefinition(const OrderedJson& draft, const std::string& idPrefix, const ChoiceOwner& owner, const dnd5e::Vocabulary& vocabulary) {
    if (S(draft, "kind") == "feature_pool") return featurePoolToDefinition(draft, idPrefix, owner);
    if (S(draft, "kind") == "point_budget") return pointBudgetToDefinition(draft, idPrefix, owner);
    const std::string kind = S(draft, "kind");
    long long count = jsParseInt(S(draft, "count")).value_or(0);
    if (count == 0) count = 1;
    count = std::max<long long>(1, count);
    const std::string mode = S(draft, "poolMode");
    OrderedJson pool;
    if (mode == "all" || mode.empty()) {
        pool = "all";
    } else {
        pool = OrderedJson::array();
        const std::vector<std::string> ids =
            mode == "restricted" ? stringArray(draft, "restrictedIds") : idsForCategories(kind, stringArray(draft, "categories"), vocabulary);
        for (const auto& id : ids) pool.push_back(optionFor(kind, id, vocabulary));
    }
    const std::string prompt = trim(S(draft, "prompt"));
    OrderedJson def = OrderedJson::object();
    def["id"] = idPrefix + S(draft, "localId");
    def["prompt"] = prompt.empty() ? defaultChoicePrompt(kind, count) : prompt;
    def["kind"] = kind;
    def["count"] = count;
    def["pool"] = pool;
    def["grants"] = OrderedJson::array();
    def["required"] = true;
    def["resolved"] = false;
    if (kind == "spell") {
        // a spell pick written here (the class's own spell choices, made by its spellcasting, are not, and are not reopened as these)
        def["authoredSpellPick"] = true;
        const std::vector<std::string> lists = stringArray(draft, "spellLists");
        OrderedJson levels = OrderedJson::array();
        if (draft.contains("spellLevels") && draft["spellLevels"].is_array()) {
            for (const auto& l : draft["spellLevels"])
                if (l.is_number()) levels.push_back(static_cast<int>(l.get<double>()));
        }
        if (!lists.empty() || !levels.empty()) {
            OrderedJson filter = OrderedJson::object();
            if (!lists.empty()) {
                filter["lists"] = OrderedJson::array();
                for (const auto& l : lists) filter["lists"].push_back(l);
            }
            if (!levels.empty()) {
                filter["levels"] = levels;
                filter["ignoreSlotCap"] = true;   // a level named outright is offered whatever the slots reach (a Mystic Arcanum is above them)
            }
            def["spellFilter"] = filter;
        }
    }
    return def;
}

namespace {
std::optional<OrderedJson> definitionToDraftChoiceCore(const OrderedJson& def, const std::string& idPrefix, const dnd5e::Vocabulary& vocabulary);
}

std::optional<OrderedJson> definitionToDraftChoice(const OrderedJson& def, const std::string& idPrefix, const dnd5e::Vocabulary& vocabulary) {
    std::optional<OrderedJson> draft = definitionToDraftChoiceCore(def, idPrefix, vocabulary);
    if (draft && def.contains("authoredUnlock") && def["authoredUnlock"].is_object()) {
        (*draft)["unlockedByChoice"] = S(def["authoredUnlock"], "choice");
        (*draft)["unlockedByOption"] = S(def["authoredUnlock"], "option");
    }
    return draft;
}

namespace {
std::optional<OrderedJson> definitionToDraftChoiceCore(const OrderedJson& def, const std::string& idPrefix, const dnd5e::Vocabulary& vocabulary) {
    const std::string kind = S(def, "kind");
    if (kind == "allocate") return definitionToPointBudget(def, idPrefix);
    if (kind == "feature_pool") return definitionToFeaturePool(def, idPrefix);
    if (kind == "spell") {
        if (!flagMember(def, "authoredSpellPick", false)) return std::nullopt;
        const std::string id = S(def, "id");
        OrderedJson draft = OrderedJson::object();
        draft["localId"] = id.rfind(idPrefix, 0) == 0 ? id.substr(idPrefix.size()) : id;
        draft["kind"] = "spell";
        draft["count"] = def.contains("count") && def["count"].is_number() ? std::to_string(static_cast<long long>(def["count"].get<double>())) : std::string();
        draft["prompt"] = S(def, "prompt");
        const OrderedJson filter = def.contains("spellFilter") && def["spellFilter"].is_object() ? def["spellFilter"] : OrderedJson::object();
        draft["spellLists"] = filter.contains("lists") && filter["lists"].is_array() ? filter["lists"] : OrderedJson::array();
        draft["spellLevels"] = filter.contains("levels") && filter["levels"].is_array() ? filter["levels"] : OrderedJson::array();
        return draft;
    }
    if (kind != "expertise" && kind != "tool" && kind != "language") return std::nullopt;
    const std::string id = S(def, "id");
    OrderedJson draft = OrderedJson::object();
    draft["localId"] = id.rfind(idPrefix, 0) == 0 ? id.substr(idPrefix.size()) : id;
    draft["kind"] = kind;
    draft["count"] = def.contains("count") && def["count"].is_number() ? std::to_string(static_cast<long long>(def["count"].get<double>())) : std::string();
    draft["prompt"] = S(def, "prompt");
    auto finish = [&](const char* mode, const std::vector<std::string>& categories, const std::vector<std::string>& restricted) {
        draft["poolMode"] = mode;
        OrderedJson c = OrderedJson::array(), r = OrderedJson::array();
        for (const auto& x : categories) c.push_back(x);
        for (const auto& x : restricted) r.push_back(x);
        draft["categories"] = c;
        draft["restrictedIds"] = r;
        return draft;
    };
    if (def.contains("pool") && def["pool"].is_string() && def["pool"].get<std::string>() == "all") return finish("all", {}, {});
    if (!def.contains("pool") || !def["pool"].is_array()) return finish("restricted", {}, {});
    std::vector<std::string> ids;
    for (const auto& o : def["pool"]) {
        if (o.contains("value") && !o["value"].is_null()) ids.push_back(o["value"].is_string() ? o["value"].get<std::string>() : o["value"].dump());
        else ids.push_back(S(o, "id"));
    }
    if (const auto detected = detectExactCategoryUnion(kind, ids, vocabulary)) return finish("category", *detected, {});
    return finish("restricted", {}, ids);
}
}   // namespace

OrderedJson compileChoiceDefinitions(const OrderedJson& drafts, const std::string& idPrefix, const ChoiceOwner& owner, const dnd5e::Vocabulary& vocabulary) {
    OrderedJson out = OrderedJson::array();
    if (drafts.is_array()) {
        for (const auto& d : drafts) out.push_back(draftChoiceToDefinition(d, idPrefix, owner, vocabulary));
        std::vector<CompiledChoice> all;
        for (size_t i = 0; i < out.size(); ++i) all.push_back(CompiledChoice{&drafts[i], &out[i]});
        linkChains(all);
    }
    return out.empty() ? OrderedJson(nullptr) : out;
}

OrderedJson compileLeveledChoices(const OrderedJson& drafts, const std::string& id, const ChoiceOwner& owner, const dnd5e::Vocabulary& vocabulary) {
    std::set<long long> levels;
    if (drafts.is_array()) {
        for (const auto& d : drafts) {
            if (d.contains("level") && d["level"].is_number()) levels.insert(static_cast<long long>(d["level"].get<double>()));
        }
    }
    OrderedJson groups = OrderedJson::array();
    std::vector<const OrderedJson*> draftOrder;   // the drafts in the order their definitions come out
    for (const long long level : levels) {
        OrderedJson atLevel = OrderedJson::array();
        for (const auto& d : drafts) {
            if (d.contains("level") && d["level"].is_number() && static_cast<long long>(d["level"].get<double>()) == level) {
                atLevel.push_back(d);
                draftOrder.push_back(&d);
            }
        }
        const OrderedJson choices = compileChoiceDefinitions(atLevel, id + "_l" + std::to_string(level) + "_", owner, vocabulary);
        if (!choices.is_null()) groups.push_back(OrderedJson{{"level", level}, {"choices", choices}});
    }
    // a choice may wait on one gained at another level, so the links are made across the groups
    std::vector<CompiledChoice> all;
    size_t next = 0;
    for (auto& group : groups) {
        for (auto& definition : group["choices"]) all.push_back(CompiledChoice{draftOrder[next++], &definition});
    }
    linkChains(all);
    return groups.empty() ? OrderedJson(nullptr) : groups;
}

// ── validation ─────────────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {

bool nonEmptyString(const OrderedJson& o, const char* key) {
    auto it = o.find(key);
    return it != o.end() && it->is_string() && !it->get<std::string>().empty();
}

void validateFeature(const OrderedJson& f, const std::string& path, ValidationResult& r) {
    if (!f.is_object()) {
        r.errors.push_back(path + ": not an object");
        return;
    }
    if (!nonEmptyString(f, "id")) r.errors.push_back(path + ".id: required string");
    if (!nonEmptyString(f, "name")) r.errors.push_back(path + ".name: required string");
    const bool sourceOk = f.contains("source") && (f["source"].is_object() || f["source"].is_array());
    if (!sourceOk) r.errors.push_back(path + ".source: required");
    static const std::set<std::string> kinds = {"race", "class", "subclass", "background", "feat", "item", "spell", "condition", "campaign", "manual"};
    {
        const std::string kind = f.contains("source") && f["source"].is_object() && f["source"].contains("kind") && f["source"]["kind"].is_string()
                                     ? f["source"]["kind"].get<std::string>()
                                     : std::string("undefined");
        if (sourceOk && !kinds.count(kind)) r.warnings.push_back(path + ".source.kind: \"" + kind + "\" is not a known kind");
    }
    const bool effectsOk = f.contains("effects") && f["effects"].is_array();
    if (!effectsOk) r.errors.push_back(path + ".effects: must be an array");
    if (!(f.contains("actions") && f["actions"].is_array())) r.warnings.push_back(path + ".actions: missing (using [])");
    if (!(f.contains("choices") && f["choices"].is_array())) r.warnings.push_back(path + ".choices: missing (using [])");
    if (effectsOk) {
        static const std::set<std::string> types = {
            "stat_modifier",   "grant_proficiency",          "grant_resistance",   "grant_immunity", "apply_condition", "grant_resource", "override_rule",
            "base_ac_formula", "suppress_condition_effects", "condition_immunity", "grant_spell",    "grant_sense",     "grant_movement", "ability_substitute"};
        size_t i = 0;
        for (const auto& e : f["effects"]) {
            const std::string type = e.is_object() && e.contains("type") && e["type"].is_string() ? e["type"].get<std::string>() : std::string("undefined");
            if (!types.count(type)) r.warnings.push_back(path + ".effects[" + std::to_string(i) + "].type: \"" + type + "\" is not a known effect type");
            ++i;
        }
    }
}

ValidationResult finish(ValidationResult r) {
    r.valid = r.errors.empty();
    return r;
}

}   // namespace

ValidationResult validateFeat(const OrderedJson& feat) {
    ValidationResult r;
    if (!feat.is_object()) {
        r.errors.push_back("Root: not an object");
        return finish(r);
    }
    if (!nonEmptyString(feat, "id")) r.errors.push_back("id: required string");
    if (!nonEmptyString(feat, "name")) r.errors.push_back("name: required string");
    if (!nonEmptyString(feat, "description")) r.errors.push_back("description: required string");
    if (!feat.contains("feature") || !feat["feature"].is_object()) r.errors.push_back("feature: required object");
    else validateFeature(feat["feature"], "feature", r);

    if (feat.contains("abilityChoice") && feat["abilityChoice"].is_object()) {
        const OrderedJson& a = feat["abilityChoice"];
        if (!(a.contains("options") && a["options"].is_array() && !a["options"].empty()))
            r.errors.push_back("abilityChoice.options: must be a non-empty array");
        if (!(a.contains("amount") && a["amount"].is_number() && a["amount"].get<double>() > 0))
            r.errors.push_back("abilityChoice.amount: must be a positive number");
    }
    if (feat.contains("skillChoice") && feat["skillChoice"].is_object()) {
        const OrderedJson& s = feat["skillChoice"];
        if (!(s.contains("picks") && s["picks"].is_array() && !s["picks"].empty())) {
            r.errors.push_back("skillChoice.picks: must be a non-empty array");
        } else {
            size_t i = 0;
            for (const auto& p : s["picks"]) {
                const std::string at = "skillChoice.picks[" + std::to_string(i++) + "]";
                if (!nonEmptyString(p, "id") || !nonEmptyString(p, "label")) r.errors.push_back(at + ": id and label are required");
                const std::string mode = S(p, "mode"), from = S(p, "from");
                if (mode != "proficiency" && mode != "expertise") r.errors.push_back(at + ".mode: must be \"proficiency\" or \"expertise\"");
                if (from != "any" && from != "proficient") r.errors.push_back(at + ".from: must be \"any\" or \"proficient\"");
            }
        }
    }
    return finish(r);
}

ValidationResult validateSpell(const OrderedJson& spell) {
    ValidationResult r;
    if (!spell.is_object()) {
        r.errors.push_back("Root: not an object");
        return finish(r);
    }
    for (const char* key : {"id", "name", "school", "castingTime", "range", "duration", "description"}) {
        if (!nonEmptyString(spell, key)) r.errors.push_back(std::string(key) + ": required string");
    }
    const bool levelNumber = spell.contains("level") && spell["level"].is_number();
    const double level = levelNumber ? spell["level"].get<double>() : 0;
    if (!levelNumber || level < 0 || level != std::floor(level)) {
        r.errors.push_back("level: must be a whole number, 0 or higher");
    } else if (level > 9) {
        r.warnings.push_back("level: beyond 9 has no spell-slot tier to consume from (will display correctly, but can't be tracked as \"slots remaining\")");
    }
    if (!(spell.contains("ritual") && spell["ritual"].is_boolean())) r.warnings.push_back("ritual: missing (defaulting false)");
    if (!(spell.contains("concentration") && spell["concentration"].is_boolean())) r.warnings.push_back("concentration: missing (defaulting false)");
    if (!(spell.contains("components") && spell["components"].is_array())) r.warnings.push_back("components: missing (defaulting [])");
    return finish(r);
}

namespace {

bool isHitDie(const OrderedJson& die) {
    if (!die.is_number()) return false;
    const double d = die.get<double>();
    return d == 4 || d == 6 || d == 8 || d == 10 || d == 12;
}

// what is wrong with one grant of a level; empty when nothing is. Only a feature and a count of uses are described in the grant itself, the rest
// may name what they give by its id.
std::string grantProblem(const OrderedJson& grant) {
    const std::string kind = textMember(grant, "kind");
    if (kind.empty() || memberOrNull(grant, "value").is_null()) return "must have a kind and a value";
    if (kind != "feature" && kind != "resource") return {};
    const OrderedJson& value = grant["value"];
    if (!value.is_object()) return "must describe the " + kind;
    if (kind == "resource")
        return memberOrNull(value, "maximum").is_number() ? std::string() : "must say how many uses \"" + textMember(value, "name") + "\" has";
    ValidationResult feature;
    validateFeature(value, "feature", feature);
    return feature.errors.empty() ? std::string() : "has a feature that is not complete: " + feature.errors.front().substr(std::string("feature.").size());
}

// What is wrong with the levels of a class or subclass, one by one (the phone app's levelErrors). What may be left out: the hit die (none or 0:
// the class's is used) and an empty list.
void levelErrors(const OrderedJson& entries, const std::string& path, bool wholeClass, std::vector<std::string>& errors) {
    if (!entries.is_array()) {
        errors.push_back(path + ": must be a list of levels");
        return;
    }
    const size_t before = errors.size();
    std::set<int> seen;
    for (size_t i = 0; i < entries.size(); ++i) {
        const OrderedJson& entry = entries[i];
        const std::string at = path + "[" + std::to_string(i) + "]";
        if (!entry.is_object()) {
            errors.push_back(at + ": must be a level");
            continue;
        }
        const OrderedJson& number = memberOrNull(entry, "level");
        const int level = number.is_number() && number.get<double>() == std::floor(number.get<double>()) ? number.get<int>() : 0;
        if (level < 1 || level > 20) {
            errors.push_back(at + ": the level must be a whole number from 1 to 20");
            continue;
        }
        const std::string of = "level " + std::to_string(level) + ": ";
        if (!seen.insert(level).second) errors.push_back(of + "is there twice");
        if (truthyMember(entry, "hpDie") && !isHitDie(entry["hpDie"])) errors.push_back(of + "the hit die must be 4, 6, 8, 10, or 12");
        const auto list = [&](const char* name, const std::function<std::string(const OrderedJson&)>& problem) {
            const OrderedJson& items = memberOrNull(entry, name);
            if (items.is_null()) return;
            if (!items.is_array()) {
                errors.push_back(of + name + " must be a list");
                return;
            }
            for (size_t n = 0; n < items.size(); ++n)
                if (const std::string wrong = problem(items[n]); !wrong.empty()) errors.push_back(of + name + "[" + std::to_string(n) + "] " + wrong);
        };
        list("grants", grantProblem);
        list("choices", [](const OrderedJson& c) {
            const bool whole = memberOrNull(c, "id").is_string() && memberOrNull(c, "kind").is_string() && memberOrNull(c, "count").is_number();
            return whole ? std::string() : std::string("must have an id, a kind and a count");
        });
    }
    if (wholeClass && errors.size() == before && !seen.count(1)) errors.push_back(path + ": has no level 1");
}

}   // namespace

ValidationResult validateClass(const OrderedJson& cls) {
    ValidationResult r;
    if (!cls.is_object()) {
        r.errors.push_back("Root: not an object");
        return finish(r);
    }
    if (!nonEmptyString(cls, "id")) r.errors.push_back("id: required string");
    if (!nonEmptyString(cls, "name")) r.errors.push_back("name: required string");
    if (!isHitDie(memberOrNull(cls, "hitDie"))) r.errors.push_back("hitDie: must be 4, 6, 8, 10, or 12");
    if (!(cls.contains("features") && cls["features"].is_array())) r.errors.push_back("features: must be an array");
    if (const OrderedJson& raw = memberOrNull(cls, "rawProgression"); !raw.is_null())
        levelErrors(memberOrNull(raw, "entries"), "rawProgression.entries", true, r.errors);
    return finish(r);
}

ValidationResult validateRace(const OrderedJson& race) {
    ValidationResult r;
    if (!race.is_object()) {
        r.errors.push_back("Root: not an object");
        return finish(r);
    }
    if (!nonEmptyString(race, "id")) r.errors.push_back("id: required string");
    if (!nonEmptyString(race, "name")) r.errors.push_back("name: required string");
    if (!(race.contains("features") && race["features"].is_array())) {
        r.errors.push_back("features: must be an array");
    } else {
        size_t i = 0;
        for (const auto& f : race["features"]) validateFeature(f, "features[" + std::to_string(i++) + "]", r);
    }
    return finish(r);
}

ValidationResult validateSubclass(const OrderedJson& sub) {
    ValidationResult r;
    if (!sub.is_object()) {
        r.errors.push_back("Root: not an object");
        return finish(r);
    }
    if (!nonEmptyString(sub, "id")) r.errors.push_back("id: required string");
    if (!nonEmptyString(sub, "name")) r.errors.push_back("name: required string");
    if (!nonEmptyString(sub, "classId")) r.errors.push_back("classId: required string");
    const OrderedJson& levels = memberOrNull(sub, "entries");
    levelErrors(levels, "entries", false, r.errors);
    if (levels.is_array()) {
        size_t i = 0;
        for (const auto& e : levels) {
            const std::string at = "entries[" + std::to_string(i++) + "]";
            if (!(e.is_object() && e.contains("grants") && e["grants"].is_array())) r.warnings.push_back(at + ".grants: missing (using [])");
            if (!(e.is_object() && e.contains("choices") && e["choices"].is_array())) r.warnings.push_back(at + ".choices: missing (using [])");
        }
    }
    return finish(r);
}

ValidationResult validateItem(const OrderedJson& item) {
    ValidationResult r;
    if (!item.is_object()) {
        r.errors.push_back("Root: not an object");
        return finish(r);
    }
    if (!nonEmptyString(item, "id")) r.errors.push_back("id: required string");
    if (!nonEmptyString(item, "name")) r.errors.push_back("name: required string");
    if (!(item.contains("features") && item["features"].is_array())) {
        r.errors.push_back("features: must be an array");
    } else {
        size_t i = 0;
        for (const auto& f : item["features"]) validateFeature(f, "features[" + std::to_string(i++) + "]", r);
    }
    if (!(item.contains("weight") && item["weight"].is_number())) r.warnings.push_back("weight: missing (using 0)");
    if (!(item.contains("cost") && item["cost"].is_string())) r.warnings.push_back("cost: missing (using \"\")");
    if (!(item.contains("properties") && item["properties"].is_array())) r.warnings.push_back("properties: missing (using [])");
    return finish(r);
}

ValidationResult validateMonster(const OrderedJson& m) {
    ValidationResult r;
    if (!m.is_object()) {
        r.valid = false;
        r.errors.push_back("Root: not an object");
        return r;
    }
    auto nonEmptyString = [&](const char* key) {
        const auto it = m.find(key);
        return it != m.end() && it->is_string() && !it->get<std::string>().empty();
    };
    if (!nonEmptyString("id")) r.errors.push_back("id: required string");
    if (!nonEmptyString("name")) r.errors.push_back("name: required string");
    const auto cr = m.find("cr");
    if (cr == m.end() || !cr->is_number() || cr->get<double>() < 0) r.errors.push_back("cr: must be a number, 0 or higher");
    if (!nonEmptyString("size")) r.errors.push_back("size: required string");
    if (!nonEmptyString("type")) r.errors.push_back("type: required string");
    if (!nonEmptyString("alignment")) r.errors.push_back("alignment: required string");

    const auto stats = m.find("stats");
    if (stats == m.end() || !stats->is_object()) {
        r.errors.push_back("stats: required object");
    } else {
        for (const char* a : {"str", "dex", "con", "int", "wis", "cha"}) {
            const auto v = stats->find(a);
            if (v == stats->end() || !v->is_number()) {
                r.errors.push_back(std::string("stats.") + a + ": required number");
            } else {
                const double n = v->get<double>();
                if (n < 1 || n > 30) {
                    const std::string shown = n == std::floor(n) ? std::to_string(static_cast<long long>(n)) : std::to_string(n);
                    r.warnings.push_back(std::string("stats.") + a + ": " + shown + " is outside the usual 1-30 range");
                }
            }
        }
    }

    const auto hp = m.find("hp");
    const bool hpObject = hp != m.end() && hp->is_object();
    const std::string dice = hpObject && hp->contains("dice") && (*hp)["dice"].is_string() ? (*hp)["dice"].get<std::string>() : std::string();
    if (!hpObject || !hp->contains("dice") || !(*hp)["dice"].is_string() || trim(dice).empty()) {
        r.errors.push_back("hp.dice: required string");
    } else {
        const std::string d = trim(dice);
        size_t i = 0;
        auto digits = [&] {
            size_t n = 0;
            while (i < d.size() && std::isdigit(static_cast<unsigned char>(d[i]))) {
                ++i;
                ++n;
            }
            return n;
        };
        bool ok = digits() > 0 && i < d.size() && d[i] == 'd';
        if (ok) {
            ++i;
            ok = digits() > 0;
        }
        if (ok && i < d.size() && (d[i] == '+' || d[i] == '-')) {
            ++i;
            ok = digits() > 0;
        }
        ok = ok && i == d.size();
        if (!ok) r.warnings.push_back("hp.dice: \"" + dice + "\" doesn't look like a dice expression (e.g. \"2d6+2\")");
    }
    const auto average = hpObject ? hp->find("average") : m.end();
    if (!hpObject || average == hp->end() || !average->is_number() || average->get<double>() <= 0) r.errors.push_back("hp.average: must be a positive number");

    const auto ac = m.find("ac");
    const bool acObject = ac != m.end() && ac->is_object();
    const auto acValue = acObject ? ac->find("value") : m.end();
    if (!acObject || acValue == ac->end() || !acValue->is_number() || acValue->get<double>() <= 0) r.errors.push_back("ac.value: must be a positive number");

    const auto speed = m.find("speed");
    if (speed == m.end() || !speed->is_number() || speed->get<double>() < 0) r.errors.push_back("speed: must be a number, 0 or higher");
    const auto features = m.find("features");
    if (features == m.end() || !features->is_array()) r.warnings.push_back("features: missing (using [])");
    r.valid = r.errors.empty();
    return r;
}

// ── infusions and options for a class's lists ──────────────────────────────────────────────────────────────────────────────

namespace {

const OrderedJson& traitOf(const OrderedJson& draft) { return objectOrEmpty(draft, "trait"); }

// a record of either kind: the draft's words, its one effect as a feature named after it, and the draft's effect to reopen it with
OrderedJson compileOwnOption(const OrderedJson& draft, const std::string& id, const std::string& featureId, const char* sourceKind) {
    OrderedJson trait = traitOf(draft);
    trait["name"] = trim(S(draft, "name"));
    trait["description"] = S(draft, "description");
    TraitBuildContext ctx;
    OrderedJson feature = buildTraitFeature(trait, TraitBuildOptions{featureId, sourceKind, featureId, std::nullopt}, ctx).feature;
    feature["id"] = featureId;
    OrderedJson out = {{"id", id}, {"name", trim(S(draft, "name"))}, {"description", trim(S(draft, "description"))}};
    out["minLevel"] = std::max<long long>(1, jsParseInt(S(draft, "minLevel")).value_or(1));
    out["feature"] = std::move(feature);
    out["homebrewDraft"] = OrderedJson{{"trait", traitOf(draft)}};
    return out;
}

}   // namespace

OrderedJson compileInfusionFields(const OrderedJson& draft, const std::string& id) {
    OrderedJson out = compileOwnOption(draft, id, "infusion_" + id, "item");
    out["itemType"] = trim(S(draft, "itemType"));
    // one that is only words is played by the table
    const std::string kind = S(traitOf(draft), "effectKind");
    if ((kind.empty() || kind == "none") && !hasAdvancedFields(traitOf(draft)) && flagOf(out["feature"], "passive")) out["feature"] = nullptr;
    return out;
}

OrderedJson compileOptionFields(const OrderedJson& draft, const std::string& id) {
    OrderedJson out = compileOwnOption(draft, id, "option_" + id, "manual");
    out["lists"] = arrayOrEmpty(draft, "lists");
    return out;
}

ValidationResult validateOwnOption(const std::string& type, const OrderedJson& draft) {
    ValidationResult r;
    const std::string name = trim(S(draft, "name"));
    const bool infusion = type == kInfusionRecord;
    if (name.empty()) r.errors.push_back("Give it a name.");
    else poolOptionErrors(r.errors, name, traitOf(draft), S(draft, "minLevel"), infusion ? "an infusion" : "an option");
    if (!infusion && arrayOrEmpty(draft, "lists").empty()) r.errors.push_back("Pick the list it belongs to.");
    r.valid = r.errors.empty();
    return r;
}

ValidationResult validateSpellList(const OrderedJson& list) {
    ValidationResult r;
    if (!list.is_object()) {
        r.valid = false;
        r.errors.push_back("Root: not an object");
        return r;
    }
    auto isNonEmptyString = [&](const char* key) {
        const auto it = list.find(key);
        return it != list.end() && it->is_string() && !it->get<std::string>().empty();
    };
    if (!isNonEmptyString("id")) r.errors.push_back("id: required string");
    if (!isNonEmptyString("name")) r.errors.push_back("name: required string");
    const auto ids = list.find("spellIds");
    if (ids == list.end() || !ids->is_array()) {
        r.errors.push_back("spellIds: must be an array");
    } else if (ids->empty()) {
        r.warnings.push_back("This list has no spells yet");
    } else {
        bool allStrings = true;
        for (const auto& e : *ids) allStrings = allStrings && e.is_string();
        if (!allStrings) r.errors.push_back("spellIds: every entry must be a string id");
    }
    const auto classId = list.find("classId");
    if (classId != list.end() && !classId->is_string()) r.errors.push_back("classId: must be a string if present");
    r.valid = r.errors.empty();
    return r;
}

ValidationResult validateContent(const std::string& type, const OrderedJson& record) {
    if (type == "race" || type == "subrace" || type == "background" || type == "condition") return validateRace(record);
    if (type == "class") return validateClass(record);
    if (type == "subclass") return validateSubclass(record);
    if (type == "spell") return validateSpell(record);
    if (type == "feat") return validateFeat(record);
    if (type == "item") return validateItem(record);
    if (type == "monster") return validateMonster(record);
    if (type == "spellList") return validateSpellList(record);
    ValidationResult r;
    if (type == "feature") {
        validateFeature(record, "feature", r);
        r.valid = r.errors.empty();
        return r;
    }
    r.errors.push_back("Unknown type: " + type);
    r.valid = false;
    return r;
}

}   // namespace grimoire
