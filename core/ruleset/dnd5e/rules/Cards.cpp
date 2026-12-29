#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/Companion.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/FormulaScope.h"
#include "core/ruleset/dnd5e/rules/RecordOverlay.h"
#include "core/ruleset/dnd5e/rules/Summons.h"
#include "core/ruleset/dnd5e/rules/Transformation.h"
#include "core/ruleset/dnd5e/rules/Hitpoints.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/rules/WildShape.h"
#include "core/ruleset/dnd5e/rules/WeaponMastery.h"
#include "core/ruleset/dnd5e/ConditionLayout.h"
#include "core/ruleset/dnd5e/Restrictions.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

#include <algorithm>
#include <cmath>
#include <regex>
#include <map>
#include <set>

namespace grimoire {

namespace {

// ── small JSON helpers ───────────────────────────────────────────────────────────────────────────────────────────────────

bool hasStr(const OrderedJson& o, const char* key) {
    const OrderedJson* m = anyMember(o, key);
    return m && m->is_string();
}
bool contains(const std::string& hay, const char* needle) { return hay.find(needle) != std::string::npos; }
std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}
std::string capitalize(std::string s) {
    if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}
bool listHas(const OrderedJson& list, const std::string& value) {
    if (!list.is_array()) return false;
    for (const auto& x : list) {
        if (x.is_string() && x.get<std::string>() == value) return true;
    }
    return false;
}

int currentLevel(const OrderedJson& entity) { return static_cast<int>(numberMember(objectOrEmpty(entity, "identity"), "level", 1)); }

// ── classes ─────────────────────────────────────────────────────────────────────────────────────────────────────────────

struct ClassLevel {
    std::string classId;
    std::string subclassId;
};

std::vector<ClassLevel> classLevels(const OrderedJson& entity) {
    std::vector<ClassLevel> out;
    const OrderedJson& identity = objectOrEmpty(entity, "identity");
    const OrderedJson& classes = arrayOrEmpty(identity, "classes");
    if (!classes.empty()) {
        for (const auto& c : classes) out.push_back({textMember(c, "classId"), textMember(c, "subclassId")});
        return out;
    }
    if (textMember(identity, "classId").empty()) return out;
    out.push_back({textMember(identity, "classId"), textMember(identity, "subclassId")});
    return out;
}

std::string classPolicy(const std::string& classId, const ItemCatalog* catalog) {
    if (classId.empty()) return "always_available";
    const OrderedJson* c = catalog ? catalog->findClass(classId) : nullptr;
    if (c && hasStr(*c, "spellPreparationPolicy")) return textMember(*c, "spellPreparationPolicy");
    return "known";
}
std::string classAbility(const std::string& classId, const ItemCatalog* catalog) {
    if (classId.empty()) return {};
    const OrderedJson* c = catalog ? catalog->findClass(classId) : nullptr;
    return c ? textMember(*c, "spellcastingAbility") : std::string();
}
std::string classRitualPolicy(const std::string& classId, const ItemCatalog* catalog) {
    if (classId.empty()) return "none";
    const OrderedJson* c = catalog ? catalog->findClass(classId) : nullptr;
    if (c && hasStr(*c, "ritualCastingPolicy")) return textMember(*c, "ritualCastingPolicy");
    return "none";
}
bool ritualLegalForPolicy(const std::string& policy, bool isPrepared) {
    if (policy == "spellbook") return true;
    if (policy == "known") return true;
    if (policy == "prepared") return isPrepared;
    return false;
}
std::string spellcastingAbilityOf(const OrderedJson& entity) {
    const OrderedJson& sc = objectOrEmpty(entity, "spellcasting");
    return hasStr(sc, "ability") ? textMember(sc, "ability") : std::string("int");
}

std::string makeContextKey(const std::string& sourceKind, const std::string& sourceId, const std::string& classId, const std::string& entitlementKind,
                           const std::string& choiceId) {
    return sourceKind + ":" + sourceId + ":" + classId + ":" + entitlementKind + ":" + choiceId;
}

struct ClassContext {
    std::string policy, ability;
    bool legal, ritualEligible, ritualLegal;
};

ClassContext contextForClass(const std::string& classId, bool isPrepared, bool isCantrip, const OrderedJson& entity, const ItemCatalog* catalog) {
    ClassContext c;
    c.policy = isCantrip ? "always_available" : classPolicy(classId, catalog);
    const std::string ability = classAbility(classId, catalog);
    c.ability = !ability.empty() ? ability : spellcastingAbilityOf(entity);
    c.legal = c.policy == "known" || c.policy == "always_available" || isPrepared;
    const std::string ritual = classRitualPolicy(classId, catalog);
    c.ritualEligible = ritual != "none";
    c.ritualLegal = ritualLegalForPolicy(ritual, isPrepared);
    return c;
}

std::string grantedSpellAbility(const OrderedJson& entity, const OrderedJson& effect) {
    const std::string from = textMember(effect, "spellcastingAbilityFrom");
    if (!from.empty()) {
        for (const char* ab : {"int", "wis", "cha"}) {
            const std::string wanted = from + "_" + ab;
            for (const auto& f : arrayOrEmpty(entity, "features")) {
                const OrderedJson* active = anyMember(f, "isActive");
                const bool notOff = !(active && active->is_boolean() && !active->get<bool>());
                if (textMember(f, "id") == wanted && notOff) return ab;
            }
        }
    }
    return textMember(effect, "spellcastingAbility");
}

} // namespace

// ── casting contexts ───────────────────────────────────────────────────────────────────────────────────────────────────────

OrderedJson CastingContext::toJson() const {
    OrderedJson o = OrderedJson::object();
    o["contextKey"] = contextKey;
    o["sourceKind"] = sourceKind;
    if (!sourceId.empty()) o["sourceId"] = sourceId;
    if (!classId.empty()) o["classId"] = classId;
    o["preparationPolicy"] = preparationPolicy;
    o["castingAbility"] = castingAbility;
    o["legal"] = legal;
    if (hasRitualFlags) {
        o["ritualEligible"] = ritualEligible;
        o["ritualLegal"] = ritualLegal;
    }
    if (unresolvedLegacy) o["unresolvedLegacy"] = true;
    if (fromGrantEffect) o["explicitAbility"] = explicitAbility;
    return o;
}

std::vector<CastingContext> resolveSpellCastingContexts(const OrderedJson& entity, const std::string& spellId, const ItemCatalog* catalog) {
    const OrderedJson& spellcasting = objectOrEmpty(entity, "spellcasting");
    const bool isPrepared = listHas(arrayOrEmpty(spellcasting, "prepared"), spellId);
    const int level = currentLevel(entity);
    std::vector<CastingContext> contexts;

    // 1. a grant_spell effect on an active feature names its own ability
    for (const auto& f : arrayOrEmpty(entity, "features")) {
        if (!truthyMember(f, "isActive")) continue;
        const OrderedJson* lvl = anyMember(f, "level");
        if (textMember(objectOrEmpty(f, "source"), "kind") == "race" && lvl && lvl->is_number() && lvl->get<double>() > level) continue;
        const OrderedJson& effects = arrayOrEmpty(f, "effects");
        for (size_t i = 0; i < effects.size(); ++i) {
            const OrderedJson& eff = effects[i];
            if (textMember(eff, "type") != "grant_spell") continue;
            if (truthyMember(eff, "minLevel") && sourceLevel(entity, textMember(objectOrEmpty(f, "source"), "kind"),
                                                             textMember(objectOrEmpty(f, "source"), "refId")) < numberMember(eff, "minLevel"))
                continue;
            if (!listHas(arrayOrEmpty(eff, "cantripIds"), spellId) && !listHas(arrayOrEmpty(eff, "spellIds"), spellId)) continue;
            const std::string granted = grantedSpellAbility(entity, eff);
            const std::string ability = !granted.empty() ? granted : spellcastingAbilityOf(entity);
            CastingContext c;
            c.contextKey = "feature:" + textMember(f, "id") + ":" + std::to_string(i) + ":" + spellId + ":" + ability;
            c.sourceKind = "feature";
            c.sourceId = textMember(f, "id");
            c.preparationPolicy = "always_available";
            c.castingAbility = ability;
            c.legal = true;
            c.explicitAbility = !granted.empty();
            c.fromGrantEffect = true;
            contexts.push_back(c);
        }
    }

    // 2. entitlement-tracked sources
    for (const auto& s : arrayOrEmpty(entity, "entitlements")) {
        const std::string kind = textMember(s, "kind");
        if (!(kind == "spell_access" || kind == "cantrip_access") || textMember(s, "key") != spellId) continue;
        if (truthyMember(s, "minLevel") && sourceLevel(entity, textMember(s, "sourceKind"), textMember(s, "sourceId")) < numberMember(s, "minLevel")) continue;
        const bool isCantrip = kind == "cantrip_access";
        const std::string sourceKind = textMember(s, "sourceKind"), sourceId = textMember(s, "sourceId"), choiceId = textMember(s, "choiceId");

        const OrderedJson& ambiguous = arrayOrEmpty(s, "ambiguousClassIds");
        if (sourceKind == "manual" && !ambiguous.empty()) {
            for (const auto& candidate : ambiguous) {
                const std::string classId = candidate.is_string() ? candidate.get<std::string>() : std::string();
                const ClassContext cc = contextForClass(classId, isPrepared, isCantrip, entity, catalog);
                CastingContext c;
                c.contextKey = makeContextKey("manual", sourceId, classId, kind, choiceId);
                c.sourceKind = "manual";
                c.sourceId = sourceId;
                c.classId = classId;
                c.preparationPolicy = cc.policy;
                c.castingAbility = cc.ability;
                c.legal = cc.legal;
                c.hasRitualFlags = true;
                c.ritualEligible = cc.ritualEligible;
                c.ritualLegal = cc.ritualLegal;
                c.unresolvedLegacy = true;
                contexts.push_back(c);
            }
            continue;
        }

        std::string classId, policy, ability;
        bool ritualEligible = false, ritualLegal = false;
        if (sourceKind == "class") {
            classId = sourceId;
            const ClassContext cc = contextForClass(classId, isPrepared, isCantrip, entity, catalog);
            policy = cc.policy;
            ability = cc.ability;
            ritualEligible = cc.ritualEligible;
            ritualLegal = cc.ritualLegal;
        } else if (sourceKind == "subclass") {
            if (!sourceId.empty()) {
                for (const auto& cl : classLevels(entity)) {
                    if (cl.subclassId == sourceId) {
                        classId = cl.classId;
                        break;
                    }
                }
            }
            policy = "always_available";
            const std::string classAb = classAbility(classId, catalog);
            ability = !classAb.empty() ? classAb : spellcastingAbilityOf(entity);
            ritualEligible = classRitualPolicy(classId, catalog) != "none";
            ritualLegal = ritualEligible;
        } else {
            policy = "always_available";
            ability = spellcastingAbilityOf(entity);
        }
        CastingContext c;
        c.contextKey = makeContextKey(sourceKind, sourceId, classId, kind, choiceId);
        c.sourceKind = sourceKind;
        c.sourceId = sourceId;
        c.classId = classId;
        c.preparationPolicy = policy;
        c.castingAbility = ability;
        c.legal = policy == "known" || policy == "always_available" || isPrepared;
        c.hasRitualFlags = true;
        c.ritualEligible = ritualEligible;
        c.ritualLegal = ritualLegal;
        contexts.push_back(c);
    }

    // a spell with no tracked source at all fails open
    if (contexts.empty()) {
        CastingContext c;
        c.contextKey = makeContextKey("manual", "", "", "", "");
        c.sourceKind = "manual";
        c.preparationPolicy = "always_available";
        c.castingAbility = spellcastingAbilityOf(entity);
        c.legal = true;
        contexts.push_back(c);
    }
    return contexts;
}

