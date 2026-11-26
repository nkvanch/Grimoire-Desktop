#include "core/mechanics/Overrule.h"

#include <algorithm>

namespace grimoire::mechanics {

OverruleSet OverruleSet::of(const std::vector<std::string>& ids) {
    OverruleSet out;
    for (const auto& id : ids) out.add(id);
    return out;
}

void OverruleSet::add(const std::string& id) {
    if (!id.empty()) ids_.insert(id);
}

bool OverruleSet::permits(const std::string& id) const { return !id.empty() && ids_.count(id) > 0; }

bool Gate::pass(const Restriction& restriction) {
    auto same = [&](const Restriction& r) { return r.id == restriction.id && r.reason == restriction.reason; };
    if (overruled_.permits(restriction.id)) {
        if (std::none_of(passed_.begin(), passed_.end(), same)) passed_.push_back(restriction);
        return true;
    }
    if (std::none_of(blocked_.begin(), blocked_.end(), same)) blocked_.push_back(restriction);
    return false;
}

std::string Gate::reasons(const std::string& separator) const {
    std::string out;
    for (const auto& r : blocked_) out += (out.empty() ? "" : separator) + r.reason;
    return out;
}

} // namespace grimoire::mechanics
