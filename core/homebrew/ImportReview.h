#pragma once

#include "core/homebrew/PackageImport.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace grimoire {

// The application service behind "Import homebrew": a pack file is read and checked, the person looks at what it would do, and only an
// explicit confirmation writes anything, once, all or nothing. It holds the decisions that used to sit in the window's view model so
// they can be tested without a window (compliance row IMPORT-002).
//
//   open  -> Reviewing   reading and checking never write to the registry
//   choose / chooseAll / acknowledgeInUse                      the person's decisions
//   cancel  -> Cancelled   nothing was written
//   confirm -> Committed   exactly the reviewed selection, in one step; a second confirm changes nothing
//
// confirm() writes nothing, and says why, when: the file is blocked; the registry changed since the review began (the review is then
// refreshed against the registry as it is now); a replacement would overwrite something characters or campaigns use and the person has
// not acknowledged that; or the registry could not store the records (nothing was applied, and the review stays open to retry).

// What the review needs of the homebrew registry. A fake may stand in for it in tests.
class ImportRegistry {
public:
    virtual ~ImportRegistry() = default;
    // The content categories a package for this registry carries (PackageImport.h). The review asks the registry rather than naming a game.
    virtual const PackageCategories& categories() const = 0;
    virtual std::optional<OrderedJson> load(const std::string& type, const std::string& id) const = 0;
    // All of the records or none of them; throws when it cannot.
    virtual void saveAll(const std::vector<std::pair<std::string, OrderedJson>>& records) = 0;
    // Whether the app's own official content already has this record (a dependency it satisfies).
    virtual bool isOfficial(const std::string& type, const std::string& id) const {
        (void)type;
        (void)id;
        return false;
    }
    // The names of the characters and campaigns that use this record; replacing it must not change them silently.
    virtual std::vector<std::string> usedBy(const std::string& type, const std::string& id) const {
        (void)type;
        (void)id;
        return {};
    }
    // Tracks that these records arrived together as one package (G17), so they can be listed/removed as a group
    // later. One marked `shared` was here already, unchanged: it is this package's too only when another package lists it (which brought it, so an
    // update of this one leaves it alone unless both are by one author), else the person's own.
    // A default no-op: a fake registry in a test, or an import that isn't a real content-pack, needs nothing.
    virtual void recordPackage(const std::string& id, const std::string& name, const OrderedJson& itemRefs, const std::string& packageVersion,
                               const std::string& author) {
        (void)id;
        (void)name;
        (void)itemRefs;
        (void)packageVersion;
        (void)author;
    }
};

// True when any text value of `document` (at any depth) is exactly `id`. How a character or a saved fight is found to use a record.
bool documentMentions(const OrderedJson& document, const std::string& id);

struct ReplacementInUse {
    std::string type, id, name;
    std::vector<std::string> usedBy;
};

class ImportReview {
public:
    enum class State {
        Reviewing,
        Committed,
        Cancelled,
    };
    enum class Outcome {
        Committed,              // written, once
        AlreadyCommitted,       // a repeat of a confirmation that already went through: nothing written again
        Blocked,                // the file cannot be imported at all
        NotReviewing,           // cancelled
        InProgress,             // a confirmation is already writing (a repeated callback)
        NeedsAcknowledgement,   // a replacement overwrites something in use and has not been acknowledged
        Stale,                  // the registry changed since the review began: refreshed, nothing written
        Failed,                 // the registry could not store it: nothing applied, review still open
    };
    struct [[nodiscard]] Result {
        Outcome outcome = Outcome::Failed;
        std::string message;
        int saved = 0, copies = 0, replaced = 0, keptLocal = 0, identical = 0;
    };
    using NewIdFn = std::function<std::string(const std::string& type, const std::string& id)>;

    // Reads and checks the file against the registry as it is now. Writes nothing.
    // `generic` checks content of types with no built-in table (see PackageImport.h); null = imported as carried, with a warning.
    // `newIdFor` names a copy (copyIdFrom over the caller's id source); it must be given.
    // `ownBackup`: a backup this app is restoring (previewPackage's own word for it).
    ImportReview(std::string packText, std::set<std::string> knownRulesets, ImportRegistry& registry, NewIdFn newIdFor, GenericCheck generic = nullptr,
                 GenericDescribes described = nullptr, bool ownBackup = false);

    State state() const { return state_; }
    const PackagePreview& preview() const { return preview_; }
    bool blocked() const { return !preview_.blocking.empty(); }

    // The person's decisions (keyed "type:id"); a conflict nobody chose for keeps what is on the device.
    void choose(const std::string& key, ImportChoice choice);
    void chooseAll(ImportChoice choice);
    ImportChoice choiceFor(const std::string& key) const;
    // Whether this category (a "schema" record's id) is being imported as a copy: its records then go with the copy, whatever is chosen
    // for them, so there is nothing to ask about them (planImport).
    bool categoryCopied(const std::string& type) const;

    // What confirming now would write (copies show their original id until the confirmation names them).
    ImportPlan plan() const;
    // The replacements chosen for records something uses, and whether the person has accepted that.
    std::vector<ReplacementInUse> replacementsInUse() const;
    bool needsAcknowledgement() const;
    bool acknowledged() const { return acknowledged_; }
    void acknowledgeInUse(bool yes = true) { acknowledged_ = yes; }

    Result confirm();
    void cancel();
    const Result& lastResult() const { return last_; }

private:
    std::map<std::string, std::string> fingerprint() const;
    void refresh();

    std::string text_;
    std::set<std::string> known_;
    ImportRegistry& registry_;
    NewIdFn newIdFor_;
    GenericCheck generic_;
    GenericDescribes described_;
    bool ownBackup_ = false;
    PackagePreview preview_;
    std::map<std::string, ImportChoice> choices_;
    std::map<std::string, std::string> seen_;   // what the registry held, for the records the file touches, when the review was read
    State state_ = State::Reviewing;
    bool acknowledged_ = false;
    bool committing_ = false;
    Result last_;
};

} // namespace grimoire
