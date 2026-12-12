#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/Companion.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/FormulaScope.h"
#include "core/ruleset/dnd5e/rules/HeroicInspiration.h"
#include "core/ruleset/dnd5e/rules/Marks.h"
#include "core/ruleset/dnd5e/rules/ResourceGift.h"
#include "core/ruleset/dnd5e/rules/Summons.h"
#include "core/ruleset/dnd5e/rules/Transformation.h"
#include "core/mechanics/Recharge.h"
#include "core/mechanics/Timed.h"
#include "core/ruleset/dnd5e/ConditionLayout.h"
#include "core/ruleset/dnd5e/Restrictions.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace grimoire {

namespace {

OrderedJson& resources(CharacterDocument& c) { return c.entity()["resources"]; }

// hit dice: the legacy single pool, or the named pools
struct Pool {
    int die = 0, total = 0, remaining = 0;
};

std::vector<Pool> poolsOf(const OrderedJson& hitDice) {
    std::vector<Pool> out;
    auto p = hitDice.find("pools");
    if (p != hitDice.end() && p->is_array()) {
        for (const auto& pool : *p) out.push_back({intMember(pool, "die"), intMember(pool, "total"), intMember(pool, "remaining")});
    } else {
        out.push_back({intMember(hitDice, "die"), intMember(hitDice, "total"), intMember(hitDice, "remaining")});
    }
    return out;
}

bool hasPools(const OrderedJson& hitDice) {
    auto p = hitDice.find("pools");
    return p != hitDice.end() && p->is_array();
}

void writePools(OrderedJson& hitDice, const std::vector<Pool>& pools) {
    if (hasPools(hitDice)) {
        for (size_t i = 0; i < pools.size() && i < hitDice["pools"].size(); ++i) {
            hitDice["pools"][i]["remaining"] = pools[i].remaining;
        }
        int sum = 0;
        for (const auto& p : pools) sum += p.remaining;
        hitDice["remaining"] = sum;
    } else {
        hitDice["remaining"] = pools.empty() ? 0 : pools.front().remaining;
    }
}

bool dieAvailable(const std::vector<Pool>& pools, int die) {
    return std::any_of(pools.begin(), pools.end(), [&](const Pool& p) { return p.die == die && p.remaining > 0; });
}

// spendFromHitDicePools: which die one spend draws from, or nothing when the choice is ambiguous or invalid
std::optional<int> resolveSpendDie(const OrderedJson& hitDice, std::optional<int> dieSize) {
    std::vector<Pool> spendable;
    for (const auto& p : poolsOf(hitDice)) {
        if (p.remaining > 0) spendable.push_back(p);
    }
    if (spendable.empty()) return std::nullopt;
    if (dieSize) return dieAvailable(spendable, *dieSize) ? dieSize : std::nullopt;
    return spendable.size() == 1 ? std::optional<int>(spendable.front().die) : std::nullopt;
}

// the die a spend draws from when none of it need be left (the person is going ahead anyway): a named die that the character has, or the only one it has
std::optional<int> resolveSpendDieAnyway(const OrderedJson& hitDice, std::optional<int> dieSize) {
    const std::vector<Pool> all = poolsOf(hitDice);
    std::vector<int> dice;
    for (const auto& p : all) {
        if (p.die > 0 && std::find(dice.begin(), dice.end(), p.die) == dice.end()) dice.push_back(p.die);
    }
    if (dieSize) return std::find(dice.begin(), dice.end(), *dieSize) != dice.end() ? dieSize : std::nullopt;
    return dice.size() == 1 ? std::optional<int>(dice.front()) : std::nullopt;
}

int bumpedDie(int die, int tier) {
    int d = die;
    for (int i = 0; i < tier; ++i) {
        if (d < 12) d += 2;
    }
    return d;
}

} // namespace

// ── entitlement bookkeeping (src/engine/entitlements.ts) ───────────────────────────────────────────────────────────────────

namespace {

std::vector<std::string> ownedClassIds(const OrderedJson& entity) {
    std::vector<std::string> ids;
    const OrderedJson& identity = entity["identity"];
    if (identity.contains("classes") && identity["classes"].is_array() && !identity["classes"].empty()) {
        for (const auto& c : identity["classes"]) ids.push_back(textMember(c, "classId"));
    } else if (!textMember(identity, "classId").empty()) {
        ids.push_back(textMember(identity, "classId"));
    }
    return ids;
}

bool sameStringSet(const OrderedJson& a, const std::vector<std::string>& b) {
    if (!a.is_array() || a.size() != b.size()) return false;
    std::set<std::string> left, right(b.begin(), b.end());
    for (const auto& x : a) left.insert(x.is_string() ? x.get<std::string>() : std::string());
    return left == right;
}

// A spell or cantrip granted by hand is attributed to the one class that has it on its list, when exactly one of the character's does.
void reclassifyManualSpellSources(OrderedJson& entity, const ItemCatalog* items) {
    if (!entity.contains("entitlements") || !entity["entitlements"].is_array() || entity["entitlements"].empty()) return;
    OrderedJson& records = entity["entitlements"];
    bool anyManual = false;
    for (const auto& r : records) {
        const std::string kind = textMember(r, "kind");
        if ((kind == "spell_access" || kind == "cantrip_access") && textMember(r, "sourceKind") == "manual") anyManual = true;
    }
    if (!anyManual) return;
    const auto owned = ownedClassIds(entity);
    if (owned.empty()) return;
    const std::string ruleset = textMember(entity, "rulesetId");
    for (auto& r : records) {
        const std::string kind = textMember(r, "kind");
        if (textMember(r, "sourceKind") != "manual" || (kind != "spell_access" && kind != "cantrip_access")) continue;
        const OrderedJson* spell = items ? items->findSpell(textMember(r, "key"), ruleset) : nullptr;
        std::vector<std::string> candidates;
        if (spell && spell->contains("classes") && (*spell)["classes"].is_array()) {
            for (const auto& c : (*spell)["classes"]) {
                if (c.is_string() && std::find(owned.begin(), owned.end(), c.get<std::string>()) != owned.end()) candidates.push_back(c.get<std::string>());
            }
        }
        if (candidates.size() == 1) {
            r["sourceKind"] = "class";
            r["sourceId"] = candidates.front();
            r.erase("ambiguousClassIds");
        } else if (candidates.size() >= 2) {
            if (sameStringSet(r.contains("ambiguousClassIds") ? r["ambiguousClassIds"] : OrderedJson(), candidates)) continue;
            OrderedJson list = OrderedJson::array();
            for (const auto& c : candidates) list.push_back(c);
            r["ambiguousClassIds"] = list;
        }
    }
}

} // namespace

