#include "core/io/Versions.h"

#include <algorithm>
#include <vector>

namespace grimoire {

namespace {

std::vector<long long> partsOf(const std::string& version) {
    std::vector<long long> parts;
    std::string current;
    for (char c : version + ".") {
        if (c == '.') {
            if (!current.empty() && current.find_first_not_of("0123456789") == std::string::npos)
                parts.push_back(current.size() < 12 ? std::stoll(current) : 999999999999LL);
            else parts.push_back(0);
            current.clear();
        } else {
            current += c;
        }
    }
    return parts;
}

} // namespace

int compareVersions(const std::string& a, const std::string& b) {
    const auto x = partsOf(a), y = partsOf(b);
    for (size_t i = 0; i < 3; ++i) {   // major, minor, patch: anything after is not compared, as on the phone
        const long long p = i < x.size() ? x[i] : 0, q = i < y.size() ? y[i] : 0;
        if (p != q) return p < q ? -1 : 1;
    }
    return 0;
}

} // namespace grimoire