std::vector<CastingContext> collapseDistinctCastingContexts(const std::vector<CastingContext>& contexts) {
    std::vector<std::string> seen;
    std::vector<CastingContext> out;
    for (const auto& c : contexts) {
        const std::string key = c.castingAbility + "|" + c.preparationPolicy + "|" + (c.legal ? "true" : "false");
        if (std::find(seen.begin(), seen.end(), key) != seen.end()) continue;
        seen.push_back(key);
        out.push_back(c);
    }
    return out;
}

CastingContext selectSpellCastingContext(const OrderedJson& entity, const std::string& spellId, const ItemCatalog* catalog) {
    const auto contexts = resolveSpellCastingContexts(entity, spellId, catalog);
    std::vector<CastingContext> pool;
    for (const auto& c : contexts) {
        if (c.legal) pool.push_back(c);
    }
    if (pool.empty()) pool = contexts;

    std::vector<std::string> classOrder;
    for (const auto& cl : classLevels(entity)) classOrder.push_back(cl.classId);
    static const std::vector<std::string> priority = {"class", "subclass",   "race",  "subrace", "feat",      "feature",
                                                      "item",  "background", "spell", "manual",  "condition", "campaign"};
    auto rank = [&](const CastingContext& c) {
        if (c.explicitAbility) return -1;
        if (!c.classId.empty()) {
            auto it = std::find(classOrder.begin(), classOrder.end(), c.classId);
            if (it != classOrder.end()) return static_cast<int>(it - classOrder.begin());
        }
        auto p = std::find(priority.begin(), priority.end(), c.sourceKind);
        return 1000 + (p == priority.end() ? -1 : static_cast<int>(p - priority.begin()));
    };
    std::stable_sort(pool.begin(), pool.end(), [&](const CastingContext& a, const CastingContext& b) { return rank(a) < rank(b); });
    return pool.front();
}

bool isSpellPreparationLegal(const OrderedJson& entity, const std::string& spellId, const ItemCatalog* catalog) {
    for (const auto& c : resolveSpellCastingContexts(entity, spellId, catalog)) {
        if (c.legal) return true;
    }
    return false;
}

// ── availability ─────────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {

bool isIncapacitated(const OrderedJson& entity) {
    const OrderedJson& hp = objectOrEmpty(objectOrEmpty(entity, "resources"), "hp");
    if (numberMember(hp, "maximum") > 0 && numberMember(hp, "current") == 0) return true;
    for (const auto& c : arrayOrEmpty(entity, "conditions")) {
        const std::string id = textMember(c, "id");
        if (dnd5e::conditionIncapacitates(id)) return true;   // which ones, the editions declare (rule A-18)
    }
    return false;
}

std::string incapacitationReason(const OrderedJson& entity) {
    const OrderedJson& hp = objectOrEmpty(objectOrEmpty(entity, "resources"), "hp");
    if (numberMember(hp, "maximum") > 0 && numberMember(hp, "current") == 0) return "At 0 HP";
    for (const auto& c : arrayOrEmpty(entity, "conditions")) {   // the first condition the editions say incapacitates, by its name
        const std::string id = textMember(c, "id");
        if (!dnd5e::conditionIncapacitates(id)) continue;
        const std::string name = textMember(c, "name");
        return name.empty() ? capitalize(id) : name;
    }
    return "Incapacitated";
}

bool isDead(const OrderedJson& entity) { return numberMember(objectOrEmpty(objectOrEmpty(entity, "resources"), "deathSaves"), "failures") >= 3; }

bool featureSuspended(const OrderedJson& entity, const std::string& featureId) {
    const double turn = numberMember(entity, "turnCounter", 0);
    for (const auto& s : arrayOrEmpty(entity, "suspensions")) {
        if (textMember(s, "featureId") == featureId && numberMember(s, "until") > turn) return true;
    }
    return false;
}

struct Legal {
    bool legal = true;
    std::string reason;
    std::vector<mechanics::Restriction> restrictions;   // what stands that a person may overrule
    bool stopped = false;                                // something stands that no decision can set aside
};

// legal slot payments for a cost of at least `minTier` (spellPayment.ts legalSpellPaymentOptions)
std::vector<SlotOption> legalPayments(const OrderedJson& spellcasting, int minTier) {
    std::vector<SlotOption> out;
    for (int t = 1; t <= 9; ++t) {
        if (t < minTier) continue;
        const std::string tier = std::to_string(t);
        const OrderedJson& normal = objectOrEmpty(objectOrEmpty(spellcasting, "slots"), tier.c_str());
        if (anyMember(normal, "used") && numberMember(normal, "used") >= 0 && numberMember(normal, "used") < numberMember(normal, "total")) {
            out.push_back({SlotOption::Kind::Normal, tier});
        }
        const OrderedJson& pact = objectOrEmpty(objectOrEmpty(spellcasting, "pactSlots"), tier.c_str());
        if (anyMember(pact, "used") && numberMember(pact, "used") >= 0 && numberMember(pact, "used") < numberMember(pact, "total")) {
            out.push_back({SlotOption::Kind::Pact, tier});
        }
    }
    return out;
}

// The action economy: three fixed booleans used to be the whole vocabulary here, with no way for a homebrew
// feature or item to claim its own slot (Ainz's Staff acting on its own, a legendary-action-style ability, a
// third tier of spellcasting with its own once-per-turn limit -- none of these are "your action," "your bonus
// action," or "your reaction"). The 3 standard slots keep their own historical field names on turnState (phone-app
// parity: existing content's turnState shape is untouched), and any OTHER named slot is tracked in a new, additive
// turnState.custom map instead. "free" is what an author's "Other" action type compiles to (Homebrew.cpp) and
// stays deliberately untracked, same as before -- it is D&D's own "free action" concept, with no inherent limit.
// the action counts as spent only when the turn's own is used and nothing (Action Surge) gave another
bool slotUsed(const OrderedJson& turn, const std::string& slot) {
    if (slot == "action") return truthyMember(turn, "actionUsed") && !(numberMember(turn, "extraActions") > 0);
    if (slot == "bonus_action") return truthyMember(turn, "bonusActionUsed");
    if (slot == "reaction") return truthyMember(turn, "reactionUsed");
    const OrderedJson* custom = anyMember(turn, "custom");
    return custom && custom->is_object() && truthyMember(*custom, slot.c_str());
}
void markSlotUsed(OrderedJson& turn, const std::string& slot) {
    if (slot == "action") {
        // the turn's own action first, then one granted on top of it (Action Surge)
        if (truthyMember(turn, "actionUsed") && numberMember(turn, "extraActions") > 0)
            turn["extraActions"] = static_cast<int>(numberMember(turn, "extraActions")) - 1;
        else turn["actionUsed"] = true;
        return;
    }
    if (slot == "bonus_action") {
        turn["bonusActionUsed"] = true;
        return;
    }
    if (slot == "reaction") {
        turn["reactionUsed"] = true;
        return;
    }
    if (!turn.contains("custom") || !turn["custom"].is_object()) turn["custom"] = OrderedJson::object();
    turn["custom"][slot] = true;
}
bool isTrackedSlot(const std::string& actionType) { return !actionType.empty() && actionType != "free"; }
std::string slotLabel(const std::string& slot) {
    if (slot == "action") return "action";
    if (slot == "bonus_action") return "bonus action";
    if (slot == "reaction") return "reaction";
    return slot;
}

using mechanics::Restriction;

// What stands between a feature and its use. `overridable` is what a person may go ahead past, in the order met (the turn's action, then what the ability costs);
// `stop` is the first thing no decision could set aside (no spellcasting at all, a resource that does not exist).
struct Blocking {
    std::vector<Restriction> overridable;
    std::string stop;
};

// `activation` may be null (a feature with none)
Blocking economyAndResource(const OrderedJson& activation, const OrderedJson& entity, bool bypassEconomy) {
    Blocking out;
    const std::string actionType = textMember(activation, "actionType");
    const OrderedJson* turn = anyMember(entity, "turnState");
    const bool tracking = turn && turn->is_object();
    if (!bypassEconomy && tracking && isTrackedSlot(actionType)) {
        if (slotUsed(*turn, actionType)) {
            out.overridable.push_back({restriction::kActionEconomy, "Already used your " + slotLabel(actionType) + " this turn."});
        } else {
            const std::string also = textMember(activation, "alsoCosts");
            if (!also.empty() && also != actionType && isTrackedSlot(also) && slotUsed(*turn, also)) {
                out.overridable.push_back({restriction::kActionEconomy, "Needs your " + slotLabel(also) + " as well, and it is already used this turn."});
            }
        }
    }

    const OrderedJson& options = arrayOrEmpty(activation, "options");
    if (!options.empty()) {
        bool any = false;
        for (const auto& option : options) {
            OrderedJson trial = activation;
            trial.erase("options");
            const OrderedJson* optCost = anyMember(option, "resourceCost");
            if (optCost && !optCost->is_null()) trial["resourceCost"] = *optCost;
            const Blocking b = economyAndResource(trial, entity, true);   // the turn is counted once, above
            any = any || (b.overridable.empty() && b.stop.empty());
        }
        if (!any) out.overridable.push_back({restriction::kNoPayment, "No legal activation payment remaining."});
        return out;
    }

    const OrderedJson* cost = anyMember(activation, "resourceCost");
    if (!cost || !cost->is_object()) return out;
    if (textMember(*cost, "resourceId") == "spell_slots") {
        const OrderedJson* sc = anyMember(entity, "spellcasting");
        if (!sc || !sc->is_object()) {
            out.stop = "No spellcasting.";
            return out;
        }
        const int tier = anyMember(*cost, "spellSlotTier") ? static_cast<int>(numberMember(*cost, "spellSlotTier")) : 1;
        if (legalPayments(*sc, tier).empty())
            out.overridable.push_back({restriction::kNoSpellSlot, "No spell slots of level " + std::to_string(tier) + "+ remaining."});
        return out;
    }
    for (const auto& r : arrayOrEmpty(objectOrEmpty(entity, "resources"), "custom")) {
        if (textMember(r, "id") == textMember(*cost, "resourceId")) {
            if (numberMember(r, "current") < numberMember(*cost, "quantity")) {
                out.overridable.push_back({restriction::kNoResource, textMember(r, "name") + ": " +
                                                                         std::to_string(static_cast<int>(numberMember(r, "current"))) + "/" +
                                                                         std::to_string(static_cast<int>(numberMember(r, "maximum"))) + " remaining."});
            }
            return out;
        }
    }
    out.stop = "Resource \"" + textMember(*cost, "resourceId") + "\" not found.";
    return out;
}

