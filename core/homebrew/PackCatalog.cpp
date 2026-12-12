#include "core/homebrew/PackCatalog.h"
#include "core/io/JsonMembers.h"

#include "core/io/Sha256.h"
#include "core/io/Versions.h"
#include "core/io/JsonParse.h"

#include <algorithm>
#include <cctype>

namespace grimoire {

namespace {

std::string trimmed(const std::string& s) {
    const char* space = " \t\r\n";
    const auto first = s.find_first_not_of(space);
    if (first == std::string::npos) return {};
    return s.substr(first, s.find_last_not_of(space) - first + 1);
}

std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool startsWith(const std::string& s, const std::string& prefix) { return s.compare(0, prefix.size(), prefix) == 0; }

bool isHex64(const std::string& s) {
    if (s.size() != 64) return false;
    return std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isxdigit(c) != 0; });
}

} // namespace

std::optional<std::string> checkPackUrl(const std::string& url) {
    const std::string u = trimmed(url);
    if (u.empty()) return "Enter a link to a pack file.";
    const std::string l = lower(u);
    if (startsWith(l, "https://") || startsWith(l, "http://")) {
        // the part before the first slash is the host: it may not carry a user name or password (nor hide another host behind an @)
        const size_t start = startsWith(l, "https://") ? 8 : 7;
        const size_t end = u.find_first_of("/?#", start);
        if (u.substr(start, end == std::string::npos ? std::string::npos : end - start).find('@') != std::string::npos) {
            return "Addresses with a user name or password in them are not used.";
        }
    }
    if (startsWith(l, "https://")) {
        // a host must follow, with no spaces anywhere
        const std::string rest = u.substr(8);
        if (!rest.empty() && rest[0] != '/' && u.find_first_of(" \t\r\n") == std::string::npos) return std::nullopt;
        return "That is not a web address (it should start with https://).";
    }
    if (startsWith(l, "http://")) {
        const std::string rest = l.substr(7);
        for (const char* host : {"localhost", "127.0.0.1"}) {
            const std::string h = host;
            if (!startsWith(rest, h)) continue;
            size_t i = h.size();
            if (i < rest.size() && rest[i] == ':') {
                ++i;
                const size_t digits = i;
                while (i < rest.size() && std::isdigit(static_cast<unsigned char>(rest[i]))) ++i;
                if (i == digits) continue;
            }
            if (i == rest.size() || rest[i] == '/') return std::nullopt;
        }
        return "Packs are only downloaded over https, so nobody on the way can change them.";
    }
    return "That is not a web address (it should start with https://).";
}

bool namesLocalNetwork(const std::string& url) {
    const std::string l = lower(trimmed(url));
    const size_t start = l.find("://");
    if (start == std::string::npos) return false;
    const size_t hostStart = start + 3;
    const size_t end = l.find_first_of("/?#", hostStart);
    std::string host = l.substr(hostStart, end == std::string::npos ? std::string::npos : end - hostStart);
    if (host.find('@') != std::string::npos)
        host = host.substr(host.rfind('@') + 1);   // never reached for an address the rule accepts; read the host that would be used
    if (!host.empty() && host[0] == '[')
        return true;   // an IPv6 literal (mapped IPv4, unique-local, link-local, loopback): never a public pack host worth the risk
    const size_t colon = host.find(':');
    if (colon != std::string::npos) host = host.substr(0, colon);
    while (!host.empty() && host.back() == '.') host.pop_back();   // "localhost." is localhost
    if (host.empty() || host == "localhost" || (host.size() > 10 && host.compare(host.size() - 10, 10, ".localhost") == 0)) return true;
    // a host made only of digits, dots and hex marks is a number, however it is written (2130706433, 0x7f000001, 0177.0.0.1, 127.1): read as the four
    // numbers a plain dotted quad is, and anything else of that kind is refused as local
    if (host.find_first_not_of("0123456789.abcdefx") == std::string::npos && std::isdigit(static_cast<unsigned char>(host[0]))) {
        const bool plainQuad = [&] {
            int n = 0;
            size_t i = 0;
            while (i <= host.size()) {
                const size_t dot = host.find('.', i);
                const std::string part = host.substr(i, dot == std::string::npos ? std::string::npos : dot - i);
                if (part.empty() || part.size() > 3 || part.find_first_not_of("0123456789") != std::string::npos || (part.size() > 1 && part[0] == '0'))
                    return false;
                if (std::stoi(part) > 255) return false;
                ++n;
                if (dot == std::string::npos) break;
                i = dot + 1;
            }
            return n == 4;
        }();
        if (!plainQuad) return true;
        int parts[4];
        size_t i = 0;
        for (int k = 0; k < 4; ++k) {
            const size_t dot = host.find('.', i);
            parts[k] = std::stoi(host.substr(i, dot == std::string::npos ? std::string::npos : dot - i));
            i = dot == std::string::npos ? host.size() : dot + 1;
        }
        return parts[0] == 0 || parts[0] == 10 || parts[0] == 127 || parts[0] >= 224 || (parts[0] == 100 && parts[1] >= 64 && parts[1] <= 127) ||
               (parts[0] == 172 && parts[1] >= 16 && parts[1] <= 31) || (parts[0] == 192 && parts[1] == 168) || (parts[0] == 169 && parts[1] == 254);
    }
    return false;
}