// One-time migration of a character saved before entitlements existed, then the spell reclassification.
void initializeEntitlementInputs(OrderedJson& entity, const ItemCatalog* items) {
    auto versionIt = entity.find("entitlementInputsVersion");
    if (versionIt != entity.end() && versionIt->is_number() && versionIt->get<int>() == 1) {
        reclassifyManualSpellSources(entity, items);
        return;
    }
    OrderedJson records = entity.contains("entitlements") && entity["entitlements"].is_array() ? entity["entitlements"] : OrderedJson::array();
    const OrderedJson previous = entity.contains("effectGrantedProficiencies") && entity["effectGrantedProficiencies"].is_object()
                                     ? entity["effectGrantedProficiencies"]
                                     : OrderedJson::object();
    auto listHas = [](const OrderedJson& list, const std::string& key) {
        if (!list.is_array()) return false;
        for (const auto& x : list) {
            if (x.is_string() && x.get<std::string>() == key) return true;
        }
        return false;
    };
    auto add = [&](const char* kind, const OrderedJson& keys, const char* derivedKey) {
        if (!keys.is_array()) return;
        const OrderedJson derived = previous.contains(derivedKey) ? previous[derivedKey] : OrderedJson::array();
        for (const auto& k : keys) {
            if (!k.is_string()) continue;
            const std::string key = k.get<std::string>();
            if (listHas(derived, key)) continue;
            bool exists = false;
            for (const auto& r : records) exists = exists || (textMember(r, "kind") == kind && textMember(r, "key") == key);
            if (!exists) records.push_back(OrderedJson{{"kind", kind}, {"key", key}, {"sourceKind", "manual"}});
        }
    };
    const OrderedJson none = OrderedJson::array();
    const OrderedJson& prof = entity.contains("proficiencies") && entity["proficiencies"].is_object() ? entity["proficiencies"] : OrderedJson::object();
    add("armor_proficiency", prof.contains("armor") ? prof["armor"] : none, "armor");
    add("weapon_proficiency", prof.contains("weapons") ? prof["weapons"] : none, "weapons");
    add("tool_proficiency", prof.contains("tools") ? prof["tools"] : none, "tools");
    add("language", prof.contains("languages") ? prof["languages"] : none, "languages");
    if (entity.contains("skills") && entity["skills"].is_object() && entity["skills"].contains("skills")) {
        const OrderedJson derivedSkills = previous.contains("skills") ? previous["skills"] : OrderedJson::array();
        for (const auto& [name, skill] : entity["skills"]["skills"].items()) {
            auto addSkill = [&](const char* kind) {
                if (listHas(derivedSkills, name)) return;
                for (const auto& r : records) {
                    if (textMember(r, "kind") == kind && textMember(r, "key") == name) return;
                }
                records.push_back(OrderedJson{{"kind", kind}, {"key", name}, {"sourceKind", "manual"}});
            };
            if (truthyMember(skill, "trained")) addSkill("skill_proficiency");
            if (truthyMember(skill, "expertise")) addSkill("skill_expertise");
        }
    }
    const OrderedJson* sc = entity.contains("spellcasting") && entity["spellcasting"].is_object() ? &entity["spellcasting"] : nullptr;
    add("spell_access", sc && sc->contains("known") ? (*sc)["known"] : none, "spells");
    add("cantrip_access", sc && sc->contains("cantrips") ? (*sc)["cantrips"] : none, "cantrips");
    entity["entitlements"] = records;
    entity["entitlementInputsVersion"] = 1;
    entity.erase("effectGrantedProficiencies");
    reclassifyManualSpellSources(entity, items);
}

