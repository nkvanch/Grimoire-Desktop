// Writes characters the way the native app saves them, for the TypeScript app to import (src/io/__tests__/nativeRoundTrip.test.ts).
//   changed/<file>    : one first-level spell slot spent through the native engine
//   unchanged/<file>  : opened and saved with no change
#include "tests/TestSupport.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/SpellSlots.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>

using namespace grimoire;

#ifndef GRIMOIRE_ROUNDTRIP_OUT
#error "GRIMOIRE_ROUNDTRIP_OUT must be defined"
#endif

TEST_CASE("native saves are written for the TypeScript app to re-import", "[roundtrip][export][req-DATA-005]") {
    namespace fs = std::filesystem;
    const fs::path out = GRIMOIRE_ROUNDTRIP_OUT;
    fs::create_directories(out / "changed");
    fs::create_directories(out / "unchanged");

    int written = 0;
    for (const auto& entry : fs::directory_iterator(testsupport::fixturePath("characters"))) {
        if (entry.path().extension() != ".json") continue;
        const std::string name = entry.path().filename().string();
        auto parsed = CharacterDocument::parse(testsupport::readFile(entry.path().string()));
        REQUIRE(parsed.ok());

        std::ofstream(out / "unchanged" / name, std::ios::binary) << parsed.document->serialize();

        CharacterDocument changed = *parsed.document;
        spendSpellSlot(changed, SlotOption{SlotOption::Kind::Normal, "1"});   // a no-op for a character with no first-level slots
        std::ofstream(out / "changed" / name, std::ios::binary) << changed.serialize();
        ++written;
    }
    CHECK(written >= 5);
}
