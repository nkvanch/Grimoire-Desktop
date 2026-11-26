#pragma once

#include <cstddef>
#include <map>
#include <optional>
#include <string>

namespace grimoire {

// Immutable, content-addressed storage of definitions (ADR-005, VER-001, VER-003). What a definition said is kept under the hash of that text, so a
// revision is never edited and an update to the definition adds a revision beside the one a character was pinned to instead of replacing it. This
// file holds what is true of any game; which definitions a character needs, and what text stands for one, is the ruleset's to say.

// "sha256:" and 64 lowercase hex characters.
bool isRevisionKey(const std::string& key);
// The key of a text: the hash of exactly these bytes.
std::string revisionKeyOf(const std::string& text);

enum class RevisionStatus {
    Found,    // the text, and it matches its key
    Missing,  // nothing is stored under this key
    Invalid   // the key is malformed, or what is stored does not match it: never handed out
};

struct RevisionLookup {
    RevisionStatus status = RevisionStatus::Missing;
    std::string text;      // empty unless Found
    std::string message;   // why not, for the person
};

class RevisionStore {
public:
    virtual ~RevisionStore() = default;
    // Keeps the text under its key and returns the key. A text that is already kept is left as it is. Throws only when the storage itself fails.
    virtual std::string put(const std::string& text) = 0;
    // What is stored under the key, exactly as stored, without checking it. Use get().
    virtual std::optional<std::string> readStored(const std::string& key) const = 0;

    // What is stored under the key, checked: a text is returned only when its hash is the key.
    RevisionLookup get(const std::string& key) const;
};

// For tests and for a session without a database.
class MemoryRevisionStore : public RevisionStore {
public:
    std::string put(const std::string& text) override;
    std::optional<std::string> readStored(const std::string& key) const override;
    size_t size() const { return texts_.size(); }
    // Damages an entry, to show that a damaged store is detected.
    void corruptForTest(const std::string& key, const std::string& text) { texts_[key] = text; }

private:
    std::map<std::string, std::string> texts_;
};

} // namespace grimoire