// recomputeResourceMaximums: maxima follow their upgrade records; spent amounts are kept
void recomputeResourceMaximums(OrderedJson& entity) {
    OrderedJson& res = entity["resources"];
    if (res.contains("custom") && res["custom"].is_array()) {
        std::set<std::string> ids;
        for (const auto& r : res["custom"]) ids.insert(textMember(r, "id"));
        OrderedJson kept = OrderedJson::array();
        bool entitlementsChanged = false;
        if (entity.contains("entitlements") && entity["entitlements"].is_array()) {
            for (const auto& e : entity["entitlements"]) {
                if (textMember(e, "kind") != "resource_upgrade" || ids.count(textMember(e, "key"))) kept.push_back(e);
                else entitlementsChanged = true;
            }
            if (entitlementsChanged) entity["entitlements"] = kept;
        }
        for (auto& r : res["custom"]) {
            double contributed = 0;
            bool any = false;
            for (const auto& e : kept) {
                if (textMember(e, "kind") == "resource_upgrade" && textMember(e, "key") == textMember(r, "id")) {
                    any = true;
                    contributed += e.contains("amount") && e["amount"].is_number() ? e["amount"].get<double>() : 0;
                }
            }
            const bool hasBase = r.contains("baseMaximum") && r["baseMaximum"].is_number();
            if (!any && !hasBase) continue;
            const double oldMax = numberMember(r, "maximum", 0.0), oldCur = numberMember(r, "current", 0.0);
            const double base = hasBase ? r["baseMaximum"].get<double>() : std::max(0.0, oldMax - contributed);
            const double maximum = std::max(0.0, base + contributed);
            const double spent = std::max(0.0, oldMax - oldCur);
            const double current = std::max(0.0, std::min(maximum, maximum - spent));
            if (hasBase && base == r["baseMaximum"].get<double>() && maximum == oldMax && current == oldCur) continue;
            r["baseMaximum"] = static_cast<int>(base);
            r["maximum"] = static_cast<int>(maximum);
            r["current"] = static_cast<int>(current);
        }
    }
}

// ── the end-of-change recompute ──────────────────────────────────────────────────────────────────────────────────────────

// the character's own Constitution modifier: with the beast form set aside, and, for `withGear` false, also without its worn items and conditions
int ownConModifier(const CharacterDocument& character, const ItemCatalog* items, bool withGear) {
    CharacterDocument own = character;
    OrderedJson& e = own.entity();
    if (e.contains("wildShapeState") && e["wildShapeState"].is_object()) e["wildShapeState"]["active"] = false;
    if (!withGear) {
        if (e.contains("inventory") && e["inventory"].is_object()) e["inventory"]["equipped"] = OrderedJson::array();
        e["conditions"] = OrderedJson::array();
    }
    const NativeDerived nd = recomputeDerived(own, items);
    return abilityModifier(nd.abilityScores.contains("con") && nd.abilityScores["con"].is_number() ? nd.abilityScores["con"].get<int>() : 10);
}

// shortcut: characters only, and every level counts Constitution (a homebrew class whose hit points use another ability is counted as
// Constitution), as on the phone; upgrade when hit dice per class carry their ability.
void followConModifier(CharacterDocument& character, const ItemCatalog* items) {
    OrderedJson& entity = character.entity();
    if (textMember(entity, "kind") != "character" || !entity.contains("resources") || !entity["resources"].is_object()) return;
    OrderedJson& res = entity["resources"];
    if (!res.contains("hp") || !res["hp"].is_object()) return;
    const int mod = ownConModifier(character, items, true);
    OrderedJson& hp = res["hp"];
    const OrderedJson* applied = hp.contains("conModApplied") && hp["conModApplied"].is_number() ? &hp["conModApplied"] : nullptr;
    if (applied && applied->get<int>() == mod) return;
    const int from = applied ? applied->get<int>() : ownConModifier(character, items, false);
    const int level = characterLevel(entity);
    const int delta = level > 0 ? (mod - from) * level : 0;
    if (delta != 0) {
        const int maximum = std::max(1, intMember(hp, "maximum") + delta);
        hp["maximum"] = maximum;
        hp["current"] = std::min(maximum, std::max(0, intMember(hp, "current") + delta));
    }
    hp["conModApplied"] = mod;
}

