#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/io/JsonMembers.h"

#include "core/mechanics/ChoiceLedger.h"
#include "core/mechanics/PointAllocation.h"
#include "core/ruleset/dnd5e/Restrictions.h"
#include "core/ruleset/dnd5e/rules/ChoiceChains.h"
#include "core/ruleset/dnd5e/rules/DependencyLockRules.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Infusions.h"
#include "core/ruleset/dnd5e/rules/OptionLists.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/PreparedSpells.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <chrono>
#include <regex>
#include <set>

namespace grimoire {

namespace {

bool isObject(const OrderedJson& j, const char* key) {
    auto it = j.find(key);
    return it != j.end() && it->is_object();
}

bool isArray(const OrderedJson& j, const char* key) {
    auto it = j.find(key);
    return it != j.end() && it->is_array();
}

ItemConstraint constraintFromJson(const OrderedJson& j) {
    ItemConstraint c;
    c.category = textMember(j, "category");
    c.weaponClass = textMember(j, "weaponClass");
    c.weaponRange = textMember(j, "weaponRange");
    return c;
}

bool hasSpellcasting(const OrderedJson& entity) { return entity.contains("spellcasting") && entity["spellcasting"].is_object(); }

OrderedJson* findChoice(OrderedJson& entity, const std::string& id) { return mechanics::findChoice(entity, "choices", id); }

OrderedJson stringsJson(const std::vector<std::string>& v) {
    OrderedJson out = OrderedJson::array();
    for (const auto& s : v) out.push_back(s);
    return out;
}

void markResolved(OrderedJson& entity, const std::string& choiceId, const OrderedJson& selections) {
    mechanics::markChoiceMade(entity, "choices", choiceId, selections);
}

ChoiceResult refuse(const std::string& why) {
    ChoiceResult r;
    r.note = why;
    return r;
}

ChoiceResult finish(CharacterDocument& character, CharacterDocument& work, const ItemCatalog& catalog) {
    syncChoiceChains(work.entity());   // an answer just given may open a waiting choice, one just changed may close one
    reconcileEntity(work, &catalog);
    character = std::move(work);
    ChoiceResult r;
    r.done = true;
    return r;
}

// the grant source a resolved choice carries (resolveChoice's choiceSource)
GrantSource choiceSourceOf(const OrderedJson& pending) {
    GrantSource s;
    s.choiceId = textMember(pending, "id");
    if (!textMember(pending, "sourceKind").empty()) {
        s.kind = textMember(pending, "sourceKind");
        s.id = textMember(pending, "sourceId");
    } else if (!textMember(pending["definition"], "forClassId").empty()) {
        s.kind = "class";
        s.id = textMember(pending["definition"], "forClassId");
    } else {
        s.kind = "manual";
    }
    return s;
}

// itemIdForCharacter: a 5.5e character gets an item's 5.5e record when the packs have one
std::string itemIdForCharacter(const std::string& itemId, const std::string& rulesetId, const ItemCatalog& catalog) {
    if (dnd5e::editionSuffix(rulesetId).empty()) return itemId;   // an edition whose records carry no suffix uses the id as given
    const std::string alt = dnd5e::editionRecordId(itemId, rulesetId);
    return catalog.find(alt) ? alt : itemId;
}

// parseStartingItem: "id" or "id*N"
std::pair<std::string, int> parseStartingItem(const std::string& entry) {
    const size_t star = entry.rfind('*');
    if (star != std::string::npos && star > 0 && star + 1 < entry.size() &&
        std::all_of(entry.begin() + star + 1, entry.end(), [](char c) { return c >= '0' && c <= '9'; })) {
        return {entry.substr(0, star), std::max(1, std::stoi(entry.substr(star + 1)))};
    }
    return {entry, 1};
}

// ── prerequisites (src/engine/prerequisites.ts) ──────────────────────────────────────────────────────────────────────────────

struct SpellTraits {
    bool damage = false, attackRoll = false;
    int rangeFeet = 0;
};

SpellTraits spellTraitsOf(const OrderedJson& spell) {
    SpellTraits t;
    const std::string text = textMember(spell, "description");
    t.damage = std::regex_search(text, std::regex("\\bdamage\\b", std::regex::icase));
    t.attackRoll = std::regex_search(text, std::regex("\\b(?:ranged|melee) spell attack\\b", std::regex::icase));
    std::smatch m;
    const std::string range = textMember(spell, "range");
    if (std::regex_search(range, m, std::regex("^\\s*(\\d+)\\s*(?:feet|foot|ft)", std::regex::icase))) t.rangeFeet = std::stoi(m[1].str());
    return t;
}

// a repeatable option is selected as "optionId::targetId"
std::pair<std::string, std::string> splitSelection(const std::string& selection) {
    const size_t i = selection.find("::");
    if (i == std::string::npos) return {selection, std::string()};
    return {selection.substr(0, i), selection.substr(i + 2)};
}

// whether a known cantrip's traits satisfy one "cantrip"-kind requires entry (damage/attack_roll/a 10+ foot range) --
// shared by checkPrerequisites (does the character have ANY qualifying cantrip at all) and repeatableTargetsOf
// (which of the character's cantrips qualify, for a repeatable option's own per-target picker, C26)
bool cantripTraitsMatch(const SpellTraits& t, const OrderedJson& requiresEntry) {
    bool all = true;
    if (isArray(requiresEntry, "traits")) {
        for (const auto& trait : requiresEntry["traits"]) {
            const std::string name = trait.is_string() ? trait.get<std::string>() : std::string();
            all = all && (name == "damage" ? t.damage : name == "attack_roll" ? t.attackRoll : t.rangeFeet >= 10);
        }
    }
    return all;
}

std::set<std::string> heldOptionIds(const OrderedJson& entity) {
    std::set<std::string> held;
    if (!isArray(entity, "choices")) return held;
    for (const auto& c : entity["choices"]) {
        if (!truthyMember(c, "resolved") || !isArray(c, "selections")) continue;
        for (const auto& s : c["selections"]) {
            if (!s.is_string()) continue;
            held.insert(s.get<std::string>());
            held.insert(splitSelection(s.get<std::string>()).first);
            // an entry bought in a point budget is "<entry>:<steps>": the entry is held
            if (isObject(c, "definition") && textMember(c["definition"], "kind") == "allocate") {
                const std::string text = s.get<std::string>();
                const size_t colon = text.rfind(':');
                if (colon != std::string::npos && colon > 0) held.insert(text.substr(0, colon));
            }
        }
    }
    return held;
}

struct PrereqResult {
    bool met = true;
    std::vector<std::string> unmet;
};

PrereqResult checkPrerequisites(const OrderedJson& entity, const OrderedJson* needs, const std::vector<std::string>& alsoHeld, const std::string& classContext,
                                const ItemCatalog& catalog) {
    PrereqResult result;
    if (!needs || !needs->is_array() || needs->empty()) return result;
    std::set<std::string> held = heldOptionIds(entity);
    for (const auto& id : alsoHeld) held.insert(id);
    const std::string ruleset = textMember(entity, "rulesetId");
    const OrderedJson& identity = entity["identity"];
    auto levelFor = [&](const std::string& classId) {
        if (!classId.empty()) {
            if (isArray(identity, "classes")) {
                for (const auto& c : identity["classes"]) {
                    if (textMember(c, "classId") == classId) return intMember(c, "level");
                }
            } else if (textMember(identity, "classId") == classId) {
                return characterLevel(entity);
            }
            return 0;
        }
        return characterLevel(entity);
    };
    for (const auto& r : *needs) {
        const std::string kind = textMember(r, "kind");
        const std::string label = textMember(r, "label");
        if (kind == "level") {
            std::string classId = textMember(r, "classId");
            if (classId.empty()) classId = classContext;
            if (levelFor(classId) < intMember(r, "min")) result.unmet.push_back("Level " + std::to_string(intMember(r, "min")) + "+");
        } else if (kind == "has_option") {
            if (!held.count(textMember(r, "optionId"))) result.unmet.push_back(label);
        } else if (kind == "has_feature") {
            bool has = false;
            if (isArray(entity, "features")) {
                for (const auto& f : entity["features"]) has = has || textMember(f, "id") == textMember(r, "featureId");
            }
            if (!has) result.unmet.push_back(label);
        } else if (kind == "spell") {
            bool has = false;
            if (hasSpellcasting(entity)) {
                const std::string id = textMember(r, "spellId");
                for (const char* list : {"cantrips", "known", "prepared"}) {
                    if (!isArray(entity["spellcasting"], list)) continue;
                    for (const auto& s : entity["spellcasting"][list]) has = has || (s.is_string() && s.get<std::string>() == id);
                }
            }
            if (!has) result.unmet.push_back(label);
        } else if (kind == "cantrip") {
            bool ok = false;
            if (hasSpellcasting(entity) && isArray(entity["spellcasting"], "cantrips")) {
                for (const auto& s : entity["spellcasting"]["cantrips"]) {
                    if (!s.is_string()) continue;
                    const OrderedJson* spell = catalog.findSpell(s.get<std::string>(), ruleset);
                    if (spell && cantripTraitsMatch(spellTraitsOf(*spell), r)) {
                        ok = true;
                        break;
                    }
                }
            }
            if (!ok) result.unmet.push_back(label);
        } else if (kind == "excludes") {
            bool any = false;
            if (isArray(r, "optionIds")) {
                for (const auto& id : r["optionIds"]) any = any || (id.is_string() && held.count(id.get<std::string>()));
            }
            if (any) result.unmet.push_back(label);
        }
    }
    result.met = result.unmet.empty();
    return result;
}

// the prerequisites an option lacks, told as the restriction a person may overrule: [{id, reason}]
OrderedJson unmetRestrictions(const std::vector<std::string>& unmet) {
    std::string joined;
    for (size_t i = 0; i < unmet.size(); ++i) joined += (i ? ", " : "") + unmet[i];
    return OrderedJson::array({OrderedJson{{"id", restriction::kPrerequisites}, {"reason", "Requires: " + joined}}});
}

OrderedJson effectsOf(const OrderedJson& feature) { return isArray(feature, "effects") ? feature["effects"] : OrderedJson::array(); }

// A repeatable feature_pool option (Eldritch Invocations' Agonizing Blast/Eldritch Spear/Repelling Blast, each
// targeting a known qualifying cantrip; Lessons of the First Ones, targeting an Origin feat) is taken once per
// target, not once overall -- these are the real, current targets the character could take it for right now
// (mirrors src/components/FeaturePoolPicker.tsx's own targetsFor, confirmed by reading the bundled 2024 SRD content
// directly: every repeatable option today is target:"cantrip" or target:"origin_feat", nothing else).
struct RepeatableTarget {
    std::string id, label;
};

std::vector<RepeatableTarget> repeatableTargetsOf(const OrderedJson& entity, const OrderedJson& option, const ItemCatalog& catalog) {
    std::vector<RepeatableTarget> out;
    if (!isObject(option, "repeatable")) return out;
    const std::string kind = textMember(option["repeatable"], "target");
    const std::string ruleset = textMember(entity, "rulesetId");
    if (kind == "cantrip") {
        if (hasSpellcasting(entity) && isArray(entity["spellcasting"], "cantrips")) {
            for (const auto& s : entity["spellcasting"]["cantrips"]) {
                if (!s.is_string()) continue;
                const std::string id = s.get<std::string>();
                const OrderedJson* spell = catalog.findSpell(id, ruleset);
                if (!spell) continue;
                bool qualifies = true;
                if (isArray(option, "requires")) {
                    const SpellTraits t = spellTraitsOf(*spell);
                    for (const auto& r : option["requires"]) {
                        if (textMember(r, "kind") == "cantrip") qualifies = qualifies && cantripTraitsMatch(t, r);
                    }
                }
                if (qualifies) out.push_back({id, textMember(*spell, "name").empty() ? id : textMember(*spell, "name")});
            }
        }
    } else if (kind == "origin_feat") {
        for (const OrderedJson* feat : catalog.featsFor(ruleset)) {
            if (textMember(*feat, "category") == "origin") out.push_back({textMember(*feat, "id"), textMember(*feat, "name")});
        }
    }
    return out;
}

// the character's skills, by name: whether one exists, and whether it is trained
bool skillExists(const OrderedJson& entity, const std::string& skill) {
    return entity.contains("skills") && isObject(entity["skills"], "skills") && entity["skills"]["skills"].contains(skill);
}
bool skillTrained(const OrderedJson& entity, const std::string& skill) {
    return skillExists(entity, skill) && truthyMember(entity["skills"]["skills"][skill], "trained");
}

} // namespace

bool canAutoResolve(const OrderedJson& choice) {
    const std::string kind = textMember(choice, "kind");
    if (kind == "asi" || kind == "feat" || kind == "spell") return false;
    if (isArray(choice, "pool") && choice.contains("count") && choice["count"].is_number()) {
        for (const auto& option : choice["pool"]) {
            if (isObject(option, "itemFilter")) return false;   // the only option still leaves an item to choose ("a simple weapon")
        }
        return static_cast<int>(choice["pool"].size()) == intMember(choice, "count");
    }
    return false;
}

// ── resolveChoice ────────────────────────────────────────────────────────────────────────────────────────────────────────────

// The options of a choice that lists them. A skill choice open to any skill ("pool": "all", the 2014 bard's) lists every skill the sheet has, so that it is
// taken like any other list; the choice as it is kept is not changed, since the phone app keeps it the same way and reads it itself.
OrderedJson literalPoolOf(const OrderedJson& def, const OrderedJson& entity) {
    if (isArray(def, "pool")) return def["pool"];
    OrderedJson all = OrderedJson::array();
    if (textMember(def, "kind") == "skill" && def.contains("pool") && def["pool"].is_string() && def["pool"].get<std::string>() == "all" &&
        entity.contains("skills") && isObject(entity["skills"], "skills")) {
        for (const auto& [name, skill] : entity["skills"]["skills"].items()) {
            std::string label = name;
            std::replace(label.begin(), label.end(), '_', ' ');
            if (!label.empty()) label[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(label[0])));
            all.push_back(OrderedJson{{"id", name}, {"label", label}, {"value", name}});
        }
    }
    return all;
}