// the first reason that keeps a feature from being used, as the phone app words it
Legal resourceAndEconomyLegal(const OrderedJson& activation, const OrderedJson& entity, bool bypassEconomy) {
    const Blocking b = economyAndResource(activation, entity, bypassEconomy);
    Legal out;
    out.legal = b.overridable.empty() && b.stop.empty();
    out.reason = !b.overridable.empty() ? b.overridable.front().reason : b.stop;
    out.restrictions = b.overridable;
    out.stopped = !b.stop.empty();
    return out;
}

struct Available {
    bool available = true;
    std::string reason;
    bool incapacitatedOverridable = false;
    std::vector<Restriction> restrictions;   // what stands that a person may overrule, every one of them
    bool stopped = false;   // something stands that no decision can set aside
};

Available isFeatureAvailable(const OrderedJson& activation, const OrderedJson& entity, bool bypassIncapacitated, bool bypassEconomy) {
    Available out;
    if (isDead(entity)) {
        out.available = false;
        out.reason = "Dead";
        out.stopped = true;
        return out;
    }
    const Blocking b = economyAndResource(activation, entity, bypassEconomy);
    out.restrictions = b.overridable;
    out.stopped = !b.stop.empty();
    const bool incapacitated = isIncapacitated(entity) && !bypassIncapacitated;
    if (incapacitated) out.restrictions.push_back({restriction::kIncapacitated, incapacitationReason(entity)});
    out.available = out.restrictions.empty() && !out.stopped;
    if (!b.overridable.empty()) out.reason = b.overridable.front().reason;
    else if (out.stopped) out.reason = b.stop;
    else if (incapacitated) out.reason = incapacitationReason(entity);
    out.incapacitatedOverridable = b.overridable.empty() && !out.stopped && incapacitated;
    return out;
}

// a card that cannot be used says what stands, when every one of them is something a person may go ahead past
void setBlockedBy(OrderedJson& card, const Available& a) {
    if (a.available || a.stopped || a.restrictions.empty()) return;
    OrderedJson list = OrderedJson::array();
    for (const auto& r : a.restrictions) list.push_back(OrderedJson{{"id", r.id}, {"reason", r.reason}});
    card["blockedBy"] = list;
}

// ── classification ──────────────────────────────────────────────────────────────────────────────────────────────────────

std::string classifySpell(const OrderedJson& spell) {
    const std::string name = lower(textMember(spell, "name"));
    const std::string desc = lower(textMember(spell, "description"));
    // a word in the spell's name, from the kind's declared list (Dnd5eFacts cardKindNames)
    auto named = [&](const char* kind) {
        for (const std::string& word : dnd5e::cardKindNames(kind)) {
            if (contains(name, word.c_str())) return true;
        }
        return false;
    };
    if (named("healing")) return "healing";
    for (const char* k : {"paralyz", "charm", "frighten", "banish", "sleep", "incapacitat", "restrain", "stun"}) {
        if (contains(desc, k)) return "control";
    }
    if (contains(desc, "damage") || named("damage")) return "damage";
    if (named("buff")) return "buff";
    if (contains(desc, "bonus") || contains(desc, "advantage")) return "buff";
    return "utility";
}

const OrderedJson* grantedSpell(const OrderedJson& feature, const OrderedJson& entity, const ItemCatalog* catalog) {
    if (!catalog) return nullptr;
    for (const auto& e : arrayOrEmpty(feature, "abilityEffects")) {
        if (textMember(e, "type") == "cast_spell") return catalog->findSpell(textMember(e, "spellId"), textMember(entity, "rulesetId"));
    }
    return nullptr;
}

std::string classifyFeature(const OrderedJson& feature, const OrderedJson& entity, const ItemCatalog* catalog) {
    if (const OrderedJson* spell = grantedSpell(feature, entity, catalog)) return classifySpell(*spell);
    const OrderedJson& tags = arrayOrEmpty(feature, "tags");
    if (anyMember(feature, "tags") && feature["tags"].is_array()) {
        for (const char* t : {"transformation", "damage", "healing", "control", "buff", "utility"}) {
            if (listHas(tags, t)) return t;
        }
    }
    const OrderedJson& fx = arrayOrEmpty(feature, "abilityEffects");
    auto has = [&](std::initializer_list<const char*> types) {
        for (const auto& e : fx) {
            for (const char* t : types) {
                if (textMember(e, "type") == t) return true;
            }
        }
        return false;
    };
    if (has({"transform"})) return "transformation";
    if (has({"damage"})) return "damage";
    if (has({"heal", "heal_from_damage_taken", "temp_hp"})) return "healing";
    if (has({"apply_condition"})) return "control";
    if (has({"set_flag"})) return "buff";
    for (const auto& e : arrayOrEmpty(feature, "effects")) {
        if (textMember(e, "type") == "stat_modifier" &&
            (textMember(e, "target") == "ac" || textMember(e, "target") == "initiative" || textMember(e, "target") == "speed"))
            return "buff";
    }
    if (textMember(objectOrEmpty(feature, "activation"), "actionType") == "passive") return "buff";
    return "utility";
}

std::string cardColor(const std::string& type) {
    if (type == "damage") return "red";
    if (type == "healing") return "green";
    if (type == "control" || type == "transformation") return "purple";
    if (type == "buff") return "blue";
    return "gray";
}

std::string actionTypeLabel(const std::string& t) {
    if (t == "action") return "Action";
    if (t == "bonus_action") return "Bonus Action";
    if (t == "reaction") return "Reaction";
    if (t == "free") return "Free Action";
    return "Passive";
}

std::string sourceKindLabel(const std::string& k) {
    static const std::map<std::string, std::string> m = {{"race", "Racial"},       {"class", "Class"},  {"subclass", "Subclass"}, {"background", "Background"},
                                                         {"feat", "Feat"},         {"item", "Item"},    {"spell", "Spell"},       {"condition", "Condition"},
                                                         {"campaign", "Campaign"}, {"manual", "Manual"}};
    auto it = m.find(k);
    return it == m.end() ? "undefined" : it->second;
}

std::string spellLevelLabel(int level) { return level == 0 ? "Cantrip" : "Lv " + std::to_string(level) + " Spell"; }

// ── card builders ─────────────────────────────────────────────────────────────────────────────────────────────────────────

std::string fmtBonus(double n) {
    const int v = static_cast<int>(n);
    return v >= 0 ? "+" + std::to_string(v) : std::to_string(v);
}

OrderedJson baseCard(const std::string& featureId, const std::string& name, const std::string& type) {
    OrderedJson card = OrderedJson::object();
    card["featureId"] = featureId;
    card["name"] = name;
    card["cardType"] = type;
    card["color"] = cardColor(type);
    return card;
}

void setAvailability(OrderedJson& card, const Available& a) {
    card["available"] = a.available;
    card["unavailableReason"] = a.available || a.reason.empty() ? OrderedJson(nullptr) : OrderedJson(a.reason);
    setBlockedBy(card, a);
}

// what an attack card states and whether it can be used now: a single target at `range`, nothing spent, no save (the attack cards: a weapon, the
// off-hand, unarmed, a beast form's, a summon's, a companion's). One place, so no copy forgets a line (the summon's lacked the overrule mark).
void setAttackActivation(OrderedJson& card, const OrderedJson& entity, const char* actionType, const std::string& range) {
    OrderedJson activation = OrderedJson::object();
    activation["actionType"] = actionType;
    activation["resourceCost"] = nullptr;
    activation["range"] = range;
    activation["target"] = "single";
    activation["requiresSave"] = nullptr;
    const Available av = isFeatureAvailable(activation, entity, false, false);
    card["activation"] = activation;
    card["resourceCost"] = nullptr;
    setAvailability(card, av);
    if (av.incapacitatedOverridable) card["incapacitatedOverridable"] = true;
}

// A weapon card states its attack's Great Weapon Fighting rule: the rule itself, and the words after the card's other third line, if it has one
void stateDieRule(OrderedJson& card, const OrderedJson* attack) {
    const std::string rule = attack ? textMember(*attack, "damageDieRule") : std::string();
    if (rule.empty()) return;
    const std::string before = textMember(card, "layer3");
    card["damageDieRule"] = rule;
    card["layer3"] = before.empty() ? damageDieRuleNote(rule) : before + " · " + damageDieRuleNote(rule);
}

// " • changed by A, B" when a feature changed the record (core/ruleset/dnd5e/rules/RecordOverlay), nothing otherwise
std::string changedByText(const OrderedJson& record) {
    if (!record.contains("changedBy") || !record["changedBy"].is_array() || record["changedBy"].empty()) return {};
    std::string names;
    for (const auto& n : record["changedBy"])
        if (n.is_string()) names += (names.empty() ? "" : ", ") + n.get<std::string>();
    return " • changed by " + names;
}

