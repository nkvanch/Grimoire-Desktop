#pragma once

#include <cstdint>
#include <string>

namespace grimoire {

// Where new ids come from. The caller owns the source and passes it to whatever makes an id, so no rule keeps a generator or a counter
// between calls (rule A-19): the app passes a RandomIds, a test a CountingIds, and the same steps then make the same ids.
class IdSource {
public:
    virtual ~IdSource() = default;
    // the unique part of a new id, never empty; the caller adds what kind of id it is ("item:" + next())
    virtual std::string next() = 0;
};

// The app's source: the time in milliseconds and a random number, both in base 36 ("lzx9k2:3f9a0b12"). Unique across characters and
// devices in practice, so an id stays unique wherever a copy of the character goes.
class RandomIds final : public IdSource {
public:
    RandomIds();
    std::string next() override;

private:
    std::uint64_t state_;   // SplitMix64: seeded once from the system's random device, stepped by each id
};

// A test's source: "1", "2", ... for each source on its own.
class CountingIds final : public IdSource {
public:
    std::string next() override;

private:
    std::uint64_t count_ = 0;
};

} // namespace grimoire
