#pragma once

#include "core/homebrew/ImportReview.h"

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace grimoire {

class HomebrewStore;

// The SQLite homebrew library as an ImportRegistry: the application's storage adapter for the import review. The review itself
// (ImportReview.h) depends only on the ImportRegistry interface; this class is what the application hands it. The official-content
// and use lookups are supplied by the application.
class HomebrewStoreRegistry : public ImportRegistry {
public:
    using OfficialFn = std::function<bool(const std::string&, const std::string&)>;
    using UsedByFn = std::function<std::vector<std::string>(const std::string&, const std::string&)>;
    explicit HomebrewStoreRegistry(HomebrewStore& store, OfficialFn official = nullptr, UsedByFn usedBy = nullptr);
    const PackageCategories& categories() const override;
    std::optional<OrderedJson> load(const std::string& type, const std::string& id) const override;
    void saveAll(const std::vector<std::pair<std::string, OrderedJson>>& records) override;
    bool isOfficial(const std::string& type, const std::string& id) const override;
    std::vector<std::string> usedBy(const std::string& type, const std::string& id) const override;
    void recordPackage(const std::string& id, const std::string& name, const OrderedJson& itemRefs, const std::string& packageVersion,
                       const std::string& author) override;

private:
    HomebrewStore& store_;
    OfficialFn official_;
    UsedByFn usedBy_;
};

} // namespace grimoire
