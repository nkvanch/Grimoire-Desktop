#pragma once

#include <optional>
#include <string>
#include <vector>

namespace grimoire {

// Reaching a room over whatever network a table has: a router's Wi-Fi, a phone's hotspot, a hotspot this computer makes, a cable, with or without the
// internet. The room code is the host's IPv4 address in 7 characters (SessionHost.h: encodeRoomCode) and is all a player has to type; nothing here asks for
// a router, a name service or the internet. Whoever hosts may be anyone, so the host's address is chosen from the networks the computer is actually on.

// One address of one network interface, as the system reports it (the application reads them; this file only judges them).
struct InterfaceAddress {
    std::string name;      // the interface's own name: "Wi-Fi", "Local Area Connection* 10", "wlan0"
    std::string address;   // dotted IPv4
};

struct HostAddress {
    std::string interfaceName;
    std::string address;
    std::string label;     // for the person: "Wi-Fi 192.168.1.20", "Hotspot 192.168.137.1"
    bool hotspot = false;  // a hotspot this computer makes or a phone's (by the ranges and names those use)
    bool ownHotspot = false;  // a hotspot this computer makes: the room's host is the network, so no one can take the room over (decision 2)
};

// The addresses a room can be opened on, best first. Loopback, 0.0.0.0 and what is not an address are never offered. Private ranges on real adapters
// come first (a router's network and a hotspot are both that), then private ones on virtual adapters (VM switches, VPNs), then other addresses (mobile
// data), then link-local 169.254.x.x (a cable between two machines with no router still makes a room). Within a group the system's order stands.
std::vector<HostAddress> hostAddressesRanked(const std::vector<InterfaceAddress>& found);

struct JoinTarget {
    std::string host;   // an IPv4 address, or a name
    int port = 0;
};

// What a player typed to join: a 7-character room code (spaces and case ignored), an IPv4 address, either with ":port", or a host name. `defaultPort` is
// used when none is typed. Nothing is looked up: a code or address is decoded, not resolved. Returns none, and says why, for what is none of those.
std::optional<JoinTarget> parseJoinTarget(const std::string& text, int defaultPort, std::string* problem = nullptr);

} // namespace grimoire