ChoiceResult resolveChoice(CharacterDocument& character, IdSource& ids, const std::string& choiceId, const std::vector<std::string>& given,
                           const ItemCatalog& catalog, const std::string& skillOverlapMode) {
    CharacterDocument work = character;
    OrderedJson& entity = work.entity();
    OrderedJson* pendingPtr = findChoice(entity, choiceId);
    if (!pendingPtr) return refuse("That choice is not pending on this character.");
    const OrderedJson pending = *pendingPtr;
    if (truthyMember(pending, "resolved")) return refuse("That choice has already been made.");
    const OrderedJson& def = pending["definition"];

    // A table set to "warn" accepts fewer skill picks when the background has already covered part of the class list; the picks that are
    // missing are filled with the skills already held, in the list's order (so the choice resolves with its full count, as the phone app's does).
    const OrderedJson pool = literalPoolOf(def, entity);
    std::vector<std::string> selections = given;
    if (textMember(def, "kind") == "skill" && !pool.empty() && skillOverlapMode == "warn") {
        int pickable = 0;
        std::vector<std::string> held;
        for (const auto& o : pool) {
            const std::string skill = o.contains("value") && o["value"].is_string() ? o["value"].get<std::string>() : std::string();
            if (skillTrained(entity, skill)) held.push_back(textMember(o, "id"));
            else ++pickable;
        }
        const int count = intMember(def, "count");
        const int achievable = std::min(count, pickable);
        if (achievable < count && static_cast<int>(selections.size()) == achievable) {
            for (const auto& id : held) {
                if (static_cast<int>(selections.size()) >= count) break;
                if (std::find(selections.begin(), selections.end(), id) == selections.end()) selections.push_back(id);
            }
        }
    }
    if (static_cast<int>(selections.size()) != intMember(def, "count")) {
        return refuse("Expected " + std::to_string(intMember(def, "count")) + " selections, got " + std::to_string(selections.size()) + ".");
    }
    const std::string kind = textMember(def, "kind");
    if (!isArray(def, "pool") && pool.empty()) return refuse("This choice has no fixed list of options; it is taken another way.");

    const GrantSource source = choiceSourceOf(pending);
    const int grantedAt = intMember(pending, "grantedAt");
    const std::string forClassId = textMember(def, "forClassId");
    OrderedJson grantedItemInstanceIds = OrderedJson::array();
    int grantedGold = 0;

    // a skill choice the background has left short: how many picks must come from outside the class list
    int skillShortfall = 0;
    std::set<std::string> poolSkills, replacementsTaken;
    if (kind == "skill") {
        int pickable = 0;
        for (const auto& o : pool) {
            const std::string skill = o.contains("value") && o["value"].is_string() ? o["value"].get<std::string>() : std::string();
            poolSkills.insert(skill);
            if (!skillTrained(entity, skill)) ++pickable;
        }
        skillShortfall = std::max(0, intMember(def, "count") - pickable);
    }

    for (const auto& selId : selections) {
        const OrderedJson* option = nullptr;
        OrderedJson replacement;   // a skill from outside the class list, built here rather than found in the pool
        for (const auto& o : pool) {
            if (textMember(o, "id") == selId) {
                option = &o;
                break;
            }
        }
        if (!option && kind == "skill" && selId.rfind("repl_", 0) == 0) {
            const std::string skill = selId.substr(5);
            if (skillOverlapMode != "replacement") return refuse("This table does not open replacement skills.");
            if (skillShortfall <= 0) return refuse("The class list has enough skills you do not have: there is nothing to replace.");
            if (!skillExists(entity, skill) || skillTrained(entity, skill) || poolSkills.count(skill)) {
                return refuse("\"" + skill + "\" cannot be a replacement: it is not a skill you lack outside the class list.");
            }
            if (!replacementsTaken.insert(skill).second) return refuse("\"" + skill + "\" was chosen twice.");
            replacement = OrderedJson{{"id", selId}, {"label", skill}, {"value", skill}};
            option = &replacement;
        }
        if (!option) return refuse("\"" + selId + "\" is not one of this choice's options.");
        if (isArray(def, "grants")) {
            for (const auto& g : def["grants"]) applyLevelGrant(entity, g, grantedAt, forClassId, &source, &catalog, ids);
        }
        if (kind == "equipment") {
            if (intMember(*option, "gold") != 0 && truthyMember(*option, "gold")) {
                const int gold = intMember(*option, "gold");
                grantedGold += gold;
                OrderedJson& currency = entity["inventory"]["currency"];
                currency["gp"] = intMember(currency, "gp") + gold;
            }
            if (isArray(*option, "value")) {
                for (const auto& entry : (*option)["value"]) {
                    if (!entry.is_string()) continue;
                    const auto [baseId, quantity] = parseStartingItem(entry.get<std::string>());
                    const std::string itemId = itemIdForCharacter(baseId, textMember(entity, "rulesetId"), catalog);
                    const std::string instanceId = itemInstanceId(ids);
                    grantedItemInstanceIds.push_back(instanceId);
                    entity["inventory"]["carried"].push_back(
                        OrderedJson{{"id", instanceId}, {"itemId", itemId}, {"quantity", quantity}, {"attuned", false}, {"features", OrderedJson::array()}});
                }
            }
        }
        if (kind == "skill") {
            const std::string skill = option->contains("value") && (*option)["value"].is_string() ? (*option)["value"].get<std::string>() : std::string();
            // a skill the character has, or one the vocabulary knows (a pack's: the recompute gives it its entry, as the phone app does)
            const auto known = [&] {
                const auto pack = dnd5e::dnd5eVocabulary(catalog).skills;
                return std::any_of(pack.begin(), pack.end(), [&](const dnd5e::VocabularyEntry& e) { return e.id == skill; });
            };
            if (!skill.empty() && isObject(entity["skills"], "skills") && (entity["skills"]["skills"].contains(skill) || known())) {
                OrderedJson rec = OrderedJson::object();
                rec["kind"] = "skill_proficiency";
                rec["key"] = skill;
                rec["sourceKind"] = !textMember(pending, "sourceKind").empty() ? textMember(pending, "sourceKind") : std::string("manual");
                if (!textMember(pending, "sourceId").empty()) rec["sourceId"] = textMember(pending, "sourceId");
                rec["choiceId"] = choiceId;
                grantEntitlement(entity, rec, &catalog);
            }
        }
        if (kind == "spellcasting_ability") {
            const std::string ability = option->contains("value") && (*option)["value"].is_string() ? (*option)["value"].get<std::string>() : std::string();
            applyGrant(entity, OrderedJson{{"kind", "init_spellcasting"}, {"value", OrderedJson{{"ability", ability}}}}, grantedAt, std::string(), nullptr,
                       &catalog);
        }
    }

    if (OrderedJson* c = findChoice(entity, choiceId)) {
        (*c)["resolved"] = true;
        (*c)["selections"] = stringsJson(selections);
        if (!grantedItemInstanceIds.empty()) (*c)["grantedItemInstanceIds"] = grantedItemInstanceIds;
        if (grantedGold) (*c)["grantedGold"] = grantedGold;
    }
    return finish(character, work, catalog);
}

// ── resolveEquipmentChoice ──────────────────────────────────────────────────────────────────────────────────────────────────

ChoiceResult resolveEquipmentChoice(CharacterDocument& character, IdSource& ids, const std::string& choiceId, const std::string& optionId,
                                    const std::vector<std::string>& itemIds, const ItemCatalog& catalog) {
    CharacterDocument work = character;
    OrderedJson& entity = work.entity();
    OrderedJson* pendingPtr = findChoice(entity, choiceId);
    if (!pendingPtr) return refuse("That choice is not pending on this character.");
    const OrderedJson pending = *pendingPtr;
    if (truthyMember(pending, "resolved")) return refuse("That choice has already been made.");
    const OrderedJson& def = pending["definition"];
    if (textMember(def, "kind") != "equipment" || !isArray(def, "pool")) return refuse("Not an equipment choice with a fixed list of options.");

    const OrderedJson* option = nullptr;
    for (const auto& o : def["pool"]) {
        if (textMember(o, "id") == optionId) {
            option = &o;
            break;
        }
    }
    if (!option) return refuse("\"" + optionId + "\" is not one of this choice's options.");

    std::vector<std::string> filteredItemIds;
    if (isObject(*option, "itemFilter")) {
        const OrderedJson& filter = (*option)["itemFilter"];
        const int quantity = intMember(filter, "quantity", 1);
        if (static_cast<int>(itemIds.size()) != quantity) {
            return refuse("Expected " + std::to_string(quantity) + " item(s), got " + std::to_string(itemIds.size()) + ".");
        }
        const ItemConstraint constraint = isObject(filter, "constraint") ? constraintFromJson(filter["constraint"]) : ItemConstraint{};
        const dnd5e::Vocabulary vocabulary = dnd5e::dnd5eVocabulary(catalog);   // as itemsMatching offers them
        for (const auto& itemId : itemIds) {
            const OrderedJson* found = catalog.find(itemId);
            if (!found || !itemMatchesConstraint(itemEntryOf(*found), constraint, &vocabulary)) {
                return refuse("\"" + itemId + "\" does not satisfy the required constraint for this choice.");
            }
        }
        filteredItemIds = itemIds;
    } else if (!itemIds.empty()) {
        return refuse("\"" + optionId + "\" does not take any item selections.");
    }

    const GrantSource source = choiceSourceOf(pending);
    const int grantedAt = intMember(pending, "grantedAt");
    const std::string forClassId = textMember(def, "forClassId");
    if (isArray(def, "grants")) {
        for (const auto& g : def["grants"]) applyLevelGrant(entity, g, grantedAt, forClassId, &source, &catalog, ids);
    }

    int grantedGold = 0;
    if (intMember(*option, "gold") != 0 && truthyMember(*option, "gold")) {
        grantedGold = intMember(*option, "gold");
        OrderedJson& currency = entity["inventory"]["currency"];
        currency["gp"] = intMember(currency, "gp") + grantedGold;
    }

    OrderedJson grantedItemInstanceIds = OrderedJson::array();
    std::vector<std::string> fixedEntries;
    if (isArray(*option, "value")) {
        for (const auto& entry : (*option)["value"]) {
            if (entry.is_string()) fixedEntries.push_back(entry.get<std::string>());
        }
    }
    for (const auto& entry : fixedEntries) {
        const auto [baseId, quantity] = parseStartingItem(entry);
        const std::string itemId = itemIdForCharacter(baseId, textMember(entity, "rulesetId"), catalog);
        const std::string instanceId = itemInstanceId(ids);
        grantedItemInstanceIds.push_back(instanceId);
        entity["inventory"]["carried"].push_back(
            OrderedJson{{"id", instanceId}, {"itemId", itemId}, {"quantity", quantity}, {"attuned", false}, {"features", OrderedJson::array()}});
    }
    for (const auto& itemId : filteredItemIds) {
        const std::string instanceId = itemInstanceId(ids);
        grantedItemInstanceIds.push_back(instanceId);
        entity["inventory"]["carried"].push_back(
            OrderedJson{{"id", instanceId}, {"itemId", itemId}, {"quantity", 1}, {"attuned", false}, {"features", OrderedJson::array()}});
    }

    std::vector<std::string> storedSelections{optionId};
    storedSelections.insert(storedSelections.end(), filteredItemIds.begin(), filteredItemIds.end());
    if (OrderedJson* c = findChoice(entity, choiceId)) {
        (*c)["resolved"] = true;
        (*c)["selections"] = stringsJson(storedSelections);
        if (!grantedItemInstanceIds.empty()) (*c)["grantedItemInstanceIds"] = grantedItemInstanceIds;
        if (grantedGold) (*c)["grantedGold"] = grantedGold;
    }
    return finish(character, work, catalog);
}

// ── skipping and reopening an equipment choice (CRE-10) ──────────────────────────────────────────────────────────────────────────

ChoiceResult skipEquipmentChoice(CharacterDocument& character, const std::string& choiceId, const ItemCatalog& catalog) {
    CharacterDocument work = character;
    OrderedJson* c = findChoice(work.entity(), choiceId);
    if (!c) return refuse("That choice is not on this character.");
    if (!isObject(*c, "definition") || textMember((*c)["definition"], "kind") != "equipment")
        return refuse("Only a choice of starting equipment can be given up.");
    if (truthyMember(*c, "resolved")) return refuse("That choice has already been made.");
    (*c)["resolved"] = true;
    (*c)["selections"] = OrderedJson::array();
    (*c)["skipped"] = true;
    return finish(character, work, catalog);
}

ChoiceResult reopenEquipmentChoice(CharacterDocument& character, const std::string& choiceId, const ItemCatalog& catalog) {
    CharacterDocument work = character;
    OrderedJson& entity = work.entity();
    OrderedJson* c = findChoice(entity, choiceId);
    if (!c) return refuse("That choice is not on this character.");
    if (!isObject(*c, "definition") || textMember((*c)["definition"], "kind") != "equipment")
        return refuse("Only a choice of starting equipment can be taken back.");
    if (!truthyMember(*c, "resolved")) return refuse("That choice is still waiting: there is nothing to take back.");
    if (isArray((*c)["definition"], "grants") && !(*c)["definition"]["grants"].empty())
        return refuse("That choice gave more than items, so it cannot be taken back here.");

    std::set<std::string> given;
    if (isArray(*c, "grantedItemInstanceIds")) {
        for (const auto& id : (*c)["grantedItemInstanceIds"]) {
            if (id.is_string()) given.insert(id.get<std::string>());
        }
    }
    if (entity.contains("inventory") && entity["inventory"].is_object()) {
        for (const char* list : {"carried", "equipped"}) {
            if (!isArray(entity["inventory"], list)) continue;
            OrderedJson& rows = entity["inventory"][list];
            for (size_t i = rows.size(); i-- > 0;) {
                if (given.count(textMember(rows[i], "id"))) rows.erase(rows.begin() + i);
            }
        }
        if (intMember(*c, "grantedGold") > 0 && isObject(entity["inventory"], "currency")) {
            OrderedJson& currency = entity["inventory"]["currency"];
            currency["gp"] = std::max(0, intMember(currency, "gp") - intMember(*c, "grantedGold"));
        }
    }
    (*c)["resolved"] = false;
    (*c)["selections"] = OrderedJson::array();
    c->erase("grantedItemInstanceIds");
    c->erase("grantedGold");
    c->erase("skipped");
    return finish(character, work, catalog);
}

ChoiceResult skipRemainingEquipment(CharacterDocument& character, const ItemCatalog& catalog) {
    CharacterDocument work = character;
    OrderedJson& entity = work.entity();
    int skipped = 0;
    if (isArray(entity, "choices")) {
        for (auto& c : entity["choices"]) {
            if (truthyMember(c, "resolved") || !isObject(c, "definition") || textMember(c["definition"], "kind") != "equipment") continue;
            c["resolved"] = true;
            c["selections"] = OrderedJson::array();
            c["skipped"] = true;
            ++skipped;
        }
    }
    if (skipped == 0) return refuse("There is no equipment left to choose.");
    return finish(character, work, catalog);
}

// ── applyPoolChoice ──────────────────────────────────────────────────────────────────────────────────────────────────────────