namespace {

// turns each condition a feature ties to a share of the hit point maximum on or off, as the current hit points stand
void syncHpThresholdConditions(OrderedJson& entity) {
    const OrderedJson& res = entity["resources"];   // read before the loop only: a condition it applies adds members, which moves them all
    if (res.contains("hp") && res["hp"].is_object() && entity.contains("features") && entity["features"].is_array()) {
        const int maximum = intMember(res["hp"], "maximum", 0);
        const int current = intMember(res["hp"], "current", 0);
        const double percent = maximum > 0 ? (100.0 * current / maximum) : 0.0;
        // a plain copy, not a reference: applyConditionTo/removeConditionFrom below reassign entity["features"]
        // wholesale (to append/remove a condition's own granted features), which would invalidate an iterator over
        // the live array mid-loop -- iterating a snapshot taken once, before any of those calls, avoids that
        const OrderedJson entitySnapshotFeatures = entity["features"];
        for (const auto& feature : entitySnapshotFeatures) {
            if (!feature.contains("activationHpThreshold") || !feature["activationHpThreshold"].is_object()) continue;
            const OrderedJson& th = feature["activationHpThreshold"];
            const std::string conditionId = textMember(th, "conditionId");
            if (conditionId.empty()) continue;
            const int threshold = intMember(th, "percent", 0);
            const bool atOrAbove = textMember(th, "direction") == "at_or_above";
            const bool shouldBeActive = atOrAbove ? percent >= threshold : percent <= threshold;
            const std::string sourceId = textMember(feature, "id") + "_hp_threshold";
            if (shouldBeActive) {
                applyConditionTo(entity, conditionId, sourceId, OrderedJson::array(), nullptr);
            } else {
                // only ever turns off a condition THIS feature itself turned on -- the same id active for an
                // unrelated reason (a trap's poison, another feature's own aura) must never be touched here
                bool ownedByUs = false;
                if (entity.contains("conditionMonitor") && entity["conditionMonitor"].contains("active") && entity["conditionMonitor"]["active"].is_array()) {
                    for (const auto& active : entity["conditionMonitor"]["active"]) {
                        if (textMember(active, "id") == conditionId && textMember(active, "sourceId") == sourceId) {
                            ownedByUs = true;
                            break;
                        }
                    }
                }
                if (ownedByUs) removeConditionFrom(entity, conditionId);
            }
        }
    }
}

// syncFormulaResources: pools that follow an ability modifier or the level
void syncFormulaResources(OrderedJson& entity, const NativeDerived& nd, int level) {
    OrderedJson& res = entity["resources"];
    if (res.contains("custom") && res["custom"].is_array()) {
        for (auto& r : res["custom"]) {
            const std::string ability = textMember(r, "perAbilityModifier");
            const double perLevel = r.contains("perLevel") && r["perLevel"].is_number() ? r["perLevel"].get<double>() : 0;
            int target = -1;
            if (r.contains("maxFormula") && r["maxFormula"].is_string()) {
                // a formula that cannot be worked out (or comes to dice) leaves the maximum where it was
                const auto value = evaluateFormula(r["maxFormula"].get<std::string>(), formulaInputsFrom(entity, nd.abilityScores));
                // a result past 10000 is a mistake in the formula, not a number of uses: the maximum stays where it was
                if (value && value->isPlainNumber() && value->flat < 10000) target = std::max(0, static_cast<int>(std::floor(value->flat)));
            } else if (!ability.empty() && nd.abilityScores.contains(ability)) {
                target = std::max(1, abilityModifier(nd.abilityScores[ability].get<int>()));
            } else if (perLevel != 0) {
                target = std::max(0, static_cast<int>(perLevel * level));
            }
            if (target < 0 || intMember(r, "maximum") == target) continue;
            const int spent = std::max(0, intMember(r, "maximum") - intMember(r, "current"));
            r["maximum"] = target;
            r["baseMaximum"] = target;
            r["current"] = std::max(0, target - spent);
        }
    }
}

// a Free Edit or DM override of a custom resource's current or maximum, over what the passes before it worked out
void syncResourceOverrides(OrderedJson& entity, const std::map<std::string, std::pair<int, int>>& resourceSnapshot) {
    OrderedJson& res = entity["resources"];
    if (res.contains("custom") && res["custom"].is_array()) {
        auto resolveOverride = [&](const std::string& stat, int base) -> std::optional<int> {
            for (const char* key : {"characterOverrides", "dmOverrides"}) {
                if (!entity.contains(key) || !entity[key].is_array()) continue;
                for (auto& o : entity[key]) {
                    if (!truthyMember(o, "active") || textMember(o, "stat") != stat) continue;
                    if (textMember(o, "operation") == "add") {
                        const int resolved = base + static_cast<int>(numberMember(o, "value", 0.0));
                        o["operation"] = "set";
                        o["value"] = resolved;
                        return resolved;
                    }
                    return static_cast<int>(numberMember(o, "value", 0.0));
                }
            }
            return std::nullopt;
        };
        for (auto& r : res["custom"]) {
            const std::string id = textMember(r, "id");
            if (id.empty()) continue;
            const auto snap = resourceSnapshot.find(id);
            const int baseMax = snap != resourceSnapshot.end() ? snap->second.second : intMember(r, "maximum");
            const int baseCur = snap != resourceSnapshot.end() ? snap->second.first : intMember(r, "current");
            if (const auto v = resolveOverride("resource." + id + ".maximum", baseMax)) r["maximum"] = *v;
            if (const auto v = resolveOverride("resource." + id + ".current", baseCur)) r["current"] = *v;
        }
    }
}

}   // namespace

