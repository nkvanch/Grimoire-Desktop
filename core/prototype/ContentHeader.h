#pragma once

#include <string>
#include <vector>

namespace grimoire {

// Common metadata every content definition (feature, ability, item, race,
// class, ...) carries, so search/filter/versioning/homebrew can eventually
// be generic instead of per-content-type.
struct ContentHeader {
    std::string id;
    std::string name;
    std::string description;
    std::string source; // e.g. "SRD", "homebrew"
    std::vector<std::string> tags;
};

} // namespace grimoire
