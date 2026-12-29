#include "core/app/PackManagement.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/homebrew/BuiltInCategories.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/homebrew/ImportReview.h"
#include "core/ruleset/dnd5e/rules/ContentRefs.h"

#include <algorithm>
#include <map>

namespace grimoire {

namespace {

std::set<RecordRef> carriedBy(const InstalledPackage& pkg) {
    std::set<RecordRef> out;
    for (const auto& r : pkg.itemRefs) {
        if (!r.is_object()) continue;
        const std::string type = textMember(r, "type");
        const std::string id = textMember(r, "id");
        if (!type.empty() && !id.empty()) out.insert({type, id});
    }
    return out;
}

std::vector<InstalledPackage> without(const std::vector<InstalledPackage>& installed, const std::string& id) {
    std::vector<InstalledPackage> out;
    for (const auto& p : installed) {
        if (p.id != id) out.push_back(p);
    }
    return out;
}

std::vector<InstalledPackage> withSwitch(std::vector<InstalledPackage> installed, const std::string& id, bool disabled) {
    for (auto& p : installed) {
        if (p.id == id) p.disabled = disabled;
    }
    return installed;
}

bool carriedByAny(const std::vector<InstalledPackage>& installed, const RecordRef& r) {
    return std::any_of(installed.begin(), installed.end(), [&](const InstalledPackage& p) { return carriedBy(p).count(r) > 0; });
}

// the name a record goes by, in this catalog; the id when the catalog does not know it
std::string nameIn(const ItemCatalog& catalog, const RecordRef& r) {
    const OrderedJson* record = nullptr;
    if (r.type == "item") record = catalog.find(r.id);
    else if (r.type == "spell") record = catalog.findSpell(r.id, std::string());
    else if (r.type == "class") record = catalog.findClass(r.id);
    else if (r.type == "subclass") record = catalog.findSubclass(std::string(), r.id);
    else record = catalog.findRecord(r.type, r.id);
    if (record && record->is_object()) {
        const auto name = record->find("name");
        if (name != record->end() && name->is_string() && !name->get<std::string>().empty()) return name->get<std::string>();
    }
    return r.id;
}

std::string line(const ItemCatalog& catalog, const RecordRef& r) { return r.type + " “" + nameIn(catalog, r) + "”"; }

} // namespace

std::set<RecordRef> hiddenRecords(const std::vector<InstalledPackage>& installed) {
    std::map<RecordRef, bool> anyOn;   // record -> some package that lists it is on
    for (const auto& p : installed) {
        for (const auto& r : carriedBy(p)) {
            bool& on = anyOn[r];
            on = on || !p.disabled;
        }
    }
    std::set<RecordRef> hidden;
    for (const auto& [r, on] : anyOn) {
        if (!on) hidden.insert(r);
    }
    return hidden;
}

PackEffect effectOf(const std::vector<InstalledPackage>& installed, const PackChange& change) {
    PackEffect effect;
    const auto package = std::find_if(installed.begin(), installed.end(), [&](const InstalledPackage& p) { return p.id == change.packageId; });
    if (package == installed.end()) return effect;

    std::vector<InstalledPackage> after;
    switch (change.kind) {
    case PackChange::Kind::Remove: after = without(installed, change.packageId); break;
    case PackChange::Kind::Disable: after = withSwitch(installed, change.packageId, true); break;
    case PackChange::Kind::Enable: after = withSwitch(installed, change.packageId, false); break;
    }
    const auto hiddenBefore = hiddenRecords(installed);
    const auto hiddenAfter = hiddenRecords(after);
    for (const auto& r : carriedBy(*package)) {
        const bool wasOffered = hiddenBefore.count(r) == 0;
        const bool gone = change.kind == PackChange::Kind::Remove && !carriedByAny(after, r);
        const bool offered = !gone && hiddenAfter.count(r) == 0;
        if (gone) effect.deleted.push_back(r);
        else if (wasOffered && !offered) effect.hidden.push_back(r);
        if (!wasOffered && offered) effect.restored.push_back(r);
        if (wasOffered && !offered) effect.unoffered.push_back(r);
    }
    return effect;
}

PackEffect applyChange(HomebrewStore& store, const PackChange& change) {
    const auto installed = store.listInstalledPackages();
    const PackEffect effect = effectOf(installed, change);
    const bool known = std::any_of(installed.begin(), installed.end(), [&](const InstalledPackage& p) { return p.id == change.packageId; });
    if (!known) return effect;
    switch (change.kind) {
    case PackChange::Kind::Remove: {
        std::vector<std::pair<std::string, std::string>> records;
        for (const auto& r : effect.deleted) records.emplace_back(r.type, r.id);
        store.removePackageWithRecords(change.packageId, records);
        break;
    }
    case PackChange::Kind::Disable: store.setPackageDisabled(change.packageId, true); break;
    case PackChange::Kind::Enable: store.setPackageDisabled(change.packageId, false); break;
    }
    return effect;
}

std::set<RecordRef> replacedByUpdate(const InstalledPackage& pkg, const std::string& author, const std::vector<InstalledPackage>& installed) {
    std::set<RecordRef> elsewhere;   // what somebody else's packages list; an author nobody named is somebody else
    for (const auto& p : installed) {
        if (p.id != pkg.id && (author.empty() || p.author != author)) elsewhere.merge(carriedBy(p));
    }
    std::set<RecordRef> out = carriedBy(pkg);
    for (const auto& ref : pkg.itemRefs) {
        const RecordRef r{textMember(ref, "type"), textMember(ref, "id")};
        if (flagMember(ref, "shared", false) && elsewhere.count(r)) out.erase(r);
    }
    return out;
}

std::vector<Affected> affectedBy(const std::vector<RecordRef>& unoffered, const std::string& packageId, const ItemCatalog& before, const ItemCatalog& after,
                                 const std::vector<Holder>& holders, const ResolveFn& resolve) {
    std::vector<Affected> out;
    for (const auto& holder : holders) {
        Affected hit{holder.kind, holder.name, {}};
        if (holder.kind == "character") {
            std::set<RecordRef> alreadyMissing;
            for (const auto& m : unresolvedReferences(holder.document, before)) alreadyMissing.insert({m.type, m.id});
            std::vector<RecordRef> newlyMissing;
            for (const auto& m : unresolvedReferences(holder.document, after)) {
                if (!alreadyMissing.count({m.type, m.id})) newlyMissing.push_back({m.type, m.id});
            }
            if (!newlyMissing.empty() && resolve) {
                std::set<RecordRef> stillMissing;
                for (const auto& m : unresolvedReferences(holder.document, resolve(holder, after))) stillMissing.insert({m.type, m.id});
                newlyMissing.erase(std::remove_if(newlyMissing.begin(), newlyMissing.end(), [&](const RecordRef& r) { return stillMissing.count(r) == 0; }),
                                   newlyMissing.end());
            }
            for (const auto& r : newlyMissing) hit.items.push_back(line(before, r));
        } else {
            if (std::find(holder.requiredPackages.begin(), holder.requiredPackages.end(), packageId) != holder.requiredPackages.end()) {
                hit.items.push_back("requires this package");
            }
            for (const auto& r : unoffered) {
                if (documentMentions(holder.document, r.id)) hit.items.push_back(line(before, r));
            }
        }
        if (!hit.items.empty()) out.push_back(std::move(hit));
    }
    return out;
}

std::vector<PackIssue> checkPack(const HomebrewStore& store, const InstalledPackage& package,
                                 const std::function<bool(const std::string&, const std::string&)>& exists) {
    std::vector<PackIssue> issues;
    for (const auto& r : carriedBy(package)) {
        const auto record = store.load(r.type, r.id);
        if (!record) {
            issues.push_back({r, r.id, "error", "The package lists this " + r.type + ", but it is not in the library."});
            continue;
        }
        const std::string name = record->name.empty() ? r.id : record->name;
        const ValidationResult checked = validateContent(r.type, record->json);
        for (const auto& e : checked.errors) issues.push_back({r, name, "error", e});
        for (const auto& w : checked.warnings) issues.push_back({r, name, "warning", w});
        for (const auto& [type, id] : dependenciesOf(builtInCategories(), r.type, record->json)) {
            if (!exists(type, id)) issues.push_back({r, name, "error", "It needs the " + type + " “" + id + "”, which is not installed."});
        }
    }
    return issues;
}

} // namespace grimoire