void reconcileEntity(CharacterDocument& character, const ItemCatalog* items) {
    OrderedJson& entity = character.entity();
    const int level = character.level();

    // first: this adds members to the entity, which moves every reference into it
    initializeEntitlementInputs(entity, items);
    // `resources` is looked up again at each use below, never held across a pass: the hit point conditions add members to the character and the
    // summons pass can remove one, and either moves the member a reference points at

    // a snapshot of every custom resource's current/maximum as this reconcile actually found them -- the basis an
    // "add" resource override (further down) applies onto. Taken before any pass below touches them: recomputeResourceMaximums
    // and syncFormulaResources can each transiently recompute "current" from a "spent" amount derived from whatever
    // "maximum" happened to be left over from a PRIOR reconcile (e.g. a "set" override from an earlier call), which
    // is not the same thing as "the value as the player/DM last actually left it." Anchoring "add" to this snapshot
    // instead of a live re-read after those passes keeps repeated reconciles from drifting the result.
    std::map<std::string, std::pair<int, int>> resourceSnapshot;   // id -> {current, maximum}
    if (const OrderedJson& res = entity["resources"]; res.contains("custom") && res["custom"].is_array()) {
        for (const auto& r : res["custom"]) {
            const std::string id = textMember(r, "id");
            if (!id.empty()) resourceSnapshot[id] = {intMember(r, "current"), intMember(r, "maximum")};
        }
    }

    recomputeResourceMaximums(entity);

    // a companion's hit point maximum follows the owner's current level, same "recompute at the chokepoint" approach (G08)
    syncCompanionFromOwner(entity, level);

    // syncProficiencyResources: a pool that follows the proficiency bonus
    if (OrderedJson& res = entity["resources"]; res.contains("custom") && res["custom"].is_array()) {
        const int pb = proficiencyBonusForLevel(level);
        for (auto& r : res["custom"]) {
            if (!truthyMember(r, "perProficiencyBonus") || r.contains("maxFormula")) continue;   // a formula is the maximum's one rule
            if (intMember(r, "maximum") == pb) continue;
            const int spent = std::max(0, intMember(r, "maximum") - intMember(r, "current"));
            r["maximum"] = pb;
            r["baseMaximum"] = pb;
            r["current"] = std::max(0, pb - spent);
        }
    }

    syncTransformation(entity);   // a homebrew form whose feature went ends, before its numbers are worked out (core/ruleset/dnd5e/rules/Transformation)
    const NativeDerived nd = recomputeDerived(character, items);

    // the maximum-hit-point bonus: only the difference from what is already accounted for is applied
    if (OrderedJson& res = entity["resources"]; res.contains("hp") && res["hp"].is_object()) {
        OrderedJson& hp = res["hp"];
        const int applied = intMember(hp, "bonusApplied", 0);
        if (nd.maxHpBonus != applied) {
            const int delta = nd.maxHpBonus - applied;
            const int maximum = std::max(1, intMember(hp, "maximum") + delta);
            const int current = delta > 0 ? intMember(hp, "current") + delta : std::min(intMember(hp, "current"), maximum);
            hp["maximum"] = maximum;
            hp["current"] = current;
            hp["bonusApplied"] = nd.maxHpBonus;
        }
    }

    followConModifier(character, items);

    // syncHpThresholdConditions: a feature can declare `activationHpThreshold` (built from a trait's "Activate a
    // condition as HP crosses a percentage" field, see Homebrew.cpp's layerAdvanced and TraitAdvanced.qml) to turn a
    // named condition on or off as current HP crosses an author-chosen percentage of maximum, in either direction.
    // HP isn't visible to EffectPipeline.cpp at all -- effect resolution has no concept of current/max HP -- so this
    // can't be an ordinary effect; it has to be resolved here, right after HP is finalized for this reconcile pass
    // (immediately above), the same "one more small pass over entity, piggybacked on this chokepoint" approach
    // already used for the proficiency-bonus-pool resync and syncCompanionFromOwner earlier in this function.
    // applyConditionTo/removeConditionFrom are themselves idempotent (a no-op if the condition is already in the
    // state being asked for), so calling this on every reconcile, not just when HP actually changes, is safe.
    syncHpThresholdConditions(entity);

    syncFormulaResources(entity, nd, level);

    // summons (core/ruleset/dnd5e/rules/Summons): one whose feature is gone goes, the maximums follow their formulas
    syncSummons(entity, formulaInputsFrom(entity, nd.abilityScores));

    // skills, proficiency lists and granted spells follow what is granted now
    if (entity.contains("skills") && entity["skills"].is_object() && entity["skills"].contains("skills")) {
        // a skill the recompute gave an entry (a pack's, once granted) is kept on the sheet from now on
        for (auto it = nd.skillChecks.begin(); it != nd.skillChecks.end(); ++it) {
            if (entity["skills"]["skills"].contains(it.key())) continue;
            entity["skills"]["skills"][it.key()] =
                OrderedJson{{"ability", textMember(it.value(), "ability")}, {"trained", false}, {"expertise", false}, {"bonus", nullptr}};
        }
        for (auto& [name, skill] : entity["skills"]["skills"].items()) {
            auto f = nd.skillFlags.find(name);
            if (f == nd.skillFlags.end()) continue;
            const bool trained = f->at("trained").get<bool>(), expertise = f->at("expertise").get<bool>();
            if (truthyMember(skill, "trained") != trained || truthyMember(skill, "expertise") != expertise) {
                skill["trained"] = trained;
                skill["expertise"] = expertise;
            }
        }
    }
    if (entity.contains("proficiencies") && entity["proficiencies"].is_object()) {
        entity["proficiencies"]["tools"] = nd.toolProficiencies;
        entity["proficiencies"]["weapons"] = nd.weaponProficiencies;
        entity["proficiencies"]["armor"] = nd.armorProficiencies;
        entity["proficiencies"]["languages"] = nd.languages;
    }
    if (entity.contains("spellcasting") && entity["spellcasting"].is_object()) {
        entity["spellcasting"]["known"] = nd.grantedSpells;
        entity["spellcasting"]["cantrips"] = nd.grantedCantrips;
    }

    // syncResourceOverrides: "resource.<id>.current"/".maximum" (Free Edit) always wins over whatever the passes
    // above computed (an upgrade entitlement, a perAbilityModifier/perLevel formula, the proficiency-bonus sync) --
    // resolved here instead of EffectPipeline.cpp's own withOverride/overrideByStat, because a custom resource's
    // current/maximum were never part of what that function computes into `effective`/`all` in the first place.
    // Runs last in this function so it always has final say.
    //
    // "add" is resolved against this reconcile's own starting snapshot (above) and then REWRITTEN in place into an
    // equivalent "set" on the stored override record itself -- unlike an ability score's "effective[ab]", a
    // resource's stored current/maximum is itself subject to other resyncs just above (recomputeResourceMaximums'
    // own "spent" bookkeeping, keyed off whatever current/maximum a PRIOR reconcile left behind) that can leave it
    // in a transient, overridden-already state. Leaving "add" live would keep re-adding the same delta on every
    // subsequent reconcile, drifting the resource further every time a character sheet simply reopens. Converting
    // it to a "set" the first time it resolves makes it a stable, one-time correction, which is what re-adding onto
    // a quantity whose own history already includes earlier spends/overrides actually has to mean in practice.
    syncResourceOverrides(entity, resourceSnapshot);

    if (nd.exact()) entity["derived"] = nd.derived;
}

