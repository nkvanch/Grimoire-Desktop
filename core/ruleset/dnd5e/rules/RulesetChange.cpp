#include "core/ruleset/dnd5e/rules/RulesetChange.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/ContentRefs.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

#include <algorithm>
#include <set>

namespace grimoire {

namespace {

bool hasId(const std::vector<const OrderedJson*>& list, const std::string& id) {
    for (const OrderedJson* r : list)
        if (r && textMember(*r, "id") == id) return true;
    return false;
}

// whether a record of this type and id is in the content a ruleset reads
bool inRuleset(const ItemCatalog& catalog, const std::string& type, const std::string& id, const std::string& ruleset) {
    if (type == "spell") return hasId(catalog.spellsFor(ruleset), id);
    if (type == "item") return hasId(catalog.itemsFor(ruleset), id);
    if (type == "feat") return hasId(catalog.featsFor(ruleset), id);
    if (type == "condition") return hasId(catalog.conditionsFor(ruleset), id);
    if (type == "class" || type == "subclass") {
        // the pack a class or subclass comes from says which ruleset it is for (the 2014 SRD's carry no tag of their own); the person's own are tagged on the record
        const auto packs = catalog.packsCarrying(type, id);
        if (!packs.empty()) {
            for (const auto* p : packs)
                if (p->ruleset.empty() || p->ruleset == ruleset) return true;
            return false;
        }
        const OrderedJson* record = type == "class" ? catalog.findClass(id) : catalog.findSubclass(std::string(), id);
        if (!record) return false;
        const std::string tagged = textMember(*record, "rulesetId");
        return tagged.empty() || tagged == ruleset;
    }
    if (type == "race" || type == "background") return hasId(catalog.recordsFor(type, ruleset), id);
    if (type == "subrace") {
        if (hasId(catalog.recordsFor("subrace", ruleset), id)) return true;
        for (const OrderedJson* race : catalog.recordsFor("race", ruleset)) {
            if (race && hasId(catalog.subracesOf(textMember(*race, "id")), id)) return true;
        }
        return false;
    }
    return false;
}

// a record of this type and id under any ruleset
const OrderedJson* anywhere(const ItemCatalog& catalog, const std::string& type, const std::string& id) {
    if (type == "spell") return catalog.findSpell(id, std::string());
    if (type == "feat") return catalog.findFeat(id, std::string());
    if (type == "condition") return catalog.findCondition(id, std::string());
    if (type == "item") return catalog.find(id);
    if (type == "class") return catalog.findClass(id);
    if (type == "subclass") return catalog.findSubclass(std::string(), id);
    if (type == "race" || type == "background") return catalog.findRecord(type, id);
    if (type == "subrace") {
        if (const OrderedJson* r = catalog.findRecord("subrace", id)) return r;
        for (const OrderedJson* race : catalog.recordsFor("race", std::string())) {
            for (const OrderedJson* sr : catalog.subracesOf(race ? textMember(*race, "id") : std::string()))
                if (sr && textMember(*sr, "id") == id) return sr;
        }
    }
    return nullptr;
}

const KnownRuleset* find(const std::vector<KnownRuleset>& known, const std::string& id) {
    for (const auto& k : known)
        if (k.id == id) return &k;
    return nullptr;
}

struct Ref {
    std::string type, id;
};

// every content reference the character carries: the ones the phone lists for diagnostics, plus feat picks and active conditions
std::vector<Ref> allReferences(const OrderedJson& entity) {
    std::vector<Ref> out;
    std::set<std::string> seen;
    auto add = [&](const std::string& type, const std::string& id) {
        if (!id.empty() && seen.insert(type + ":" + id).second) out.push_back({type, id});
    };
    for (const auto& r : contentReferencesOf(entity)) add(r.type, r.id);
    if (entity.contains("choices") && entity["choices"].is_array()) {
        for (const auto& c : entity["choices"]) {
            if (!c.is_object() || !c.contains("selections") || !c["selections"].is_array()) continue;
            const OrderedJson& definition = c.contains("definition") ? c["definition"] : OrderedJson::object();
            const bool resolved = c.contains("resolved") && c["resolved"].is_boolean() && c["resolved"].get<bool>();
            if (!resolved) continue;
            for (const auto& s : c["selections"]) {
                if (!s.is_string()) continue;
                const std::string sel = s.get<std::string>();
                if (sel.rfind("feat:", 0) == 0) add("feat", sel.substr(5));
                else if (textMember(definition, "kind") == "feat") add("feat", sel);
            }
        }
    }
    const OrderedJson& monitor = entity.contains("conditionMonitor") ? entity["conditionMonitor"] : OrderedJson::object();
    if (monitor.is_object() && monitor.contains("active") && monitor["active"].is_array()) {
        for (const auto& c : monitor["active"]) add("condition", textMember(c, "id"));
    }
    return out;
}

int rank(const std::string& category) { return category == "unresolved" ? 0 : category == "incompatible" ? 1 : 2; }

}   // namespace

namespace {
std::string rulesetOf(const OrderedJson& entity) {
    const std::string own = textMember(entity, "rulesetId");
    return dnd5e::rulesetOrDefault(own);
}

// why a switch is not allowed, or ""
std::string blockedReasonFor(const std::string& currentId, const std::string& targetId, const std::vector<KnownRuleset>& known) {
    const KnownRuleset* from = find(known, currentId);
    const KnownRuleset* to = find(known, targetId);
    if (!to) return "\"" + targetId + "\" isn't a ruleset this app knows.";
    if (from && from->gameId != to->gameId) return "Cannot switch between different games (" + from->gameLabel + " to " + to->gameLabel + ").";
    if (!to->playable) return to->label + " is a ruleset characters can be tagged with here, but this app cannot run them.";
    return {};
}
}   // namespace

std::vector<KnownRuleset> sameGameRulesets(const std::vector<KnownRuleset>& known, const std::string& currentRulesetId) {
    const std::string currentId = dnd5e::rulesetOrDefault(currentRulesetId);
    std::vector<KnownRuleset> out;
    const KnownRuleset* current = find(known, currentId);
    if (current) out.push_back(*current);
    for (const auto& k : known) {
        if (k.id == currentId || !k.playable) continue;
        if (!current || k.gameId == current->gameId) out.push_back(k);
    }
    return out;
}

RulesetChangePreview simulateRulesetChange(const CharacterDocument& character, const std::string& targetRulesetId, const std::vector<KnownRuleset>& known,
                                           const ItemCatalog& catalog) {
    RulesetChangePreview preview;
    const OrderedJson& entity = character.entity();
    preview.current = rulesetOf(entity);
    preview.target = targetRulesetId;
    preview.sameRuleset = preview.current == targetRulesetId;
    preview.blockedReason = blockedReasonFor(preview.current, targetRulesetId, known);
    preview.blocked = !preview.blockedReason.empty();
    if (preview.blocked) {
        preview.issues.push_back({"error", "unsupported_ruleset", preview.blockedReason, targetRulesetId, "rulesetId", ""});
        return preview;   // nothing to compare for a switch that will not be made
    }

    // the character as it would be: the same, with the ruleset set
    const SimulationResult result = simulate(character, &catalog, [&](CharacterDocument& doc) { doc.entity()["rulesetId"] = targetRulesetId; });
    const OrderedJson& after = result.afterDocument.entity();

    for (const auto& ref : allReferences(after)) {
        RulesetChangeItem item{ref.type, ref.id, ref.id, "unresolved"};
        if (inRuleset(catalog, ref.type, ref.id, targetRulesetId)) item.category = "compatible";
        else if (const OrderedJson* record = anywhere(catalog, ref.type, ref.id))
            item.category = "incompatible", item.name = textMember(*record, "name").empty() ? ref.id : textMember(*record, "name");
        if (item.category == "compatible") {
            const OrderedJson* record = anywhere(catalog, ref.type, ref.id);
            if (record && !textMember(*record, "name").empty()) item.name = textMember(*record, "name");
        }
        preview.content.push_back(item);
    }
    std::stable_sort(preview.content.begin(), preview.content.end(),
                     [](const RulesetChangeItem& a, const RulesetChangeItem& b) { return rank(a.category) < rank(b.category); });

    preview.issues = validateCharacter(after, catalog);   // what is missing altogether; "for another ruleset" is in `content`
    for (const auto& item : preview.content) {
        if (item.category == "compatible" || (item.type != "feat" && item.type != "condition"))
            continue;   // feats and conditions are not among the things validateCharacter checks
        const std::string label = item.type == "feat" ? "Feat" : "Condition";
        preview.issues.push_back({item.category == "unresolved" ? "warning" : "info", "missing_" + item.type,
                                  item.category == "unresolved" ? label + " \"" + item.name + "\" isn't in the current content library."
                                                                : label + " \"" + item.name + "\" belongs to a different ruleset than this character.",
                                  item.id, "", ""});
    }

    preview.changes = buildBackgroundSwapPreviewRows(result);

    std::set<std::string> broken;
    for (const auto& item : preview.content)
        if (item.category != "compatible") broken.insert(item.id);
    if (after.contains("choices") && after["choices"].is_array()) {
        for (const auto& c : after["choices"]) {
            if (!c.is_object()) continue;
            const OrderedJson& definition = c.contains("definition") ? c["definition"] : OrderedJson::object();
            const bool resolved = c.contains("resolved") && c["resolved"].is_boolean() && c["resolved"].get<bool>();
            if (!resolved) {
                preview.pendingChoices.push_back({textMember(c, "id"), textMember(definition, "prompt"), ""});
                continue;
            }
            if (!c.contains("selections") || !c["selections"].is_array()) continue;
            for (const auto& s : c["selections"]) {
                if (!s.is_string()) continue;
                std::string sel = s.get<std::string>();
                if (sel.rfind("feat:", 0) == 0) sel = sel.substr(5);
                if (broken.count(sel)) {
                    preview.invalidatedChoices.push_back({textMember(c, "id"), textMember(definition, "prompt"),
                                                          "One of this choice's selections is no longer compatible with the target ruleset."});
                    break;
                }
            }
        }
    }
    return preview;
}

bool canApplyRulesetChange(const RulesetChangePreview& preview) { return !preview.sameRuleset && !preview.blocked; }

bool applyRulesetChange(CharacterDocument& character, const std::string& targetRulesetId, const std::vector<KnownRuleset>& known, const ItemCatalog& catalog,
                        std::string* why) {
    (void)catalog;
    const std::string current = rulesetOf(character.entity());
    if (current == targetRulesetId) {
        if (why) *why = "The character is already on that ruleset.";
        return false;
    }
    const std::string blocked = blockedReasonFor(current, targetRulesetId, known);
    if (!blocked.empty()) {
        if (why) *why = blocked;
        return false;
    }
    OrderedJson& entity = character.entity();
    entity["rulesetId"] = targetRulesetId;
    entity.erase("customRuleProfileId");   // a custom profile is a table's rules for the ruleset it was picked under; the phone clears it too
    return true;
}

}   // namespace grimoire
