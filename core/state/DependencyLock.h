#pragma once

#include "core/io/CharacterDocument.h"
#include "core/schema/Result.h"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace grimoire {

// Revision pinning (ADR-005, CORE-008, VER-001, VER-002). A character keeps the exact revisions it was made and last resolved with, so an update to
// a package or to the engine's behavior never changes it without an explicit step. This file holds what is true of any game: the lock, the registry
// of executable operations and their revisions, and the comparison. What a lock for a particular character contains is the ruleset's to say.

// The executable operations of a ruleset, each with a stable identifier and a revision. A change in what an operation does is a new revision. Which
// revisions can still be run is the set of `available`: a character pinned to a revision that is not available cannot have that automation run.
struct OperationInfo {
    std::string id;                 // "dnd5e.apply_damage"
    int current = 1;                // the revision new work is resolved with
    std::set<int> available = {1};  // the revisions this build can still run
    std::string description;
    // False for what the person does by hand (a manual override): it is never refused for want of a revision, so a character can always be played.
    bool automatic = true;
    // The kinds of content this operation reads, as the ruleset's content keys are written ("kind:id"). A read may qualify the kind after a dot
    // ("item.equipped"): the qualifier says which of that kind the character's roots are, and the kind before the dot is what is followed through
    // what the content names. An operation that reads none is not held back by content.
    std::set<std::string> reads;
};

class OperationRegistry {
public:
    Result<void> add(OperationInfo info);   // refused: an empty id, a revision below 1, a current revision that is not available, a repeated id
    const OperationInfo* find(const std::string& id) const;
    const std::vector<OperationInfo>& all() const& { return operations_; }
    // of a registry that is about to go (`for (op : dnd5eOperations().all())`): the list itself, so a loop over it does not read freed memory
    // (found by the first Linux CI run, 2026-11-20: a crash and a bad_alloc there, where MSVC happened to leave the memory alone)
    std::vector<OperationInfo> all() && { return std::move(operations_); }

private:
    std::vector<OperationInfo> operations_;
};

struct DependencyLock {
    std::string rulesetId;
    std::string rulesetRevision;
    // what the character's content was resolved against: "pack:<id>" -> the package version, "homebrew:<type>:<id>" -> a fingerprint of the record
    std::map<std::string, std::string> content;
    // the exact revision of each definition the character was resolved with: "<type>:<id>" -> a revision key (RevisionStore.h). Written only when there
    // are any, so a lock from before this member existed is written back unchanged.
    std::map<std::string, std::string> definitions;
    std::map<std::string, int> operations;   // operation id -> the revision it was resolved with
    int64_t lockedAt = 0;
    OrderedJson extra = nullptr;             // members this version does not know, kept and written back

    static Result<DependencyLock> fromJson(const OrderedJson& json);
    OrderedJson toJson() const;
};

enum class LockMismatchKind {
    RulesetChanged,        // another ruleset, or another revision of it
    ContentChanged,        // a package or record is installed at another version, or was edited
    ContentMissing,        // a package or record the character was resolved with is not installed now
    OperationUnavailable,  // the pinned revision of an operation can no longer be run by this build
    ContentUnavailable     // the pinned revision of content an operation reads cannot be had exactly (MIG-018 step 4)
};

struct LockMismatch {
    LockMismatchKind kind = LockMismatchKind::ContentChanged;
    std::string key;
    std::string operation;   // for ContentUnavailable: the operation that needs it
    std::string pinned;
    std::string installed;
    std::string message;   // one line for the person
};

// What differs between a character's lock and what is installed now (`installedNow`, built the same way for the same character), and which of the
// differences stop automation. An operation pinned to an older revision that this build can still run is not a difference. A pinned operation that is
// no longer registered at all is unavailable.
std::vector<LockMismatch> compareLock(const DependencyLock& pinned, const DependencyLock& installedNow, const OperationRegistry& operations);

// Whether the operations a step runs may be run for a character with this lock (MIG-018 step 4, VER-002). Each operation the character is pinned to
// must be one of the revisions this build can run; one pinned to an older revision that is still available is run as that revision. Not refused: a
// character that is not pinned, an operation the lock does not mention, an operation done by hand (`automatic` false), a step that names none.
// Refused: a pinned revision this build cannot run, and an operation this build does not know at all.
//
// Content is checked the same way (ADR-005, VER-001): an automatic operation that reads a kind of content runs only if the pinned revision of each
// definition it reads, and of those they name in turn, can be had exactly. The installed version is never used in its place. Only the operation that
// reads the missing content is refused; the others, and everything done by hand, go on. A definition whose own text cannot be had cannot be followed
// (what it named is unknown), so it is reported by itself and nothing is guessed about its dependencies.
enum class ContentState {
    Exact,       // the pinned revision can be had (it is what is installed, or it is kept)
    Missing,     // it is not kept and what is installed differs or is gone
    Invalid,     // the lock key is malformed, or what is kept does not match its hash
    NotPinned,   // the lock does not name it but something is installed that would be used
    Absent       // the lock does not name it and nothing is installed: nothing to substitute
};
// What the ruleset tells the check about one character's content. Reads, never changes.
struct ContentProbe {
    std::function<std::vector<std::string>(const std::string& read)> roots;                                  // the keys the character uses, for a read
    std::function<ContentState(const std::string& key, const std::string& pinnedRevision)> state;            // empty revision: the lock does not name it
    std::function<std::vector<std::string>(const std::string& key, const std::string& pinnedRevision)> dependencies;   // keys its pinned text names
};

struct OperationCheck {
    bool allowed = true;
    std::vector<LockMismatch> problems;   // OperationUnavailable and ContentUnavailable
    std::string message;                  // one paragraph for the person when not allowed; says what can still be done
};
// `content` is optional: without it only the operation revisions are checked. A lock that names no definitions (one from before they were named) does not
// gate content: there is nothing exact to hold the character to, and the sheet says so.
OperationCheck checkOperations(const std::optional<DependencyLock>& pinned, const OperationRegistry& registry, const std::vector<std::string>& operationIds,
                               const ContentProbe* content = nullptr);

} // namespace grimoire