// ── hit dice ─────────────────────────────────────────────────────────────────────────────────────────────────────────────

int hitDiceRecoveryBudget(const CharacterDocument& character, bool restoreAll) {
    const OrderedJson& hitDice = character.entity()["resources"]["hitDice"];
    if (restoreAll) return intMember(hitDice, "total");
    return std::max(1, character.level() / 2);
}

bool hitDiceRecoveryNeedsAllocation(const CharacterDocument& character, bool restoreAll) {
    const auto pools = poolsOf(character.entity()["resources"]["hitDice"]);
    int expendedPools = 0, totalExpended = 0;
    for (const auto& p : pools) {
        if (p.total > p.remaining) {
            ++expendedPools;
            totalExpended += p.total - p.remaining;
        }
    }
    if (expendedPools <= 1) return false;
    return hitDiceRecoveryBudget(character, restoreAll) < totalExpended;
}

std::vector<int> spendableHitDieSizes(const CharacterDocument& character) {
    std::vector<int> sizes;
    for (const auto& p : poolsOf(character.entity()["resources"]["hitDice"])) {
        if (p.remaining > 0) sizes.push_back(p.die);
    }
    std::sort(sizes.begin(), sizes.end(), std::greater<int>());
    return sizes;
}

int hitDieFaces(const CharacterDocument& character, std::optional<int> dieSize, const ItemCatalog* items) {
    const OrderedJson& hitDice = character.entity()["resources"]["hitDice"];
    const int tier = hitDieTierOf(character, items);
    if (dieSize) return bumpedDie(*dieSize, tier);
    if (!hasPools(hitDice)) return bumpedDie(intMember(hitDice, "die"), tier);
    const auto sizes = spendableHitDieSizes(character);
    return bumpedDie(sizes.empty() ? intMember(hitDice, "die") : sizes.front(), tier);
}

namespace {

// validateHitDiceAllocation: every rule is a refusal, never a repair
bool validAllocation(const OrderedJson& hitDice, int budget, const std::vector<HitDiceRecovery>& allocation) {
    const auto pools = poolsOf(hitDice);
    std::set<int> seen;
    int requested = 0;
    for (const auto& entry : allocation) {
        if (entry.recover < 0) return false;
        if (!seen.insert(entry.dieSize).second) return false;
        auto pool = std::find_if(pools.begin(), pools.end(), [&](const Pool& p) { return p.die == entry.dieSize; });
        if (pool == pools.end()) return false;
        if (entry.recover > pool->total - pool->remaining) return false;
        requested += entry.recover;
    }
    return requested <= budget;
}

void restoreHitDice(OrderedJson& hitDice, int count, const std::optional<std::vector<HitDiceRecovery>>& allocation) {
    std::vector<Pool> pools = poolsOf(hitDice);
    if (allocation) {
        for (auto& p : pools) {
            for (const auto& a : *allocation) {
                if (a.dieSize == p.die) p.remaining += a.recover;
            }
        }
        writePools(hitDice, pools);
        return;
    }
    if (!hasPools(hitDice)) {
        const int total = intMember(hitDice, "total");
        hitDice["remaining"] = std::min(total, intMember(hitDice, "remaining") + count);
        return;
    }
    int toRestore = count;
    for (auto& p : pools) {
        if (toRestore <= 0) break;
        const int restore = std::min(p.total - p.remaining, toRestore);
        toRestore -= restore;
        p.remaining += restore;
    }
    writePools(hitDice, pools);
}

void rechargeSlotPool(OrderedJson& slots) {
    if (!slots.is_object()) return;
    for (const char* tier : {"1", "2", "3", "4", "5", "6", "7", "8", "9"}) {
        if (slots.contains(tier) && slots[tier].is_object()) slots[tier]["used"] = 0;
        else slots[tier] = OrderedJson{{"used", 0}};   // the phone app writes { ...undefined, used: 0 } for a tier it lacks
    }
}

// A pact pool with slots on the character, or a class that has a pact-magic table (warlock and its homebrew relatives).
bool isPactCaster(const OrderedJson& entity, const ItemCatalog* items) {
    if (entity.contains("spellcasting") && entity["spellcasting"].is_object()) {
        auto p = entity["spellcasting"].find("pactSlots");
        if (p != entity["spellcasting"].end() && p->is_object()) {
            for (const auto& [tier, slot] : p->items()) {
                (void)tier;
                if (slot.is_object() && intMember(slot, "total") > 0) return true;
            }
        }
    }
    const OrderedJson& identity = entity["identity"];
    std::vector<std::pair<std::string, std::string>> classes;   // classId, subclassId
    if (identity.contains("classes") && identity["classes"].is_array() && !identity["classes"].empty()) {
        for (const auto& c : identity["classes"]) classes.emplace_back(textMember(c, "classId"), textMember(c, "subclassId"));
    } else {
        classes.emplace_back(textMember(identity, "classId"), textMember(identity, "subclassId"));
    }
    for (const auto& [classId, subclassId] : classes) {
        if (isPactClass(classId, subclassId, items)) return true;
    }
    return false;
}

// how a pool's recharge rule reads here (core/mechanics/Recharge.h): "dawn:2d4" gives back that many, "turn:5-6" is rolled for on a d6
const mechanics::RechargePolicy& rechargePolicy() {
    static const mechanics::RechargePolicy policy{{{"dawn", mechanics::Detail::Amount}, {"turn", mechanics::Detail::Roll}}, 6};
    return policy;
}

} // namespace

