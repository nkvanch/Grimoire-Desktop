#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/state/DependencyLock.h"
#include "core/state/RevisionStore.h"

#include <map>
#include <string>
#include <vector>

namespace grimoire {

// The exact definitions a D&D character was resolved with (MIG-018 step 3, ADR-005, VER-001, VER-003). The definitions a character depends on are
// the ones it names (its species, classes, background, spells, items, the feats it took) and those they name in turn (a class's starting equipment).
// Each is kept in a RevisionStore under the hash of its text, and the character's lock names that hash. Opening a pinned character lays the kept
// revisions over a private copy of the catalog, so what it is resolved with is what it was pinned to, not what is installed now.

struct DefinitionRef {
    std::string type;   // race | subrace | class | subclass | background | spell | item | feat
    std::string id;
    std::string key() const { return type + ":" + id; }
};

// The definition the catalog resolves for a character of this ruleset right now, or none (an unknown id, or a kind that is not pinned).
const OrderedJson* currentDefinition(const ItemCatalog& catalog, const std::string& rulesetId, const std::string& type, const std::string& id);

// What the character depends on, in the order found, each once. A reference the catalog cannot resolve is not listed.
std::vector<DefinitionRef> definitionsOf(const OrderedJson& entity, const ItemCatalog& catalog);

// "<type>:<id>" -> the revision key of the definition as the catalog has it. When `archive` is given the text of each revision is kept there.
std::map<std::string, std::string> definitionRevisions(const OrderedJson& entity, const ItemCatalog& catalog, RevisionStore* archive);

enum class ResolutionIssueKind {
    RevisionMissing,   // the revision the character was pinned to is not kept
    RevisionInvalid,   // the lock's key is malformed, or what is kept does not match its hash: not used
    NotPinned          // the character uses a definition its lock does not name
};

struct ResolutionIssue {
    ResolutionIssueKind kind = ResolutionIssueKind::NotPinned;
    std::string key;       // "item:hb_blade"
    std::string message;   // one line for the person
    std::string revision;  // the revision the lock names, when it names one
    // The catalog has an installed version under this key that is shown in its place. It is for looking at: it is not the pinned definition, and the
    // execution gate refuses the automatic steps that need the definition (see checkOperationsFor).
    bool substituted = false;
};

struct PinnedRecord {
    std::string type;
    std::string id;
    OrderedJson record;
};

struct PinnedResolution {
    bool pinned = false;                    // the character carries a lock
    std::vector<PinnedRecord> records;      // the kept revisions that differ from what is installed: to be laid over the catalog
    std::vector<ResolutionIssue> issues;    // what could not be resolved exactly; each such definition is used as installed, and this says so
};

// Resolves a character against its lock. Reads the character, the installed catalog and the store; changes none of them.
PinnedResolution resolvePinnedContent(const OrderedJson& entity, const ItemCatalog& installed, const RevisionStore& store);

// Whether the automatic operations a step runs may run for this character, in the ruleset's own terms (MIG-018 step 4): the revisions of the operations
// (checkOperations) and the pinned content each reads, followed through what that content names. A definition whose pinned revision cannot be had exactly
// (not kept, damaged, or not named by the lock) stops the operations that read it, and no others; the installed version is never used in its place.
// Reads the character, the catalog and the store; changes none of them.
ContentProbe contentProbeFor(const OrderedJson& entity, const ItemCatalog& installed, const RevisionStore& store);
OperationCheck checkOperationsFor(const OrderedJson& entity, const OperationRegistry& registry, const std::vector<std::string>& operations,
                                  const ItemCatalog& installed, const RevisionStore& store);

// Lays the resolution's records over `catalog` (a private copy made for the open character).
void applyPinnedContent(ItemCatalog& catalog, const std::string& rulesetId, const PinnedResolution& resolution);

// For a character that is pinned and whose lock names definitions: names the definitions it has taken on since (and keeps their revisions). Adds
// only what the lock lacks; every revision already in the lock stays as it is. Returns how many were added; a character that is not pinned, or whose
// lock names no definitions, is left alone.
int extendLockDefinitions(CharacterDocument& character, const ItemCatalog& catalog, RevisionStore& store);

} // namespace grimoire
