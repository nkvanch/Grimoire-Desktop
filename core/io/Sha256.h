#pragma once

#include <string>
#include <string_view>

namespace grimoire {

// SHA-256 of `data`, as 64 lowercase hex characters. Used for a pack's content hash.
std::string sha256Hex(std::string_view data);

} // namespace grimoire