// Ends concentration (concentration.ts dropConcentration): the features the spell gave go, and the spell, its duration and the flag are cleared.
void dropConcentration(OrderedJson& entity) {
    if (!entity.contains("spellcasting") || !entity["spellcasting"].is_object()) return;
    OrderedJson& sc = entity["spellcasting"];
    const auto c = sc.find("concentrating");
    if (c == sc.end() || !c->is_string() || c->get<std::string>().empty()) return;
    const std::string dropped = c->get<std::string>();
    OrderedJson features = OrderedJson::array();
    if (entity.contains("features") && entity["features"].is_array()) {
        for (const auto& f : entity["features"]) {
            const OrderedJson source = f.contains("source") && f["source"].is_object() ? f["source"] : OrderedJson::object();
            if (!(textMember(source, "kind") == "spell" && textMember(source, "refId") == dropped)) features.push_back(f);
        }
    }
    entity["features"] = features;
    sc["concentrating"] = nullptr;
    sc.erase("concentratingDuration");
    if (!entity["conditionMonitor"].is_object()) entity["conditionMonitor"] = OrderedJson::object();
    if (!entity["conditionMonitor"]["flags"].is_object()) entity["conditionMonitor"]["flags"] = OrderedJson::object();
    entity["conditionMonitor"]["flags"]["concentrating"] = false;
}

RestResult takeRest(CharacterDocument& character, RestKind kind, const ItemCatalog* items, const std::optional<std::vector<HitDiceRecovery>>& allocation,
                    bool restoreAllHitDice) {
    RestResult result;
    OrderedJson& entity = character.entity();
    OrderedJson& res = entity["resources"];

    // Whether the rest is taken or refused, the phone app clears outcomes still waiting on the table and recomputes afterwards.
    auto settle = [&] {
        if (entity.contains("pendingOutcomes") && entity["pendingOutcomes"].is_array() && !entity["pendingOutcomes"].empty()) {
            entity["pendingOutcomes"] = OrderedJson::array();
        }
        reconcileEntity(character, items);
    };

    if (kind == RestKind::Short) {
        for (auto& r : res["custom"]) mechanics::recharge(r, {"short_rest"}, rechargePolicy(), nullptr);
        // only pact casters recover slots on a short rest: their pact pool when they have one, otherwise (an older save) their slots
        if (entity.contains("spellcasting") && entity["spellcasting"].is_object() && isPactCaster(entity, items)) {
            OrderedJson& sc = entity["spellcasting"];
            if (sc.contains("pactSlots") && sc["pactSlots"].is_object()) rechargeSlotPool(sc["pactSlots"]);
            else rechargeSlotPool(sc["slots"]);
        }
        endMarksAtRest(entity, false);
        endGiftsAtRest(entity, false);
        result.changed = true;
        result.note = "Short rest taken";
    } else {
        // refuse the whole rest, with nothing applied, when the hit dice choice is missing or not legal
        const int budget = hitDiceRecoveryBudget(character, restoreAllHitDice);
        if (allocation) {
            if (!validAllocation(res["hitDice"], budget, *allocation)) {
                result.refused = true;
                result.note = "That hit dice choice is not allowed";
                settle();
                return result;
            }
        } else if (hitDiceRecoveryNeedsAllocation(character, restoreAllHitDice)) {
            result.refused = true;
            result.note = "Choose which hit dice to recover first";
            settle();
            return result;
        }

        OrderedJson& hp = res["hp"];
        hp["current"] = hp["maximum"];
        hp["temp"] = 0;
        {
            // reset in place: a member the app does not know of the same record stays
            if (!res.contains("deathSaves") || !res["deathSaves"].is_object()) res["deathSaves"] = OrderedJson::object();
            OrderedJson& saves = res["deathSaves"];
            saves["successes"] = 0;
            saves["failures"] = 0;
            saves["stable"] = false;
        }

        for (auto& r : res["custom"]) mechanics::recharge(r, {"short_rest", "long_rest"}, rechargePolicy(), nullptr);   // a long rest has the short rest in it

        restoreHitDice(res["hitDice"], budget, allocation);

        if (entity.contains("spellcasting") && entity["spellcasting"].is_object()) {
            OrderedJson& sc = entity["spellcasting"];
            rechargeSlotPool(sc["slots"]);
            if (sc.contains("pactSlots") && sc["pactSlots"].is_object()) rechargeSlotPool(sc["pactSlots"]);
        }

        dropConcentration(entity);

        for (const auto& id : mechanics::running(entity, conditionLayout(), "until_rest"))
            mechanics::end(entity, conditionLayout(), id);   // what lasted until rest is over

        OrderedJson& monitor = entity["conditionMonitor"];
        monitor["exhaustion"] = std::max(0, intMember(monitor, "exhaustion") - 1);

        // heroic inspiration, the damage log and the turn counter, and outcomes still waiting on the table
        if (grantsHeroicInspirationOnLongRest(entity)) entity["heroicInspiration"] = true;
        entity.erase("damageLog");
        entity.erase("turnCounter");
        endMarksAtRest(entity, true);
        endGiftsAtRest(entity, true);

        result.changed = true;
        result.note = "Long rest taken";
    }

    settle();
    return result;
}