OrderedJson spellCard(const std::string& spellId, const OrderedJson& entity, const ItemCatalog* catalog, const OrderedJson& derived) {
    const OrderedJson* record = catalog ? catalog->findSpell(spellId, textMember(entity, "rulesetId")) : nullptr;
    if (!record) return nullptr;
    const OrderedJson overlaid = applyOverlays(*record, "spell", entity);   // as the character's features change it (core/ruleset/dnd5e/rules/RecordOverlay)
    const OrderedJson* spell = &overlaid;
    const std::string type = classifySpell(*spell);
    const int level = static_cast<int>(numberMember(*spell, "level"));
    OrderedJson card = baseCard(spellId, textMember(*spell, "name"), type);

    OrderedJson cost = nullptr;
    if (level > 0) {
        cost = OrderedJson{{"resourceId", "spell_slots"}, {"quantity", 1}, {"spellSlotTier", level}};
    }
    const std::string castingTime = textMember(*spell, "castingTime");
    // read without regard to case: the 5.1 pack writes "1 bonus action" and the 5.2.1 pack "Bonus Action" (SpellBrowse's castingTimeKind reads it the same way)
    const std::string timeWords = lower(castingTime);
    const std::string actionType = contains(timeWords, "bonus action") ? "bonus_action" : contains(timeWords, "reaction") ? "reaction" : "action";
    const std::string range = textMember(*spell, "range");
    OrderedJson activation = OrderedJson::object();
    activation["actionType"] = actionType;
    activation["resourceCost"] = cost;
    activation["range"] = range;
    activation["target"] = (contains(range, "cone") || contains(range, "radius") || contains(range, "cube")) ? "area" : "single";
    activation["requiresSave"] = nullptr;

    const Legal ce = resourceAndEconomyLegal(activation, entity, false);
    const auto all = resolveSpellCastingContexts(entity, spellId, catalog);
    const auto distinct = collapseDistinctCastingContexts(all);
    const CastingContext selected = selectSpellCastingContext(entity, spellId, catalog);
    bool preparationLegal = false, anyRitual = false;
    for (const auto& c : distinct) {
        preparationLegal = preparationLegal || c.legal;
        anyRitual = anyRitual || c.ritualEligible;
    }
    const bool ritualEligible = truthyMember(*spell, "ritual") && anyRitual;
    const bool dead = isDead(entity);
    const bool incapacitated = !dead && isIncapacitated(entity);
    const bool available = ce.legal && preparationLegal && !incapacitated && !dead;
    const bool preparationOverridable = ce.legal && !preparationLegal && !dead;
    const bool incapOverridable = ce.legal && incapacitated && !dead;
    std::string reason;
    if (dead) reason = "Dead";
    else if (!ce.legal) reason = ce.reason;
    else {
        std::string joined;
        if (!preparationLegal) joined = "Not prepared";
        if (incapacitated) joined += (joined.empty() ? "" : " • ") + incapacitationReason(entity);
        reason = joined;
    }

    card["layer1"] = spellLevelLabel(level) + " • " + textMember(*spell, "school") + " • " + capitalize(type);
    card["layer2"] = castingTime + " • " + range + " • " + textMember(*spell, "duration") + changedByText(*spell);
    card["description"] = textMember(*spell, "description");
    card["activation"] = activation;
    card["resourceCost"] = cost;
    card["available"] = available;
    card["unavailableReason"] = reason.empty() ? OrderedJson(nullptr) : OrderedJson(reason);
    card["preparationOverridable"] = preparationOverridable;
    card["incapacitatedOverridable"] = incapOverridable;
    {
        Available av;
        av.available = available;
        av.stopped = dead || ce.stopped;
        av.restrictions = ce.restrictions;
        if (!preparationLegal && !dead) av.restrictions.push_back({restriction::kNotPrepared, "Not prepared"});
        if (incapacitated) av.restrictions.push_back({restriction::kIncapacitated, incapacitationReason(entity)});
        setBlockedBy(card, av);
    }
    card["spellCastingContext"] = selected.toJson();
    if (distinct.size() > 1) {
        OrderedJson list = OrderedJson::array();
        for (const auto& c : distinct) list.push_back(c.toJson());
        card["spellCastingContexts"] = list;
    }
    if (ritualEligible) card["ritualEligible"] = true;
    card["spellLevel"] = level;
    card["concentration"] = truthyMember(*spell, "concentration");

    // which slots could pay, for the window's chooser
    OrderedJson payments = OrderedJson::array();
    if (level > 0) {
        for (const auto& p : legalPayments(objectOrEmpty(entity, "spellcasting"), level)) {
            payments.push_back(OrderedJson{{"kind", p.kind == SlotOption::Kind::Pact ? "pact" : "normal"}, {"tier", p.tier}});
        }
    }
    card["payments"] = payments;
    // the save DC and attack bonus for the selected context
    const OrderedJson& sc = objectOrEmpty(entity, "spellcasting");
    if (anyMember(derived, "spellSaveDC") && !derived["spellSaveDC"].is_null() && anyMember(derived, "spellAttackBonus") &&
        !derived["spellAttackBonus"].is_null()) {
        const std::string globalAbility = textMember(sc, "ability");
        const std::string ability = selected.castingAbility;
        const OrderedJson& baseDc = objectOrEmpty(derived, "abilityBasedDC");
        double dc = numberMember(derived, "spellSaveDC"), atk = numberMember(derived, "spellAttackBonus");
        bool overrideDc = false, overrideAtk = false;
        for (const char* key : {"characterOverrides", "dmOverrides"}) {
            for (const auto& o : arrayOrEmpty(entity, key)) {
                if (truthyMember(o, "active") && textMember(o, "stat") == "spellSaveDC") overrideDc = true;
                if (truthyMember(o, "active") && textMember(o, "stat") == "spellAttackBonus") overrideAtk = true;
            }
        }
        if (ability != globalAbility) {
            if (!overrideDc) dc = numberMember(baseDc, ability.c_str()) + (numberMember(derived, "spellSaveDC") - numberMember(baseDc, globalAbility.c_str()));
            if (!overrideAtk) {
                const double flat = numberMember(derived, "spellAttackBonus") - (numberMember(baseDc, globalAbility.c_str()) - 8);
                atk = (numberMember(baseDc, ability.c_str()) - 8) + flat;
            }
        }
        card["spellSaveDC"] = static_cast<int>(dc);
        card["spellAttackBonus"] = static_cast<int>(atk);
    }
    return card;
}

OrderedJson featureCard(const OrderedJson& feature, const OrderedJson& entity, const ItemCatalog* catalog, const std::string& itemInstanceId,
                        const FormulaInputs& formulas) {
    const OrderedJson* activationJson = anyMember(feature, "activation");
    if (!activationJson || !activationJson->is_object()) return nullptr;
    OrderedJson activation = *activationJson;
    const std::string type = classifyFeature(feature, entity, catalog);
    // the 2014 Druid's Wild Shape is one card whose picker lists the forms their level allows
    if (truthyMember(activation, "beastFormPicker")) {
        const auto limits = wildShapeLimits(entity, catalog);
        if (limits && limits->bonusAction) activation["actionType"] = "bonus_action";
        activation["options"] = wildShapeOptions(eligibleWildShapeForms(entity, catalog));
        for (auto& past : wildShapeOptions(wildShapeFormsPastLimits(entity, catalog))) activation["options"].push_back(past);   // overrulable (decision 10)
    }

    Available base = isFeatureAvailable(activation, entity, false, false);
    const std::string featureId = textMember(feature, "id");
    const bool suspended = featureSuspended(entity, featureId);
    OrderedJson card = baseCard(featureId, textMember(feature, "name"), type);

    // layer1 as the phone app words it
    std::string layer1;
    if (const OrderedJson* gs = grantedSpell(feature, entity, catalog)) {
        layer1 = spellLevelLabel(static_cast<int>(numberMember(*gs, "level"))) + " • " + textMember(*gs, "school") + " • " + capitalize(type);
    } else if (textMember(objectOrEmpty(feature, "source"), "kind") == "spell") {
        const OrderedJson* sp = catalog ? catalog->findSpell(textMember(objectOrEmpty(feature, "source"), "refId"), textMember(entity, "rulesetId")) : nullptr;
        layer1 = sp ? spellLevelLabel(static_cast<int>(numberMember(*sp, "level"))) + " • " + capitalize(type) : "Spell • " + capitalize(type);
    } else {
        layer1 = sourceKindLabel(textMember(objectOrEmpty(feature, "source"), "kind")) + " • " + actionTypeLabel(textMember(activation, "actionType")) + " • " +
                 capitalize(type);
    }
    card["layer1"] = layer1;
    // dice written as a formula show what they come to for this character ("Temporary hit points 3d6"), and dice that grow with the level (the
    // level in the class that gives them) the step it has reached; plain dice stay in the text
    {
        std::string computed;
        const OrderedJson& source = objectOrEmpty(feature, "source");
        const int level = sourceLevel(entity, textMember(source, "kind"), textMember(source, "refId"));
        for (const auto& e : arrayOrEmpty(feature, "abilityEffects")) {
            const std::string kind = textMember(e, "type");
            const char* label = kind == "temp_hp" ? "Temporary hit points" : kind == "heal" ? "Healing" : kind == "damage" ? "Damage" : nullptr;
            if (!label || !hasStr(e, "dice")) continue;
            std::string dice = textMember(e, "dice");
            const OrderedJson& steps = arrayOrEmpty(e, "diceByLevel");
            int reached = 0;
            for (const auto& step : steps)
                if (const int from = intMember(step, "level"); from <= level && from > reached) {
                    reached = from;
                    dice = textMember(step, "dice");
                }
            const auto text = computedDiceText(dice, formulas);
            if (text || !steps.empty()) computed += std::string(computed.empty() ? "" : " • ") + label + " " + text.value_or(dice);
        }
        if (!computed.empty()) card["layer2"] = layer1 + " • " + computed;
    }
    card["description"] = textMember(feature, "description");
    card["activation"] = activation;
    card["resourceCost"] = anyMember(activation, "resourceCost") ? activation["resourceCost"] : OrderedJson(nullptr);
    const bool available = base.available && !suspended;
    card["available"] = available;
    const std::string reason = suspended ? "Switched off for now (until the end of your next turn)." : base.reason;
    card["unavailableReason"] = reason.empty() ? OrderedJson(nullptr) : OrderedJson(reason);
    const bool overridable = suspended ? false : base.incapacitatedOverridable;
    if (suspended || base.incapacitatedOverridable) card["incapacitatedOverridable"] = overridable;
    if (!suspended) setBlockedBy(card, base);
    if (!itemInstanceId.empty()) {
        card["sourceKind"] = "item";
        card["sourceId"] = itemInstanceId;
    }
    return card;
}

}   // namespace

std::string damageDieRuleNote(const std::string& rule) {
    if (rule == "reroll_1_2") return "Great Weapon Fighting: a 1 or 2 on a damage die is rolled again once";
    if (rule == "min_3") return "Great Weapon Fighting: a 1 or 2 on a damage die counts as 3";
    return {};
}

std::string doubleDice(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size();) {
        size_t j = i;
        while (j < text.size() && std::isdigit(static_cast<unsigned char>(text[j]))) ++j;
        if (j > i && j + 1 < text.size() && text[j] == 'd' && std::isdigit(static_cast<unsigned char>(text[j + 1]))) {
            out += std::to_string(std::stoi(text.substr(i, j - i)) * 2);
            out += 'd';
            i = j + 1;
            while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) out += text[i++];
        } else if (j > i) {
            out += text.substr(i, j - i);
            i = j;
        } else {
            out += text[i++];
        }
    }
    return out;
}

std::string attackDiceFor(const OrderedJson& attack, bool doubleWeaponDice) {
    const std::string dice = textMember(attack, "damageDice");
    return doubleWeaponDice && textMember(attack, "id") != "unarmed_strike" ? doubleDice(dice) : dice;
}

bool isLargeCreature(const OrderedJson& entity, const ItemCatalog* catalog) {
    const OrderedJson& identity = objectOrEmpty(entity, "identity");
    const std::string raceId = textMember(identity, "raceId");
    if (catalog && !raceId.empty()) {
        if (const OrderedJson* race = catalog->findRecord("race", raceId)) {
            std::string size = textMember(*race, "size");
            const std::string subRaceId = textMember(identity, "subRaceId");
            if (!subRaceId.empty()) {
                for (const OrderedJson* sub : catalog->subracesOf(raceId)) {
                    if (textMember(*sub, "id") == subRaceId && !textMember(*sub, "size").empty()) size = textMember(*sub, "size");
                }
            }
            if (!size.empty()) return size == "Large" || size == "Huge" || size == "Gargantuan";
        }
    }
    return false;
}

