#include "core/storage/HomebrewStoreRegistry.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/homebrew/BuiltInCategories.h"
#include "core/storage/HomebrewLibrary.h"

#include <set>

namespace grimoire {

HomebrewStoreRegistry::HomebrewStoreRegistry(HomebrewStore& store, OfficialFn official, UsedByFn usedBy)
    : store_(store), official_(std::move(official)), usedBy_(std::move(usedBy)) {}

const PackageCategories& HomebrewStoreRegistry::categories() const { return builtInCategories(); }

std::optional<OrderedJson> HomebrewStoreRegistry::load(const std::string& type, const std::string& id) const {
    const auto record = store_.load(type, id);
    if (!record) return std::nullopt;
    return record->json;
}

void HomebrewStoreRegistry::saveAll(const std::vector<std::pair<std::string, OrderedJson>>& records) { store_.saveAll(records); }

bool HomebrewStoreRegistry::isOfficial(const std::string& type, const std::string& id) const { return official_ && official_(type, id); }

std::vector<std::string> HomebrewStoreRegistry::usedBy(const std::string& type, const std::string& id) const {
    return usedBy_ ? usedBy_(type, id) : std::vector<std::string>();
}

void HomebrewStoreRegistry::recordPackage(const std::string& id, const std::string& name, const OrderedJson& itemRefs, const std::string& packageVersion,
                                          const std::string& author) {
    if (id.empty()) return;   // a parsed pack with no packageId has nothing to key the registry row by
    // the same package arriving again (an update, or a second copy) is the same id by the same author: what it owned before it still owns, and what it
    // brings now is added. shortcut: "Update it" on another author's file (asked, with a warning) is kept under that author's row; the records it
    // replaced stay listed under the first one's too, so removing either removes them. A choice the review passes on would end that.
    const std::vector<InstalledPackage> installed = store_.listInstalledPackages();
    const std::string row = packageRowId(installed, id, author);
    const auto keyOf = [](const OrderedJson& ref) { return std::pair(textMember(ref, "type"), textMember(ref, "id")); };
    std::set<std::pair<std::string, std::string>> elsewhere, listed;   // what the other packages list; what this one does
    OrderedJson merged = OrderedJson::array();
    const auto add = [&](const OrderedJson& ref) {
        if (listed.insert(keyOf(ref)).second) merged.push_back(ref);
    };
    const InstalledPackage* before = nullptr;
    for (const auto& p : installed) {
        if (p.id == row) before = &p;
        else
            for (const auto& ref : p.itemRefs) elsewhere.insert(keyOf(ref));
    }
    for (const auto& ref : itemRefs)
        if (!flagMember(ref, "shared", false)) add(ref);
    if (before)
        for (const auto& ref : before->itemRefs) add(ref);
    for (const auto& ref : itemRefs)   // the shared ones last: a record this package brought itself is not marked as another's
        if (elsewhere.count(keyOf(ref))) add(ref);
    store_.recordInstalledPackage(row, name, merged, packageVersion, author);
}

} // namespace grimoire