ChoiceResult applyPoolChoice(CharacterDocument& character, const std::string& choiceId, const std::vector<std::string>& selections, const ItemCatalog& catalog,
                             const mechanics::OverruleSet& overrule) {
    mechanics::Gate gate(overrule);
    CharacterDocument work = character;
    OrderedJson& entity = work.entity();
    OrderedJson* pendingPtr = findChoice(entity, choiceId);
    if (!pendingPtr) return refuse("That choice is not pending on this character.");
    const OrderedJson pending = *pendingPtr;
    if (truthyMember(pending, "resolved")) return refuse("That choice has already been made.");
    const OrderedJson& def = pending["definition"];
    if (!isArray(def, "pool")) return refuse("This choice has no fixed list of options.");
    if (textMember(def, "kind") == "allocate") return refuse("This choice is spent in points, not picked.");
    const OrderedJson pool = optionsOf(def, catalog);
    if (const int count = intMember(def, "count"); count > 0 && static_cast<int>(selections.size()) > count) {
        return refuse("Choose at most " + std::to_string(count) + " of these, not " + std::to_string(selections.size()) + ".");
    }
    const std::string classContext = !textMember(def, "forClassId").empty() ? textMember(def, "forClassId") : textMember(entity["identity"], "classId");

    std::set<std::string> takenSelections;
    for (const auto& c : entity["choices"]) {
        if (!truthyMember(c, "resolved") || !isArray(c, "selections")) continue;
        for (const auto& s : c["selections"]) {
            if (s.is_string()) takenSelections.insert(s.get<std::string>());
        }
    }

    std::vector<std::string> optionIdsOnly;
    for (const auto& s : selections) optionIdsOnly.push_back(splitSelection(s).first);

    std::set<std::string> seen;
    for (const auto& sel : selections) {
        const auto [optId, target] = splitSelection(sel);
        const OrderedJson* option = nullptr;
        for (const auto& o : pool) {
            if (textMember(o, "id") == optId) {
                option = &o;
                break;
            }
        }
        const std::string label = option && !textMember(*option, "label").empty() ? textMember(*option, "label") : optId;
        if (!seen.insert(sel).second) return refuse(label + " was picked twice.");
        if (!option) return refuse(optId + " is not one of the options of this choice.");   // it would be recorded as made and give nothing
        if (!target.empty()) {
            // a repeatable option (C26): the target itself must be real and eligible, re-checked here rather than
            // trusted from whatever describePendingChoices last offered (the character may have changed since)
            if (!option || !isObject(*option, "repeatable")) return refuse(label + " cannot be taken more than once.");
            const std::string targetKind = textMember((*option)["repeatable"], "target");
            if (targetKind == "cantrip") {
                bool known = false;
                if (hasSpellcasting(entity) && isArray(entity["spellcasting"], "cantrips")) {
                    for (const auto& c : entity["spellcasting"]["cantrips"]) known = known || (c.is_string() && c.get<std::string>() == target);
                }
                if (!known) return refuse("Pick one of your known cantrips.");
                const OrderedJson* spell = catalog.findSpell(target, textMember(entity, "rulesetId"));
                if (!spell) return refuse("That cantrip is not in the installed content.");
                bool qualifies = true;
                if (isArray(*option, "requires")) {
                    const SpellTraits t = spellTraitsOf(*spell);
                    for (const auto& r : (*option)["requires"]) {
                        if (textMember(r, "kind") == "cantrip") qualifies = qualifies && cantripTraitsMatch(t, r);
                    }
                }
                if (!qualifies) return refuse(textMember(*spell, "name") + " does not qualify for " + label + ".");
            } else if (targetKind == "origin_feat") {
                const OrderedJson* feat = catalog.findFeat(target, textMember(entity, "rulesetId"));
                if (!feat || textMember(*feat, "category") != "origin") return refuse("Pick an Origin feat.");
            } else {
                return refuse(label + " cannot be taken more than once.");
            }
        }
        if (takenSelections.count(sel)) return refuse("You already have " + label + ".");
        std::vector<std::string> others;
        for (const auto& id : optionIdsOnly) {
            if (id != optId) others.push_back(id);
        }
        const OrderedJson* needs = option && isArray(*option, "requires") ? &(*option)["requires"] : nullptr;
        const PrereqResult check = checkPrerequisites(entity, needs, others, classContext, catalog);
        if (!check.met) {
            std::string joined;
            for (size_t i = 0; i < check.unmet.size(); ++i) joined += (i ? ", " : "") + check.unmet[i];
            gate.pass({restriction::kPrerequisites,
                       label + " requires: " + joined + "."});   // told with the rest of the picks, so one refusal names every option short
        }
    }
    if (!gate.open()) {
        ChoiceResult refused = refuse(gate.blocked().front().reason);
        refused.blockedBy = gate.blocked();
        return refused;
    }

    const int grantedAt = intMember(pending, "grantedAt");
    for (const auto& sel : selections) {
        const auto [optId, target] = splitSelection(sel);
        for (const auto& o : pool) {
            if (textMember(o, "id") != optId) continue;
            if (!(o.contains("value") && o["value"].is_object() && truthyMember(o, "value"))) break;
            OrderedJson feature = o["value"];
            if (target.empty() || !isObject(o, "repeatable")) {
                applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", feature}}, grantedAt, std::string(), nullptr, &catalog);
                break;
            }
            // a repeatable option taken for a target (C26): the granted feature is renamed/annotated per target
            // (mirrors leveling.ts's applyPoolChoiceToEntity) so the sheet reads "Agonizing Blast (Fire Bolt)" etc.,
            // and so taking the same option again for a DIFFERENT target doesn't collide on feature id
            const std::string targetKind = textMember(o["repeatable"], "target");
            const std::string baseId = textMember(feature, "id");
            std::string targetLabel = target;
            const OrderedJson* originFeat = nullptr;
            if (targetKind == "cantrip") {
                const OrderedJson* spell = catalog.findSpell(target, textMember(entity, "rulesetId"));
                if (spell && !textMember(*spell, "name").empty()) targetLabel = textMember(*spell, "name");
            } else if (targetKind == "origin_feat") {
                originFeat = catalog.findFeat(target, textMember(entity, "rulesetId"));
                if (originFeat && !textMember(*originFeat, "name").empty()) targetLabel = textMember(*originFeat, "name");
            }
            feature["id"] = baseId + "::" + target;
            feature["name"] = textMember(feature, "name") + " (" + targetLabel + ")";
            feature["description"] = textMember(feature, "description") + " Taken for: " + targetLabel + ".";
            applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", feature}}, grantedAt, std::string(), nullptr, &catalog);
            // Lessons of the First Ones also brings the chosen Origin feat's own feature/resources/pending choices,
            // namespaced under the granted invocation feature so a later replacePoolOption's removeFeature sweeps
            // them together (not ported here: replacing a repeatable+targeted option back out is its own gap, see
            // the Context note -- this phase only covers taking one, matching the doc's own C26 wording)
            if (targetKind == "origin_feat" && originFeat && isObject(*originFeat, "feature")) {
                const std::string featFeatureId = baseId + "::" + target + "::feat";
                OrderedJson featFeature = (*originFeat)["feature"];
                featFeature["id"] = featFeatureId;
                featFeature["name"] = textMember(*originFeat, "name") + " (" + textMember(o, "label") + ")";
                featFeature["source"] = OrderedJson{{"kind", "feat"}, {"refId", textMember(*originFeat, "id")}};
                featFeature["level"] = nullptr;
                featFeature["isActive"] = true;
                applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", featFeature}}, grantedAt, std::string(), nullptr, &catalog);
                if (isArray(*originFeat, "resources")) {
                    const GrantSource own{"feature", featFeatureId, ""};
                    for (const auto& r : (*originFeat)["resources"])
                        applyGrant(entity, OrderedJson{{"kind", "resource"}, {"value", r}}, grantedAt, std::string(), &own, &catalog);
                }
                if (isArray(*originFeat, "pendingChoices")) {
                    const GrantSource own{"feature", featFeatureId, ""};
                    for (const auto& c : (*originFeat)["pendingChoices"]) queueChoice(entity, c, grantedAt, featFeatureId, &own);
                }
            }
            break;
        }
    }
    markResolved(entity, choiceId, stringsJson(selections));
    (*findChoice(entity, choiceId))["definition"] = listWithPicks(def, optionIdsOnly, catalog);
    ChoiceResult done = finish(character, work, catalog);
    done.overruled = gate.overruled();
    return done;
}

// ── applyAllocation (engine gaps, Task 4) ───────────────────────────────────────────────────────────────────────────────────────

ChoiceResult applyAllocation(CharacterDocument& character, const std::string& choiceId, const std::vector<std::string>& selections,
                             const ItemCatalog& catalog) {
    CharacterDocument work = character;
    OrderedJson& entity = work.entity();
    OrderedJson* pendingPtr = findChoice(entity, choiceId);
    if (!pendingPtr) return refuse("That choice is not pending on this character.");
    const OrderedJson pending = *pendingPtr;
    const OrderedJson& def = pending["definition"];
    if (textMember(def, "kind") != "allocate" || !isArray(def, "pool")) return refuse("This is not a point-budget choice.");
    const bool resolved = truthyMember(pending, "resolved");
    if (resolved && !isObject(def, "replace")) return refuse("That choice has already been made.");

    // what was asked: "<entry>:<steps>", each entry once, within its own most
    std::map<std::string, int> asked;
    for (const auto& sel : selections) {
        const size_t colon = sel.rfind(':');
        if (colon == std::string::npos || colon == 0 || colon + 1 == sel.size()) return refuse("\"" + sel + "\" is not an entry and a number of steps.");
        const std::string entryId = sel.substr(0, colon);
        const std::string digits = sel.substr(colon + 1);
        if (digits.size() > 4 || digits.find_first_not_of("0123456789") != std::string::npos) return refuse("\"" + sel + "\" is not a number of steps.");
        const OrderedJson* entry = nullptr;
        for (const auto& o : def["pool"]) {
            if (textMember(o, "id") == entryId) {
                entry = &o;
                break;
            }
        }
        if (!entry) return refuse("There is no entry named " + entryId + " in this choice.");
        if (asked.count(entryId)) return refuse(entryId + " was given twice.");
        const int steps = std::stoi(digits);
        const int most = intMember(*entry, "max", 1);
        if (steps > most) return refuse(entryId + " can take at most " + std::to_string(most) + (most == 1 ? " step." : " steps."));
        asked[entryId] = steps;
    }

    // the budget, judged by the mechanic: a step costs `costPerStep`, so n steps cost n times that
    // bounded, so a hand-written or imported definition cannot make this loop for ever or overflow: steps are at most 9999 (the digit check above)
    int globalMost = 0;
    for (const auto& [entryId, steps] : asked) globalMost = std::max(globalMost, steps);
    const int cost = std::min(10000, std::max(1, intMember(def, "costPerStep", 1)));
    mechanics::AllocationPolicy policy;
    policy.budget = std::min(1000000, std::max(0, intMember(def, "budget")));
    policy.minimum = 0;
    policy.maximum = globalMost;
    for (int steps = 0; steps <= globalMost; ++steps) policy.costs[steps] = steps * cost;
    const mechanics::AllocationResult judged = mechanics::validateAllocation(asked, policy);
    if (!judged.valid) {
        return refuse("That spends " + std::to_string(policy.budget - judged.remaining) + " points of a budget of " + std::to_string(policy.budget) + ".");
    }
    if (truthyMember(def, "spendAll") && judged.remaining != 0) {
        return refuse("This choice has to be spent in full: " + std::to_string(judged.remaining) + " of " + std::to_string(policy.budget) +
                      " points are left.");
    }

    // a choice spent before gives back what it granted; the uses already spent from its pools stay spent
    std::map<std::string, int> spentFrom;
    if (resolved && isObject(entity, "resources") && isArray(entity["resources"], "custom")) {
        for (const auto& o : def["pool"]) {
            if (!isObject(o, "resource")) continue;
            const std::string poolId = textMember(o["resource"], "resourceId");
            for (const auto& r : entity["resources"]["custom"]) {
                if (textMember(r, "id") == poolId) spentFrom[poolId] = std::max(0, intMember(r, "maximum") - intMember(r, "current"));
            }
        }
    }
    if (resolved && isArray(pending, "selections")) {
        for (const auto& s : pending["selections"]) {
            if (!s.is_string()) continue;
            const std::string text = s.get<std::string>();
            const std::string entryId = text.substr(0, text.rfind(':'));
            for (const auto& o : def["pool"]) {
                if (textMember(o, "id") == entryId && isObject(o, "value")) removeFeature(entity, textMember(o["value"], "id"));
            }
        }
    }

    const int grantedAt = intMember(pending, "grantedAt");
    OrderedJson kept = OrderedJson::array();
    for (const auto& o : def["pool"]) {
        const std::string entryId = textMember(o, "id");
        const auto it = asked.find(entryId);
        if (it == asked.end() || it->second < 1) continue;
        kept.push_back(entryId + ":" + std::to_string(it->second));
        if (isObject(o, "value")) {
            applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", o["value"]}}, grantedAt, std::string(), nullptr, &catalog);
            if (isObject(o, "resource")) {
                const GrantSource own{"feature", textMember(o["value"], "id"), ""};
                applyGrant(entity, OrderedJson{{"kind", "resource"}, {"value", o["resource"]}}, grantedAt, std::string(), &own, &catalog);
            }
        }
    }
    markResolved(entity, choiceId, kept);
    if (!spentFrom.empty()) {
        // the pools came back at full: work out their new maximums, then take the spent uses off again
        reconcileEntity(work, &catalog);
        for (auto& r : entity["resources"]["custom"]) {
            const auto it = spentFrom.find(textMember(r, "id"));
            if (it != spentFrom.end()) r["current"] = std::max(0, intMember(r, "maximum") - it->second);
        }
    }
    return finish(character, work, catalog);
}

// ── replacePoolOption (G06) ──────────────────────────────────────────────────────────────────────────────────────────────────

std::vector<std::string> dependentsOf(const OrderedJson& entity, const std::string& optionId) {
    std::vector<std::string> blockers;
    if (!isArray(entity, "choices")) return blockers;
    for (const auto& c : entity["choices"]) {
        if (!truthyMember(c, "resolved") || !isArray(c, "selections") || !isObject(c, "definition")) continue;
        const OrderedJson& def = c["definition"];
        if (!isArray(def, "pool")) continue;
        for (const auto& sel : c["selections"]) {
            if (!sel.is_string()) continue;
            const std::string heldOptId = splitSelection(sel.get<std::string>()).first;
            if (heldOptId == optionId) continue;   // don't consider the option against itself
            const OrderedJson* option = nullptr;
            for (const auto& o : def["pool"]) {
                if (textMember(o, "id") == heldOptId) {
                    option = &o;
                    break;
                }
            }
            if (!option || !isArray(*option, "requires")) continue;
            for (const auto& r : (*option)["requires"]) {
                if (textMember(r, "kind") == "has_option" && textMember(r, "optionId") == optionId) {
                    const std::string label = !textMember(*option, "label").empty() ? textMember(*option, "label") : heldOptId;
                    blockers.push_back(label);
                }
            }
        }
    }
    return blockers;
}

