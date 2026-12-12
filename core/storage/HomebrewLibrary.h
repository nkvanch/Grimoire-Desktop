#pragma once

#include "core/io/CharacterDocument.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace grimoire {

// One piece of homebrew the person made or imported: a record exactly as the phone app keeps it (a Feat, Spell, Item, ...), with the
// type it is filed under ("item", "spell", "feat", "race", "subrace", "class", "subclass", "background", "feature", "monster",
// "condition", "spellList").
struct HomebrewRecord {
    std::string type;
    std::string id;
    std::string name;
    std::string rulesetId;        // empty = available under every ruleset
    OrderedJson json = OrderedJson::object();
    int64_t updatedAt = 0;        // seconds since the epoch
};

// One archived past version of a homebrew record (G18): the full content a save() call overwrote, kept forever so
// it can be restored. The record's CURRENT content is never in this list -- that's load()'s job.
struct HomebrewVersion {
    int version = 0;
    OrderedJson record = OrderedJson::object();
    int64_t savedAt = 0;        // seconds since the epoch
};

// One imported content-pack, tracked so its records can be listed and removed together (G17).
struct InstalledPackage {
    std::string id, name, packageVersion, author;
    int64_t importedAt = 0;              // seconds since the epoch
    OrderedJson itemRefs = OrderedJson::array();   // [{type, id, included: "selected"|"dependency"}]
    bool disabled = false;               // switched off: its records stay stored, and are not offered while every package that carries them is off
};

// The row a package file of this id and author is kept under (audit finding 19): its id, unless an installed pack of that id is another author's; then
// "<id> by <author>", so a file that only claims an installed pack's id is never merged into it.
std::string packageRowId(const std::vector<InstalledPackage>& installed, const std::string& id, const std::string& author);

// The homebrew library: the desktop app's own SQLite file. A record is stored as its exact JSON text, so unknown members survive.
class HomebrewStore {
public:
    explicit HomebrewStore(const std::string& path);   // ":memory:" for tests; throws std::runtime_error when it cannot open
    ~HomebrewStore();
    HomebrewStore(const HomebrewStore&) = delete;
    HomebrewStore& operator=(const HomebrewStore&) = delete;

    // Saves (inserts or replaces) a record; id, name and ruleset are read from the record itself.
    void save(const std::string& type, const OrderedJson& record);
    // Saves several records as one step: all of them, or (when one cannot be written) none.
    void saveAll(const std::vector<std::pair<std::string, OrderedJson>>& records);
    std::optional<HomebrewRecord> load(const std::string& type, const std::string& id) const;
    // Every record, newest first; `type` empty means every type.
    std::vector<HomebrewRecord> list(const std::string& type = std::string()) const;
    bool remove(const std::string& type, const std::string& id);

    // Version history (G18; src/db/contentCacheRepo.ts): save() archives the content it is about to overwrite,
    // unconditionally, every time, exactly mirroring mobile's own upsertOne -- no distinct "save a version" action
    // and no content-equality check. Unbounded, never pruned (including by remove(), so a deleted record's history
    // survives it, matching mobile's own actual behavior). Restoring a version is not a separate operation: it is
    // calling save() again with that version's old content.
    std::vector<HomebrewVersion> historyFor(const std::string& type, const std::string& id) const;   // newest first

    // Installed-package inventory (G17; src/db/packRegistryRepo.ts): one row per imported content-pack, tracking
    // which records arrived together so they can be listed and removed as a group. Deliberately not a full pack
    // system -- no version/dependency/priority tracking beyond this, matching mobile's own stated scope.
    void recordInstalledPackage(const std::string& id, const std::string& name, const OrderedJson& itemRefs, const std::string& packageVersion,
                                const std::string& author);
    std::vector<InstalledPackage> listInstalledPackages() const;   // newest importedAt first
    // The registry row only -- the caller removes each itemRef's own content first (via remove() above), same two
    // explicit steps mobile's own deleteInstalledPack keeps separate, so untracking a pack never loses content the
    // person has since edited.
    bool removeInstalledPackage(const std::string& id);
    // Switches a package off or on (PACK-MGMT-001). Nothing is deleted; false when no such package is installed. An update of the same package
    // (recordInstalledPackage) keeps the switch where it was.
    bool setPackageDisabled(const std::string& id, bool disabled);
    // Removes a package and the records only it carried as one step: all of it, or (when something cannot be written) none. The caller decides
    // which records those are (PackManagement.h: effectOf); history is kept, as for any deletion.
    bool removePackageWithRecords(const std::string& id, const std::vector<std::pair<std::string, std::string>>& records);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// ── packages (the .grimoire-pack envelope of src/engine/backup.ts, packType "content-pack") ─────────────────────────────────

struct PackageMeta {
    std::string name = "Homebrew";
    std::string author;
    std::string description;
    std::string packageVersion = "1.0.0";
    std::string appVersion = "desktop-0.1";
    std::string packageId;        // generated from the time when empty
    int64_t nowMs = 0;            // 0 = the current time
};

// The package text for these records, which the phone app imports (it lists, reviews and installs it like its own export).
// dependencyKeys (G20): "type:id" entries to mark included:"dependency" in the manifest rather than "selected" --
// default empty, so a whole-library export (no selection at all) is unaffected.
// A record whose type is not one of the 12 above is not dropped: it travels whole in a top-level `genericDefinitions` array
// (never inside `homebrew`, which the phone app rejects on an unknown member). Reading it back is PackageImport (previewPackage).
std::string exportPackage(const std::vector<HomebrewRecord>& records, const PackageMeta& meta, const std::set<std::string>& dependencyKeys = {});

// Reading a package is core/homebrew/PackageImport (previewPackage): it checks the whole file before anything is saved.

} // namespace grimoire