HpChange spendHitDie(CharacterDocument& character, int roll, std::optional<int> dieSize, const ItemCatalog* items, const mechanics::OverruleSet& overrule,
                     bool ownConstitution) {
    HpChange result;
    OrderedJson& entity = character.entity();
    OrderedJson& hitDice = entity["resources"]["hitDice"];
    mechanics::Gate gate(overrule);
    std::optional<int> die = resolveSpendDie(hitDice, dieSize);
    bool noneLeft = false;
    if (!die) {
        // none of the die asked for (or none at all) is left: a person may go ahead anyway, where which die is plain
        const auto anyway = resolveSpendDieAnyway(hitDice, dieSize);
        if (anyway && (intMember(hitDice, "remaining") <= 0 || dieSize)) {
            if (!gate.pass({restriction::kNoHitDice, "No hit dice left"})) {
                result.note = "No hit dice left";
                result.blockedBy = gate.blocked();
                return result;
            }
            die = anyway;
            noneLeft = true;
        } else {
            if (intMember(hitDice, "remaining") <= 0 && !overrule.permits(restriction::kNoHitDice)) return result;
            result.note = "Choose which hit die to spend";
            return result;
        }
    }
    std::vector<Pool> pools = poolsOf(hitDice);
    if (hasPools(hitDice)) {
        for (auto& p : pools) {
            if (p.die == *die) {
                p.remaining = std::max(0, p.remaining - 1);
                break;
            }
        }
        writePools(hitDice, pools);
    } else {
        hitDice["remaining"] = std::max(0, intMember(hitDice, "remaining") - 1);
    }
    OrderedJson& hp = entity["resources"]["hp"];
    // revision 2: the modifier the hit point maximum follows (hp.conModApplied, which the end-of-change recompute keeps), as the phone reads it
    const OrderedJson* applied = hp.contains("conModApplied") && hp["conModApplied"].is_number() ? &hp["conModApplied"] : nullptr;
    const int conMod = !ownConstitution ? abilityModifierFromEffects(character, "con", items)
                       : applied        ? applied->get<int>()
                                        : ownConModifier(character, items);
    const int heal = std::max(1, roll + conMod);
    const int before = intMember(hp, "current");
    hp["current"] = std::min(intMember(hp, "maximum"), before + heal);
    reconcileEntity(character, items);
    result.changed = true;
    result.applied = intMember(entity["resources"]["hp"], "current") - before;
    result.note = "Spent a d" + std::to_string(*die) + ": " + std::to_string(result.applied) + " hit points restored";
    if (noneLeft) result.overruled = gate.overruled();
    return result;
}

HpChange discardHitDie(CharacterDocument& character, std::optional<int> dieSize, const ItemCatalog* items) {
    HpChange result;
    OrderedJson& hitDice = character.entity()["resources"]["hitDice"];
    if (intMember(hitDice, "remaining") <= 0) return result;
    const auto die = resolveSpendDie(hitDice, dieSize);
    if (!die) return result;
    std::vector<Pool> pools = poolsOf(hitDice);
    if (hasPools(hitDice)) {
        for (auto& p : pools) {
            if (p.die == *die) {
                --p.remaining;
                break;
            }
        }
        writePools(hitDice, pools);
    } else {
        hitDice["remaining"] = intMember(hitDice, "remaining") - 1;
    }
    reconcileEntity(character, items);
    result.changed = true;
    result.note = "Spent a d" + std::to_string(*die);
    return result;
}

RestResult takeDawn(CharacterDocument& character, Rng& rng, const ItemCatalog* items) {
    RestResult result;
    OrderedJson& res = character.entity()["resources"];
    bool any = false;
    for (const auto& r : res["custom"]) {
        const std::string rc = textMember(r, "recharge");
        if ((rc == "dawn" || rc.rfind("dawn:", 0) == 0) && intMember(r, "current") < intMember(r, "maximum")) any = true;
    }
    if (!any) return result;
    for (auto& r : res["custom"]) mechanics::recharge(r, {"dawn"}, rechargePolicy(), &rng);
    reconcileEntity(character, items);
    result.changed = true;
    result.note = "A new day begins";
    return result;
}

RestResult tickTurnRecharge(CharacterDocument& character, Rng& rng, const ItemCatalog* items) {
    RestResult result;
    OrderedJson& res = character.entity()["resources"];
    if (!res.contains("custom") || !res["custom"].is_array()) return result;
    int recharged = 0;
    // "turn:5-6" succeeds on a d6 of 5 or 6; the low end of the range is all that matters (a malformed one just never succeeds, not a crash)
    for (auto& r : res["custom"]) {
        if (mechanics::recharge(r, {"turn"}, rechargePolicy(), &rng)) ++recharged;
    }
    if (recharged > 0) {
        reconcileEntity(character, items);
        result.changed = true;
        result.note = std::to_string(recharged) + " pool" + (recharged == 1 ? "" : "s") + " recharged";
    }
    return result;
}

}   // namespace grimoire