ChoiceResult replacePoolOption(CharacterDocument& character, const std::string& choiceId, const std::string& oldOptionId, const std::string& newOptionId,
                               const ItemCatalog& catalog, const mechanics::OverruleSet& overrule) {
    mechanics::Gate gate(overrule);
    CharacterDocument work = character;
    OrderedJson& entity = work.entity();
    OrderedJson* pendingPtr = findChoice(entity, choiceId);
    if (!pendingPtr) return refuse("That choice is not pending on this character.");
    const OrderedJson pending = *pendingPtr;
    if (!truthyMember(pending, "resolved")) return refuse("That choice has not been made yet.");
    const OrderedJson& def = pending["definition"];
    if (!isArray(def, "pool")) return refuse("This choice has no fixed list of options.");
    if (!isObject(def, "replace")) return refuse("This choice cannot be swapped.");

    std::vector<std::string> selections;
    if (isArray(pending, "selections")) {
        for (const auto& s : pending["selections"]) {
            if (s.is_string()) selections.push_back(s.get<std::string>());
        }
    }
    auto matchesOld = [&](const std::string& s) { return splitSelection(s).first == oldOptionId; };
    const auto oldIt = std::find_if(selections.begin(), selections.end(), matchesOld);
    if (oldIt == selections.end()) return refuse("\"" + oldOptionId + "\" is not one of this choice's current selections.");
    if (!splitSelection(*oldIt).second.empty()) {
        return refuse("That option was taken for a target; the native app does not swap those yet.");
    }

    const OrderedJson pool = optionsOf(def, catalog);
    const OrderedJson* newOption = nullptr;
    for (const auto& o : pool) {
        if (textMember(o, "id") == newOptionId) {
            newOption = &o;
            break;
        }
    }
    if (!newOption) return refuse("\"" + newOptionId + "\" is not one of this choice's options.");
    if (!isObject(*newOption, "value")) return refuse("That option does not grant anything this app can apply.");
    if (heldOptionIds(entity).count(newOptionId)) return refuse("You already have that option.");

    const auto blockers = dependentsOf(entity, oldOptionId);
    if (!blockers.empty()) {
        std::string joined;
        for (size_t i = 0; i < blockers.size(); ++i) joined += (i ? ", " : "") + blockers[i];
        return refuse("Replacing this would leave " + joined + " without its prerequisite.");
    }

    const OrderedJson* oldOption = nullptr;
    for (const auto& o : pool) {
        if (textMember(o, "id") == oldOptionId) {
            oldOption = &o;
            break;
        }
    }
    const std::string oldFeatureId = oldOption && isObject(*oldOption, "value") ? textMember((*oldOption)["value"], "id") : std::string();

    // the choice's own selections are spliced BEFORE the old feature is removed and the new one's prerequisites are
    // rechecked: checkPrerequisites's has_option gate reads heldOptionIds, which scans selections, not the granted
    // feature list, so the "post-removal state" the recheck must see is the SELECTIONS after the swap, not before it.
    // Safe either way: `work` is a scratch copy, discarded untouched-on-`character` if anything below still refuses.
    *oldIt = newOptionId;
    markResolved(entity, choiceId, stringsJson(selections));
    (*findChoice(entity, choiceId))["definition"] = listWithPicks(def, selections, catalog);
    if (!oldFeatureId.empty()) removeFeature(entity, oldFeatureId);

    const std::string classContext = !textMember(def, "forClassId").empty() ? textMember(def, "forClassId") : textMember(entity["identity"], "classId");
    const OrderedJson* needs = isArray(*newOption, "requires") ? &(*newOption)["requires"] : nullptr;
    const PrereqResult check = checkPrerequisites(entity, needs, {}, classContext, catalog);
    if (!check.met) {
        std::string joined;
        for (size_t i = 0; i < check.unmet.size(); ++i) joined += (i ? ", " : "") + check.unmet[i];
        const std::string why = "\"" + newOptionId + "\" requires: " + joined + ".";
        if (!gate.pass({restriction::kPrerequisites, why})) {
            ChoiceResult refused = refuse(why);
            refused.blockedBy = gate.blocked();
            return refused;
        }
    }

    const int grantedAt = intMember(pending, "grantedAt");
    applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", (*newOption)["value"]}}, grantedAt, classContext, nullptr, &catalog);
    // choices that waited on the old answer close; one already answered with something that cannot be given back stops the change
    const ChainSync chain = syncChoiceChains(entity);
    if (!chain.stuck.empty()) {
        std::string joined;
        for (size_t i = 0; i < chain.stuck.size(); ++i) joined += (i ? ", " : "") + chain.stuck[i];
        return refuse("Changing this would leave " + joined + " without the answer it waited for, and that cannot be taken back here.");
    }
    ChoiceResult done = finish(character, work, catalog);
    done.overruled = gate.overruled();
    return done;
}

OrderedJson poolOptionCandidates(const CharacterDocument& character, const std::string& choiceId, const std::string& oldOptionId, const ItemCatalog& catalog) {
    OrderedJson out = OrderedJson::array();
    const OrderedJson& entity = character.entity();
    if (!isArray(entity, "choices")) return out;
    const OrderedJson* pending = nullptr;
    for (const auto& c : entity["choices"]) {
        if (textMember(c, "id") == choiceId) {
            pending = &c;
            break;
        }
    }
    if (!pending || !isObject(*pending, "definition")) return out;
    const OrderedJson& def = (*pending)["definition"];
    if (!isArray(def, "pool")) return out;
    const std::string classContext = !textMember(def, "forClassId").empty() ? textMember(def, "forClassId") : textMember(entity["identity"], "classId");
    const std::set<std::string> held = heldOptionIds(entity);

    for (const auto& o : optionsOf(def, catalog)) {
        const std::string id = textMember(o, "id");
        if (id.empty() || id == oldOptionId || held.count(id)) continue;
        const OrderedJson* needs = isArray(o, "requires") ? &o["requires"] : nullptr;
        const PrereqResult check = checkPrerequisites(entity, needs, {}, classContext, catalog);
        OrderedJson row = OrderedJson::object();
        row["id"] = id;
        row["label"] = !textMember(o, "label").empty() ? textMember(o, "label") : id;
        row["unmet"] = stringsJson(check.unmet);
        if (!check.unmet.empty()) row["blockedBy"] = unmetRestrictions(check.unmet);
        if (flagMember(o, "homebrew", false)) row["homebrew"] = true;
        out.push_back(row);
    }
    return out;
}

// ── applyAsi / applyFeat ─────────────────────────────────────────────────────────────────────────────────────────────────────

int abilityCapNeeded(const CharacterDocument& character, const std::vector<std::pair<std::string, int>>& increases, const ItemCatalog& catalog) {
    const NativeDerived now = recomputeDerived(character, &catalog);
    std::map<std::string, int> wanted;
    for (const auto& [ability, want] : increases) wanted[ability] += want;
    int needed = 0;
    for (const auto& [ability, want] : wanted)
        needed = std::max(needed, (now.abilityScores.contains(ability) ? now.abilityScores[ability].get<int>() : 10) + want);
    return needed;
}

