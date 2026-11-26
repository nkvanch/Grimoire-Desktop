#include "core/storage/HomebrewStoreRegistry.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/homebrew/BuiltInCategories.h"
#include "core/storage/HomebrewLibrary.h"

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
    // the same package arriving again (an update, or a second copy): what it owned before it still owns, and what it brings now is added
    OrderedJson merged = itemRefs;
    for (const auto& old : store_.listInstalledPackages()) {
        if (old.id != id) continue;
        for (const auto& ref : old.itemRefs) {
            if (!ref.is_object() || !ref.contains("type") || !ref.contains("id")) continue;
            bool there = false;
            for (const auto& now : merged)
                there = there || (now.is_object() && textMember(now, "type") == textMember(ref, "type") && textMember(now, "id") == textMember(ref, "id"));
            if (!there) merged.push_back(ref);
        }
        break;
    }
    store_.recordInstalledPackage(id, name, merged, packageVersion, author);
}

} // namespace grimoire
