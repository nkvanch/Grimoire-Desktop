#include "core/state/IdSource.h"

#include <chrono>
#include <random>

namespace grimoire {

namespace {

std::string base36(std::uint64_t v) {
    const char* digits = "0123456789abcdefghijklmnopqrstuvwxyz";
    std::string s;
    do {
        s.insert(s.begin(), digits[v % 36]);
        v /= 36;
    } while (v);
    return s;
}

constexpr std::uint64_t kRandomRange = 2821109907456ULL;   // 36^8: eight base-36 digits of randomness after the time

} // namespace

RandomIds::RandomIds() {
    std::random_device device;
    state_ = (static_cast<std::uint64_t>(device()) << 32) ^ device();
}

std::string RandomIds::next() {
    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    // SplitMix64 (Steele, Lea and Flood): a full-period step and a mix of its bits, plenty for ids that only need to differ
    std::uint64_t z = (state_ += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    z ^= z >> 31;
    return base36(static_cast<std::uint64_t>(now)) + ":" + base36(z % kRandomRange);
}

std::string CountingIds::next() { return std::to_string(++count_); }

} // namespace grimoire