ChoiceResult applyAsi(CharacterDocument& character, const std::string& choiceId, const std::vector<std::pair<std::string, int>>& increases,
                      std::optional<int> maxAbilityScore, const ItemCatalog& catalog, bool checked, bool askPastCap, const mechanics::OverruleSet& overrule) {
    CharacterDocument work = character;
    OrderedJson& entity = work.entity();
    OrderedJson* pending = findChoice(entity, choiceId);
    if (!pending) return refuse("That choice is not pending on this character.");
    if (truthyMember(*pending, "resolved")) return refuse("That choice has already been made.");
    if (textMember((*pending)["definition"], "kind") != "asi") return refuse("That choice is not an ability score improvement.");
    if (textMember((*pending)["definition"], "allow") == "feat") return refuse("This choice is a feat at this table, not an ability score improvement.");
    if (checked) {
        int total = 0;
        for (const auto& [ability, want] : increases) {
            if (want < 0) return refuse("An improvement only raises abilities.");
            total += want;
        }
        if (total > 2) return refuse("An improvement is +2 to one ability or +1 to two.");
    }

    const NativeDerived before = recomputeDerived(work, &catalog);
    followConModifier(work, &catalog);   // the maximum counts today's Constitution first; finish() then follows the change
    std::string label;
    std::map<std::string, int> raised;   // an ability named twice is held to the cap by what this improvement has already given it
    mechanics::Gate gate(overrule);
    std::string pastCap;   // "STR 22, DEX 21": each ability this improvement would take past the cap, with the score it would reach
    std::vector<std::pair<std::string, int>> wanted;   // an ability named twice counts once, with both increases
    for (const auto& [ability, want] : increases) {
        auto it = std::find_if(wanted.begin(), wanted.end(), [&](const auto& w) { return w.first == ability; });
        if (it == wanted.end()) wanted.emplace_back(ability, want);
        else it->second += want;
    }
    for (const auto& [ability, want] : wanted) {
        if (!askPastCap || !maxAbilityScore || !entity["stats"].contains(ability)) continue;
        const int reached = (before.abilityScores.contains(ability) ? before.abilityScores[ability].get<int>() : 10) + want;
        if (reached > *maxAbilityScore) {
            std::string upper = ability;
            for (char& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            pastCap += (pastCap.empty() ? "" : ", ") + upper + " " + std::to_string(reached);
        }
    }
    // from revision 3, past the cap is asked about, never trimmed (decision 10): overruled, every increase is taken in full
    const bool liftCap =
        !pastCap.empty() && gate.pass({restriction::kAbilityCap, pastCap + ": the cap at this table is " + std::to_string(*maxAbilityScore) + "."});
    for (const auto& [ability, want] : increases) {
        if (!entity["stats"].contains(ability)) return refuse("\"" + ability + "\" is not an ability.");
        const int effective = (before.abilityScores.contains(ability) ? before.abilityScores[ability].get<int>() : 10) + raised[ability];
        const int headroom = maxAbilityScore && !liftCap ? std::max(0, *maxAbilityScore - effective) : want;
        if (!gate.open()) continue;
        const int inc = std::min(want, headroom);
        if (inc > 0) {
            raised[ability] += inc;
            entity["stats"][ability] = intMember(entity["stats"], ability.c_str()) + inc;
            label += (label.empty() ? "" : ",") + ability + "+" + std::to_string(inc);
        }
    }
    if (!gate.open()) {
        ChoiceResult refused = refuse(gate.reasons());
        refused.blockedBy = gate.blocked();
        return refused;
    }
    if (label.empty() && checked) return refuse("None of these abilities can go higher at this table, so nothing was taken: choose others, or a feat.");
    if (label.empty()) label = "no_change";
    markResolved(entity, choiceId, OrderedJson::array({label}));
    ChoiceResult done = finish(character, work, catalog);
    if (done.done) done.overruled = gate.overruled();
    return done;
}

ChoiceResult applyFeat(CharacterDocument& character, const std::string& choiceId, const FeatPick& pick, std::optional<int> maxAbilityScore,
                       const ItemCatalog& catalog, bool featsEnabled) {
    if (!featsEnabled) return refuse("Feats are not allowed at this table.");
    CharacterDocument work = character;
    OrderedJson& entity = work.entity();
    OrderedJson* pending = findChoice(entity, choiceId);
    if (!pending) return refuse("That choice is not pending on this character.");
    if (truthyMember(*pending, "resolved")) return refuse("That choice has already been made.");
    if (textMember((*pending)["definition"], "allow") == "asi") return refuse("This choice is an ability score improvement at this table, not a feat.");
    const std::optional<OrderedJson> featOpt = catalog.findFeatOrStandaloneFeature(pick.featId, textMember(entity, "rulesetId"));
    if (!featOpt) return refuse("The feat \"" + pick.featId + "\" is not in the installed content packs.");
    const OrderedJson feat = *featOpt;
    if (!isObject(feat, "feature")) return refuse("That feat has no feature to take.");
    const int grantedAt = intMember(*pending, "grantedAt");

    const bool needsAbility = isObject(feat, "abilityChoice") && pick.ability.empty();
    if (needsAbility) return refuse("Choose which ability this feat raises.");
    if (isObject(feat, "abilityChoice") && !pick.ability.empty()) {
        static const std::set<std::string> abilities = {"str", "dex", "con", "int", "wis", "cha"};
        std::set<std::string> allowed;
        if (isArray(feat["abilityChoice"], "options")) {
            for (const auto& o : feat["abilityChoice"]["options"])
                if (o.is_string()) allowed.insert(o.get<std::string>());
        }
        if (allowed.empty()) allowed = abilities;
        if (!abilities.count(pick.ability) || !allowed.count(pick.ability)) return refuse("This feat does not raise \"" + pick.ability + "\".");
    }
    if (isObject(feat, "skillChoice") && isArray(feat["skillChoice"], "picks")) {
        for (const auto& p : feat["skillChoice"]["picks"]) {
            if (!pick.skills.count(textMember(p, "id"))) return refuse("Choose a skill for every pick this feat grants.");
        }
    }

    const NativeDerived effectiveNow = recomputeDerived(work, &catalog);

    // a feat that raises an ability and grants its saving throws adds the proficiency first
    if (isObject(feat, "abilityChoice") && truthyMember(feat["abilityChoice"], "grantsSaveProficiency") && !pick.ability.empty()) {
        OrderedJson& saves = entity["proficiencies"]["savingThrows"];
        bool has = false;
        for (const auto& s : saves) has = has || (s.is_string() && s.get<std::string>() == pick.ability);
        if (!has) saves.push_back(pick.ability);
    }

    OrderedJson feature = feat["feature"];
    OrderedJson effects = effectsOf(feature);
    if (isObject(feat, "abilityChoice") && !pick.ability.empty()) {
        const int effective = effectiveNow.abilityScores.contains(pick.ability) ? effectiveNow.abilityScores[pick.ability].get<int>() : 10;
        const int headroom = maxAbilityScore ? std::max(0, *maxAbilityScore - effective) : intMember(feat["abilityChoice"], "amount");
        const int amount = std::min(intMember(feat["abilityChoice"], "amount"), headroom);
        if (amount > 0) {
            effects.push_back(
                OrderedJson{{"type", "stat_modifier"}, {"target", pick.ability}, {"operation", "add"}, {"value", amount}, {"condition", nullptr}});
        }
    }
    if (isObject(feat, "skillChoice") && isArray(feat["skillChoice"], "picks")) {
        for (const auto& p : feat["skillChoice"]["picks"]) {
            const std::string skill = pick.skills.at(textMember(p, "id"));
            effects.push_back(OrderedJson{{"type", "grant_proficiency"},
                                          {"target", "skill:" + skill},
                                          {"operation", textMember(p, "mode") == "expertise" ? "multiply" : "add"},
                                          {"value", nullptr},
                                          {"condition", nullptr}});
        }
    }
    feature["effects"] = effects;

    followConModifier(work, &catalog);   // the maximum counts today's Constitution first; finish() then follows the change
    applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", feature}}, grantedAt, std::string(), nullptr, &catalog);
    const std::string featureId = textMember(feature, "id");
    if (isArray(feat, "resources")) {
        const GrantSource own{"feature", featureId, ""};
        for (const auto& r : feat["resources"]) applyGrant(entity, OrderedJson{{"kind", "resource"}, {"value", r}}, grantedAt, std::string(), &own, &catalog);
    }
    markResolved(entity, choiceId, OrderedJson::array({"feat:" + pick.featId}));
    if (isArray(feat, "pendingChoices")) {
        const GrantSource own{"feature", featureId, ""};
        for (const auto& c : feat["pendingChoices"]) queueChoice(entity, c, grantedAt, featureId, &own);
    }
    return finish(character, work, catalog);
}

// ── applySubclass ────────────────────────────────────────────────────────────────────────────────────────────────────────────

ChoiceResult applySubclass(CharacterDocument& character, IdSource& ids, const std::string& choiceId, const std::string& subclassId, const std::string& classId,
                           const ItemCatalog& catalog) {
    CharacterDocument work = character;
    OrderedJson& entity = work.entity();
    OrderedJson* pending = findChoice(entity, choiceId);
    if (!pending) return refuse("That choice is not pending on this character.");
    if (truthyMember(*pending, "resolved")) return refuse("That choice has already been made.");
    if (!isObject(*pending, "definition") || textMember((*pending)["definition"], "kind") != "subclass")
        return refuse("That choice is not a choice of subclass.");
    const OrderedJson* subPtr = catalog.findSubclass(std::string(), subclassId);
    if (!subPtr) return refuse("The subclass \"" + subclassId + "\" is not in the installed content packs.");
    const OrderedJson subclass = *subPtr;

    OrderedJson& identity = entity["identity"];
    const bool hasClasses = isArray(identity, "classes") && !identity["classes"].empty();
    std::string targetClassId = classId;
    if (targetClassId.empty() && hasClasses) targetClassId = textMember(identity["classes"][0], "classId");
    int ownClassLevel = characterLevel(entity);
    if (!targetClassId.empty() && hasClasses) {
        for (const auto& c : identity["classes"]) {
            if (textMember(c, "classId") == targetClassId) {
                ownClassLevel = intMember(c, "level", ownClassLevel);
                break;
            }
        }
    }
    std::string previous;
    if (!targetClassId.empty() && hasClasses) {
        for (const auto& c : identity["classes"]) {
            if (textMember(c, "classId") == targetClassId) previous = textMember(c, "subclassId");
        }
    } else {
        previous = textMember(identity, "subclassId");
    }
    if (!previous.empty()) return refuse("This class already has a subclass; changing it is not supported yet.");
    // the subclass of another class is not this class's to take (an empty class id in the lookup above means any class)
    if (!targetClassId.empty() && !catalog.findSubclass(targetClassId, subclassId)) {
        return refuse("The subclass \"" + subclassId + "\" belongs to another class, not to " + targetClassId + ".");
    }

    if (hasClasses && !targetClassId.empty()) {
        for (auto& c : identity["classes"]) {
            if (textMember(c, "classId") == targetClassId) c["subclassId"] = subclassId;
        }
        const OrderedJson& first = identity["classes"][0];
        int total = 0;
        for (const auto& c : identity["classes"]) total += intMember(c, "level");
        identity["classId"] = first.contains("classId") ? first["classId"] : OrderedJson(nullptr);
        identity["subclassId"] = first.contains("subclassId") ? first["subclassId"] : OrderedJson(nullptr);
        identity["level"] = total;
    } else {
        identity["subclassId"] = subclassId;
    }

    const GrantSource source{"subclass", subclassId, ""};
    if (isArray(subclass, "entries")) {
        for (const auto& entry : subclass["entries"]) {
            const int level = intMember(entry, "level");
            if (level > ownClassLevel) continue;
            if (isArray(entry, "grants")) {
                for (const auto& g : entry["grants"]) applyLevelGrant(entity, g, level, classId, &source, &catalog, ids);
            }
            if (isArray(entry, "choices")) {
                for (const auto& choice : entry["choices"]) {
                    if (canAutoResolve(choice)) {
                        if (isArray(choice, "pool") && !choice["pool"].empty() && isArray(choice, "grants")) {
                            for (const auto& g : choice["grants"]) applyLevelGrant(entity, g, level, classId, nullptr, &catalog, ids);
                        }
                    } else {
                        queueChoice(entity, choice, level, classId, &source);
                    }
                }
            }
        }
    }
    // a subclass that casts gave its own slots alone above; the character has what all its classes give together
    (void)settleSpellSlots(entity, character.entity(), catalog, levelRulesFor(entity, EffectiveRules{}));
    markResolved(entity, choiceId, OrderedJson::array({subclassId}));
    return finish(character, work, catalog);
}

// ── applySpellChoice ─────────────────────────────────────────────────────────────────────────────────────────────────────────

ChoiceResult applySpellChoice(CharacterDocument& character, const std::string& choiceId, const std::vector<std::string>& spellIds, const ItemCatalog& catalog) {
    CharacterDocument work = character;
    OrderedJson& entity = work.entity();
    OrderedJson* pending = findChoice(entity, choiceId);
    if (!pending) return refuse("That choice is not pending on this character.");
    if (truthyMember(*pending, "resolved")) return refuse("That choice has already been made.");
    if (!hasSpellcasting(entity)) return refuse("This character does not cast spells.");
    // no more than the choice gives, and no spell twice: the same limits a group of choices is held to in applySpellChoices. Fewer is taken (a list can run short).
    const size_t allowed = static_cast<size_t>(std::max(1, intMember((*pending)["definition"], "count", 1)));
    if (spellIds.size() > allowed) return refuse("Choose at most " + std::to_string(allowed) + (allowed == 1 ? " spell." : " spells."));
    if (std::set<std::string>(spellIds.begin(), spellIds.end()).size() != spellIds.size()) return refuse("A spell is named twice.");

    std::string srcKind = "manual", srcId;
    if (!textMember(*pending, "sourceKind").empty()) {
        srcKind = textMember(*pending, "sourceKind");
        srcId = textMember(*pending, "sourceId");
    }
    std::vector<std::string> cantrips, known;
    const std::string ruleset = textMember(entity, "rulesetId");
    for (const auto& id : spellIds) {
        const OrderedJson* spell = catalog.findSpell(id, ruleset);
        if (!spell) return refuse("The spell \"" + id + "\" is not in the installed content packs.");
        if (spell->contains("level") && (*spell)["level"].is_number() && intMember(*spell, "level") == 0) cantrips.push_back(id);
        else known.push_back(id);
    }
    auto record = [&](const char* kind, const std::string& key) {
        OrderedJson r = OrderedJson::object();
        r["kind"] = kind;
        r["key"] = key;
        r["sourceKind"] = srcKind;
        if (!srcId.empty()) r["sourceId"] = srcId;
        r["choiceId"] = choiceId;
        return r;
    };
    for (const auto& id : cantrips) grantEntitlement(entity, record("cantrip_access", id), &catalog);
    for (const auto& id : known) grantEntitlement(entity, record("spell_access", id), &catalog);
    markResolved(entity, choiceId, stringsJson(spellIds));
    return finish(character, work, catalog);
}

ChoiceResult replaceSpellChoiceSelection(CharacterDocument& character, const std::string& choiceId, const std::string& oldSpellId,
                                         const std::string& newSpellId, const ItemCatalog& catalog) {
    CharacterDocument work = character;
    OrderedJson& entity = work.entity();
    OrderedJson* pending = findChoice(entity, choiceId);
    if (!pending) return refuse("That choice is not pending on this character.");
    if (!truthyMember(*pending, "resolved")) return refuse("That choice has not been made yet.");

    if (!catalog.findSpell(newSpellId, textMember(entity, "rulesetId")))
        return refuse("The spell \"" + newSpellId + "\" is not in the installed content packs.");
    std::vector<std::string> selections;
    if (isArray(*pending, "selections")) {
        for (const auto& s : (*pending)["selections"]) {
            if (s.is_string()) selections.push_back(s.get<std::string>());
        }
    }
    bool found = false;
    for (auto& s : selections) {
        if (s == oldSpellId) {
            s = newSpellId;
            found = true;
            break;
        }
    }
    if (!found) return refuse("\"" + oldSpellId + "\" is not one of this choice's current selections.");
    const std::string srcKind = textMember(*pending, "sourceKind").empty() ? "manual" : textMember(*pending, "sourceKind");
    const std::string srcId = textMember(*pending, "sourceId");

    const std::string ruleset = textMember(entity, "rulesetId");
    const OrderedJson* newSpell = catalog.findSpell(newSpellId, ruleset);
    const bool newIsCantrip = newSpell && newSpell->contains("level") && (*newSpell)["level"].is_number() && intMember(*newSpell, "level") == 0;

    const OrderedJson& sc = entity.contains("spellcasting") ? entity["spellcasting"] : OrderedJson();
    auto hasSpell = [&](const char* list) {
        if (!sc.is_object() || !isArray(sc, list)) return false;
        for (const auto& v : sc[list]) {
            if (v.is_string() && v.get<std::string>() == newSpellId) return true;
        }
        return false;
    };
    if (hasSpell(newIsCantrip ? "cantrips" : "known") || hasSpell("prepared")) {
        return refuse("This character already has that spell.");
    }

    // remove exactly the one entitlement this choice granted for the old spell — not every entitlement for that spell, in case
    // more than one source grants access to it
    if (isArray(entity, "entitlements")) {
        OrderedJson kept = OrderedJson::array();
        for (const auto& e : entity["entitlements"]) {
            const bool isSpellKind = textMember(e, "kind") == "cantrip_access" || textMember(e, "kind") == "spell_access";
            const bool matches = isSpellKind && textMember(e, "key") == oldSpellId && textMember(e, "choiceId") == choiceId;
            if (!matches) kept.push_back(e);
        }
        entity["entitlements"] = kept;
    }
    OrderedJson newRecord = OrderedJson::object();
    newRecord["kind"] = newIsCantrip ? "cantrip_access" : "spell_access";
    newRecord["key"] = newSpellId;
    newRecord["sourceKind"] = srcKind;
    if (!srcId.empty()) newRecord["sourceId"] = srcId;
    newRecord["choiceId"] = choiceId;
    grantEntitlement(entity, newRecord, &catalog);

    // a prepared leveled spell transfers its prepared status to the replacement, matching "replace" rather than "add and remove"
    if (entity.contains("spellcasting") && entity["spellcasting"].is_object() && isArray(entity["spellcasting"], "prepared")) {
        OrderedJson& prepared = entity["spellcasting"]["prepared"];
        for (auto& p : prepared) {
            if (p.is_string() && p.get<std::string>() == oldSpellId) {
                p = newSpellId;
                break;
            }
        }
    }

    markResolved(entity, choiceId, stringsJson(selections));
    return finish(character, work, catalog);
}

// ── expertise, tools, languages ──────────────────────────────────────────────────────────────────────────────────────────────

ChoiceResult applyExpertise(CharacterDocument& character, const std::string& choiceId, const std::vector<std::string>& skills, const ItemCatalog& catalog) {
    CharacterDocument work = character;
    OrderedJson& entity = work.entity();
    OrderedJson* pendingPtr = findChoice(entity, choiceId);
    if (!pendingPtr) return refuse("That choice is not pending on this character.");
    const OrderedJson pending = *pendingPtr;
    if (truthyMember(pending, "resolved")) return refuse("That choice has already been made; changing it is not supported yet.");
    const OrderedJson& def = pending["definition"];

    std::set<std::string> restrictTo;
    const bool restricted = isArray(def, "pool");
    if (restricted) {
        for (const auto& o : def["pool"])
            restrictTo.insert(o.contains("value") && o["value"].is_string() ? o["value"].get<std::string>() : textMember(o, "id"));
    }
    int eligible = 0;
    if (isObject(entity["skills"], "skills")) {
        const dnd5e::Vocabulary vocabulary = dnd5e::dnd5eVocabulary(catalog);
        for (const auto& entry : vocabulary.skills) {
            if (!entity["skills"]["skills"].contains(entry.id)) continue;
            const OrderedJson& skill = entity["skills"]["skills"][entry.id];
            if (truthyMember(skill, "trained") && !truthyMember(skill, "expertise") && (!restricted || restrictTo.count(entry.id))) ++eligible;
        }
    }
    const int required = std::min(intMember(def, "count"), eligible);
    if (static_cast<int>(skills.size()) != required) {
        return refuse("Expected " + std::to_string(required) + " expertise selection" + (required == 1 ? "" : "s") + ", got " + std::to_string(skills.size()) +
                      ".");
    }
    if (std::set<std::string>(skills.begin(), skills.end()).size() != skills.size()) return refuse("Duplicate expertise selections in the same choice.");
    for (const auto& id : skills) {
        if (restricted && !restrictTo.count(id)) return refuse("\"" + id + "\" is not in this choice's restricted skill pool.");
        if (!isObject(entity["skills"], "skills") || !entity["skills"]["skills"].contains(id)) return refuse("\"" + id + "\" isn't a real skill.");
        const OrderedJson& skill = entity["skills"]["skills"][id];
        if (!truthyMember(skill, "trained")) return refuse("Not proficient in \"" + id + "\": expertise needs existing proficiency.");
        if (truthyMember(skill, "expertise")) return refuse("Already has expertise in \"" + id + "\".");
    }
    if (skills.empty()) {
        markResolved(entity, choiceId, OrderedJson::array());
        return finish(character, work, catalog);
    }

    OrderedJson feature = OrderedJson::object();
    feature["id"] = choiceId + "_grant";
    feature["name"] = !textMember(def, "prompt").empty() ? textMember(def, "prompt") : std::string("Expertise");
    std::string joined;
    for (size_t i = 0; i < skills.size(); ++i) joined += (i ? ", " : "") + skills[i];
    feature["description"] = "Expertise: " + joined + ".";
    OrderedJson source = OrderedJson::object();
    source["kind"] = "class";
    const std::string owner = !textMember(def, "forClassId").empty() ? textMember(def, "forClassId") : textMember(entity["identity"], "classId");
    if (!owner.empty()) source["refId"] = owner;
    feature["source"] = source;
    feature["level"] = pending.contains("grantedAt") ? pending["grantedAt"] : OrderedJson(nullptr);
    OrderedJson effects = OrderedJson::array();
    for (const auto& id : skills) {
        effects.push_back(
            OrderedJson{{"type", "grant_proficiency"}, {"target", "skill:" + id}, {"operation", "multiply"}, {"value", nullptr}, {"condition", nullptr}});
    }
    feature["effects"] = effects;
    feature["actions"] = OrderedJson::array();
    feature["choices"] = OrderedJson::array();
    feature["passive"] = true;
    applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", feature}}, intMember(pending, "grantedAt"), textMember(def, "forClassId"), nullptr, &catalog);
    markResolved(entity, choiceId, stringsJson(skills));
    return finish(character, work, catalog);
}

ChoiceResult applyProficiencyChoice(CharacterDocument& character, const std::string& choiceId, const std::string& kind, const std::vector<std::string>& ids,
                                    const ItemCatalog& catalog) {
    if (kind != "tool" && kind != "language") return refuse("Not a tool or language choice.");
    CharacterDocument work = character;
    OrderedJson& entity = work.entity();
    OrderedJson* pendingPtr = findChoice(entity, choiceId);
    if (!pendingPtr) return refuse("That choice is not pending on this character.");
    const OrderedJson pending = *pendingPtr;
    if (truthyMember(pending, "resolved")) return refuse("That choice has already been made; changing it is not supported yet.");
    const OrderedJson& def = pending["definition"];
    const char* listKey = kind == "tool" ? "tools" : "languages";
    std::set<std::string> held;
    if (isObject(entity, "proficiencies") && isArray(entity["proficiencies"], listKey)) {
        for (const auto& t : entity["proficiencies"][listKey]) {
            if (t.is_string()) held.insert(t.get<std::string>());
        }
    }
    std::set<std::string> restrictTo;
    const bool restricted = isArray(def, "pool");
    if (restricted) {
        for (const auto& o : def["pool"])
            restrictTo.insert(o.contains("value") && o["value"].is_string() ? o["value"].get<std::string>() : textMember(o, "id"));
    }
    std::set<std::string> offered;
    const dnd5e::Vocabulary vocabulary = dnd5e::dnd5eVocabulary(catalog);
    for (const auto& entry : kind == "tool" ? vocabulary.tools : vocabulary.languages) {
        if (held.count(entry.id)) continue;
        if (restricted) {
            if (!restrictTo.count(entry.id)) continue;
        } else if (kind == "language") {
            const auto& selectable = vocabulary.selectableLanguageGroups;
            if (std::find(selectable.begin(), selectable.end(), entry.group) == selectable.end()) continue;
        }
        offered.insert(entry.id);
    }
    const int required = std::min(intMember(def, "count"), static_cast<int>(offered.size()));
    if (static_cast<int>(ids.size()) != required) {
        return refuse("Expected " + std::to_string(required) + " " + kind + " selection" + (required == 1 ? "" : "s") + ", got " + std::to_string(ids.size()) +
                      ".");
    }
    if (std::set<std::string>(ids.begin(), ids.end()).size() != ids.size()) return refuse("Duplicate " + kind + " selections in the same choice.");
    for (const auto& id : ids) {
        if (restricted && !restrictTo.count(id)) return refuse("\"" + id + "\" is not in this choice's " + kind + " pool.");
        if (held.count(id)) return refuse("Already has \"" + id + "\".");
        if (!offered.count(id)) return refuse("\"" + id + "\" is not a " + kind + " this choice can give.");
    }
    if (ids.empty()) {
        markResolved(entity, choiceId, OrderedJson::array());
        return finish(character, work, catalog);
    }
    const GrantSource source = choiceSourceOf(pending);
    OrderedJson value = OrderedJson::object();
    value[listKey] = stringsJson(ids);
    applyGrant(entity, OrderedJson{{"kind", "proficiency"}, {"value", value}}, intMember(pending, "grantedAt"), textMember(def, "forClassId"), &source,
               &catalog);
    markResolved(entity, choiceId, stringsJson(ids));
    return finish(character, work, catalog);
}

}   // namespace grimoire

