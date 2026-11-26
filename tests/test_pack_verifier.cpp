#include "tests/TestSupport.h"
#include "core/io/PackVerifier.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {
nlohmann::json srdPack() { return testsupport::readJsonFixture("packs/grimoire.srd.5.1.json"); }
} // namespace

TEST_CASE("the shipped SRD 5.1 pack verifies exactly as the TypeScript app verifies it", "[pack][req-CONTENT-001]") {
    const PackCheck check = verifyPack(srdPack());
    INFO("declared " << check.contentHash << " computed " << check.computedHash);
    CHECK(check.contentHashMatches);
    CHECK(check.signature == SignatureStatus::Valid);
    CHECK(check.keyId == "grimoire-2026-1");
    CHECK(check.packId == "grimoire.srd.5.1");
    CHECK(check.trusted());
    CHECK(check.problems.empty());
}

TEST_CASE("a changed record breaks the content hash", "[pack][req-CONTENT-001]") {
    nlohmann::json pack = srdPack();
    REQUIRE(pack["homebrew"]["spells"].is_array());
    pack["homebrew"]["spells"][0]["name"] = "Not The Original Name";
    const PackCheck check = verifyPack(pack);
    CHECK_FALSE(check.contentHashMatches);
    CHECK_FALSE(check.trusted());
    CHECK_FALSE(check.problems.empty());
}

TEST_CASE("a changed manifest breaks the signature", "[pack][req-CONTENT-001]") {
    nlohmann::json pack = srdPack();
    pack["manifest"]["name"] = "Grimoire SRD 5.1 (edited)";
    const PackCheck check = verifyPack(pack);
    CHECK(check.contentHashMatches);   // the records were not touched
    CHECK(check.signature == SignatureStatus::Invalid);
    CHECK_FALSE(check.trusted());
}

TEST_CASE("a damaged signature is invalid, not trusted", "[pack][req-CONTENT-001]") {
    nlohmann::json pack = srdPack();
    std::string value = pack["manifest"]["signature"]["value"].get<std::string>();
    value[0] = value[0] == '0' ? '1' : '0';
    pack["manifest"]["signature"]["value"] = value;
    CHECK(verifyPack(pack).signature == SignatureStatus::Invalid);
}

TEST_CASE("unsigned and unknown-key packs are reported as such", "[pack][req-CONTENT-002]") {
    nlohmann::json unsignedPack = srdPack();
    unsignedPack["manifest"].erase("signature");
    CHECK(verifyPack(unsignedPack).signature == SignatureStatus::Unsigned);
    CHECK(verifyPack(unsignedPack).contentHashMatches);

    nlohmann::json unknown = srdPack();
    unknown["manifest"]["signature"]["keyId"] = "someone-else";
    const PackCheck check = verifyPack(unknown);
    CHECK(check.signature == SignatureStatus::UnknownKey);
    CHECK(check.keyId == "someone-else");
    CHECK_FALSE(check.trusted());
}

TEST_CASE("a file with no manifest is a problem, not a crash", "[pack][req-CONTENT-002]") {
    const PackCheck check = verifyPack(nlohmann::json::parse(R"({"homebrew":{}})"));
    CHECK_FALSE(check.problems.empty());
    CHECK_FALSE(check.trusted());
}
