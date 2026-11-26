// Downloading a pack from a link or a catalog (phone features, Task 7; the phone's content/packDownload.ts).
#include "core/homebrew/PackCatalog.h"
#include "core/io/Sha256.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {
const std::string kHash = std::string(64, 'a');
}

TEST_CASE("an address must be https, or plain http to this computer only", "[pack-catalog]") {
    CHECK_FALSE(checkPackUrl("https://example.org/packs/a.json").has_value());
    CHECK_FALSE(checkPackUrl("  HTTPS://example.org/a  ").has_value());
    CHECK_FALSE(checkPackUrl("http://localhost:8080/a.json").has_value());
    CHECK_FALSE(checkPackUrl("http://127.0.0.1/a.json").has_value());
    CHECK(checkPackUrl("http://10.0.2.2:3000").has_value());   // the phone allows its emulator's host; on a desktop that is a LAN address
    CHECK(checkPackUrl("http://example.org/a.json")->find("https") != std::string::npos);
    CHECK(checkPackUrl("http://localhost.evil.example/a.json").has_value());   // a host that only starts like this one
    CHECK(checkPackUrl("http://127.0.0.1.evil.example/a").has_value());
    CHECK(checkPackUrl("ftp://example.org/a.json")->find("not a web address") != std::string::npos);
    CHECK(checkPackUrl("example.org/a.json").has_value());
    CHECK(checkPackUrl("https://").has_value());
    CHECK(checkPackUrl("https://exa mple.org/a").has_value());
    CHECK(checkPackUrl("   ")->find("Enter a link") != std::string::npos);
    CHECK(checkPackUrl("file:///C:/packs/a.json").has_value());
}

TEST_CASE("a relative address is resolved against the catalog's own", "[pack-catalog]") {
    CHECK(resolveUrl("https://x.org/packs/catalog.json", "a.json") == "https://x.org/packs/a.json");
    CHECK(resolveUrl("https://x.org/packs/catalog.json", "./sub/a.json") == "https://x.org/packs/sub/a.json");
    CHECK(resolveUrl("https://x.org/packs/catalog.json", "../a.json") == "https://x.org/a.json");
    CHECK(resolveUrl("https://x.org/packs/catalog.json", "/root/a.json") == "https://x.org/root/a.json");
    CHECK(resolveUrl("https://x.org/packs/catalog.json?v=2", "a.json") == "https://x.org/packs/a.json");
    CHECK(resolveUrl("https://x.org", "a.json") == "https://x.org/a.json");
    CHECK(resolveUrl("https://x.org/p/c.json", "https://y.org/a.json") == "https://y.org/a.json");
    CHECK(resolveUrl("https://x.org/p/c.json", "../../../a.json") == "https://x.org/a.json");   // never above the root
}

TEST_CASE("a catalog is read, and what cannot be trusted or downloaded is left out", "[pack-catalog]") {
    const std::string text = R"({"format":"grimoire-pack-catalog","version":1,"packs":[
        {"id":"good","name":"Good","version":"1.0.0","ruleset":"dnd5e-2014","url":"good.json","sha256":")" +
                             kHash + R"(","size":1234,"description":"d"},
        {"id":"upper","version":"1.0","url":"https://y.org/u.json","sha256":")" +
                             std::string(64, 'A') + R"("},
        {"id":"shorthash","version":"1.0","url":"s.json","sha256":"abc"},
        {"id":"nourl","version":"1.0","sha256":")" +
                             kHash + R"("},
        {"version":"1.0","url":"n.json","sha256":")" +
                             kHash + R"("},
        {"id":"plainhttp","version":"1.0","url":"http://evil.example/p.json","sha256":")" +
                             kHash + R"("},
        "junk"]})";
    const ParsedCatalog parsed = parseCatalog(text, "https://x.org/packs/catalog.json");
    REQUIRE(parsed.ok);
    REQUIRE(parsed.catalog.packs.size() == 2);
    CHECK(parsed.catalog.packs[0].url == "https://x.org/packs/good.json");
    CHECK(parsed.catalog.packs[0].size == 1234);
    CHECK(parsed.catalog.packs[0].description == "d");
    CHECK(parsed.catalog.packs[1].id == "upper");
    CHECK(parsed.catalog.packs[1].name == "upper");               // a pack with no name goes by its id
    CHECK(parsed.catalog.packs[1].sha256 == std::string(64, 'a'));   // lower-cased
}

TEST_CASE("a file that is not a catalog says so", "[pack-catalog]") {
    CHECK(parseCatalog("not json", "https://x.org/c.json").error.find("not valid JSON") != std::string::npos);
    CHECK_FALSE(parseCatalog(R"({"format":"something-else","version":1,"packs":[]})", "https://x.org/c.json").ok);
    CHECK_FALSE(parseCatalog(R"({"format":"grimoire-pack-catalog","version":2,"packs":[]})", "https://x.org/c.json").ok);
    CHECK_FALSE(parseCatalog(R"({"format":"grimoire-pack-catalog","version":1})", "https://x.org/c.json").ok);
    CHECK_FALSE(parseCatalog("[]", "https://x.org/c.json").ok);
}

