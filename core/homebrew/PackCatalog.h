#pragma once
// Downloading a pack from a link or a catalog (phone features, Task 7; the phone's content/packDownload.ts): the address rule, the catalog file, what is new or
// newer than what is installed, and the checks a downloaded file passes before anything reads it. No network here: the app fetches, these decide.
#include "core/io/CharacterDocument.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace grimoire {

constexpr size_t kMaxPackDownloadBytes = 40u * 1024u * 1024u;   // a pack is never more than this

// Whether a pack may be fetched from this address: https, or plain http only to this computer (localhost, 127.0.0.1; the phone also allows the Android emulator's
// 10.0.2.2, which on a desktop is a real LAN address). No user name or password in it. Nothing when it is fine, else why not.
std::optional<std::string> checkPackUrl(const std::string& url);

// Whether the address names this computer or a private network by its host as written (localhost, 127.x, 10.x, 172.16-31.x, 192.168.x, 169.254.x, 0.0.0.0, an IPv6
// literal): what a catalog or a redirect from the internet may not point the app at. A name is not resolved, so this is a first line, not the whole defence.
bool namesLocalNetwork(const std::string& url);

// What a downloaded file must pass before it is used: not over the size limit (by what the server said it would send, and by what came), and, when a catalog
// listed a checksum, the same SHA-256. Nothing when fine, else why not.
std::optional<std::string> checkDownload(const std::string& text, long long declaredLength, const std::string& expectedSha256,
                                         size_t maxBytes = kMaxPackDownloadBytes);

struct CatalogEntry {
    std::string id, name, version, ruleset, url, sha256, description;
    long long size = 0;
};
struct PackCatalog {
    std::vector<CatalogEntry> packs;
};
struct ParsedCatalog {
    bool ok = false;
    std::string error;   // readable, when not ok
    PackCatalog catalog;
};

// Reads a catalog ({"format":"grimoire-pack-catalog","version":1,"packs":[{id, name, version, ruleset, url, sha256, size}]}). A relative url is resolved against
// the catalog's own address. An entry with no id, version or url, a checksum that is not 64 hex digits, or an address that may not be downloaded from is left out;
// so is a plain-http entry in a catalog that did not itself come from this computer.
ParsedCatalog parseCatalog(const std::string& text, const std::string& catalogUrl);

// `relative` against `base` (an address): an absolute one is returned as it is; otherwise "/x", "x" and "../x" as a browser would
std::string resolveUrl(const std::string& base, const std::string& relative);

struct CatalogStatus {
    CatalogEntry entry;
    std::string status;   // "new" (not installed) | "update" (a newer version is listed) | "installed" (up to date)
    std::string installedVersion;   // when installed
};
// each pack of the catalog against what is installed ({id, version}); the newest listed version of an id only
std::vector<CatalogStatus> catalogStatus(const PackCatalog& catalog, const std::vector<std::pair<std::string, std::string>>& installed);

}   // namespace grimoire
