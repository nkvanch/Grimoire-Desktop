#pragma once

#include "core/storage/HomebrewLibrary.h"
#include "core/ruleset/dnd5e/content/Items.h"

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace grimoire {

// Managing the installed packages (PACK-MGMT-001, CONTENT-REMOVE-001): switching one off and on, removing one, and saying what that did to the
// characters and campaigns that use its content. Nothing here writes a character or a campaign. What they hold stays exactly as it is; what no
// longer resolves is reported, and installing or switching the content on again brings the sheet back.
//
// A record belongs to every installed package that lists it. It is offered (to the catalog, the pickers, the sheet) unless every package that lists it
// is switched off; a record no package lists is the person's own and is always offered. Removing a package deletes only the records no other
// installed package lists.

struct RecordRef {
    std::string type, id;
    auto operator<=>(const RecordRef&) const = default;
};

// The records that are stored but not offered, because every package that lists them is switched off.
std::set<RecordRef> hiddenRecords(const std::vector<InstalledPackage>& installed);

struct PackChange {
    enum class Kind {
        Remove,
        Disable,
        Enable,
    };
    Kind kind = Kind::Remove;
    std::string packageId;
};

struct PackEffect {
    std::vector<RecordRef> deleted;     // leave the library (only for Remove, and only what no other package lists)
    std::vector<RecordRef> hidden;      // stay stored, and stop being offered
    std::vector<RecordRef> restored;    // offered again
    std::vector<RecordRef> unoffered;   // everything that was offered and no longer is: deleted or hidden, whichever it was
};

// What the change would do. Reads only the package list.
PackEffect effectOf(const std::vector<InstalledPackage>& installed, const PackChange& change);
// Does it, in one step, and returns the effect it had. A package that is not installed changes nothing.
PackEffect applyChange(HomebrewStore& store, const PackChange& change);

// Of what `pkg` lists, the records its update by `author` replaces unless the person says otherwise: those it brought itself, and those it shares only
// with packages by the same author. What somebody else's package lists too stays as it is.
std::set<RecordRef> replacedByUpdate(const InstalledPackage& pkg, const std::string& author, const std::vector<InstalledPackage>& installed);

// Something that holds references to content: a character (its sheet) or a campaign (the content its saved fights mention, and the packages it requires).
struct Holder {
    std::string kind;       // "character" | "campaign"
    std::string name;
    OrderedJson document;   // a character's entity; for a campaign, its saved fights as one array
    std::vector<std::string> requiredPackages;   // a campaign's policy: packages it requires
};

struct Affected {
    std::string kind, name;
    std::vector<std::string> items;   // each one a line for the person: `spell “Spark”`, or `requires this package`
};

// The catalog a character really resolves against once `after` is what is installed. A character pinned to the revisions of what it uses (MIG-018)
// resolves those from their kept copies, so content taken away from the library leaves it whole; the application knows how, the rules here do not.
using ResolveFn = std::function<ItemCatalog(const Holder& holder, const ItemCatalog& after)>;

// Who is affected when `unoffered` stops being offered: a character by the references that resolved against `before` and do not against `after`
// (a reference that was already missing is not this change's doing); a campaign by what its fights mention, or by requiring the package.
// `resolve` is asked only for a character that would otherwise be reported, and what it still resolves is not reported. Reads the holders and changes none of them.
std::vector<Affected> affectedBy(const std::vector<RecordRef>& unoffered, const std::string& packageId, const ItemCatalog& before, const ItemCatalog& after,
                                 const std::vector<Holder>& holders, const ResolveFn& resolve = nullptr);

// A finding about one record of an installed package.
struct PackIssue {
    RecordRef record;
    std::string name;
    std::string severity;   // "error" | "warning"
    std::string message;
};
// Checks the package as it stands: every record it lists is still stored, passes the checks an import runs, and its dependencies are there.
// `exists` says whether a record of that type and id is available (stored and offered, or official).
std::vector<PackIssue> checkPack(const HomebrewStore& store, const InstalledPackage& package,
                                 const std::function<bool(const std::string&, const std::string&)>& exists);

}   // namespace grimoire
