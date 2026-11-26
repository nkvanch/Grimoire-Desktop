#pragma once

#include "core/state/RevisionStore.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace grimoire {

struct StoredCharacterSummary {
    std::string id;
    std::string name;
    int level = 0;
    int64_t updatedAt = 0;   // seconds since the epoch
};

// The desktop app's own character database (a SQLite file; never shared with the phone app, which exchanges files instead).
// A character is stored as its exact document text, so what comes out is byte for byte what went in.
class CharacterStore : public RevisionStore {
public:
    // Opens or creates the database at `path` (":memory:" for tests). Throws std::runtime_error when it cannot.
    explicit CharacterStore(const std::string& path);
    ~CharacterStore();
    CharacterStore(const CharacterStore&) = delete;
    CharacterStore& operator=(const CharacterStore&) = delete;

    void save(const std::string& id, const std::string& name, int level, const std::string& documentText);
    // Replaces a kept character's document and nothing else: its name, level and the time it was last changed stay (for a change the person did
    // not make, such as moving it to the current rules). Nothing happens for an id that is not kept.
    void rewriteDocument(const std::string& id, const std::string& documentText);
    std::optional<std::string> load(const std::string& id) const;
    std::vector<StoredCharacterSummary> list() const;
    // Removes the character and its history together (see the timeline below).
    bool remove(const std::string& id);

    // The mechanical history (G01): append-only, never edited, and deleted only together with its character — a record of what happened, not a save point.
    // Undo/redo itself is not recorded here (that's an in-memory stack on the view model); only real edits are.
    // `summary` says what the step changed (the state service's change summary as text); empty when it is not known.
    void recordTimelineEntry(const std::string& entityId, const std::string& label, int64_t timestampMs, const std::string& category,
                             const std::string& summary = std::string());
    struct TimelineRow {
        int64_t id = 0;
        std::string label;
        int64_t timestamp = 0;
        std::string category;
        std::string summary;
    };
    std::vector<TimelineRow> timelineFor(const std::string& entityId) const;   // newest first
    // Deletes the history of characters that are no longer here (left by a removal before `remove` took the history with it); returns how many entries went.
    int removeOrphanedHistory();

    // Custom rule profiles (G03): the store persists text only, the same split as `characters`/`document` above; parsing a
    // record into a grimoire::RuleProfile is core/ruleset/dnd5e/rules/RuleProfiles's job, not this class's.
    void saveRuleProfile(const std::string& id, const std::string& name, const std::string& baseRulesetId, const std::string& recordJsonText);
    std::vector<std::string> ruleProfileRecords() const;   // raw JSON texts, newest first
    bool deleteRuleProfile(const std::string& id);

    // The definition revisions (MIG-018 step 3): content-addressed and immutable. A kept revision is never updated or deleted -- the table has triggers
    // that refuse both -- and one read back is checked against its hash by get(). Revisions outlive the characters that were pinned to them.
    std::string put(const std::string& text) override;
    std::optional<std::string> readStored(const std::string& key) const override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}   // namespace grimoire