namespace {

// the cards the equipped items give: their own features (a weapon's marked as its attack), a weapon's basic attack, the off-hand attack
void addEquippedItemCards(CardSet& set, const CharacterDocument& character, const OrderedJson& entity, const ItemCatalog* catalog, const OrderedJson& derived,
                          const FormulaInputs& formulas, bool doubleWeaponDice) {
    const dnd5e::Vocabulary vocabulary = catalog ? dnd5e::dnd5eVocabulary(*catalog) : dnd5e::bookVocabulary();   // a pack's weapon types too
    for (const auto& inst : arrayOrEmpty(objectOrEmpty(entity, "inventory"), "equipped")) {
        const std::string itemId = textMember(inst, "itemId");
        const OrderedJson* def = catalog ? catalog->find(itemId) : nullptr;
        const bool needsAttunement = def ? itemRequiresAttunement(*def) : truthyMember(inst, "requiresAttunement");
        if (needsAttunement && !truthyMember(inst, "attuned")) continue;
        std::vector<const OrderedJson*> feats;
        if (!def) {
            for (const auto& f : arrayOrEmpty(inst, "features")) feats.push_back(&f);
        } else {
            std::set<std::string> ids;
            for (const auto& f : arrayOrEmpty(*def, "features")) {
                feats.push_back(&f);
                ids.insert(textMember(f, "id"));
            }
            const std::string infused = textMember(inst, "infusedWith");
            if (!infused.empty()) {
                for (const auto& f : arrayOrEmpty(inst, "features")) {
                    if (textMember(f, "id") == "infusion_" + infused && !ids.count(textMember(f, "id"))) feats.push_back(&f);
                }
            }
        }
        const std::string instId = hasStr(inst, "id") ? textMember(inst, "id") : std::string();
        // a magic weapon with a chosen base weapon is a weapon though its own record says nothing about one (baseWeaponChoices)
        // and so is one whose name names a pack weapon ("Katana +1", the phone's baseWeaponIdFromName)
        const auto named = def && catalog ? packWeaponInName(textMember(*def, "name"), *catalog, textMember(entity, "rulesetId")) : std::optional<PackWeapon>();
        const bool weapon = def && (isWeapon(itemEntryOf(*def), &vocabulary) || !textMember(inst, "baseWeapon").empty() || named);
        // a mastered weapon names its mastery; a magic weapon with a chosen base is that kind of weapon (the phone's actionCards.ts)
        std::string masteryNote;
        if (weapon) {
            const std::string base = textMember(inst, "baseWeapon");
            std::string property = masteryPropertyFor(character, base.empty() ? itemId : base, catalog);
            // else the weapon its name names, the books' or a pack's ("Longsword +1", "Katana +1"), also for one with its own attack
            if (property.empty())
                property = masteryPropertyFor(character, named ? textMember(*named->item, "id") : baseWeaponIdFromName(textMember(*def, "name")), catalog);
            if (!property.empty()) masteryNote = "Mastery: " + capitalize(property);
        }
        const OrderedJson* weaponAttack = nullptr;   // this copy's line in the attack list, when it has one
        for (const auto& a : arrayOrEmpty(derived, "attackBonuses")) {
            if (!instId.empty() ? textMember(a, "instanceId") == instId : textMember(a, "id") == itemId) {
                weaponAttack = &a;
                break;
            }
        }
        bool hasAuthoredAttack = false;
        for (const OrderedJson* fi : feats) {
            if (!anyMember(*fi, "activation") || !(*fi)["activation"].is_object()) continue;
            OrderedJson card = featureCard(*fi, entity, catalog, instId, formulas);
            if (card.is_null()) continue;
            bool damage = false;
            for (const auto& a : arrayOrEmpty(*fi, "abilityEffects")) damage = damage || textMember(a, "type") == "damage";
            if (damage) hasAuthoredAttack = true;
            if (damage && weapon && !masteryNote.empty()) card["layer3"] = masteryNote;
            if (damage && weapon && textMember(objectOrEmpty(*fi, "activation"), "actionType") == "action") {
                card["isWeaponAttack"] = true;
                stateDieRule(card, weaponAttack);
            }
            // a weapon a feature changed (core/ruleset/dnd5e/rules/RecordOverlay): its card shows the attack as changed, and by what
            if (damage && weapon) {
                for (const auto& a : arrayOrEmpty(derived, "attackBonuses")) {
                    const bool same = !instId.empty() ? textMember(a, "instanceId") == instId : textMember(a, "id") == itemId;
                    if (!same || !a.contains("changedBy")) continue;
                    const int dmgBonus = static_cast<int>(numberMember(a, "damageBonus"));
                    card["layer2"] = fmtBonus(numberMember(a, "bonus")) + " to hit • " + attackDiceFor(a, doubleWeaponDice) +
                                     (dmgBonus != 0 ? fmtBonus(dmgBonus) : "") + " " + capitalize(textMember(a, "damageType")) + changedByText(a);
                    break;
                }
            }
            set.cards.push_back(card);
        }
        if (def && weapon && !hasAuthoredAttack) {
            const OrderedJson* attack = weaponAttack;
            if (attack) {
                OrderedJson card = baseCard((instId.empty() ? itemId : instId) + "_basic_weapon_attack",
                                            textMember(inst, "baseWeapon").empty() ? textMember(*def, "name") : textMember(*attack, "name"), "damage");
                card["color"] = "red";
                card["layer1"] = "Action • " + capitalize(textMember(*attack, "type")) + " Weapon Attack";
                const int dmgBonus = static_cast<int>(numberMember(*attack, "damageBonus"));
                card["layer2"] = fmtBonus(numberMember(*attack, "bonus")) + " to hit • " + attackDiceFor(*attack, doubleWeaponDice) +
                                 (dmgBonus != 0 ? fmtBonus(dmgBonus) : "") + " " + capitalize(textMember(*attack, "damageType")) + changedByText(*attack);
                setAttackActivation(card, entity, "action", textMember(*attack, "type") == "ranged" ? "weapon range" : "5 feet");
                card["isWeaponAttack"] = true;
                if (!masteryNote.empty()) card["layer3"] = masteryNote;
                stateDieRule(card, attack);
                if (!instId.empty()) {
                    card["sourceKind"] = "item";
                    card["sourceId"] = instId;
                }
                set.cards.push_back(card);
            }
        }
        // the off-hand attack of two-weapon fighting: a Bonus Action, not one of the Attack action's attacks
        if (def && weaponAttack && weaponAttack->contains("offHandDamageBonus")) {
            OrderedJson card = baseCard((instId.empty() ? itemId : instId) + "_offhand_attack", textMember(*def, "name") + " (off-hand)", "damage");
            card["color"] = "red";
            card["layer1"] = "Bonus Action • Melee Weapon Attack";
            const int offHandBonus = static_cast<int>(numberMember(*weaponAttack, "offHandDamageBonus"));
            card["layer2"] = fmtBonus(numberMember(*weaponAttack, "bonus")) + " to hit • " + attackDiceFor(*weaponAttack, doubleWeaponDice) +
                             (offHandBonus != 0 ? fmtBonus(offHandBonus) : "") + " " + capitalize(textMember(*weaponAttack, "damageType"));
            card["layer3"] = "After you attack with a light weapon in your other hand.";
            setAttackActivation(card, entity, "bonus_action", "5 feet");
            if (!instId.empty()) {
                card["sourceKind"] = "item";
                card["sourceId"] = instId;
            }
            set.cards.push_back(card);
        }
    }
}

}   // namespace

CardSet generateActionCards(const CharacterDocument& character, const ItemCatalog* catalog, bool largeWeaponDiceRule) {
    CardSet set;
    const OrderedJson& entity = character.entity();
    const bool doubleWeaponDice = largeWeaponDiceRule && isLargeCreature(entity, catalog);
    const NativeDerived nd = recomputeDerived(character, catalog);
    const OrderedJson& derived = nd.exact() ? nd.derived : objectOrEmpty(entity, "derived");
    const int level = currentLevel(entity);
    const FormulaInputs formulas = formulaInputsFrom(entity, nd.abilityScores);

    // 1. features
    for (const auto& fi : arrayOrEmpty(entity, "features")) {
        if (!truthyMember(fi, "isActive")) continue;
        const OrderedJson* lvl = anyMember(fi, "level");
        if (lvl && lvl->is_number() && lvl->get<double>() > level) continue;
        OrderedJson card = featureCard(fi, entity, catalog, "", formulas);
        if (!card.is_null()) set.cards.push_back(card);
    }

    // 1b. equipped items
    addEquippedItemCards(set, character, entity, catalog, derived, formulas, doubleWeaponDice);

    // 1c. unarmed strike
    for (const auto& a : arrayOrEmpty(derived, "attackBonuses")) {
        if (textMember(a, "id") != "unarmed_strike") continue;
        OrderedJson card = baseCard("unarmed_strike", "Unarmed Strike", "damage");
        card["layer1"] = "Action • Damage";
        const int dmgBonus = static_cast<int>(numberMember(a, "damageBonus"));
        card["layer2"] = fmtBonus(numberMember(a, "bonus")) + " to hit • " + textMember(a, "damageDice") + (dmgBonus != 0 ? fmtBonus(dmgBonus) : "") + " " +
                         capitalize(textMember(a, "damageType"));
        setAttackActivation(card, entity, "action", "5 feet");
        card["isWeaponAttack"] = true;
        set.cards.push_back(card);
        break;
    }

    // 1d. a beast form's own attacks
    const OrderedJson* ws = anyMember(entity, "wildShapeState");
    const OrderedJson* shaped = ws && ws->is_object() && truthyMember(*ws, "active") ? activeFormOf(entity, catalog) : nullptr;
    if (ws && ws->is_object() && truthyMember(*ws, "active") && !shaped)
        set.notes.push_back("Wild Shape is active in a form that is not in the installed content");
    if (shaped) {
        const int strMod = static_cast<int>(std::floor((numberMember(objectOrEmpty(*shaped, "stats"), "str") - 10) / 2));
        const int dexMod = static_cast<int>(std::floor((numberMember(objectOrEmpty(*shaped, "stats"), "dex") - 10) / 2));
        const int pb = static_cast<int>(numberMember(derived, "proficiencyBonus", 2));
        const OrderedJson& attacks = arrayOrEmpty(*shaped, "attacks");
        for (size_t i = 0; i < attacks.size(); ++i) {
            const OrderedJson& a = attacks[i];
            if (textMember(objectOrEmpty(a, "effect"), "type") != "damage") continue;
            const int toHit =
                anyMember(a, "attackBonus") && a["attackBonus"].is_number() ? static_cast<int>(numberMember(a, "attackBonus")) : std::max(strMod, dexMod) + pb;
            OrderedJson card = baseCard("wild_shape_attack_" + textMember(*shaped, "id") + "_" + std::to_string(i),
                                        textMember(a, "name") + " (" + textMember(*shaped, "name") + ")", "damage");
            card["color"] = "red";
            card["layer1"] = "Action • Beast Attack";
            card["layer2"] = fmtBonus(toHit) + " to hit • " + textMember(objectOrEmpty(a, "effect"), "dice") + " " +
                             capitalize(textMember(objectOrEmpty(a, "effect"), "damageType"));
            setAttackActivation(card, entity, "action", "5 feet");
            card["isWeaponAttack"] = true;
            set.cards.push_back(card);
        }
    }

    // 1f. a homebrew summon's attacks (core/ruleset/dnd5e/rules/Summons): the dice, as the companions' are; to-hit and save DC are the table's
    for (const auto& s : summonsOf(entity)) {
        int i = 0;
        for (const auto& a : arrayOrEmpty(s, "attacks")) {
            OrderedJson card = baseCard("summon_attack_" + textMember(s, "id") + "_" + std::to_string(i++),
                                        textMember(a, "name") + " (" + textMember(s, "name") + ")", "damage");
            card["color"] = "red";
            card["layer1"] = "Action \xE2\x80\xA2 Summon Attack";
            card["layer2"] = textMember(a, "damageDice") + " " + capitalize(textMember(a, "damageType")) + " (to-hit/DC: add by hand)";
            setAttackActivation(card, entity, "action", "5 feet");
            set.cards.push_back(card);
        }
    }

    // 1e. a companion's own attacks (G08) -- no to-hit bonus: neither companion has a real attack-roll mechanism on
    // mobile either (src/engine/companion.ts's own header comment), so the card says the dice honestly and nothing more
    {
        const OrderedJson* cs = anyMember(entity, "companionState");
        if (cs && cs->is_object() && truthyMember(*cs, "active")) {
            const std::string templateId = textMember(*cs, "templateId");
            const CompanionTemplate* tmpl = nullptr;
            for (const auto& t : companionTemplates()) {
                if (t.id == templateId) {
                    tmpl = &t;
                    break;
                }
            }
            if (tmpl) {
                for (size_t i = 0; i < tmpl->attacks.size(); ++i) {
                    const CompanionAttack& a = tmpl->attacks[i];
                    OrderedJson card = baseCard("companion_attack_" + tmpl->id + "_" + std::to_string(i), a.name + " (" + tmpl->name + ")", "damage");
                    card["color"] = "red";
                    card["layer1"] = "Action • Companion Attack";
                    card["layer2"] = a.damageDice + " " + capitalize(a.damageType) + " (to-hit/DC: add by hand)";
                    setAttackActivation(card, entity, "action", "5 feet");
                    set.cards.push_back(card);
                }
            }
        }
    }

    // 2. spells
    if (const OrderedJson* sc = anyMember(entity, "spellcasting"); sc && sc->is_object()) {
        std::vector<std::string> ids;
        for (const char* key : {"cantrips", "known", "prepared"}) {
            for (const auto& s : arrayOrEmpty(*sc, key)) {
                if (s.is_string() && std::find(ids.begin(), ids.end(), s.get<std::string>()) == ids.end()) ids.push_back(s.get<std::string>());
            }
        }
        for (const auto& id : ids) {
            OrderedJson card = spellCard(id, entity, catalog, derived);
            if (!card.is_null()) set.cards.push_back(card);
        }
    }

    // An Attack action under way (Extra Attack) has attacks left: its weapon attacks stay usable though the Action is spent
    const OrderedJson& open = objectOrEmpty(entity, "attackSequence");
    if (open.is_object() && !open.empty() && textMember(open, "actorId") == textMember(entity, "id") &&
        numberMember(open, "usedAttacks") < numberMember(open, "maxAttacks")) {
        for (OrderedJson& card : set.cards) {
            if (truthyMember(card, "available") || !truthyMember(card, "isWeaponAttack") ||
                textMember(objectOrEmpty(card, "activation"), "actionType") != "action")
                continue;
            if (!isFeatureAvailable(objectOrEmpty(card, "activation"), entity, false, true).available) continue;
            card["available"] = true;
            card["unavailableReason"] = nullptr;
        }
    }
    return set;
}