// ── describing what is pending ───────────────────────────────────────────────────────────────────────────────────────────────

namespace grimoire {

namespace {

std::string prettify(const std::string& id) {
    std::string out = id;
    std::replace(out.begin(), out.end(), '_', ' ');
    if (!out.empty()) out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
    return out;
}

OrderedJson option(const std::string& id, const std::string& label, const std::string& detail = std::string(), const std::vector<std::string>& unmet = {}) {
    OrderedJson o = OrderedJson::object();
    o["id"] = id;
    o["label"] = label;
    o["detail"] = detail;
    OrderedJson list = OrderedJson::array();
    for (const auto& u : unmet) list.push_back(u);
    o["unmet"] = list;
    return o;
}

// extraClassSpellIds from the character's feature effects: spells an effect adds to a class's list for this character
std::set<std::string> extraSpellIds(const OrderedJson& entity, const std::string& classId) {
    std::set<std::string> ids;
    const std::string target = "spell_list:" + classId;
    if (!isArray(entity, "features")) return ids;
    for (const auto& f : entity["features"]) {
        if (f.contains("isActive") && f["isActive"].is_boolean() && !f["isActive"].get<bool>()) continue;
        if (!isArray(f, "effects")) continue;
        for (const auto& e : f["effects"]) {
            if (textMember(e, "target") != target || textMember(e, "operation") != "add" || !isArray(e, "value")) continue;
            for (const auto& id : e["value"]) {
                if (id.is_string()) ids.insert(id.get<std::string>());
            }
        }
    }
    return ids;
}

bool listContains(const OrderedJson& list, const std::string& v) {
    if (!list.is_array()) return false;
    for (const auto& x : list) {
        if (x.is_string() && x.get<std::string>() == v) return true;
    }
    return false;
}

// spellMatchesChoice (src/content/spellChoiceFilter.ts)
// Which spells a class list (or a spell list the person made) puts in the pool of a choice that has no rules of its own.
struct ListPool {
    bool useIds = false;   // a spell list: exactly these spells
    std::set<std::string> ids;
    std::string classPoolId;   // otherwise: the spells tagged for this class (or untagged)
};

bool spellMatchesChoice(const OrderedJson& spell, const OrderedJson& def, const std::string& ownClassId, int maxCastable, const std::set<std::string>& extra,
                        const ListPool* pool = nullptr) {
    const OrderedJson* f = isObject(def, "spellFilter") ? &def["spellFilter"] : nullptr;
    const bool cantripChoice = textMember(def, "id").find("cantrip") != std::string::npos;
    const int level = intMember(spell, "level");
    if (f && isArray(*f, "levels")) {
        bool ok = false;
        for (const auto& l : (*f)["levels"]) ok = ok || (l.is_number() && static_cast<int>(l.get<double>()) == level);
        if (!ok) return false;
    } else if (cantripChoice) {
        if (level != 0) return false;
    } else if (level == 0) {
        if (!(f && truthyMember(*f, "includeCantrips"))) return false;
    } else if (!(f && truthyMember(*f, "ignoreSlotCap")) && level > maxCastable) {
        return false;
    }
    if (f && isArray(*f, "schools") && !listContains((*f)["schools"], textMember(spell, "school"))) return false;
    if (f && truthyMember(*f, "ritualOnly") && !truthyMember(spell, "ritual")) return false;
    const OrderedJson* lists = f && f->contains("lists") ? &(*f)["lists"] : nullptr;
    if (!lists || lists->is_null()) {
        const bool untagged = !isArray(spell, "classes") || spell["classes"].empty();
        if (pool) {
            // a choice that names no lists follows the list in play: the class's source or the spell list the player picked (a filter that
            // only names levels, as a builder spell pick does, too; the phone app's matcher reads class tags there, and no shipped pack has one)
            if (extra.count(textMember(spell, "id"))) return true;
            if (pool->useIds) return pool->ids.count(textMember(spell, "id")) > 0;
            return untagged || listContains(spell["classes"], pool->classPoolId);
        }
        return untagged || listContains(spell["classes"], ownClassId) || extra.count(textMember(spell, "id"));
    }
    if (lists->is_string()) return lists->get<std::string>() == "any";
    if (lists->is_array()) {
        for (const auto& id : *lists) {
            if (id.is_string() && listContains(spell["classes"], id.get<std::string>())) return true;
        }
    }
    return false;
}

int maxCastableLevelOf(const OrderedJson& entity) {
    int highest = 0;
    if (hasSpellcasting(entity)) {
        for (const char* key : {"slots", "pactSlots"}) {
            if (!isObject(entity["spellcasting"], key)) continue;
            for (const auto& [tier, slot] : entity["spellcasting"][key].items()) {
                if (slot.is_object() && intMember(slot, "total") > 0) highest = std::max(highest, std::atoi(tier.c_str()));
            }
        }
    }
    return highest > 0 ? highest : 1;
}

// The options of one spell choice, with the spell list the player picked for it (empty: none).
OrderedJson spellOptionsOf(const OrderedJson& entity, const OrderedJson& def, const std::string& owner, const std::string& ruleset,
                           const std::string& activeListId, const ItemCatalog& catalog) {
    const int maxCastable = maxCastableLevelOf(entity);
    const std::set<std::string> extra = extraSpellIds(entity, owner);

    // filterSpellsForClass: the picked list replaces the pool; then the class's chosen source; then the class's own tags
    ListPool pool;
    pool.classPoolId = owner;
    bool resolved = false;
    auto takeList = [&](const std::string& id) {
        const OrderedJson* list = id.empty() ? nullptr : catalog.findRecord("spellList", id);
        if (!list) return false;
        pool.useIds = true;
        if (isArray(*list, "spellIds")) {
            for (const auto& s : (*list)["spellIds"]) {
                if (s.is_string()) pool.ids.insert(s.get<std::string>());
            }
        }
        return true;
    };
    resolved = takeList(activeListId);
    if (!resolved) {
        const OrderedJson* cls = catalog.findClass(owner);
        if (cls && isObject(*cls, "spellListSource")) {
            const OrderedJson& source = (*cls)["spellListSource"];
            if (textMember(source, "kind") == "list") resolved = takeList(textMember(source, "listId"));
            else if (textMember(source, "kind") == "class") pool.classPoolId = textMember(source, "classId");
        }
    }

    std::vector<const OrderedJson*> matching;
    for (const OrderedJson* spell : catalog.spellsFor(ruleset)) {
        if (spellMatchesChoice(*spell, def, owner, maxCastable, extra, &pool)) matching.push_back(spell);
    }
    std::sort(matching.begin(), matching.end(), [](const OrderedJson* a, const OrderedJson* b) { return textMember(*a, "name") < textMember(*b, "name"); });
    std::set<std::string> have;
    if (hasSpellcasting(entity)) {
        for (const char* list : {"cantrips", "known", "prepared"}) {
            if (!isArray(entity["spellcasting"], list)) continue;
            for (const auto& s : entity["spellcasting"][list]) {
                if (s.is_string()) have.insert(s.get<std::string>());
            }
        }
    }
    OrderedJson options = OrderedJson::array();
    for (const OrderedJson* spell : matching) {
        if (have.count(textMember(*spell, "id"))) continue;
        const int level = intMember(*spell, "level");
        options.push_back(option(textMember(*spell, "id"), textMember(*spell, "name"),
                                 (level == 0 ? std::string("Cantrip") : "Level " + std::to_string(level)) + ", " + textMember(*spell, "school")));
    }
    return options;
}

}   // namespace

OrderedJson spellChoiceOptions(const CharacterDocument& character, const std::string& choiceId, const std::string& activeListId, const ItemCatalog& catalog) {
    const OrderedJson& entity = character.entity();
    if (!isArray(entity, "choices")) return OrderedJson::array();
    std::string ruleset = textMember(entity, "rulesetId");
    if (ruleset.empty()) ruleset = dnd5e::defaultRulesetId();
    for (const auto& state : entity["choices"]) {
        if (textMember(state, "id") != choiceId || !isObject(state, "definition")) continue;
        const OrderedJson& def = state["definition"];
        if (textMember(def, "kind") != "spell") return OrderedJson::array();
        const std::string owner = !textMember(def, "forClassId").empty() ? textMember(def, "forClassId") : textMember(entity["identity"], "classId");
        return spellOptionsOf(entity, def, owner, ruleset, activeListId, catalog);
    }
    return OrderedJson::array();
}

std::vector<SpellChoiceGroup> mergedSpellChoices(const CharacterDocument& character, const ItemCatalog& catalog) {
    const OrderedJson& entity = character.entity();
    struct Building {
        std::string key;
        std::string kindKey;   // the key without made-or-not: a waiting group whose kind was made before asks for "more"
        char kind = 's';   // c: cantrips, b: a spellbook, s: other spells
        std::string classId;
        SpellChoiceGroup group;
    };
    std::vector<Building> found;
    if (!isArray(entity, "choices")) return {};
    for (const auto& state : entity["choices"]) {
        if (!isObject(state, "definition") || textMember(state["definition"], "kind") != "spell" || textMember(state, "sourceKind") != "class") continue;
        // the same choice but for its size: the definition without its id, prompt and count, from the same class, made or not alike
        OrderedJson def = state["definition"];
        const std::string defId = textMember(def, "id");
        def.erase("id");
        def.erase("prompt");
        def.erase("count");
        const char kind = defId.find("cantrip") != std::string::npos ? 'c' : defId.find("spellbook") != std::string::npos ? 'b' : 's';
        const bool resolved = truthyMember(state, "resolved");
        const std::string kindKey = def.dump() + "|" + kind + "|" + textMember(state, "sourceId");
        const std::string key = kindKey + "|" + (resolved ? "1" : "0");
        auto at = std::find_if(found.begin(), found.end(), [&](const Building& b) { return b.key == key; });
        if (at == found.end()) {
            Building b;
            b.key = key;
            b.kindKey = kindKey;
            b.kind = kind;
            b.classId = textMember(state["definition"], "forClassId").empty() ? textMember(state, "sourceId") : textMember(state["definition"], "forClassId");
            b.group.resolved = resolved;
            found.push_back(std::move(b));
            at = found.end() - 1;
        }
        at->group.ids.push_back(textMember(state, "id"));
        at->group.count += intMember(state["definition"], "count", 1);
    }
    std::vector<SpellChoiceGroup> out;
    for (auto& b : found) {
        if (b.group.ids.size() < 2) continue;
        const OrderedJson* cls = catalog.findClass(b.classId);
        const std::string name = cls && !textMember(*cls, "name").empty() ? textMember(*cls, "name") : prettify(b.classId);
        bool madeBefore = false;
        for (const auto& other : found) madeBefore = madeBefore || (other.group.resolved && !b.group.resolved && other.kindKey == b.kindKey);
        const std::string n = std::to_string(b.group.count) + (madeBefore ? " more" : "");
        b.group.prompt = b.kind == 'c'   ? "Choose " + n + " " + name + " cantrips."
                         : b.kind == 'b' ? "Choose " + n + " spells for your spellbook."
                                         : "Choose " + n + " " + name + " spells.";
        out.push_back(std::move(b.group));
    }
    return out;
}

std::string choiceGroupId(const std::vector<std::string>& ids) {
    std::string out;
    for (const auto& id : ids) out += (out.empty() ? "" : "|") + id;
    return out;
}

std::vector<std::string> choiceGroupMembers(const std::string& id) {
    std::vector<std::string> out;
    size_t from = 0;
    for (size_t bar = id.find('|');; bar = id.find('|', from)) {
        out.push_back(id.substr(from, bar == std::string::npos ? std::string::npos : bar - from));
        if (bar == std::string::npos) break;
        from = bar + 1;
    }
    return out;
}

std::vector<std::string> choiceGroupMembersIn(const CharacterDocument& character, const std::string& id) {
    const OrderedJson& entity = character.entity();
    if (isArray(entity, "choices")) {
        for (const auto& c : entity["choices"]) {
            if (textMember(c, "id") == id) return {id};   // a choice that really has this id, "|" or not
        }
    }
    return choiceGroupMembers(id);
}

ChoiceResult applySpellChoices(CharacterDocument& character, const std::vector<std::string>& ids, const std::vector<std::string>& spellIds,
                               const ItemCatalog& catalog) {
    if (ids.size() == 1) return applySpellChoice(character, ids.front(), spellIds, catalog);
    CharacterDocument work = character;
    size_t wanted = 0;
    for (const auto& id : ids) {
        const OrderedJson* c = findChoice(work.entity(), id);
        if (!c) return refuse("That choice is not pending on this character.");
        wanted += static_cast<size_t>(intMember((*c)["definition"], "count", 1));
    }
    // fewer is taken, as each level's choice took a short pick on its own when its list ran short; the earlier levels are filled first
    if (spellIds.size() > wanted) return refuse("Choose at most " + std::to_string(wanted) + " spells.");
    if (std::set<std::string>(spellIds.begin(), spellIds.end()).size() != spellIds.size()) return refuse("A spell is named twice.");
    size_t at = 0;
    for (const auto& id : ids) {
        const size_t n = std::min(static_cast<size_t>(intMember((*findChoice(work.entity(), id))["definition"], "count", 1)), spellIds.size() - at);
        const ChoiceResult r = applySpellChoice(work, id, std::vector<std::string>(spellIds.begin() + at, spellIds.begin() + at + n), catalog);
        if (!r.done) return r;
        at += n;
    }
    character = work;
    ChoiceResult done;
    done.done = true;
    return done;
}

namespace {

// the spells a spellbook caster has learned from this class's list (an entitlement from the class), at the levels its slots reach, as options
OrderedJson spellbookOf(const OrderedJson& entity, const std::string& classId, const ItemCatalog& catalog) {
    OrderedJson out = OrderedJson::array();
    std::string ruleset = textMember(entity, "rulesetId");
    if (ruleset.empty()) ruleset = dnd5e::defaultRulesetId();
    const int castable = maxCastableLevelOf(entity);
    std::set<std::string> seen;
    if (!isArray(entity, "entitlements")) return out;
    for (const auto& e : entity["entitlements"]) {
        if (textMember(e, "kind") != "spell_access" || textMember(e, "sourceKind") != "class" || textMember(e, "sourceId") != classId) continue;
        const std::string id = textMember(e, "key");
        const OrderedJson* spell = catalog.findSpell(id, ruleset);
        if (!spell || !seen.insert(id).second) continue;
        const int level = intMember(*spell, "level");
        if (level < 1 || level > castable) continue;
        out.push_back(option(id, textMember(*spell, "name").empty() ? prettify(id) : textMember(*spell, "name"), "Level " + std::to_string(level)));
    }
    return out;
}

bool keepsSpellbook(const OrderedJson* classRecord) { return classRecord && textMember(*classRecord, "spellPreparationPolicy") == "spellbook_prepared"; }

}   // namespace

OrderedJson classPreparableSpells(const CharacterDocument& character, const std::string& classId, const ItemCatalog& catalog) {
    const OrderedJson& entity = character.entity();
    // a wizard prepares from the spellbook it has learned
    if (keepsSpellbook(catalog.findClass(classId))) return spellbookOf(entity, classId, catalog);
    std::string ruleset = textMember(entity, "rulesetId");
    if (ruleset.empty()) ruleset = dnd5e::defaultRulesetId();
    OrderedJson def = OrderedJson::object();
    def["id"] = "prepare";   // no "cantrip" in it, so the leveled spells of the list, up to what the slots allow
    def["kind"] = "spell";
    def["forClassId"] = classId;
    return spellOptionsOf(entity, def, classId, ruleset, std::string(), catalog);
}

ChoiceResult setPreparedFromClassList(CharacterDocument& character, const std::string& classId, const std::vector<std::string>& spellIds,
                                      const ItemCatalog& catalog, const mechanics::OverruleSet& overrule) {
    int limit = -1;
    for (const auto& a : preparedAllowances(character, catalog)) {
        if (a.classId == classId) limit = a.limit;
    }
    if (limit < 0) return refuse("That class does not prepare spells from a list.");
    // more than the allowance is a stop the person may go past ("Prepare anyway", 2026-11-15)
    mechanics::Gate gate(overrule);
    if (static_cast<int>(spellIds.size()) > limit &&
        !gate.pass({restriction::kPreparedLimit, "This class may prepare " + std::to_string(limit) + " spell" + (limit == 1 ? "" : "s") + ", not " +
                                                     std::to_string(spellIds.size()) + "."})) {
        ChoiceResult refused = refuse(gate.blocked().front().reason);
        refused.blockedBy = gate.blocked();
        return refused;
    }
    std::set<std::string> wanted(spellIds.begin(), spellIds.end());
    if (wanted.size() != spellIds.size()) return refuse("A spell can be prepared only once.");
    const bool book = keepsSpellbook(catalog.findClass(classId));

    CharacterDocument work = character;
    OrderedJson& entity = work.entity();
    const std::string choiceId = "prepared_list:" + classId;
    if (!entity.contains("spellcasting") || !entity["spellcasting"].is_object()) return refuse("This character does not cast spells.");
    if (!entity["spellcasting"]["prepared"].is_array()) entity["spellcasting"]["prepared"] = OrderedJson::array();
    if (!entity.contains("entitlements") || !entity["entitlements"].is_array()) entity["entitlements"] = OrderedJson::array();

    // what was prepared from this class before. A list caster's own entitlements mark it; a spellbook caster's are the prepared spells that are in the book.
    std::set<std::string> before;
    if (book) {
        std::set<std::string> inBook;
        for (const auto& o : spellbookOf(entity, classId, catalog)) inBook.insert(textMember(o, "id"));
        for (const auto& id : entity["spellcasting"]["prepared"]) {
            if (id.is_string() && inBook.count(id.get<std::string>())) before.insert(id.get<std::string>());
        }
        for (const auto& id : spellIds) {
            if (!inBook.count(id)) return refuse("\"" + id + "\" is not in this class's spellbook at a level the character can cast.");
        }
    } else {
        OrderedJson kept = OrderedJson::array();
        for (const auto& e : entity["entitlements"]) {
            if (textMember(e, "kind") == "spell_access" && textMember(e, "sourceKind") == "class" && textMember(e, "sourceId") == classId &&
                textMember(e, "choiceId") == choiceId)
                before.insert(textMember(e, "key"));
            else kept.push_back(e);
        }
        entity["entitlements"] = kept;
    }
    if (before == wanted) return refuse("Those spells are already prepared.");
    OrderedJson stillPrepared = OrderedJson::array();
    for (const auto& id : entity["spellcasting"]["prepared"]) {
        if (!(id.is_string() && before.count(id.get<std::string>()))) stillPrepared.push_back(id);
    }
    entity["spellcasting"]["prepared"] = stillPrepared;
    if (!book) {
        reconcileEntity(work, &catalog);   // the character's known spells follow its entitlements
        // what the list offers is judged with the earlier choice set aside: the list leaves out what the character already has, and that includes what it chose before
        std::set<std::string> offered;
        for (const auto& o : classPreparableSpells(work, classId, catalog)) offered.insert(textMember(o, "id"));
        for (const auto& id : spellIds) {
            if (!offered.count(id)) return refuse("\"" + id + "\" is not on this class's list at a level the character can cast.");
        }
    }
    for (const auto& id : spellIds) {
        if (!book) {
            OrderedJson rec = OrderedJson::object();
            rec["kind"] = "spell_access";
            rec["key"] = id;
            rec["sourceKind"] = "class";
            rec["sourceId"] = classId;
            rec["choiceId"] = choiceId;
            grantEntitlement(entity, rec, &catalog);
        }
        OrderedJson& now = entity["spellcasting"]["prepared"];
        bool has = false;
        for (const auto& p : now) has = has || (p.is_string() && p.get<std::string>() == id);
        if (!has) now.push_back(id);
    }
    ChoiceResult done = finish(character, work, catalog);
    done.overruled = gate.overruled();
    return done;
}

namespace {

// the spells prepared from this class: a list caster's own picks are marked by their entitlement, a spellbook caster's are the prepared spells in the book
std::set<std::string> preparedFromClass(const OrderedJson& entity, const std::string& classId, const ItemCatalog& catalog) {
    std::set<std::string> out;
    if (keepsSpellbook(catalog.findClass(classId))) {
        std::set<std::string> inBook;
        for (const auto& o : spellbookOf(entity, classId, catalog)) inBook.insert(textMember(o, "id"));
        if (entity.contains("spellcasting") && entity["spellcasting"].is_object() && isArray(entity["spellcasting"], "prepared")) {
            for (const auto& id : entity["spellcasting"]["prepared"]) {
                if (id.is_string() && inBook.count(id.get<std::string>())) out.insert(id.get<std::string>());
            }
        }
        return out;
    }
    if (!isArray(entity, "entitlements")) return out;
    const std::string choiceId = "prepared_list:" + classId;
    for (const auto& e : entity["entitlements"]) {
        if (textMember(e, "kind") == "spell_access" && textMember(e, "sourceKind") == "class" && textMember(e, "sourceId") == classId &&
            textMember(e, "choiceId") == choiceId)
            out.insert(textMember(e, "key"));
    }
    return out;
}

}   // namespace

OrderedJson classPreparePicker(const CharacterDocument& character, const std::string& classId, const ItemCatalog& catalog) {
    const OrderedJson& entity = character.entity();
    std::string ruleset = textMember(entity, "rulesetId");
    if (ruleset.empty()) ruleset = dnd5e::defaultRulesetId();
    const std::set<std::string> chosen = preparedFromClass(entity, classId, catalog);
    struct Row {
        int level;
        std::string label;
        OrderedJson json;
    };
    std::vector<Row> rows;
    std::set<std::string> seen;
    auto add = [&](const std::string& id, const std::string& label, bool isChosen) {
        if (!seen.insert(id).second) return;
        const OrderedJson* spell = catalog.findSpell(id, ruleset);
        const int level = spell ? intMember(*spell, "level") : 0;
        OrderedJson row = option(id, label, "Level " + std::to_string(level));
        row["chosen"] = isChosen;
        rows.push_back({level, label, row});
    };
    // a list caster's choice is on its entitlements, so the offered list leaves it out; it comes first and the rest follow
    for (const auto& id : chosen) {
        const OrderedJson* spell = catalog.findSpell(id, ruleset);
        add(id, spell && !textMember(*spell, "name").empty() ? textMember(*spell, "name") : prettify(id), true);
    }
    for (const auto& o : classPreparableSpells(character, classId, catalog))
        add(textMember(o, "id"), textMember(o, "label"), chosen.count(textMember(o, "id")) > 0);
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.level != b.level ? a.level < b.level : a.label < b.label; });
    OrderedJson out = OrderedJson::array();
    for (const auto& r : rows) out.push_back(r.json);
    return out;
}

