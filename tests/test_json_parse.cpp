// JSON text is read through parseJson (core/io/JsonParse.h): text nested deeper than kMaxJsonDepth is refused before it is read, because
// copying a deeply nested value ends the program (audit of 2026-12-07, finding 2: 10,000 nested lists, 20 KB, were enough).
#include "core/app/Backup.h"
#include "core/io/CharacterDocument.h"
#include "core/io/JsonParse.h"
#include "core/ruleset/dnd5e/homebrew/BuiltInCategories.h"
#include "core/ruleset/dnd5e/live/SessionHost.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

std::string nested(int depth) { return std::string(depth, '[') + std::string(depth, ']'); }

}   // namespace

TEST_CASE("JSON text is read to a fixed depth and refused past it", "[json][security]") {
    CHECK(parseJson(nested(kMaxJsonDepth)).is_array());
    CHECK_THROWS_AS(parseJson(nested(kMaxJsonDepth + 1)), std::length_error);
    CHECK(tryParseJson(nested(kMaxJsonDepth)).is_array());
    CHECK(tryParseJson(nested(kMaxJsonDepth + 1)).is_discarded());
    CHECK_THROWS(parseJson("not json"));
    CHECK(tryParseJson("not json").is_discarded());

    // brackets inside a text are not nesting, and a quote after a backslash does not end the text
    const std::string brackets(1000, '[');
    CHECK(parseJson("{\"a\":\"" + brackets + "\"}")["a"] == brackets);
    CHECK(parseJson("{\"a\":\"\\\"" + brackets + "\"}")["a"] == "\"" + brackets);
}

TEST_CASE("a frame nested too deep is a malformed message to the room, from a device with no role", "[json][session][security]") {
    SessionHost::Options o;
    o.sessionId = "s";
    SessionHost host(std::move(o));
    host.registerLocalHost("h", "Host");
    const nlohmann::json hello = {
        {"type", "hello"}, {"participantId", "p1"}, {"token", nullptr}, {"nickname", "Aster"}, {"requestedCapabilities", nlohmann::json::array({"player"})}};
    REQUIRE_FALSE(host.receive("c1", hello.dump()).empty());

    // an operation numbered ahead of the next one is held until the ones before it arrive, and holding it copies it
    const std::string op = "{\"type\":\"op\",\"op\":{\"opId\":\"a\",\"seq\":2,\"body\":{\"kind\":\"k\",\"z\":" + nested(10000) + "}}}";
    const auto out = host.receive("c1", op);
    REQUIRE(out.size() == 1);
    CHECK(nlohmann::json::parse(out[0].frame)["message"] == "malformed message");
}

TEST_CASE("a file nested too deep is refused as a character, as a pack and as a backup", "[json][security]") {
    const std::string deep = "{\"formatVersion\":1,\"entity\":{},\"homebrew\":{},\"x\":" + nested(10000) + "}";
    CHECK_FALSE(CharacterDocument::parse(deep).ok());
    CHECK_FALSE(readBackup(deep).error.empty());
    auto nothingLocal = [](const std::string&, const std::string&) -> std::optional<OrderedJson> { return std::nullopt; };
    auto nothingOfficial = [](const std::string&, const std::string&) { return false; };
    CHECK_FALSE(previewPackage(deep, {"dnd5e-2014"}, nothingLocal, nothingOfficial).blocking.empty());
}