// ── using a card ───────────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {

std::vector<std::string> collectSuppressors(const OrderedJson& entity, const std::string& conditionId) {
    std::vector<std::string> out;
    for (const auto& f : arrayOrEmpty(entity, "features")) {
        if (!truthyMember(f, "isActive")) continue;
        for (const auto& e : arrayOrEmpty(f, "effects")) {
            if (textMember(e, "type") == "suppress_condition_effects" && textMember(e, "target") == conditionId) out.push_back(textMember(f, "id"));
        }
    }
    return out;
}

bool immuneToCondition(const OrderedJson& entity, const std::string& conditionId) {
    for (const auto& f : arrayOrEmpty(entity, "features")) {
        if (!truthyMember(f, "isActive")) continue;
        for (const auto& e : arrayOrEmpty(f, "effects")) {
            if (textMember(e, "type") == "condition_immunity" && textMember(e, "target") == conditionId) return true;
        }
    }
    return false;
}

// conditions.ts applyCondition
void applyCondition(OrderedJson& entity, const std::string& conditionId, const std::string& sourceId, const OrderedJson& features,
                    const OrderedJson& duration) {
    if (immuneToCondition(entity, conditionId)) return;
    OrderedJson& monitor = entity["conditionMonitor"];
    if (conditionId == "exhaustion") {
        monitor["exhaustion"] = std::min(6, static_cast<int>(numberMember(monitor, "exhaustion")) + 1);
        return;
    }
    OrderedJson suppressed = OrderedJson::array();
    for (const auto& id : collectSuppressors(entity, conditionId)) suppressed.push_back(id);
    OrderedJson condition = OrderedJson::object();
    condition["id"] = conditionId;
    condition["sourceId"] = sourceId;
    condition["duration"] = duration.is_null() ? OrderedJson(nullptr) : duration;
    condition["suppressedBy"] = suppressed;
    if (!mechanics::begin(entity, conditionLayout(), condition, features)) return;   // already on: it stays as it is

    // becoming Incapacitated (which these conditions include, as the editions declare) ends concentration, in both editions
    if (dnd5e::conditionIncapacitates(conditionId)) dropConcentration(entity);
}

// a speed an ability grants for a while, carried by a self-owned timed entry (combat.ts grantTemporarySpeed)
void grantTemporarySpeed(OrderedJson& entity, const OrderedJson& effect) {
    const std::string speedType = textMember(effect, "speedType");
    const int amount = static_cast<int>(numberMember(effect, "amount"));
    const std::string label = capitalize(speedType) + " speed " + std::to_string(amount) + " ft";
    OrderedJson carrier = OrderedJson::object();
    carrier["id"] = "granted_speed_" + speedType;
    carrier["name"] = label;
    carrier["description"] = "A " + speedType + " speed of " + std::to_string(amount) + " feet from an ability, for as long as it lasts.";
    carrier["source"] = OrderedJson{{"kind", "condition"}, {"refId", label}};
    carrier["level"] = nullptr;
    carrier["passive"] = true;
    carrier["actions"] = OrderedJson::array();
    carrier["choices"] = OrderedJson::array();
    OrderedJson fx = OrderedJson::object();
    if (speedType == "walk") {
        fx = OrderedJson{{"type", "stat_modifier"}, {"target", "speed"}, {"operation", "add"}, {"value", amount}, {"condition", nullptr}};
    } else {
        fx = OrderedJson{{"type", "grant_movement"}, {"target", "movement"},      {"operation", "add"},     {"value", nullptr},
                         {"condition", nullptr},     {"movementType", speedType}, {"movementRange", amount}};
    }
    carrier["effects"] = OrderedJson::array({fx});
    OrderedJson features = OrderedJson::array({carrier});
    const OrderedJson* duration = anyMember(effect, "duration");
    applyCondition(entity, label, "ability", features, duration ? *duration : OrderedJson(nullptr));
}

// trackedEffects.ts addTrackedEffect
void addTrackedEffect(OrderedJson& entity, const OrderedJson& spec) {
    OrderedJson list = arrayOrEmpty(entity, "trackedEffects");
    int n = 0;
    for (const auto& x : list) {
        const std::string id = textMember(x, "id");
        const size_t us = id.find_last_of('_');
        int v = 0;
        try {
            v = std::stoi(us == std::string::npos ? id : id.substr(us + 1));
        } catch (const std::exception&) {
            v = 0;
        }
        n = std::max(n, v);
    }
    ++n;
    const int turn = static_cast<int>(numberMember(entity, "turnCounter", 0));
    const std::string until = textMember(spec, "until");
    const std::string recordUntil = textMember(spec, "recordUntil");
    OrderedJson effect = OrderedJson::object();
    effect["id"] = "te_" + std::to_string(n);
    effect["name"] = textMember(spec, "name");
    effect["targetName"] = textMember(spec, "targetName");
    effect["visibility"] = hasStr(spec, "visibility") ? textMember(spec, "visibility") : std::string("party");
    if (!until.empty()) effect["dueTurn"] = turn + (until == "end_of_this_turn" ? 1 : 2);
    if (truthyMember(spec, "records")) {
        effect["records"] = true;
        effect["recordedDamage"] = 0;
    }
    if (truthyMember(spec, "records") && !recordUntil.empty()) effect["recordsUntilTurn"] = turn + (recordUntil == "end_of_this_turn" ? 1 : 2);
    if (hasStr(spec, "note") && !textMember(spec, "note").empty()) effect["note"] = textMember(spec, "note");
    // a rest ends it (kept apart from `until`, which the phone turns into a turn count whatever it says)
    if (textMember(spec, "endsOn") == "short_rest" || textMember(spec, "endsOn") == "long_rest") effect["endsOn"] = textMember(spec, "endsOn");
    list.push_back(effect);
    entity["trackedEffects"] = list;
}

const OrderedJson* findCard(const CardSet& set, const std::string& featureId, const std::string& sourceId) {
    for (const auto& c : set.cards) {
        if (textMember(c, "featureId") != featureId) continue;
        if (!sourceId.empty() && textMember(c, "sourceId") != sourceId) continue;
        return &c;
    }
    return nullptr;
}

void removeCondition(OrderedJson& entity, const std::string& id) { mechanics::end(entity, conditionLayout(), id); }

void beginConcentrationOn(OrderedJson& entity, const OrderedJson& spell) {
    OrderedJson features = arrayOrEmpty(entity, "features");
    for (const auto& f : arrayOrEmpty(spell, "onConcentrationFeatures")) {
        OrderedJson copy = f;
        copy["source"] = OrderedJson{{"kind", "spell"}, {"refId", textMember(spell, "id")}};
        copy["level"] = currentLevel(entity);
        copy["isActive"] = true;
        features.push_back(copy);
    }
    entity["features"] = features;
    OrderedJson& sc = entity["spellcasting"];
    sc["concentrating"] = textMember(spell, "id");
    static const std::regex duration(R"((\d+)\s*(round|rounds|minute|minutes|hour|hours)\b)", std::regex::icase);
    std::smatch m;
    const std::string text = textMember(spell, "duration");
    if (std::regex_search(text, m, duration)) {
        const int amount = std::stoi(m[1].str());
        std::string unit = lower(m[2].str());
        const int rounds = unit.rfind("round", 0) == 0 ? amount : unit.rfind("minute", 0) == 0 ? amount * 10 : amount * 600;
        sc["concentratingDuration"] = OrderedJson{{"unit", "rounds"}, {"remaining", rounds}};
    } else {
        sc.erase("concentratingDuration");
    }
    if (!entity["conditionMonitor"]["flags"].is_object()) entity["conditionMonitor"]["flags"] = OrderedJson::object();
    entity["conditionMonitor"]["flags"]["concentrating"] = true;
}

enum class Sequence {
    None,
    Lead,
    Chained,
};

// what the activation option chosen asks for: a form to take, and whether the form being worn ends first (overruled)
struct ChosenOption {
    const OrderedJson* chosen = nullptr;
    std::string transformFormId;
    bool replacesForm = false;
};