OrderedJson preparedClassRows(const CharacterDocument& character, const ItemCatalog& catalog) {
    OrderedJson out = OrderedJson::array();
    for (const auto& a : preparedAllowances(character, catalog)) {
        const OrderedJson* record = catalog.findClass(a.classId);
        OrderedJson row = OrderedJson::object();
        row["classId"] = a.classId;
        row["label"] = record && !textMember(*record, "name").empty() ? textMember(*record, "name") : prettify(a.classId);
        row["policy"] = a.policy;
        row["classLevel"] = a.classLevel;
        row["limit"] = a.limit;
        row["prepared"] = static_cast<int>(preparedFromClass(character.entity(), a.classId, catalog).size());
        row["fromList"] = !keepsSpellbook(record);
        out.push_back(row);
    }
    return out;
}

namespace {

// a tool or language choice's options: those not held, from its own list, or else every one a person may choose
void addToolOrLanguageOptions(OrderedJson& options, const OrderedJson& def, const OrderedJson& entity, const std::string& kind, bool literal,
                              const dnd5e::Vocabulary& vocabulary) {
    std::set<std::string> held;
    const char* listKey = kind == "tool" ? "tools" : "languages";
    if (isObject(entity, "proficiencies") && isArray(entity["proficiencies"], listKey)) {
        for (const auto& t : entity["proficiencies"][listKey]) {
            if (t.is_string()) held.insert(t.get<std::string>());
        }
    }
    std::set<std::string> restrictTo;
    if (literal) {
        for (const auto& o : def["pool"])
            restrictTo.insert(o.contains("value") && o["value"].is_string() ? o["value"].get<std::string>() : textMember(o, "id"));
    }
    for (const auto& entry : kind == "tool" ? vocabulary.tools : vocabulary.languages) {
        if (held.count(entry.id)) continue;
        if (literal) {
            if (!restrictTo.count(entry.id)) continue;
        } else if (kind == "language") {
            const auto& selectable = vocabulary.selectableLanguageGroups;
            if (std::find(selectable.begin(), selectable.end(), entry.group) == selectable.end()) continue;
        }
        options.push_back(option(entry.id, entry.name, prettify(entry.group)));
    }
}

// a feature pool's options: a repeatable one once per target left, the others unless already held, each with what it lacks
void addFeaturePoolOptions(OrderedJson& options, const OrderedJson& def, const OrderedJson& entity, const std::string& owner, const ItemCatalog& catalog,
                           const std::set<std::string>& knownFeatureIds, const std::set<std::string>& takenSelections) {
    for (const auto& o : optionsOf(def, catalog)) {
        const std::string id = textMember(o, "id");
        const OrderedJson feature = o.contains("value") && o["value"].is_object() ? o["value"] : OrderedJson::object();
        const bool repeatable = isObject(o, "repeatable");
        if (repeatable) {
            // the option's OWN prerequisites (e.g. "Level 2+, a damage-dealing cantrip") gate whether it's
            // offered at all; which cantrip/feat it can be taken FOR is a separate, per-target narrowing
            const OrderedJson* needs = isArray(o, "requires") ? &o["requires"] : nullptr;
            const std::vector<std::string> unmet = checkPrerequisites(entity, needs, {}, owner, catalog).unmet;
            if (!unmet.empty()) {
                options.push_back(option(id, textMember(o, "label"), textMember(feature, "description"), unmet));
                continue;
            }
            bool any = false;
            for (const auto& t : repeatableTargetsOf(entity, o, catalog)) {
                const std::string sel = id + "::" + t.id;
                if (takenSelections.count(sel)) continue;
                any = true;
                options.push_back(option(sel, textMember(o, "label") + " (" + t.label + ")", textMember(feature, "description"), {}));
            }
            if (!any) options.push_back(option(id, textMember(o, "label"), textMember(feature, "description"), {"No eligible target left for this option."}));
            continue;
        }
        if (knownFeatureIds.count(textMember(feature, "id"))) continue;
        const OrderedJson* needs = isArray(o, "requires") ? &o["requires"] : nullptr;
        const std::vector<std::string> unmet = checkPrerequisites(entity, needs, {}, owner, catalog).unmet;
        options.push_back(option(id, textMember(o, "label"), textMember(feature, "description"), unmet));
        if (flagMember(o, "homebrew", false)) options.back()["homebrew"] = true;
        if (!unmet.empty()) options.back()["blockedBy"] = unmetRestrictions(unmet);   // what a person may overrule to take it anyway
    }
}

// the ability a skill is based on ("dex"), a pack's skills included; empty for a skill nobody described
std::string abilityOfSkill(const dnd5e::Vocabulary& vocabulary, const std::string& skill) {
    for (const auto& entry : vocabulary.skills)
        if (entry.id == skill) return entry.ability;
    return {};
}

// a pick from a fixed list (skills, equipment, a casting ability): its options and, for skills, how many picks those already held leave
void addPickOptions(OrderedJson& options, OrderedJson& row, const OrderedJson& def, const OrderedJson& entity, const std::string& kind,
                    const ItemCatalog& catalog, const std::string& skillOverlapMode, const dnd5e::Vocabulary& vocabulary) {
    const OrderedJson pool = literalPoolOf(def, entity);
    for (const auto& o : pool) {
        std::string detail;
        OrderedJson items = OrderedJson::array();   // what an equipment option gives, for a card: the same item twice is one entry with a count
        if (kind == "equipment" && isArray(o, "value")) {
            for (const auto& item : o["value"]) {
                if (!item.is_string()) continue;
                const auto [baseId, quantity] = parseStartingItem(item.get<std::string>());
                const OrderedJson* itemDef = catalog.find(itemIdForCharacter(baseId, textMember(entity, "rulesetId"), catalog));
                std::string name = itemDef ? textMember(*itemDef, "name") : std::string();
                if (name.empty()) name = prettify(baseId);
                bool merged = false;
                for (auto& held : items) {
                    if (textMember(held, "id") != baseId) continue;
                    held["quantity"] = intMember(held, "quantity", 0) + quantity;
                    merged = true;
                }
                if (!merged) items.push_back(OrderedJson{{"id", baseId}, {"name", name}, {"quantity", quantity}});
                if (quantity > 1) name += " x" + std::to_string(quantity);
                detail += (detail.empty() ? "" : ", ") + name;
            }
        }
        OrderedJson entry = option(textMember(o, "id"), textMember(o, "label"), detail);
        if (kind == "equipment") entry["items"] = items;
        if (kind == "equipment" && isObject(o, "itemFilter")) {
            const OrderedJson& filter = o["itemFilter"];
            const int quantity = intMember(filter, "quantity", 1);
            const std::string weaponClass = isObject(filter, "constraint") ? textMember(filter["constraint"], "weaponClass") : std::string();
            std::string note =
                "choose " + std::to_string(quantity) + " " + (weaponClass.empty() ? "" : weaponClass + " ") + "weapon" + (quantity > 1 ? "s" : "");
            detail += (detail.empty() ? "" : " + ") + note;
            entry["detail"] = detail;
            entry["filterNote"] = note;   // the pick still to make, apart from the items it gives
            entry["itemFilter"] = filter;   // raw {quantity, constraint:{category,weaponClass,weaponRange}} for the QML picker
        }
        if (kind == "skill") {
            const std::string skill = o.contains("value") && o["value"].is_string() ? o["value"].get<std::string>() : std::string();
            entry["alreadyTrained"] = skillTrained(entity, skill);
            entry["ability"] = abilityOfSkill(vocabulary, skill);
        }
        options.push_back(entry);
    }
    if (kind == "skill") {
        // the background (or species) may already hold some of the class's skills: how many picks that leaves, by the table's rule
        int pickable = 0;
        std::set<std::string> listed;
        for (const auto& o : pool) {
            const std::string skill = o.contains("value") && o["value"].is_string() ? o["value"].get<std::string>() : std::string();
            listed.insert(skill);
            if (!skillTrained(entity, skill)) ++pickable;
        }
        const int count = intMember(def, "count");
        const int shortfall = std::max(0, count - pickable);
        row["achievable"] = skillOverlapMode == "warn" ? std::min(count, pickable) : count;
        row["held"] = static_cast<int>(listed.size()) - pickable;   // listed skills the character already has
        int replacementsOpened = 0;
        if (skillOverlapMode != "warn" && shortfall > 0 && isObject(entity["skills"], "skills")) {
            for (const auto& [name, skill] : entity["skills"]["skills"].items()) {
                if (listed.count(name) || truthyMember(skill, "trained")) continue;
                OrderedJson entry = option("repl_" + name, prettify(name), "Replacement");
                entry["alreadyTrained"] = false;
                entry["ability"] = abilityOfSkill(vocabulary, name);
                entry["replacement"] = true;
                options.push_back(entry);
                ++replacementsOpened;
            }
        }
        row["replacements"] = replacementsOpened;
    }
}

}   // namespace