TEST_CASE("each catalog pack is new, an update, or installed, by the newest version listed", "[pack-catalog]") {
    PackCatalog catalog;
    auto entry = [](const char* id, const char* version) {
        CatalogEntry e;
        e.id = id;
        e.version = version;
        return e;
    };
    catalog.packs = {entry("a", "1.0.0"), entry("a", "1.10.0"), entry("b", "2.0.0"), entry("c", "1.0.0"), entry("d", "1.0.0")};
    const auto statuses = catalogStatus(catalog, {{"a", "1.9.0"}, {"b", "2.0.0"}, {"c", "3.0.0"}});
    REQUIRE(statuses.size() == 4);
    CHECK(statuses[0].entry.version == "1.10.0");   // 1.10 is newer than 1.9, not older
    CHECK(statuses[0].status == "update");
    CHECK(statuses[0].installedVersion == "1.9.0");
    CHECK(statuses[1].status == "installed");
    CHECK(statuses[2].status == "installed");        // installed is newer than listed
    CHECK(statuses[3].status == "new");
}

TEST_CASE("a download over the size limit, or with another checksum, is refused", "[pack-catalog]") {
    const std::string text = "{\"a\":1}";
    CHECK_FALSE(checkDownload(text, 0, "").has_value());
    CHECK_FALSE(checkDownload(text, static_cast<long long>(text.size()), sha256Hex(text)).has_value());
    CHECK_FALSE(checkDownload(text, 0,
                              [&] {
                                  std::string h = sha256Hex(text);
                                  for (auto& c : h) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                                  return h;
                              }())
                    .has_value());   // the case of the hash does not matter
    CHECK(checkDownload(text, 41LL * 1024 * 1024, "")->find("40 MB") != std::string::npos);   // what the server said it would send
    CHECK(checkDownload(std::string(2000, 'x'), 0, "", 1000)->find("larger than") != std::string::npos);   // what came
    CHECK(checkDownload(text, 0, kHash)->find("checksum") != std::string::npos);
}

TEST_CASE("an address with a user name or password in it, or another host behind an @, is refused", "[pack-catalog]") {
    CHECK(checkPackUrl("https://user:pass@example.org/a.json")->find("user name") != std::string::npos);
    CHECK(checkPackUrl("https://example.org@evil.example/a.json").has_value());
    CHECK(checkPackUrl("http://localhost@evil.example/a.json").has_value());
    CHECK_FALSE(checkPackUrl("https://example.org/a@b.json").has_value());   // an @ in the path is only a character
    CHECK_FALSE(checkPackUrl("https://example.org/a.json?who=me@x").has_value());
}

TEST_CASE("a catalog from the internet cannot list a plain-http address, one from this computer can", "[pack-catalog]") {
    const std::string text = R"({"format":"grimoire-pack-catalog","version":1,"packs":[
        {"id":"local","version":"1.0","url":"http://127.0.0.1:9/a.json","sha256":")" +
                             kHash + R"(","size":"2048"},
        {"id":"web","version":"1.0","url":"https://y.org/a.json","sha256":")" +
                             kHash + R"(","size":1e300}]})";
    const ParsedCatalog remote = parseCatalog(text, "https://x.org/catalog.json");
    REQUIRE(remote.ok);
    REQUIRE(remote.catalog.packs.size() == 1);
    CHECK(remote.catalog.packs[0].id == "web");
    CHECK(remote.catalog.packs[0].size == 0);          // nothing absurd
    const ParsedCatalog local = parseCatalog(text, "http://127.0.0.1:8080/catalog.json");
    REQUIRE(local.ok);
    REQUIRE(local.catalog.packs.size() == 2);
    CHECK(local.catalog.packs[0].size == 2048);        // a size written as text, as the phone reads it
}

TEST_CASE("an address that names this computer or a private network is recognised, and a remote catalog cannot list one", "[pack-catalog]") {
    for (const char* url : {"https://localhost/a",
                            "https://127.0.0.1/a",
                            "https://10.1.2.3/a",
                            "https://192.168.0.5:8443/a",
                            "https://172.16.0.1/a",
                            "https://172.31.255.1/a",
                            "https://169.254.169.254/latest",
                            "https://0.0.0.0/a",
                            "https://[::1]/a",
                            "https://foo.localhost/a",
                            "https://localhost./a",
                            "https://127.0.0.1./a",
                            "https://2130706433/a",
                            "https://0x7f000001/a",
                            "https://0177.0.0.1/a",
                            "https://127.1/a",
                            "https://100.64.0.1/a",
                            "https://224.0.0.1/a",
                            "https://255.255.255.255/a",
                            "https://[::ffff:127.0.0.1]/a"})
        CHECK(namesLocalNetwork(url));
    for (const char* url : {"https://example.org/a", "https://172.32.0.1/a", "https://172.15.0.1/a", "https://11.1.2.3/a", "https://192.169.0.1/a",
                            "https://10.example.org/a", "https://8.8.8.8/a"})
        CHECK_FALSE(namesLocalNetwork(url));
    const std::string text = R"({"format":"grimoire-pack-catalog","version":1,"packs":[
        {"id":"meta","version":"1.0","url":"https://169.254.169.254/a.json","sha256":")" +
                             kHash + R"("},
        {"id":"web","version":"1.0","url":"https://y.org/a.json","sha256":")" +
                             kHash + R"("}]})";
    const ParsedCatalog remote = parseCatalog(text, "https://x.org/catalog.json");
    REQUIRE(remote.catalog.packs.size() == 1);
    CHECK(remote.catalog.packs[0].id == "web");
    CHECK(parseCatalog(text, "https://192.168.0.5/catalog.json").catalog.packs.size() == 2);   // a catalog on that network may name it
}
