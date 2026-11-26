#pragma once
#include <string>

namespace grimoire {

// "1.2.0" against "1.10.0": major, minor and patch by number (anything after is not compared, as on the phone), a missing part being 0, a part that is not a
// number being 0. Negative, 0 or positive.
int compareVersions(const std::string& a, const std::string& b);

} // namespace grimoire
