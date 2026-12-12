#include "core/ruleset/dnd5e/rules/DependencyLockRules.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/DefinitionRevisions.h"
#include "core/ruleset/dnd5e/SpellProgression.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

namespace grimoire {

DependencyLock currentLockFor(const OrderedJson& entity, const ItemCatalog& catalog, const RulesetCatalog& rulesets, const OperationRegistry& operations,
                              int64_t now, RevisionStore* archive) {
    DependencyLock lock;
    lock.rulesetId = entity.is_object() ? textMember(entity, "rulesetId", dnd5e::defaultRulesetId()) : dnd5e::defaultRulesetId();
    if (lock.rulesetId.empty()) lock.rulesetId = dnd5e::defaultRulesetId();
    if (const RulesetDeclaration* declared = rulesets.find(lock.rulesetId)) lock.rulesetRevision = declared->revision;
    lock.lockedAt = now;

    // the packs that serve this ruleset
    for (const auto& pack : catalog.packs()) {
        if (pack.ruleset.empty() || pack.ruleset == lock.rulesetId) lock.content["pack:" + pack.id] = pack.version;
    }
    // every definition the character depends on, packs' and the person's own, by the hash of what it says
    lock.definitions = definitionRevisions(entity, catalog, archive);
    for (const auto& op : operations.all()) lock.operations[op.id] = op.current;
    return lock;
}

std::optional<DependencyLock> pinnedLockOf(const OrderedJson& entity) {
    if (!entity.is_object() || !entity.contains("pins")) return std::nullopt;
    auto lock = DependencyLock::fromJson(entity["pins"]);
    if (!lock) return std::nullopt;
    // the first version of pinning fingerprinted the person's own records in `content`: the same hash a definition has, so they are definitions
    for (auto it = lock->content.begin(); it != lock->content.end();) {
        static const std::string prefix = "homebrew:";
        if (it->first.compare(0, prefix.size(), prefix) == 0) {
            lock->definitions.emplace(it->first.substr(prefix.size()), it->second);
            it = lock->content.erase(it);
        } else {
            ++it;
        }
    }
    return *lock;
}

LevelRules levelRulesFor(const OrderedJson& entity, const EffectiveRules& rules) {
    LevelRules out = toLevelRules(rules);
    if (const auto lock = pinnedLockOf(entity)) {
        const auto it = lock->operations.find("dnd5e.level_up");
        if (it != lock->operations.end() && it->second < kSpellGapFillRevision) out.fillSrdSpellGaps = false;
        if (it != lock->operations.end() && it->second < kMulticlassPrerequisiteRevision) out.multiclassPrerequisites = false;
        if (it != lock->operations.end() && it->second < kHalfCasterRoundUpRevision) out.halfCastersRoundUp = false;
        if (it != lock->operations.end() && it->second < kSoleCasterOwnTableRevision) out.soleCasterOwnTable = false;
    }
    return out;
}

bool operationRevisionAtLeast(const OrderedJson& entity, const std::string& operationId, int revision) {
    const auto lock = pinnedLockOf(entity);
    if (!lock) return true;
    const auto it = lock->operations.find(operationId);
    return it == lock->operations.end() || it->second >= revision;
}

bool moveToCurrentOperations(OrderedJson& entity, const OperationRegistry& operations) {
    if (!entity.is_object() || !entity.contains("pins") || !entity["pins"].is_object()) return false;
    OrderedJson& pinned = entity["pins"];
    if (!pinned.contains("operations") || !pinned["operations"].is_object()) return false;
    bool changed = false;
    for (auto& [id, revision] : pinned["operations"].items()) {
        const OperationInfo* info = operations.find(id);
        if (!info || !revision.is_number_integer() || revision.get<int>() >= info->current) continue;
        revision = info->current;
        changed = true;
    }
    return changed;
}

bool damageReductionFirst(const OrderedJson& entity, const std::string& operationId) {
    return operationRevisionAtLeast(entity, operationId, kDamageReductionFirstRevision);
}

void attachLock(CharacterDocument& character, const DependencyLock& lock) { character.entity()["pins"] = lock.toJson(); }

std::vector<LockMismatch> lockReport(const OrderedJson& entity, const ItemCatalog& catalog, const RulesetCatalog& rulesets,
                                     const OperationRegistry& operations) {
    const auto pinned = pinnedLockOf(entity);
    if (!pinned) return {};
    return compareLock(*pinned, currentLockFor(entity, catalog, rulesets, operations, 0), operations);
}

} // namespace grimoire
