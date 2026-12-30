#include "core/ruleset/dnd5e/rules/OlderCharacter.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/OriginPicks.h"

#include <algorithm>
#include <map>
#include <regex>
#include <set>
#include <vector>

namespace grimoire {

namespace {

// every feature, count and choice today's content gives this character, wherever it stands in its record (a level's grants, an option to pick)
struct CurrentRules {
    const OrderedJson* race = nullptr;
    const OrderedJson* subrace = nullptr;
    std::map<std::string, OrderedJson> counts;   // by resource id; one that follows a formula before one that does not
    std::map<std::string, OrderedJson> traits;   // by traitKey
    std::map<std::string, OrderedJson> choices;   // by id
};

bool empty(const OrderedJson& record, const char* list) { return arrayOrEmpty(record, list).empty(); }

std::string traitKey(const OrderedJson& feature) { return textMember(objectOrEmpty(feature, "source"), "refId") + ":" + textMember(feature, "id"); }

bool hasFormula(const OrderedJson& count) {
    return truthyMember(count, "perProficiencyBonus") || truthyMember(count, "perAbilityModifier") || truthyMember(count, "perLevel");
}

void readRecord(const OrderedJson& x, CurrentRules& rules) {
    if (x.is_object()) {
        const std::string id = textMember(x, "id"), count = textMember(x, "resourceId");
        if (!count.empty() && memberOrNull(x, "maximum").is_number()) {
            const auto [at, added] = rules.counts.emplace(count, x);
            if (!added && !hasFormula(at->second) && hasFormula(x)) at->second = x;
        }
        if (!id.empty() && arrayMember(x, "effects") && objectMember(x, "source")) rules.traits[traitKey(x)] = x;
        if (!id.empty() && !textMember(x, "kind").empty() && memberOrNull(x, "prompt").is_string()) rules.choices[id] = x;
    }
    if (x.is_structured())
        for (const auto& part : x) readRecord(part, rules);
}

struct HeldClass {
    std::string classId, subclassId;
    int level = 0;
};

std::vector<HeldClass> classesOf(const OrderedJson& entity) {
    std::vector<HeldClass> out;
    const OrderedJson& identity = objectOrEmpty(entity, "identity");
    for (const auto& c : arrayOrEmpty(identity, "classes")) out.push_back({textMember(c, "classId"), textMember(c, "subclassId"), intMember(c, "level")});
    if (out.empty() && !textMember(identity, "classId").empty())
        out.push_back({textMember(identity, "classId"), textMember(identity, "subclassId"), intMember(identity, "level")});
    return out;
}

CurrentRules currentRulesFor(const OrderedJson& entity, const ItemCatalog& catalog) {
    CurrentRules rules;
    const OrderedJson& identity = objectOrEmpty(entity, "identity");
    const std::string raceId = textMember(identity, "raceId"), subraceId = textMember(identity, "subRaceId");
    for (const HeldClass& held : classesOf(entity)) {
        if (const OrderedJson* cls = catalog.findClass(held.classId)) readRecord(classProgression(*cls), rules);
        if (const OrderedJson* sub = held.subclassId.empty() ? nullptr : catalog.findSubclass(held.classId, held.subclassId))
            readRecord(arrayOrEmpty(*sub, "entries"), rules);
    }
    rules.race = raceId.empty() ? nullptr : catalog.findRecord("race", raceId);
    if (rules.race) {
        for (const OrderedJson* s : catalog.subracesOf(raceId))
            if (textMember(*s, "id") == subraceId) rules.subrace = s;
        readRecord(*rules.race, rules);
        if (rules.subrace) readRecord(*rules.subrace, rules);
    }
    for (const auto& id : arrayOrEmpty(entity, "knownInfusionIds"))
        if (const OrderedJson* infusion = id.is_string() ? catalog.findInfusion(id.get<std::string>()) : nullptr) readRecord(*infusion, rules);
    std::set<std::string> feats;
    for (const auto& f : arrayOrEmpty(entity, "features"))
        if (const OrderedJson& source = objectOrEmpty(f, "source"); textMember(source, "kind") == "feat") feats.insert(textMember(source, "refId"));
    for (const auto& id : feats)
        if (const OrderedJson* feat = catalog.findFeat(id, textMember(entity, "rulesetId"))) readRecord(*feat, rules);
    return rules;
}

// a count that was a fixed number follows the ability, the proficiency bonus or the level its rule names
void giveCountFormulas(OrderedJson& entity, const CurrentRules& rules) {
    for (auto& held : entity["resources"]["custom"]) {
        const auto now = rules.counts.find(textMember(held, "id"));
        if (hasFormula(held) || now == rules.counts.end() || !hasFormula(now->second)) continue;
        held["name"] = memberOrNull(now->second, "name");
        for (const char* key : kCountFormula)
            if (truthyMember(now->second, key)) held[key] = now->second[key];
    }
}

bool growsWithLevel(const OrderedJson& feature) {
    const OrderedJson& does = arrayOrEmpty(feature, "abilityEffects");
    return std::any_of(does.begin(), does.end(), [](const OrderedJson& a) { return a.is_object() && truthyMember(a, "diceByLevel"); });
}

bool addsToASense(const OrderedJson& feature) {
    const OrderedJson& effects = arrayOrEmpty(feature, "effects");
    return std::any_of(effects.begin(), effects.end(), [](const OrderedJson& e) { return truthyMember(e, "senseExtends"); });
}

const OrderedJson& costOf(const OrderedJson& feature) { return objectOrEmpty(objectOrEmpty(feature, "activation"), "resourceCost"); }

// an old copy that speaks about the program, or lacks what makes the trait do what its text says
bool isBehind(const OrderedJson& held, const OrderedJson& now) {
    return (speaksOfTheProgram(textMember(held, "description")) && !speaksOfTheProgram(textMember(now, "description"))) ||
           (empty(held, "effects") && !empty(now, "effects")) || (empty(held, "abilityEffects") && !empty(now, "abilityEffects")) ||
           (costOf(held).empty() && !costOf(now).empty()) || (!growsWithLevel(held) && growsWithLevel(now)) || (!addsToASense(held) && addsToASense(now));
}

// the count a trait spends, when the character does not have it yet
void giveUses(OrderedJson& entity, const OrderedJson& trait, const CurrentRules& rules, const ItemCatalog& catalog) {
    const std::string id = textMember(costOf(trait), "resourceId");
    const auto uses = rules.counts.find(id);
    if (id.empty() || uses == rules.counts.end()) return;
    for (const auto& r : entity["resources"]["custom"])
        if (textMember(r, "id") == id) return;
    const auto has = [&](const OrderedJson* from) {
        if (!from) return false;
        const OrderedJson& counts = arrayOrEmpty(*from, "resources");
        return std::any_of(counts.begin(), counts.end(), [&](const OrderedJson& r) { return textMember(r, "resourceId") == id; });
    };
    const OrderedJson& from = objectOrEmpty(trait, "source");
    const GrantSource source = has(&trait)          ? GrantSource{"feature", textMember(trait, "id"), ""}
                               : has(rules.subrace) ? GrantSource{"subrace", textMember(*rules.subrace, "id"), ""}
                               : has(rules.race)    ? GrantSource{"race", textMember(*rules.race, "id"), ""}
                                                    : GrantSource{textMember(from, "kind"), textMember(from, "refId"), ""};
    applyGrant(entity, OrderedJson{{"kind", "resource"}, {"value", uses->second}}, 0, "", &source, &catalog);
}

// Such a copy becomes today's. A text the player wrote stays.
void giveTodaysTraits(OrderedJson& entity, const CurrentRules& rules, const ItemCatalog& catalog) {
    std::vector<OrderedJson> renewed;
    for (auto& held : entity["features"]) {
        const auto found = rules.traits.find(traitKey(held));
        if (found == rules.traits.end() || !isBehind(held, found->second)) continue;
        const OrderedJson& now = found->second;
        for (const char* key : {"name", "passive"})
            if (now.contains(key)) held[key] = now[key];
        if (speaksOfTheProgram(textMember(held, "description"))) held["description"] = textMember(now, "description");
        if (textMember(objectOrEmpty(held, "source"), "kind") == "race" && memberOrNull(now, "level").is_number()) held["level"] = now["level"];
        for (const char* key : {"effects", "abilityEffects"})
            if (!empty(now, key)) held[key] = now[key];
        if (objectMember(now, "activation")) held["activation"] = now["activation"];
        renewed.push_back(held);
    }
    for (const auto& trait : renewed) {
        grantFeatureSpells(entity, trait, &catalog);
        giveUses(entity, trait, rules, catalog);
    }
}

// An infused item holds a copy too. The damage type it was made for is in that copy, so only what it lacks is taken over.
void giveTodaysInfusions(OrderedJson& entity, const CurrentRules& rules) {
    for (const char* place : {"equipped", "carried"}) {
        if (!arrayMember(objectOrEmpty(entity, "inventory"), place)) continue;
        for (auto& item : entity["inventory"][place]) {
            if (textMember(item, "infusedWith").empty() || !arrayMember(item, "features")) continue;
            for (auto& held : item["features"]) {
                const auto now = rules.traits.find(traitKey(held));
                if (now == rules.traits.end() || addsToASense(held) || !addsToASense(now->second)) continue;
                held["description"] = textMember(now->second, "description");
                held["effects"] = now->second["effects"];
            }
        }
    }
}

std::vector<std::string> spellsOf(const OrderedJson& feature) {
    std::vector<std::string> out;
    for (const auto& e : arrayOrEmpty(feature, "effects")) {
        if (textMember(e, "type") != "grant_spell") continue;
        for (const char* key : {"spellIds", "cantripIds"})
            for (const auto& id : arrayOrEmpty(e, key))
                if (id.is_string()) out.push_back(id.get<std::string>());
    }
    return out;
}

bool bringsOnlySpells(const OrderedJson& feature) {
    const OrderedJson& effects = arrayOrEmpty(feature, "effects");
    return !effects.empty() && std::all_of(effects.begin(), effects.end(), [](const OrderedJson& e) {
        return textMember(e, "type") == "grant_spell" || textMember(e, "target").rfind("spell_list:", 0) == 0;
    });
}

bool isTakenOff(const OrderedJson& entity, const std::string& id) {
    const OrderedJson& off = arrayOrEmpty(entity, "takenOff");
    return std::any_of(off.begin(), off.end(), [&](const OrderedJson& x) { return x.is_string() && x.get<std::string>() == id; });
}

bool isAccess(const OrderedJson& entitlement) {
    const std::string kind = textMember(entitlement, "kind");
    return kind == "spell_access" || kind == "cantrip_access";
}

void giveTrait(OrderedJson& entity, const OrderedJson& trait, int level, const CurrentRules& rules, const ItemCatalog& catalog) {
    const std::string id = textMember(trait, "id");
    if (isTakenOff(entity, id)) return;
    for (const auto& f : arrayOrEmpty(entity, "features"))
        if (textMember(f, "id") == id) return;
    applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", trait}}, level, "", nullptr, &catalog);
    giveUses(entity, trait, rules, catalog);
}

// takes these features off, with the spells that only they brought
void takeTraits(OrderedJson& entity, const std::set<std::string>& ids) {
    OrderedJson features = OrderedJson::array(), entitlements = OrderedJson::array();
    std::set<std::string> kept, taught;   // what the others bring; what these brought, with where from
    const auto from = [](const std::string& kind, const std::string& id, const std::string& spell) { return kind + ":" + id + ":" + spell; };
    for (const auto& f : arrayOrEmpty(entity, "features")) {
        const OrderedJson& source = objectOrEmpty(f, "source");
        const bool goes = ids.count(textMember(f, "id")) > 0;
        for (const auto& spell : spellsOf(f))
            (goes ? taught : kept).insert(goes ? from(textMember(source, "kind"), textMember(source, "refId"), spell) : spell);
        if (!goes) features.push_back(f);
    }
    if (features.size() == arrayOrEmpty(entity, "features").size()) return;
    entity["features"] = features;
    if (!arrayMember(entity, "entitlements")) return;
    for (const auto& e : entity["entitlements"]) {
        const std::string key = textMember(e, "key");
        if (!(isAccess(e) && !kept.count(key) && taught.count(from(textMember(e, "sourceKind"), textMember(e, "sourceId"), key)))) entitlements.push_back(e);
    }
    entity["entitlements"] = entitlements;
}

// The spells of the species, those of a later level too. Of its lineages only the chosen one's: once everyone was given the spells of all of them.
void giveSpeciesSpells(OrderedJson& entity, const CurrentRules& rules, const ItemCatalog& catalog) {
    if (!rules.race) return;
    const OrderedJson& lineages = arrayOrEmpty(objectOrEmpty(speciesAsking(*rules.race, rules.subrace, "ancestryChoice"), "ancestryChoice"), "options");
    std::set<std::string> held;
    for (const auto& f : arrayOrEmpty(entity, "features")) held.insert(textMember(f, "id"));
    const auto chosen =
        std::find_if(lineages.begin(), lineages.end(), [&](const OrderedJson& o) { return held.count(textMember(objectOrEmpty(o, "feature"), "id")) > 0; });
    std::vector<OrderedJson> gives = speciesTraitsLeft(*rules.race, rules.subrace);
    if (rules.subrace)
        for (const auto& f : arrayOrEmpty(*rules.subrace, "features")) gives.push_back(f);
    if (chosen != lineages.end()) {
        std::set<std::string> others;
        for (auto o = lineages.begin(); o != lineages.end(); ++o)
            for (const auto& f : arrayOrEmpty(*o, "features")) {
                if (o == chosen) gives.push_back(f);
                else others.insert(textMember(f, "id"));
            }
        takeTraits(entity, others);
    }
    for (const auto& f : gives) {
        const int level = intMember(f, "level");
        if (level > 0 || bringsOnlySpells(f)) giveTrait(entity, f, level, rules, catalog);
    }
}

bool bringsSpells(const OrderedJson& choice) {
    if (textMember(choice, "kind") == "spell") return true;
    const OrderedJson& pool = arrayOrEmpty(choice, "pool");
    return std::any_of(pool.begin(), pool.end(), [](const OrderedJson& o) { return !spellsOf(objectOrEmpty(o, "value")).empty(); });
}

bool isAsked(const OrderedJson& entity, const std::string& choiceId) {
    for (const char* list : {"choices", "lockedChoices"})
        for (const auto& c : arrayOrEmpty(entity, list))
            if (textMember(objectOrEmpty(c, "definition"), "id") == choiceId) return true;
    return false;
}

// the spells a subclass always has ready, the list it adds, and the choices that bring spells: what an older character was never given
void giveSubclassSpells(OrderedJson& entity, const CurrentRules& rules, const ItemCatalog& catalog) {
    for (const HeldClass& in : classesOf(entity)) {
        const OrderedJson* record = in.subclassId.empty() ? nullptr : catalog.findSubclass(in.classId, in.subclassId);
        if (!record) continue;
        const GrantSource source{"subclass", in.subclassId, ""};
        const auto missing = [&](const OrderedJson& ids) {
            OrderedJson out = OrderedJson::array();
            for (const auto& id : ids) {
                if (!id.is_string() || isTakenOff(entity, id.get<std::string>())) continue;
                const OrderedJson& owned = arrayOrEmpty(entity, "entitlements");
                const bool has = std::any_of(owned.begin(), owned.end(), [&](const OrderedJson& e) {
                    const std::string from = textMember(e, "sourceId");
                    return isAccess(e) && textMember(e, "key") == id.get<std::string>() && textMember(e, "choiceId").empty() &&
                           (from == in.subclassId || from == in.classId);
                });
                if (!has) out.push_back(id);
            }
            return out;
        };
        for (const auto& entry : arrayOrEmpty(*record, "entries")) {
            const int level = intMember(entry, "level");
            if (level > in.level) continue;
            for (const auto& grant : arrayOrEmpty(entry, "grants")) {
                const std::string kind = textMember(grant, "kind");
                const OrderedJson& value = objectOrEmpty(grant, "value");
                if (kind == "known_spells") {
                    const OrderedJson given{{"spellIds", missing(arrayOrEmpty(value, "spellIds"))}, {"cantripIds", missing(arrayOrEmpty(value, "cantripIds"))}};
                    if (!empty(given, "spellIds") || !empty(given, "cantripIds"))
                        applyGrant(entity, OrderedJson{{"kind", kind}, {"value", given}}, level, in.classId, &source, &catalog);
                } else if (kind == "feature" && bringsOnlySpells(value)) {
                    giveTrait(entity, value, level, rules, catalog);
                }
            }
            for (const auto& choice : arrayOrEmpty(entry, "choices")) {
                if (!bringsSpells(choice) || isAsked(entity, textMember(choice, "id"))) continue;
                OrderedJson asked = choice;
                asked["forClassId"] = in.classId;
                queueChoice(entity, asked, level, in.classId, &source);
            }
        }
    }
}

// every class after the first gives its reduced package: what was left out of it, and the choice it never asked
void giveSecondClasses(OrderedJson& entity, const ItemCatalog& catalog) {
    const std::vector<HeldClass> classes = classesOf(entity);
    for (size_t i = 1; i < classes.size(); ++i)
        if (const OrderedJson* record = catalog.findClass(classes[i].classId)) grantSecondClass(entity, *record, catalog);
}

// a spell still to be picked is picked from the lists its rule names today
void giveTodaysQuestions(OrderedJson& entity, const CurrentRules& rules) {
    if (!arrayMember(entity, "choices")) return;
    for (auto& c : entity["choices"]) {
        if (flagMember(c, "resolved", false) || !objectMember(c, "definition") || textMember(c["definition"], "kind") != "spell") continue;
        OrderedJson& asked = c["definition"];
        const auto now = rules.choices.find(textMember(asked, "id"));
        if (now == rules.choices.end()) continue;
        asked["prompt"] = now->second["prompt"];
        if (const OrderedJson* filter = objectMember(now->second, "spellFilter")) asked["spellFilter"] = *filter;
        else asked.erase("spellFilter");
    }
}

}   // namespace

bool correctOlderCharacter(OrderedJson& entity, const ItemCatalog& catalog) {
    if (textMember(entity, "kind", "character") != "character" || !objectMember(entity, "resources") || !arrayMember(entity["resources"], "custom") ||
        !arrayMember(entity, "features"))
        return false;
    const OrderedJson before = entity;
    const CurrentRules rules = currentRulesFor(entity, catalog);
    giveCountFormulas(entity, rules);
    giveTodaysTraits(entity, rules, catalog);
    giveTodaysInfusions(entity, rules);
    giveSpeciesSpells(entity, rules, catalog);
    giveSubclassSpells(entity, rules, catalog);
    giveSecondClasses(entity, catalog);
    giveTodaysQuestions(entity, rules);
    return entity != before;
}

bool speaksOfTheProgram(const std::string& text) {
    static const std::regex note(
        R"(\b(?:engine|codebase|this app|the app|spell library|content pack|resource pool|formula slot|schema|stat_modifier|grant_\w+|known_spells|cast_spell)\b)"
        R"(|\b(?:modell?ed|disclosed|hard-?coded|placeholder|simplified (?:to|here)|(?:description|flavor|reference)[- ]only|for reference only)\b)"
        R"(|\b(?:not|isn't|aren't|is|are) (?:wired|automated|enforced|auto-\w+|tracked by)\b)"
        R"(|\bapplied mechanically\b|\btracked (?:here|as a)\b|\benforced by\b)"
        R"(|\bno [\w/' -]{0,60}\b(?:hook|mechanism|mechanic|automation|automated effect)\b)"
        R"(|\b(?:on this card|this card only)\b|\bgranted for real\b|\bas a reminder to\b|\bdie to attach\b|\bmanually\b)",
        std::regex::icase | std::regex::optimize);
    static const std::regex raw(R"(\bRAW\b)");
    return std::regex_search(text, note) || std::regex_search(text, raw);
}

}   // namespace grimoire
