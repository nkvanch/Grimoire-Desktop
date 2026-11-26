#include "core/ruleset/dnd5e/live/RoomAddress.h"

#include "core/ruleset/dnd5e/live/SessionHost.h"

#include <algorithm>
#include <cctype>
#include <cstdint>

namespace grimoire {

namespace {

bool blank(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }

std::optional<uint32_t> parseIPv4(const std::string& text) {
    uint32_t value = 0;
    int parts = 0;
    size_t i = 0;
    while (i <= text.size() && parts < 4) {
        size_t j = text.find('.', i);
        if (j == std::string::npos) j = text.size();
        const std::string piece = text.substr(i, j - i);
        if (piece.empty() || piece.size() > 3 || !std::all_of(piece.begin(), piece.end(), [](unsigned char c) { return std::isdigit(c); })) return std::nullopt;
        const int v = std::stoi(piece);
        if (v > 255) return std::nullopt;
        value = (value << 8) | static_cast<uint32_t>(v);
        ++parts;
        i = j + 1;
        if (j == text.size()) break;
    }
    if (parts != 4 || i <= text.size()) return std::nullopt;   // four parts, and nothing after them ("1.2.3.4.5" is not 1.2.3.4)
    return value;
}

bool isPrivate(uint32_t v) { return (v >> 24) == 10 || (v >> 20) == 0xAC1 /* 172.16/12 */ || (v >> 16) == 0xC0A8 /* 192.168/16 */; }
bool isLinkLocal(uint32_t v) { return (v >> 16) == 0xA9FE; }

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool contains(const std::string& haystack, const char* needle) { return haystack.find(needle) != std::string::npos; }

// Adapters that are not a network the table is on: VM switches, containers, VPN and overlay networks. "Virtual" alone is not a sign: Windows makes its own
// hotspot on a "Microsoft Wi-Fi Direct Virtual Adapter".
bool virtualAdapter(const std::string& name) {
    const std::string n = lower(name);
    if (contains(n, "wi-fi direct")) return false;
    for (const char* sign :
         {"vethernet", "virtualbox", "vbox", "vmware", "vmnet", "hyper-v", "wsl", "docker", "veth", "tailscale", "zerotier", "tap-", "tun", "utun", "vpn"}) {
        if (contains(n, sign)) return true;
    }
    return false;
}

// The ranges a phone's hotspot or this computer's own hotspot hands out, and the names its adapter goes by.
bool hotspotLike(const std::string& name, uint32_t v) {
    const std::string n = lower(name);
    if (contains(n, "wi-fi direct") || contains(n, "local area connection*") || contains(n, "hotspot")) return true;
    return (v >> 8) == 0xC0A82B     // 192.168.43.x   Android
           || (v >> 8) == 0xAC140A     // 172.20.10.x    iPhone
           || (v >> 8) == 0xC0A889     // 192.168.137.x  Windows Mobile Hotspot
           || (v >> 8) == 0xC0A831;    // 192.168.49.x   Wi-Fi Direct
}

// A hotspot this computer makes, as against one it joined: Windows names the adapter that way; Windows and Linux (NetworkManager) give it these addresses.
bool ownHotspotLike(const std::string& name, uint32_t v) {
    const std::string n = lower(name);
    if (contains(n, "wi-fi direct") || contains(n, "local area connection*")) return true;
    return v == 0xC0A88901u     // 192.168.137.1  Windows Mobile Hotspot
           || v == 0x0A2A0001u;   // 10.42.0.1      a Linux computer sharing its connection
}

bool alnumOnly(const std::string& s) {
    return std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isalnum(c) != 0; });
}

} // namespace

std::vector<HostAddress> hostAddressesRanked(const std::vector<InterfaceAddress>& found) {
    struct Candidate {
        int group;
        HostAddress address;
    };
    std::vector<Candidate> candidates;
    for (const auto& f : found) {
        const auto v = parseIPv4(f.address);
        if (!v || *v == 0 || (*v >> 24) == 127 || *v == 0xFFFFFFFFu) continue;
        const bool virt = virtualAdapter(f.name);
        const bool hotspot = hotspotLike(f.name, *v);
        int group = 2;   // other: mobile data, a public address
        if (isLinkLocal(*v)) group = 3;
        else if (isPrivate(*v)) group = virt ? 1 : 0;
        HostAddress a;
        a.interfaceName = f.name;
        a.address = f.address;
        a.hotspot = hotspot;
        a.ownHotspot = ownHotspotLike(f.name, *v);
        a.label = (hotspot ? std::string("Hotspot ") : f.name + " ") + f.address;
        candidates.push_back({group, a});
    }
    std::stable_sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) { return a.group < b.group; });
    std::vector<HostAddress> out;
    for (auto& c : candidates) out.push_back(std::move(c.address));
    return out;
}

std::optional<JoinTarget> parseJoinTarget(const std::string& text, int defaultPort, std::string* problem) {
    const auto fail = [&](const std::string& why) -> std::optional<JoinTarget> {
        if (problem) *problem = why;
        return std::nullopt;
    };
    const std::string neither = "That is neither a room code nor an address. A code has seven letters and digits; an address looks like 192.168.1.20.";

    // spaces round it are nothing; spaces inside are only how a code is read out ("DAL SAKL"), so they are dropped for a code and refused for anything else
    const auto first = std::find_if_not(text.begin(), text.end(), blank);
    if (first == text.end()) return fail("Enter the room code, or the host's address.");
    const auto last = std::find_if_not(text.rbegin(), text.rend(), blank).base();
    const std::string trimmed(first, last);
    std::string typed;
    for (char c : trimmed) {
        if (!blank(c)) typed += c;
    }
    if (typed.size() != trimmed.size() && !(typed.size() == 7 && alnumOnly(typed))) return fail(neither);

    int port = defaultPort;
    const size_t colon = typed.find(':');
    if (colon != std::string::npos) {
        const std::string number = typed.substr(colon + 1);
        const std::string badPort = "The port after the colon must be a number from 1 to 65535.";
        if (number.empty() || number.size() > 5 || !std::all_of(number.begin(), number.end(), [](unsigned char c) { return std::isdigit(c) != 0; }))
            return fail(badPort);
        port = std::stoi(number);
        if (port < 1 || port > 65535) return fail(badPort);
        typed.erase(colon);
        if (typed.empty()) return fail("Enter the room code, or the host's address, before the port.");
    }

    // a room code: seven letters and digits, none of 0, 1, I, O (which a code never has, so a mistyped one is caught instead of tried)
    if (typed.size() == 7 && alnumOnly(typed)) {
        const auto address = decodeRoomCode(typed);
        if (!address) return fail("That is not a room code: a code has seven letters and digits, never 0, 1, I or O. Check it with the host.");
        return JoinTarget{*address, port};
    }
    // an address
    if (typed.find_first_not_of("0123456789.") == std::string::npos) {
        if (!parseIPv4(typed)) return fail("That is not an address: four numbers from 0 to 255 with dots between them, like 192.168.1.20.");
        return JoinTarget{typed, port};
    }
    // a name
    const bool name = std::all_of(typed.begin(), typed.end(), [](unsigned char c) { return std::isalnum(c) || c == '-' || c == '.' || c == '_'; }) &&
                      typed.front() != '.' && typed.back() != '.';
    if (!name) return fail(neither);
    return JoinTarget{typed, port};
}

}   // namespace grimoire