// the activation option chosen; false when it does not exist or its form is not open to the character
bool chooseOption(const OrderedJson& card, const CardUse& use, const OrderedJson& entity, const ItemCatalog* catalog, mechanics::Gate& gate,
                  CardUseResult& result, ChosenOption& option) {
    if (!use.optionId) return true;
    for (const auto& o : arrayOrEmpty(objectOrEmpty(card, "activation"), "options")) {
        if (textMember(o, "id") == *use.optionId) option.chosen = &o;
    }
    if (!option.chosen) {
        result.note = "That option does not exist";
        return false;
    }
    if (hasStr(*option.chosen, "transformFormId")) {
        // the option.chosen form is checked against the character now; a character already in a form takes another only when the person goes ahead anyway
        const std::string formId = textMember(*option.chosen, "transformFormId");
        bool eligible = false;
        for (const OrderedJson* f : eligibleWildShapeForms(entity, catalog)) eligible = eligible || textMember(*f, "id") == formId;
        // past the limits: taken only when the person overrules them (decision 10); anything else is not a form this character takes at all
        std::string pastLimits;
        for (const auto& [f, why] : wildShapeFormsPastLimits(entity, catalog))
            if (textMember(*f, "id") == formId) pastLimits = why;
        if (!eligible && pastLimits.empty()) {
            result.note = "That form is not available to this character";
            return false;
        }
        if (!eligible) gate.pass({restriction::kBeastFormLimit, pastLimits});
        const OrderedJson* ws = anyMember(entity, "wildShapeState");
        if (ws && ws->is_object() && truthyMember(*ws, "active")) {
            // passed with the rest below (not refused here), so a refusal names everything that stands at once
            option.replacesForm = gate.pass({restriction::kAlreadyInForm, "Already in a beast form"});
        }
        option.transformFormId = textMember(*option.chosen, "transformFormId");
    }
    return true;
}

// attack sequence
// A weapon attack used on its own is one attack of the Attack action (the phone app since f6c5c0f): with Extra Attack it continues the Attack
// action this character has under way, or starts one, instead of spending a whole Action on a single attack.
bool settleSequence(const OrderedJson& card, const CardUse& use, const OrderedJson& entity, mechanics::Gate& gate, CardUseResult& result,
                    std::optional<std::string>& sequenceId, Sequence& sequence) {
    sequenceId = use.attackSequenceId;
    if (!sequenceId && truthyMember(card, "isWeaponAttack") && textMember(objectOrEmpty(card, "activation"), "actionType") == "action" &&
        numberMember(objectOrEmpty(entity, "derived"), "attackActionAttacks", 1) > 1) {
        const OrderedJson& open = objectOrEmpty(entity, "attackSequence");
        const bool underWay = open.is_object() && !open.empty() && textMember(open, "actorId") == textMember(entity, "id") &&
                              numberMember(open, "usedAttacks") < numberMember(open, "maxAttacks");
        sequenceId = underWay ? textMember(open, "sequenceId") : std::string("attack-action");
    }
    if (sequenceId) {
        if (!truthyMember(card, "isWeaponAttack") || textMember(objectOrEmpty(card, "activation"), "actionType") != "action") {
            result.note = "Only an attack can be part of an attack sequence";
            return false;
        }
        const OrderedJson& active = objectOrEmpty(entity, "attackSequence");
        if (active.is_object() && !active.empty() && textMember(active, "sequenceId") == *sequenceId &&
            textMember(active, "actorId") == textMember(entity, "id")) {
            if (numberMember(active, "usedAttacks") >= numberMember(active, "maxAttacks") &&
                !gate.pass({restriction::kNoAttacksLeft, "No attacks left in this Attack action"})) {
                result.note = "No attacks left in this Attack action";
                result.blockedBy = gate.blocked();
                return false;
            }
            sequence = Sequence::Chained;
        } else {
            sequence = Sequence::Lead;
        }
    }
    return true;
}

// what still stands in the way: the economy and the conditions (every restriction passed, so a refusal names them all), an item no
// longer equipped, the casting source, preparation, and a ritual the spell or the source does not allow. The spell, when there is one.
bool passChecks(const OrderedJson& card, const CardUse& use, const OrderedJson& entity, const ItemCatalog* catalog, const OrderedJson& cost, bool bypassEconomy,
                mechanics::Gate& gate, CardUseResult& result, const OrderedJson*& spell) {
    OrderedJson availabilityActivation = objectOrEmpty(card, "activation");
    availabilityActivation.erase("options");
    availabilityActivation["resourceCost"] = cost;
    const bool isSpellCard = anyMember(card, "spellCastingContext") != nullptr;
    // whether the spell is not prepared for the way it is cast; told with the rest that stands, and checked again below where it always was
    auto unpreparedNow = [&]() {
        if (isSpellCard) {
            const std::string wanted = use.contextKey ? *use.contextKey : textMember(objectOrEmpty(card, "spellCastingContext"), "contextKey");
            for (const auto& c : resolveSpellCastingContexts(entity, textMember(card, "featureId"), catalog)) {
                if (c.contextKey == wanted) return !(use.ritual ? c.ritualLegal : c.legal);
            }
            return false;   // no such source: refused for that below
        }
        return !isSpellPreparationLegal(entity, textMember(card, "featureId"), catalog);
    };
    const Available avail = isFeatureAvailable(availabilityActivation, entity, false, bypassEconomy);
    for (const auto& r : avail.restrictions) gate.pass(r);   // every one is passed, so a refusal names all that stand
    if (avail.stopped || !gate.open()) {
        if (!avail.stopped && unpreparedNow()) gate.pass({restriction::kNotPrepared, "Not prepared"});
        result.note = avail.stopped ? (avail.reason.empty() ? "Not available" : avail.reason) : gate.blocked().front().reason;
        if (!avail.stopped) result.blockedBy = gate.blocked();
        return false;
    }

    // an item card must still be equipped
    if (textMember(card, "sourceKind") == "item" && hasStr(card, "sourceId")) {
        bool still = false;
        for (const auto& inst : arrayOrEmpty(objectOrEmpty(entity, "inventory"), "equipped"))
            still = still || textMember(inst, "id") == textMember(card, "sourceId");
        if (!still) {
            result.note = "That item is no longer equipped";
            return false;
        }
    }

    // the casting context and preparation
    std::optional<CastingContext> context;
    if (isSpellCard) {
        const std::string wanted = use.contextKey ? *use.contextKey : textMember(objectOrEmpty(card, "spellCastingContext"), "contextKey");
        for (const auto& c : resolveSpellCastingContexts(entity, textMember(card, "featureId"), catalog)) {
            if (c.contextKey == wanted) {
                context = c;
                break;
            }
        }
        if (!context) {
            result.note = "That casting source is no longer available";
            return false;
        }
    }
    if (unpreparedNow() && !gate.pass({restriction::kNotPrepared, "Not prepared"})) {
        result.note = "Not prepared";
        result.blockedBy = gate.blocked();
        return false;
    }
    spell = catalog ? catalog->findSpell(textMember(card, "featureId"), textMember(entity, "rulesetId")) : nullptr;
    if (use.ritual) {
        if (!spell || !truthyMember(*spell, "ritual") || !context || !context->ritualEligible) {
            result.note = "That spell cannot be cast as a ritual from this source";
            return false;
        }
    }
    return true;
}

// the feature behind the card: an item's own, else the character's, else one on any equipped item
const OrderedJson* sourceFeatureOf(const OrderedJson& card, const OrderedJson& entity) {
    const OrderedJson* sourceFeature = nullptr;
    if (textMember(card, "sourceKind") == "item" && hasStr(card, "sourceId")) {
        for (const auto& inst : arrayOrEmpty(objectOrEmpty(entity, "inventory"), "equipped")) {
            if (textMember(inst, "id") != textMember(card, "sourceId")) continue;
            // the instance's own features (hydrated), as the phone app reads them
            for (const auto& f : arrayOrEmpty(inst, "features")) {
                if (textMember(f, "id") == textMember(card, "featureId")) sourceFeature = &f;
            }
        }
    } else {
        for (const auto& f : arrayOrEmpty(entity, "features")) {
            if (textMember(f, "id") == textMember(card, "featureId")) {
                sourceFeature = &f;
                break;
            }
        }
        if (!sourceFeature) {
            for (const auto& inst : arrayOrEmpty(objectOrEmpty(entity, "inventory"), "equipped")) {
                for (const auto& f : arrayOrEmpty(inst, "features")) {
                    if (textMember(f, "id") == textMember(card, "featureId") && !sourceFeature) sourceFeature = &f;
                }
            }
        }
    }
    return sourceFeature;
}

// the cost first: it can still refuse (which slot? not enough of the resource), and a refusal must leave the turn's action unspent
bool payCost(CharacterDocument& character, const CardUse& use, const OrderedJson& cost, const mechanics::OverruleSet& overrule, CardUseResult& result) {
    if (cost.is_null()) return true;
    OrderedJson& entity = character.entity();
    if (textMember(cost, "resourceId") == "spell_slots") {
        const OrderedJson* sc = anyMember(entity, "spellcasting");
        if (!sc || !sc->is_object()) {
            result.note = "No spellcasting";
            return false;
        }
        const int tier = anyMember(cost, "spellSlotTier") ? static_cast<int>(numberMember(cost, "spellSlotTier")) : 1;
        const auto legal = legalPayments(*sc, tier);
        std::optional<SlotOption> payment = use.payment;
        if (!payment && legal.size() == 1) payment = legal.front();
        bool ok = false;
        if (payment) {
            for (const auto& o : legal) ok = ok || (o.kind == payment->kind && o.tier == payment->tier);
        }
        const bool noSlotSetAside = !ok && legal.empty() && (overrule.permits(restriction::kNoSpellSlot) || overrule.permits(restriction::kNoPayment));
        if (!ok && !noSlotSetAside) {
            result.note = legal.empty() ? "No slot left" : "Choose which slot to spend";
            return false;
        }
        if (ok) spendSpellSlot(character, *payment);   // overruled with none to spend: the spell is cast and no slot is taken
    } else {
        bool ok = false;
        for (auto& r : entity["resources"]["custom"]) {
            if (textMember(r, "id") != textMember(cost, "resourceId")) continue;
            if (numberMember(r, "current") < numberMember(cost, "quantity") &&
                !(overrule.permits(restriction::kNoResource) || overrule.permits(restriction::kNoPayment)))
                break;
            r["current"] = static_cast<int>(std::max(0.0, numberMember(r, "current") - numberMember(cost, "quantity")));
            ok = true;
            break;
        }
        if (!ok) {
            result.note = "Not enough of that resource";
            return false;
        }
    }
    return true;
}

// the turn's action (and what it also costs) is spent
void spendAction(OrderedJson& entity, const OrderedJson& card) {
    const std::string actionType = textMember(objectOrEmpty(card, "activation"), "actionType");
    if (!isTrackedSlot(actionType)) return;
    auto mark = [&](const std::string& slot) {
        OrderedJson* turn = anyMember(entity, "turnState") && entity["turnState"].is_object() ? &entity["turnState"] : nullptr;
        if (!turn) return;
        markSlotUsed(*turn, slot);
    };
    mark(actionType);
    const std::string also = textMember(objectOrEmpty(card, "activation"), "alsoCosts");
    if (!also.empty()) mark(also);
}