std::optional<std::string> checkDownload(const std::string& text, long long declaredLength, const std::string& expectedSha256, size_t maxBytes) {
    const auto mb = [](size_t n) { return std::to_string((n + 524288) / 1048576); };
    if (declaredLength > 0 && static_cast<unsigned long long>(declaredLength) > maxBytes) {
        return "That file is " + mb(static_cast<size_t>(declaredLength)) + " MB, more than the " + mb(maxBytes) + " MB a pack can be.";
    }
    if (text.size() > maxBytes) return "That file is larger than the " + mb(maxBytes) + " MB a pack can be.";
    if (!expectedSha256.empty() && sha256Hex(text) != lower(expectedSha256)) {
        return "The downloaded file does not match the checksum its catalog lists, so it was changed or damaged. It was not used.";
    }
    return std::nullopt;
}

std::string resolveUrl(const std::string& base, const std::string& relative) {
    const std::string rel = trimmed(relative);
    const std::string l = lower(rel);
    if (startsWith(l, "https://") || startsWith(l, "http://")) return rel;
    const size_t schemeEnd = base.find("://");
    if (schemeEnd == std::string::npos) return rel;
    const size_t hostEnd = base.find('/', schemeEnd + 3);
    const std::string origin = hostEnd == std::string::npos ? base : base.substr(0, hostEnd);
    std::string path = hostEnd == std::string::npos ? std::string("/") : base.substr(hostEnd);
    const size_t cut = path.find_first_of("?#");
    if (cut != std::string::npos) path = path.substr(0, cut);
    std::string tail = rel;
    if (!tail.empty() && tail[0] == '/') return origin + tail;
    // the directory of the base path, then each segment of the relative one
    std::vector<std::string> parts;
    {
        const size_t slash = path.rfind('/');
        std::string dir = path.substr(0, slash + 1);
        size_t i = 0;
        while (i < dir.size()) {
            const size_t next = dir.find('/', i);
            const std::string seg = dir.substr(i, next - i);
            if (!seg.empty()) parts.push_back(seg);
            i = next == std::string::npos ? dir.size() : next + 1;
        }
    }
    size_t i = 0;
    while (i <= tail.size()) {
        const size_t next = tail.find('/', i);
        const std::string seg = tail.substr(i, next == std::string::npos ? std::string::npos : next - i);
        const bool last = next == std::string::npos;
        if (seg == "..") {
            if (!parts.empty()) parts.pop_back();
        } else if (seg != "." && !(seg.empty() && !last)) parts.push_back(seg);
        if (last) break;
        i = next + 1;
    }
    std::string out = origin;
    for (const auto& p : parts) out += "/" + p;
    return out;
}

ParsedCatalog parseCatalog(const std::string& text, const std::string& catalogUrl) {
    ParsedCatalog out;
    OrderedJson raw;
    try {
        raw = parseJson(text);
    } catch (const std::exception&) {
        out.error = "That is not a pack catalog (it is not valid JSON).";
        return out;
    }
    if (!raw.is_object() || textMember(raw, "format") != "grimoire-pack-catalog" || !raw.contains("version") || !raw["version"].is_number_integer() ||
        raw["version"].get<int>() != 1 || !raw.contains("packs") || !raw["packs"].is_array()) {
        out.error = "That is not a Grimoire pack catalog.";
        return out;
    }
    for (const auto& p : raw["packs"]) {
        if (!p.is_object()) continue;
        CatalogEntry e;
        e.id = textMember(p, "id");
        e.version = textMember(p, "version");
        std::string url = textMember(p, "url");
        e.sha256 = textMember(p, "sha256");
        if (e.id.empty() || e.version.empty() || url.empty() || !isHex64(e.sha256)) continue;
        e.url = resolveUrl(catalogUrl, url);
        if (checkPackUrl(e.url)) continue;
        // plain http is for a catalog on this computer only: a catalog from the internet cannot send the app to local services
        const bool catalogIsLocal = startsWith(lower(catalogUrl), "http://") && !checkPackUrl(catalogUrl);
        if (startsWith(lower(e.url), "http://") && !catalogIsLocal) continue;
        // and an address on a local network is for a catalog that is itself there
        if (namesLocalNetwork(e.url) && !namesLocalNetwork(catalogUrl)) continue;
        e.sha256 = lower(e.sha256);
        e.name = textMember(p, "name").empty() ? e.id : textMember(p, "name");
        e.ruleset = textMember(p, "ruleset");
        e.description = textMember(p, "description");
        if (p.contains("size")) {
            double size = 0;
            if (p["size"].is_number()) size = p["size"].get<double>();
            else if (p["size"].is_string()) {
                try {
                    size = std::stod(p["size"].get<std::string>());
                } catch (const std::exception&) {}
            }
            e.size = size > 0 && size < 1e12 ? static_cast<long long>(size) : 0;   // what the phone's Number() reads; nothing absurd
        }
        out.catalog.packs.push_back(std::move(e));
    }
    out.ok = true;
    return out;
}

std::vector<CatalogStatus> catalogStatus(const PackCatalog& catalog, const std::vector<std::pair<std::string, std::string>>& installed) {
    std::vector<CatalogEntry> newest;
    for (const auto& p : catalog.packs) {
        auto it = std::find_if(newest.begin(), newest.end(), [&](const CatalogEntry& e) { return e.id == p.id; });
        if (it == newest.end()) newest.push_back(p);
        else if (compareVersions(p.version, it->version) > 0) *it = p;
    }
    std::vector<CatalogStatus> out;
    for (const auto& p : newest) {
        CatalogStatus s;
        s.entry = p;
        s.status = "new";
        for (const auto& [id, version] : installed) {
            if (id != p.id) continue;
            s.installedVersion = version;
            s.status = compareVersions(p.version, version) > 0 ? "update" : "installed";
            break;
        }
        out.push_back(std::move(s));
    }
    return out;
}

} // namespace grimoire