OrderedJson describePendingChoices(const CharacterDocument& character, const ItemCatalog& catalog, bool featsEnabled, const std::string& skillOverlapMode) {
    const OrderedJson& entity = character.entity();
    OrderedJson out = OrderedJson::array();
    if (!isArray(entity, "choices")) return out;
    std::string ruleset = textMember(entity, "rulesetId");
    if (ruleset.empty()) ruleset = dnd5e::defaultRulesetId();
    const dnd5e::Vocabulary vocabulary = dnd5e::dnd5eVocabulary(catalog);   // once for every skill, tool and language choice below

    std::set<std::string> knownFeatureIds;
    if (isArray(entity, "features")) {
        for (const auto& f : entity["features"]) knownFeatureIds.insert(textMember(f, "id"));
    }
    // every resolved choice's own selections, whole strings ("optId" or "optId::targetId") -- a repeatable option
    // (C26) is taken once per target, so its availability is keyed on the exact selection, not the bare feature id
    std::set<std::string> takenSelections;
    if (isArray(entity, "choices")) {
        for (const auto& c : entity["choices"]) {
            if (!truthyMember(c, "resolved") || !isArray(c, "selections")) continue;
            for (const auto& s : c["selections"]) {
                if (s.is_string()) takenSelections.insert(s.get<std::string>());
            }
        }
    }

    for (const auto& state : entity["choices"]) {
        if (truthyMember(state, "resolved")) continue;
        const OrderedJson& def = state["definition"];
        const std::string kind = textMember(def, "kind");
        OrderedJson row = OrderedJson::object();
        row["id"] = textMember(state, "id");
        row["prompt"] = textMember(def, "prompt");
        row["kind"] = kind;
        row["count"] = intMember(def, "count");
        row["grantedAt"] = intMember(state, "grantedAt");
        row["forClassId"] = textMember(def, "forClassId");
        OrderedJson options = OrderedJson::array();
        std::string mode = "unsupported", reason;
        const std::string owner = !textMember(def, "forClassId").empty() ? textMember(def, "forClassId") : textMember(entity["identity"], "classId");
        const bool literal = isArray(def, "pool");

        if (kind == "asi") {
            // which paths the window may offer: the table's asiMode was written on the choice when it was opened
            std::string allow = textMember(def, "allow");
            if (!featsEnabled && allow == "feat") {
                reason = "Feats are not allowed at this table.";   // a feat-only choice cannot be taken: mode stays unsupported
            } else {
                mode = "asi";
                if (!featsEnabled) allow = "asi";
            }
            row["allow"] = (allow == "asi" || allow == "feat") ? allow : std::string("either");
        } else if (kind == "subclass") {
            const auto subs = catalog.subclassesOf(owner);
            if (subs.empty()) {
                reason = "No subclass of this class is in the installed content packs.";
            } else {
                mode = "subclass";
                for (const OrderedJson* s : subs) options.push_back(option(textMember(*s, "id"), textMember(*s, "name")));
            }
        } else if (kind == "spell") {
            mode = "spell";
            options = spellOptionsOf(entity, def, owner, ruleset, std::string(), catalog);
        } else if (kind == "expertise") {
            mode = "expertise";
            std::set<std::string> restrict;
            if (literal) {
                for (const auto& o : def["pool"])
                    restrict.insert(o.contains("value") && o["value"].is_string() ? o["value"].get<std::string>() : textMember(o, "id"));
            }
            if (isObject(entity["skills"], "skills")) {
                for (const auto& [name, skill] : entity["skills"]["skills"].items()) {
                    if (!truthyMember(skill, "trained") || truthyMember(skill, "expertise") || (literal && !restrict.count(name))) continue;
                    options.push_back(option(name, prettify(name)));
                    options.back()["ability"] = abilityOfSkill(vocabulary, name);
                }
            }
        } else if (kind == "tool" || kind == "language") {
            mode = kind;
            addToolOrLanguageOptions(options, def, entity, kind, literal, vocabulary);
        } else if (kind == "allocate") {
            if (!literal) {
                reason = "This choice has no fixed list of entries.";
            } else {
                mode = "allocate";
                row["budget"] = intMember(def, "budget");
                row["costPerStep"] = std::max(1, intMember(def, "costPerStep", 1));
                row["spendAll"] = truthyMember(def, "spendAll");
                for (const auto& o : def["pool"]) {
                    OrderedJson entry = OrderedJson::object();
                    entry["id"] = textMember(o, "id");
                    entry["label"] = textMember(o, "label");
                    entry["description"] = isObject(o, "value") ? textMember(o["value"], "description") : std::string();
                    entry["max"] = intMember(o, "max", 1);
                    options.push_back(entry);
                }
            }
        } else if (kind == "feature_pool") {
            if (!literal) {
                reason = "This choice has no fixed list of options.";
            } else {
                mode = "pool";
                addFeaturePoolOptions(options, def, entity, owner, catalog, knownFeatureIds, takenSelections);
                row["takesOwnOptions"] = takesOwnOptions(def);
                row["listId"] = textMember(def, "id");
            }
        } else if (kind == "infusion") {
            for (const KnownInfusion& i : learnableInfusions(entity, catalog)) {
                OrderedJson o = option(i.id, i.name, "Level " + std::to_string(i.minLevel) + (i.itemType.empty() ? std::string() : " · " + i.itemType));
                o["description"] = i.description;
                if (i.homebrew) o["homebrew"] = true;
                options.push_back(std::move(o));
            }
            if (options.empty()) reason = "The installed content has no infusion this character can learn now.";
            else mode = "infusion";
        } else if ((literal || (kind == "skill" && !literalPoolOf(def, entity).empty())) &&
                   (kind == "skill" || kind == "equipment" || kind == "spellcasting_ability")) {
            mode = "pick";
            addPickOptions(options, row, def, entity, kind, catalog, skillOverlapMode, vocabulary);
        } else {
            reason = "The native app cannot take this kind of choice yet (" + kind + ").";
        }
        row["mode"] = mode;
        row["reason"] = reason;
        row["options"] = options;
        if (kind == "equipment") {   // which group of the starting gear a choice is, and how it is offered
            row["group"] = textMember(def, "equipmentGroup");
            row["style"] = textMember(def, "equipmentStyle");
        }
        out.push_back(row);
    }
    return out;
}

OrderedJson describeFeats(const CharacterDocument& character, const ItemCatalog& catalog) {
    const OrderedJson& entity = character.entity();
    std::string ruleset = textMember(entity, "rulesetId");
    if (ruleset.empty()) ruleset = dnd5e::defaultRulesetId();
    std::set<std::string> taken;
    if (isArray(entity, "features")) {
        for (const auto& f : entity["features"]) {
            if (isObject(f, "source") && textMember(f["source"], "kind") == "feat") taken.insert(textMember(f["source"], "refId"));
        }
    }
    OrderedJson out = OrderedJson::array();
    auto describeOne = [&](const OrderedJson& feat) -> void {
        const std::string id = textMember(feat, "id");
        if (taken.count(id)) return;
        OrderedJson row = OrderedJson::object();
        row["id"] = id;
        row["name"] = textMember(feat, "name");
        row["description"] = textMember(feat, "description");
        row["prerequisite"] = textMember(feat, "prerequisite");
        OrderedJson abilities = OrderedJson::array();
        int amount = 0;
        if (isObject(feat, "abilityChoice")) {
            abilities = isArray(feat["abilityChoice"], "options") ? feat["abilityChoice"]["options"] : OrderedJson::array();
            amount = intMember(feat["abilityChoice"], "amount");
        }
        row["abilityOptions"] = abilities;
        row["amount"] = amount;
        OrderedJson picks = OrderedJson::array();
        if (isObject(feat, "skillChoice") && isArray(feat["skillChoice"], "picks")) {
            for (const auto& p : feat["skillChoice"]["picks"]) {
                picks.push_back(OrderedJson{
                    {"id", textMember(p, "id")}, {"label", textMember(p, "label")}, {"mode", textMember(p, "mode")}, {"from", textMember(p, "from")}});
            }
        }
        row["skillPicks"] = picks;
        row["needsPendingChoices"] = isArray(feat, "pendingChoices") && !feat["pendingChoices"].empty();
        out.push_back(row);
    };
    for (const OrderedJson* feat : catalog.featsFor(ruleset)) describeOne(*feat);
    for (const OrderedJson& feature : catalog.standaloneFeaturesAsFeats(ruleset)) describeOne(feature);
    return out;
}

}   // namespace grimoire
