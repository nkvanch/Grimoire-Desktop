#include "core/ruleset/dnd5e/rules/DefinitionRevisions.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/homebrew/BuiltInCategories.h"
#include "core/io/CanonicalJson.h"
#include "core/ruleset/dnd5e/rules/ContentRefs.h"
#include "core/ruleset/dnd5e/rules/DependencyLockRules.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"
#include "core/io/JsonParse.h"

#include <set>

namespace grimoire {

namespace {

const std::set<std::string>& pinnedKinds() {
    static const std::set<std::string> kinds = {"race", "subrace", "class", "subclass", "background", "spell", "item", "feat"};
    return kinds;
}

std::string rulesetOf(const OrderedJson& entity) {
    const std::string id = entity.is_object() ? textMember(entity, "rulesetId", dnd5e::defaultRulesetId()) : dnd5e::defaultRulesetId();
    return dnd5e::rulesetOrDefault(id);
}

std::string shortKey(const std::string& key) { return key.size() > 19 ? key.substr(0, 19) : key; }

// "item:hb_blade" -> {"item", "hb_blade"}; the type has no colon, the id may
bool splitKey(const std::string& key, std::string& type, std::string& id) {
    const size_t colon = key.find(':');
    if (colon == std::string::npos || colon == 0 || colon + 1 >= key.size()) return false;
    type = key.substr(0, colon);
    id = key.substr(colon + 1);
    return true;
}

// Can the pinned revision of one definition be had exactly? It can when it is what is installed, or when it is kept and reads back whole.
struct PinnedAccess {
    ContentState state = ContentState::Missing;
    bool fromStore = false;      // the exact text is the kept one, not the installed one
    bool installed = false;      // something is installed under this key now (and would be used if nothing stopped it)
    OrderedJson record;          // the exact definition, when state is Exact and it came from the store
    std::string detail;
};

PinnedAccess accessPinned(const ItemCatalog& installed, const std::string& ruleset, const RevisionStore& store, const std::string& type, const std::string& id,
                          const std::string& revision) {
    PinnedAccess out;
    const OrderedJson* now = currentDefinition(installed, ruleset, type, id);
    out.installed = now != nullptr;
    if (now && revisionKeyOf(canonicalJson(*now)) == revision) {
        out.state = ContentState::Exact;
        return out;
    }
    const RevisionLookup lookup = store.get(revision);
    out.detail = lookup.message;
    if (lookup.status == RevisionStatus::Found) {
        try {
            out.record = parseJson(lookup.text);
            out.state = ContentState::Exact;
            out.fromStore = true;
        } catch (const std::exception&) {
            out.state = ContentState::Invalid;
            out.detail = "the kept text is not readable";
        }
    } else {
        out.state = lookup.status == RevisionStatus::Missing ? ContentState::Missing : ContentState::Invalid;
    }
    return out;
}

} // namespace

const OrderedJson* currentDefinition(const ItemCatalog& catalog, const std::string& rulesetId, const std::string& type, const std::string& id) {
    if (!pinnedKinds().count(type) || id.empty()) return nullptr;
    if (type == "item") return catalog.find(id);
    if (type == "spell") return catalog.findSpell(id, rulesetId);
    if (type == "feat") return catalog.findFeat(id, rulesetId);
    if (type == "class") return catalog.findClass(id);
    if (type == "subclass") return catalog.findSubclass(std::string(), id);
    return catalog.findRecord(type, id);   // race, subrace, background
}

std::vector<DefinitionRef> definitionsOf(const OrderedJson& entity, const ItemCatalog& catalog) {
    const std::string ruleset = rulesetOf(entity);
    std::vector<DefinitionRef> roots;
    for (const auto& ref : contentReferencesOf(entity)) roots.push_back({ref.type, ref.id});
    if (entity.is_object() && entity.contains("features") && entity["features"].is_array()) {
        for (const auto& f : entity["features"]) {
            if (!f.is_object() || !f.contains("source") || !f["source"].is_object()) continue;
            if (textMember(f["source"], "kind") == "feat") roots.push_back({"feat", textMember(f["source"], "refId")});
        }
    }

    std::vector<DefinitionRef> out;
    std::set<std::string> seen;
    const size_t limit = 5000;   // a guard against a reference cycle in content that is not well formed
    for (size_t i = 0; i < roots.size() && out.size() < limit; ++i) {
        const DefinitionRef ref = roots[i];
        if (ref.id.empty() || !seen.insert(ref.key()).second) continue;
        const OrderedJson* record = currentDefinition(catalog, ruleset, ref.type, ref.id);
        if (!record) continue;
        out.push_back(ref);
        for (const auto& [type, id] : dependenciesOf(ref.type, *record)) roots.push_back({type, id});
    }
    return out;
}

std::map<std::string, std::string> definitionRevisions(const OrderedJson& entity, const ItemCatalog& catalog, RevisionStore* archive) {
    const std::string ruleset = rulesetOf(entity);
    std::map<std::string, std::string> out;
    for (const auto& ref : definitionsOf(entity, catalog)) {
        const OrderedJson* record = currentDefinition(catalog, ruleset, ref.type, ref.id);
        if (!record) continue;
        const std::string text = canonicalJson(*record);
        out[ref.key()] = archive ? archive->put(text) : revisionKeyOf(text);
    }
    return out;
}

PinnedResolution resolvePinnedContent(const OrderedJson& entity, const ItemCatalog& installed, const RevisionStore& store) {
    PinnedResolution out;
    const std::optional<DependencyLock> lock = pinnedLockOf(entity);
    if (!lock) return out;
    out.pinned = true;
    const std::string ruleset = lock->rulesetId.empty() ? rulesetOf(entity) : lock->rulesetId;

    for (const auto& [key, revision] : lock->definitions) {
        std::string type, id;
        if (!splitKey(key, type, id)) continue;
        const PinnedAccess access = accessPinned(installed, ruleset, store, type, id, revision);
        if (access.state == ContentState::Exact) {
            if (access.fromStore) out.records.push_back({type, id, access.record});   // otherwise the installed one is the pinned one
            continue;
        }
        // The installed version, where there is one, is shown for inspection; automatic steps that read this definition are refused (the execution gate).
        const std::string used = access.installed ? "the installed version is shown for inspection only, and automatic steps that need this definition are off"
                                                  : "it is not installed, so it cannot be resolved, and automatic steps that need it are off";
        ResolutionIssue issue;
        issue.key = key;
        issue.revision = revision;
        issue.substituted = access.installed;
        if (access.state == ContentState::Missing) {
            issue.kind = ResolutionIssueKind::RevisionMissing;
            issue.message = key + ": the revision this character was pinned to (" + shortKey(revision) + ") is not kept; " + used + ".";
        } else {
            issue.kind = ResolutionIssueKind::RevisionInvalid;
            issue.message = key + ": the revision this character was pinned to is damaged (" + access.detail + "), so it was not used; " + used + ".";
        }
        out.issues.push_back(issue);
    }
    for (const auto& ref : definitionsOf(entity, installed)) {
        if (lock->definitions.count(ref.key())) continue;
        ResolutionIssue issue;
        issue.kind = ResolutionIssueKind::NotPinned;
        issue.key = ref.key();
        issue.message = ref.key() + " is not pinned to a revision; automatic steps that need it are off until it is pinned (pin to installed).";
        issue.substituted = true;
        out.issues.push_back(issue);
    }
    return out;
}

ContentProbe contentProbeFor(const OrderedJson& entity, const ItemCatalog& installed, const RevisionStore& store) {
    const std::string ruleset = rulesetOf(entity);
    // the keys the character names, with no help from the catalog: a definition that is gone is still named
    std::vector<DefinitionRef> named;
    for (const auto& ref : contentReferencesOf(entity)) named.push_back({ref.type, ref.id});
    if (entity.is_object() && entity.contains("features") && entity["features"].is_array()) {
        for (const auto& f : entity["features"]) {
            if (!f.is_object() || !f.contains("source") || !f["source"].is_object()) continue;
            if (textMember(f["source"], "kind") == "feat") named.push_back({"feat", textMember(f["source"], "refId")});
        }
    }
    std::vector<std::string> equipped, carried;
    if (entity.is_object() && entity.contains("inventory") && entity["inventory"].is_object()) {
        auto collect = [&](const char* side, std::vector<std::string>& into) {
            if (!entity["inventory"].contains(side) || !entity["inventory"][side].is_array()) return;
            for (const auto& i : entity["inventory"][side]) {
                const std::string id = i.is_object() ? textMember(i, "itemId") : std::string();
                if (!id.empty()) into.push_back("item:" + id);
            }
        };
        collect("equipped", equipped);
        collect("carried", carried);
    }
    ContentProbe probe;
    probe.roots = [named, equipped, carried](const std::string& read) {
        std::vector<std::string> out;
        if (read == "item.equipped") return equipped;
        if (read == "item.carried") {
            out = carried;
            out.insert(out.end(), equipped.begin(), equipped.end());
            return out;
        }
        for (const auto& ref : named) {
            if (ref.type == read && !ref.id.empty()) out.push_back(ref.key());
        }
        return out;
    };
    probe.state = [&installed, &store, ruleset](const std::string& key, const std::string& revision) {
        std::string type, id;
        if (!splitKey(key, type, id) || !pinnedKinds().count(type)) return ContentState::Absent;   // a kind that is not pinned is not gated
        if (revision.empty()) return currentDefinition(installed, ruleset, type, id) ? ContentState::NotPinned : ContentState::Absent;
        return accessPinned(installed, ruleset, store, type, id, revision).state;
    };
    probe.dependencies = [&installed, &store, ruleset](const std::string& key, const std::string& revision) {
        std::vector<std::string> out;
        std::string type, id;
        if (!splitKey(key, type, id)) return out;
        const PinnedAccess access = accessPinned(installed, ruleset, store, type, id, revision);
        if (access.state != ContentState::Exact) return out;
        const OrderedJson* record = access.fromStore ? &access.record : currentDefinition(installed, ruleset, type, id);
        if (!record) return out;
        for (const auto& [t, i] : dependenciesOf(type, *record)) {
            if (pinnedKinds().count(t)) out.push_back(t + ":" + i);
        }
        return out;
    };
    return probe;
}

OperationCheck checkOperationsFor(const OrderedJson& entity, const OperationRegistry& registry, const std::vector<std::string>& operations,
                                  const ItemCatalog& installed, const RevisionStore& store) {
    const std::optional<DependencyLock> lock = pinnedLockOf(entity);
    if (!lock) return checkOperations(lock, registry, operations);   // never pinned: nothing to hold it to
    const ContentProbe probe = contentProbeFor(entity, installed, store);
    return checkOperations(lock, registry, operations, &probe);
}

void applyPinnedContent(ItemCatalog& catalog, const std::string& rulesetId, const PinnedResolution& resolution) {
    for (const auto& r : resolution.records) catalog.pinRecord(r.type, rulesetId, r.id, r.record);
}

int extendLockDefinitions(CharacterDocument& character, const ItemCatalog& catalog, RevisionStore& store) {
    const OrderedJson& entity = character.entity();
    if (!entity.is_object() || !entity.contains("pins")) return 0;
    auto raw = DependencyLock::fromJson(entity["pins"]);
    if (!raw || raw->definitions.empty()) return 0;   // not pinned, or a lock from before definitions were named: not completed behind the person's back
    const std::optional<DependencyLock> known = pinnedLockOf(entity);   // the same lock with older homebrew fingerprints read as definitions

    const std::string ruleset = rulesetOf(entity);
    int added = 0;
    for (const auto& ref : definitionsOf(entity, catalog)) {
        if (known->definitions.count(ref.key())) continue;
        const OrderedJson* record = currentDefinition(catalog, ruleset, ref.type, ref.id);
        if (!record) continue;
        raw->definitions[ref.key()] = store.put(canonicalJson(*record));
        ++added;
    }
    if (added > 0) attachLock(character, *raw);
    return added;
}

}   // namespace grimoire
