#pragma once

#include "core/state/IdSource.h"
#include "core/io/CharacterDocument.h"

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace grimoire {

// Importing a .grimoire-pack the way the phone app's "Import Homebrew" screen does (src/engine/packageValidation.ts,
// packageConflicts.ts, io/packageIO.ts): the file is read and checked, shown to the person with what already exists on this device,
// and nothing is saved until they confirm. Pure: no files and no database; the caller supplies the homebrew already on the device.

struct PackageEntry {
    std::string type;        // a built-in category's record type, or the id of the schema a generic record satisfies
    OrderedJson item;        // the record exactly as the package carries it
    std::string id() const;
    std::string name() const;
};

struct PackageIssue {
    std::string severity;    // "warning"
    std::string code;        // package_unsupported_ruleset | package_missing_dependency
    std::string message;
    std::string affectedId;
};

// A package record that matches one already on the device. Identical ones need no choice; the rest are conflicts.
struct PackageConflictRow {
    std::string type, id, localName, incomingName;
    bool official = false;   // the id is the app's own official content (none of the person's): keeping it skips the file's record
};

struct PackagePreview {
    std::vector<std::string> blocking;     // non-empty: the file cannot be imported at all (nothing is saved)
    std::vector<PackageIssue> issues;      // warnings the review shows; they do not stop the import
    std::vector<PackageEntry> entries;     // every record in the package, in the order they are saved
    std::vector<PackageConflictRow> conflicts;
    std::vector<PackageConflictRow> identical;

    std::string name, version, author, description, suggestedName;
    std::vector<std::string> rulesets;                 // compatibleRulesets as written
    std::map<std::string, std::string> included;       // "type:id" -> "selected" | "dependency" (the package's manifest)
    int charactersInFile = 0;                          // characters a backup carries; they are not imported here
    OrderedJson pack = OrderedJson::object();
};

// The content categories a package carries under `homebrew`, and everything the engine below needs to know about them. The engine
// names no game: which categories exist, what makes a record of one valid, what it refers to and how those references are rewritten
// are all answered by the PackageCategories the caller passes. The D&D 5e set is builtInCategories() (BuiltInCategories.h); a
// ruleset that carries other categories supplies its own.
struct PackageCategory {
    std::string key;    // the member of `homebrew` that lists them
    std::string type;   // the record type
};

class PackageCategories {
public:
    virtual ~PackageCategories() = default;
    // The order records are saved in, and the order they are checked in. Every member of `homebrew` must be a key listed here.
    virtual const std::vector<PackageCategory>& saveOrder() const = 0;
    virtual const std::vector<PackageCategory>& checkOrder() const = 0;
    // What is wrong with one record of a category, as lines for the person (empty = fine).
    virtual std::vector<std::string> check(const std::string& type, const OrderedJson& record) const = 0;
    // How a record differs from the shape the ruleset describes for its category (its schema), as lines for the person (empty = it fits, which is also
    // the answer of a ruleset that describes none). A hint shown with the package and never a reason to refuse it.
    virtual std::vector<std::string> shape(const std::string& type, const OrderedJson& record) const {
        (void)type;
        (void)record;
        return {};
    }
    // References a record cannot do without (a missing parent), as lines for the person (empty = fine). Asked after every record has been checked.
    virtual std::vector<std::string> checkReferences(const std::string& type, const OrderedJson& record) const = 0;
    // The records one record refers to ({type, id} pairs, one hop). Duplicates and the record itself are removed by the engine.
    virtual std::vector<std::pair<std::string, std::string>> dependenciesOf(const std::string& type, const OrderedJson& record) const = 0;
    // The record with every reference it holds rewritten through `remap` ("type:id" -> new id).
    virtual OrderedJson rewriteReferences(const std::string& type, const OrderedJson& record, const std::map<std::string, std::string>& remap) const = 0;
    // Whether a reference to a missing record of this type is worth a warning (some are too common to flag).
    virtual bool reportsMissing(const std::string& type) const = 0;
    // Whether a schema id belongs to the application itself (always present), so a category definition using it depends on nothing.
    virtual bool isBuiltInSchema(const std::string& schemaId) const = 0;
};

// The homebrew already on the device: a record by type and id, or none.
using LocalLookup = std::function<std::optional<OrderedJson>(const std::string& type, const std::string& id)>;
// Whether a reference points at the app's own official content (a class, a species, ...), which needs nothing imported.
using OfficialLookup = std::function<bool(const std::string& type, const std::string& id)>;

// Content of a type the app has no C++ for travels in the package's top-level `genericDefinitions` list, each entry
// {type, id, name, rulesetId?, record} (never under `homebrew`, which the phone app rejects on an unknown member). It is read
// into ordinary entries. A GenericCheck says what is wrong with one such record, as human-readable lines (empty = fine);
// genericCheckFor (GenericPackage.h) builds one from a schema registry. With no check, such records are still imported as
// carried, and the preview carries a warning saying they were not checked.
using GenericCheck = std::function<std::vector<std::string>(const std::string& type, const OrderedJson& record)>;
// Whether anything describes a generic type (a schema does). With a check supplied, a type that is not described is carried
// as it is and the preview warns that it was not validated, exactly as with no check at all; null = every type is described.
using GenericDescribes = std::function<bool(const std::string& type)>;

// `ownBackup`: the text is the homebrew of a backup this app is restoring, held to none of the limits that tell a broken shared package (2,000
// records, 25 MB): writing a backup has none either. A file that only says it is a backup (`packType`) keeps them.
PackagePreview previewPackage(const std::string& text, const PackageCategories& categories, const std::set<std::string>& knownRulesets,
                              const LocalLookup& local, const OfficialLookup& official, const GenericCheck& generic = nullptr,
                              const GenericDescribes& described = nullptr, bool ownBackup = false);
// The same for a package already parsed (the checks above, then the conflicts).
PackagePreview previewPackage(const OrderedJson& pack, const PackageCategories& categories, const std::set<std::string>& knownRulesets,
                              const LocalLookup& local, const OfficialLookup& official, const GenericCheck& generic = nullptr,
                              const GenericDescribes& described = nullptr, bool ownBackup = false);

enum class ImportChoice {
    KeepLocal,
    Replace,
    Copy,
};

struct PlanEntry {
    std::string type;
    std::string originalId;
    std::string finalId;             // the id it is saved under: the original unless it is a copy
    OrderedJson item;                // with every reference rewritten to the copies' new ids
    std::string resolution;          // keep_local | replace | copy | no_conflict | identical
};

struct ImportPlan {
    std::vector<PlanEntry> toSave;
    std::vector<PlanEntry> skipped;  // kept local, or identical (item is left empty)
};

// What saving the package would do under these choices, keyed "type:id" (a conflict with no choice keeps the local one). `newIdFor`
// names a copy (copyIdFrom below, over the caller's id source); it must be given.
// A copy's id: the record's own id, "_copy_" and a unique part from `ids` with any ':' taken out (a package keys a record "type:id").
std::string copyIdFrom(const std::string& id, IdSource& ids);

ImportPlan planImport(const PackagePreview& preview, const PackageCategories& categories, const std::map<std::string, ImportChoice>& choices,
                      const std::function<std::string(const std::string& type, const std::string& id)>& newIdFor);

// Rewrites the references one record holds to other records through `remap` ("type:id" -> new id). Exposed for tests.
OrderedJson rewriteReferences(const PackageCategories& categories, const std::string& type, const OrderedJson& item,
                              const std::map<std::string, std::string>& remap);

// The records a record refers to (one hop, de-duplicated, never itself): {type, id} pairs. A category definition (type "schema")
// refers to the other categories its fields use, and a record of a category the person defined to the definition it satisfies.
std::vector<std::pair<std::string, std::string>> dependenciesOf(const PackageCategories& categories, const std::string& type, const OrderedJson& item);

// Building a portable package from an explicit selection (G20; src/engine/packageBuilder.ts's computePackagePlan,
// export direction): the mirror of previewPackage's own dependency BFS, rooted at a selection instead of a pack's
// contents. An explicit pick always wins over being merely required by another selection -- it is recorded as
// `selected` or `missingSelected` before the BFS over dependencies even starts, so a dependency discovered later
// that happens to also be an explicit pick is never double-counted as a dependency.
struct ExportPlan {
    std::vector<std::pair<std::string, std::string>> selected;          // explicit picks that resolved locally, input order
    std::vector<std::pair<std::string, std::string>> dependencies;      // pulled in, not explicitly picked
    std::vector<std::pair<std::string, std::string>> missingSelected;   // explicitly picked but no longer resolves locally
    std::vector<std::pair<std::string, std::string>> externalized;      // unresolved locally, but official content -- not bundled, not a warning
    std::vector<PackageIssue> warnings;                                 // unresolved, not official: the export may be incomplete
};

// GOV-12: what an export of these records would lose in another app. Records of a category the application has no table for travel in the
// package's `genericDefinitions`, which the phone app does not read (and drops when it exports a package again). Empty when every record is of
// a built-in category; otherwise a sentence for the person that names the categories and says to keep this copy.
std::string interchangeWarning(const PackageCategories& categories, const std::vector<std::pair<std::string, std::string>>& records);

ExportPlan planExport(const PackageCategories& categories, const std::vector<std::pair<std::string, std::string>>& explicitRefs, const LocalLookup& local,
                      const OfficialLookup& official);

} // namespace grimoire
