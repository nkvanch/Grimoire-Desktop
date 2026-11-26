#include "tests/TestSupport.h"
#include "core/io/CanonicalJson.h"
#include "core/io/Sha256.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

TEST_CASE("sha256 matches the standard test vectors", "[io][sha256][req-CONTENT-001]") {
    CHECK(sha256Hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(sha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(sha256Hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    // crosses the 55/56 and 64 byte padding boundaries
    CHECK(sha256Hex(std::string(55, 'a')) == "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318");
    CHECK(sha256Hex(std::string(56, 'a')) == "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a");
    CHECK(sha256Hex(std::string(64, 'a')) == "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb");
    CHECK(sha256Hex(std::string(1000000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

TEST_CASE("canonical JSON matches what the TypeScript app writes", "[io][canonical][req-CONTENT-001]") {
    const auto cases = testsupport::readJsonFixture("contracts/canonical-json.json");
    REQUIRE(cases["cases"].size() >= 10);
    for (const auto& c : cases["cases"]) {
        const std::string input = c["json"].get<std::string>();
        const std::string expected = c["canonical"].get<std::string>();
        INFO("input: " << input);
        CHECK(canonicalJson(nlohmann::json::parse(input)) == expected);
    }
}

TEST_CASE("JavaScript number formatting", "[io][canonical][req-CONTENT-001]") {
    CHECK(jsNumber(0.0) == "0");
    CHECK(jsNumber(-0.0) == "0");
    CHECK(jsNumber(1.0) == "1");
    CHECK(jsNumber(2.5) == "2.5");
    CHECK(jsNumber(1e21) == "1e+21");
    CHECK(jsNumber(1e-7) == "1e-7");
    CHECK(jsNumber(0.000001) == "0.000001");
    CHECK(jsNumber(123456789012.0) == "123456789012");
}