// the ability's own effects (damage, heal and temp_hp stay with the table's own rolls)
void applyOwnEffects(CharacterDocument& character, const CardUse& use, const ItemCatalog* catalog, const OrderedJson& effects, bool selfAndUnconditional) {
    OrderedJson& entity = character.entity();
    for (const auto& e : effects) {
        const std::string type = textMember(e, "type");
        if (type == "set_flag") {
            if (!entity["conditionMonitor"]["flags"].is_object()) entity["conditionMonitor"]["flags"] = OrderedJson::object();
            entity["conditionMonitor"]["flags"][textMember(e, "flag")] = anyMember(e, "value") ? e["value"] : OrderedJson(nullptr);
        } else if (type == "restore_resource") {
            const std::string id = textMember(e, "resourceId");
            const OrderedJson* amountJson = anyMember(e, "amount");
            const bool full = amountJson && amountJson->is_string() && amountJson->get<std::string>() == "full";
            if (id == "spell_slots") {
                if (full && entity["spellcasting"].is_object()) {
                    for (const char* key : {"slots", "pactSlots"}) {
                        if (!entity["spellcasting"].contains(key) || !entity["spellcasting"][key].is_object()) continue;
                        for (auto& [tier, slot] : entity["spellcasting"][key].items()) {
                            (void)tier;
                            if (slot.is_object()) slot["used"] = 0;
                        }
                    }
                }
            } else {
                for (auto& r : entity["resources"]["custom"]) {
                    if (textMember(r, "id") != id) continue;
                    const double maximum = numberMember(r, "maximum");
                    const double next =
                        full ? maximum
                             : std::min(maximum, numberMember(r, "current") + (amountJson && amountJson->is_number() ? amountJson->get<double>() : 0));
                    r["current"] = static_cast<int>(next);
                }
            }
        } else if (type == "remove_condition" && selfAndUnconditional) {
            removeCondition(entity, textMember(e, "conditionId"));
        } else if (type == "apply_condition" && selfAndUnconditional) {
            const OrderedJson* cond = catalog ? catalog->findCondition(textMember(e, "conditionId"), textMember(entity, "rulesetId")) : nullptr;
            const OrderedJson features = cond ? arrayOrEmpty(*cond, "features") : OrderedJson::array();
            const OrderedJson* duration = anyMember(e, "duration");
            applyCondition(entity, textMember(e, "conditionId"), "ability", features, duration ? *duration : OrderedJson(nullptr));
        } else if (type == "grant_speed" && selfAndUnconditional) {
            grantTemporarySpeed(entity, e);
        } else if (type == "track_effect") {
            addTrackedEffect(entity, e);
        } else if (type == "heal_from_damage_taken") {
            const int turn = static_cast<int>(numberMember(entity, "turnCounter", 0));
            const int from = turn - std::max(0, static_cast<int>(numberMember(e, "turnsBack")));
            double total = 0;
            for (const auto& entry : arrayOrEmpty(entity, "damageLog")) {
                if (numberMember(entry, "turn") >= from) total += numberMember(entry, "amount");
            }
            applyHealing(character, static_cast<int>(std::floor(total * numberMember(e, "fraction"))), use.deathSavesPersist);
        }
        // damage, heal and temp_hp stay with the table's own rolls
    }
}

// outcomes that carry effects wait for the table to say what happened
void awaitOutcomes(OrderedJson& entity, const OrderedJson& featureCopy) {
    std::vector<std::string> keys;
    for (const char* k : {"hit", "miss", "success", "failure"}) {
        const OrderedJson& list = arrayOrEmpty(objectOrEmpty(objectOrEmpty(featureCopy, "outcomes"), k), "effects");
        if (!list.empty()) keys.push_back(k);
    }
    OrderedJson rest = OrderedJson::array();
    for (const auto& p : arrayOrEmpty(entity, "pendingOutcomes")) {
        if (textMember(p, "featureId") != textMember(featureCopy, "id")) rest.push_back(p);
    }
    const bool had = arrayOrEmpty(entity, "pendingOutcomes").size() != rest.size();
    if (!keys.empty()) {
        OrderedJson keyList = OrderedJson::array();
        for (const auto& k : keys) keyList.push_back(k);
        rest.push_back(OrderedJson{{"featureId", textMember(featureCopy, "id")}, {"keys", keyList}});
        entity["pendingOutcomes"] = rest;
    } else if (had) {
        entity["pendingOutcomes"] = rest;
    }
}

// the Attack action under way: started, one attack further, or done
void advanceSequence(OrderedJson& entity, Sequence sequence, const std::optional<std::string>& sequenceId) {
    if (sequence == Sequence::Lead) {
        const int maxAttacks = std::max(1, static_cast<int>(numberMember(objectOrEmpty(entity, "derived"), "attackActionAttacks", 1)));
        if (maxAttacks <= 1) entity["attackSequence"] = nullptr;
        else
            entity["attackSequence"] =
                OrderedJson{{"sequenceId", *sequenceId}, {"actorId", textMember(entity, "id")}, {"maxAttacks", maxAttacks}, {"usedAttacks", 1}};
    } else if (sequence == Sequence::Chained) {
        OrderedJson active = entity["attackSequence"];
        const int used = static_cast<int>(numberMember(active, "usedAttacks")) + 1;
        if (used >= numberMember(active, "maxAttacks")) entity["attackSequence"] = nullptr;
        else {
            active["usedAttacks"] = used;
            entity["attackSequence"] = active;
        }
    }
}

}   // namespace

bool endConcentration(CharacterDocument& character, const ItemCatalog* catalog) {
    OrderedJson& entity = character.entity();
    const OrderedJson* c = anyMember(objectOrEmpty(entity, "spellcasting"), "concentrating");
    if (!c || !c->is_string() || c->get<std::string>().empty()) return false;
    dropConcentration(entity);
    reconcileEntity(character, catalog);
    return true;
}

CardUseResult useActionCard(CharacterDocument& character, const CardUse& use, const ItemCatalog* catalog) {
    CardUseResult result;
    OrderedJson& entity = character.entity();
    // what the person chose to go ahead past; the two older flags are decisions about one restriction each
    mechanics::OverruleSet overrule = use.overrule;
    if (use.bypassSpellPreparation) overrule.add(restriction::kNotPrepared);
    if (use.bypassIncapacitated) overrule.add(restriction::kIncapacitated);
    mechanics::Gate gate(overrule);
    const CardSet set = generateActionCards(character, catalog);
    const OrderedJson* found = findCard(set, use.featureId, use.sourceId);
    if (!found) {
        result.note = "That ability is not available on this character";
        return result;
    }
    const OrderedJson card = *found;   // the entity changes below; the card is a snapshot

    ChosenOption option;
    if (!chooseOption(card, use, entity, catalog, gate, result, option)) return result;
    std::optional<std::string> sequenceId;
    Sequence sequence = Sequence::None;
    if (!settleSequence(card, use, entity, gate, result, sequenceId, sequence)) return result;

    const bool bypassEconomy = use.ritual || sequence == Sequence::Chained;
    OrderedJson cost = nullptr;
    if (!use.ritual) {
        if (option.chosen && anyMember(*option.chosen, "resourceCost") && !(*option.chosen)["resourceCost"].is_null()) cost = (*option.chosen)["resourceCost"];
        else if (anyMember(card, "resourceCost")) cost = card["resourceCost"];
    }
    const OrderedJson* spell = nullptr;
    if (!passChecks(card, use, entity, catalog, cost, bypassEconomy, gate, result, spell)) return result;

    // the ability's own effects, found before anything is spent so an unsupported one refuses the whole use
    const OrderedJson* sourceFeature = sourceFeatureOf(card, entity);
    OrderedJson featureCopy;   // the entity is edited below, so keep our own copy
    if (sourceFeature) featureCopy = *sourceFeature;
    const OrderedJson& effects = arrayOrEmpty(featureCopy, "abilityEffects");
    const OrderedJson& featActivation = objectOrEmpty(featureCopy, "activation");
    const bool selfAndUnconditional =
        !anyMember(featureCopy, "activation") ||
        (textMember(featActivation, "target") == "self" && (!anyMember(featActivation, "requiresSave") || featActivation["requiresSave"].is_null()));
    for (const auto& e : effects) {
        const std::string type = textMember(e, "type");
        const bool unsupported = type == "transform";
        if (unsupported) {
            result.note = "This ability applies an effect (" + type + ") the desktop app cannot apply yet";
            return result;
        }
    }

    if (!payCost(character, use, cost, overrule, result)) return result;

    // from here on nothing refuses: economy, effects, concentration, sequence
    if (!bypassEconomy) spendAction(entity, card);
    if (!effects.empty()) applyOwnEffects(character, use, catalog, effects, selfAndUnconditional);
    if (!featureCopy.is_null()) awaitOutcomes(entity, featureCopy);

    // a concentration spell replaces whatever was being concentrated on (as the character's features change the spell)
    if (spell) {
        const OrderedJson cast = applyOverlays(*spell, "spell", entity);
        if (truthyMember(cast, "concentration")) {
            dropConcentration(entity);
            beginConcentrationOn(entity, cast);
        }
    }
    advanceSequence(entity, sequence, sequenceId);

    // Action Surge and the like: one more action this turn (only counted while a turn is being tracked)
    if (dnd5e::givesExtraAction(use.featureId)) {
        if (entity.contains("turnState") && entity["turnState"].is_object())
            entity["turnState"]["extraActions"] = static_cast<int>(numberMember(entity["turnState"], "extraActions")) + 1;
    }

    if (option.replacesForm)
        endWildShape(character, catalog);   // the beast's own hit points go with the form; the druid's wait underneath, as at any end of a form
    if (!option.transformFormId.empty()) startWildShape(character, option.transformFormId, catalog);
    reconcileEntity(character, catalog);
    result.used = true;
    result.overruled = gate.overruled();
    result.note = "Used " + textMember(card, "name");
    return result;
}

void resetTurnEconomy(OrderedJson& entity) {
    OrderedJson* turn = anyMember(entity, "turnState") && entity["turnState"].is_object() ? &entity["turnState"] : nullptr;
    if (!turn) return;
    (*turn)["actionUsed"] = false;
    (*turn)["bonusActionUsed"] = false;
    (*turn)["reactionUsed"] = false;
    turn->erase("extraActions");   // Action Surge's action is this turn's only
    if (turn->contains("custom") && (*turn)["custom"].is_object()) {
        for (auto& [name, used] : (*turn)["custom"].items()) used = false;
    }
}

void applyConditionTo(OrderedJson& entity, const std::string& conditionId, const std::string& sourceId, const OrderedJson& features,
                      const OrderedJson& duration) {
    applyCondition(entity, conditionId, sourceId, features, duration);
}

void removeConditionFrom(OrderedJson& entity, const std::string& conditionId) { removeCondition(entity, conditionId); }

}   // namespace grimoire
