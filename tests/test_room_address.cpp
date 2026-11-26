// Reaching a room over any network a table has: Wi-Fi, a phone's hotspot, a hotspot this computer makes, a cable, with or without the internet.
// The room code is the host's address in 7 characters (as on the phone app) and is all a player types; nothing here needs a router, a name or the internet.
#include "core/ruleset/dnd5e/live/RoomAddress.h"
#include "core/ruleset/dnd5e/live/SessionHost.h"

#include <map>
#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

std::vector<std::string> addresses(const std::vector<HostAddress>& ranked) {
    std::vector<std::string> out;
    for (const auto& a : ranked) out.push_back(a.address);
    return out;
}

} // namespace

TEST_CASE("the address a hotspot gives a host makes a code and back, whichever phone or computer makes the hotspot",
          "[live][room-address][req-LIVE-HOTSPOT-001]") {
    for (const char* ip : {"192.168.43.1", "192.168.43.117",    // an Android phone's hotspot
                           "172.20.10.1", "172.20.10.2",         // an iPhone's
                           "192.168.137.1",                       // this computer's own (Windows Mobile Hotspot)
                           "192.168.49.1",                        // Wi-Fi Direct
                           "10.42.0.1",                           // Linux NetworkManager hotspot
                           "192.168.1.20"}) {                     // a router
        INFO(ip);
        const std::string code = encodeRoomCode(ip);
        CHECK(code.size() == 7);
        REQUIRE(decodeRoomCode(code).has_value());
        CHECK(*decodeRoomCode(code) == ip);
        const auto target = parseJoinTarget(code, 7743);
        REQUIRE(target.has_value());
        CHECK(target->host == ip);
        CHECK(target->port == 7743);
    }
}

TEST_CASE("a player types a room code, an address or an address with a port, and gets somewhere to connect", "[live][room-address][req-LIVE-HOTSPOT-001]") {
    const auto code = encodeRoomCode("192.168.43.1");
    CHECK(parseJoinTarget(code, 7743)->host == "192.168.43.1");
    CHECK(parseJoinTarget("  " + code.substr(0, 3) + " " + code.substr(3) + "  ", 7743)->host == "192.168.43.1");   // spaces, as a code is read out
    std::string lower = code;
    for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    CHECK(parseJoinTarget(lower, 7743)->host == "192.168.43.1");
    CHECK(parseJoinTarget("172.20.10.1", 7743)->host == "172.20.10.1");
    const auto withPort = parseJoinTarget("172.20.10.1:7800", 7743);
    REQUIRE(withPort.has_value());
    CHECK(withPort->port == 7800);
    CHECK(parseJoinTarget("table-pc.local", 7743)->host == "table-pc.local");   // a name still works where there is one
    CHECK(parseJoinTarget("table-pc.local:9000", 7743)->port == 9000);
}

TEST_CASE("something that is not a code or an address is refused with a reason, not tried", "[live][room-address][req-LIVE-HOTSPOT-001]") {
    std::string why;
    CHECK_FALSE(parseJoinTarget("", 7743, &why).has_value());
    CHECK_FALSE(why.empty());
    CHECK_FALSE(parseJoinTarget("ABCDE0I", 7743, &why).has_value());   // seven characters, but 0 and I are not in a code: a mistyped code
    CHECK(why.find("room code") != std::string::npos);
    CHECK_FALSE(parseJoinTarget("999.1.1.1", 7743, &why).has_value());
    CHECK_FALSE(parseJoinTarget("192.168.1.1:0", 7743, &why).has_value());
    CHECK_FALSE(parseJoinTarget("192.168.1.1:70000", 7743, &why).has_value());
    CHECK_FALSE(parseJoinTarget("a b c d", 7743, &why).has_value());
    CHECK_FALSE(parseJoinTarget("host:port", 7743, &why).has_value());
}

TEST_CASE("the host's address is the one on the network the players are on: a router, or a hotspot, before a virtual adapter or a mobile connection",
          "[live][room-address][req-LIVE-HOTSPOT-001]") {
    SECTION("Wi-Fi only") {
        const auto ranked = hostAddressesRanked({{"Wi-Fi", "192.168.1.20"}});
        REQUIRE(ranked.size() == 1);
        CHECK(ranked[0].address == "192.168.1.20");
    }
    SECTION("this computer makes the hotspot while also on the router: both offered, neither hidden") {
        const auto ranked = hostAddressesRanked({{"Wi-Fi", "192.168.1.20"}, {"Local Area Connection* 10", "192.168.137.1"}});
        CHECK(addresses(ranked) == std::vector<std::string>{"192.168.1.20", "192.168.137.1"});
        CHECK(ranked[1].hotspot);
        CHECK(ranked[1].label.find("Hotspot") != std::string::npos);
    }
    SECTION("on a phone's hotspot and nothing else: no router, no internet") {
        const auto ranked = hostAddressesRanked({{"Wi-Fi", "192.168.43.2"}});
        REQUIRE(ranked.size() == 1);
        CHECK(ranked[0].address == "192.168.43.2");
    }
    SECTION("virtual adapters come after real ones, and a Windows Wi-Fi Direct hotspot adapter is not one of them") {
        const auto ranked = hostAddressesRanked({{"vEthernet (Default Switch)", "172.28.80.1"},
                                                 {"VirtualBox Host-Only Network", "192.168.56.1"},
                                                 {"Microsoft Wi-Fi Direct Virtual Adapter #2", "192.168.137.1"},
                                                 {"Ethernet", "192.168.0.15"}});
        CHECK(addresses(ranked) == std::vector<std::string>{"192.168.137.1", "192.168.0.15", "172.28.80.1", "192.168.56.1"});
    }
    SECTION("a mobile-data address is only used when nothing private is there, and a link-local one only after that") {
        CHECK(hostAddressesRanked({{"Cellular", "100.72.4.9"}, {"Wi-Fi", "10.0.0.5"}})[0].address == "10.0.0.5");
        CHECK(addresses(hostAddressesRanked({{"Ethernet", "169.254.8.8"}, {"Cellular", "100.72.4.9"}})) ==
              std::vector<std::string>{"100.72.4.9", "169.254.8.8"});
        CHECK(hostAddressesRanked({{"Ethernet", "169.254.8.8"}}).size() == 1);   // a cable between two machines with no router still makes a room
    }
    SECTION("loopback and unusable addresses are never offered") {
        CHECK(hostAddressesRanked({{"lo", "127.0.0.1"}, {"x", "0.0.0.0"}, {"y", "not an address"}, {"z", ""}}).empty());
    }
}

// backlog "small faults in the room code" (found 2026-11-16): the address reader stopped after four parts and took the rest as nothing
TEST_CASE("an address with a fifth part is not an address", "[live][room-address]") {
    CHECK_FALSE(parseJoinTarget("1.2.3.4.5", 7743).has_value());
    CHECK_FALSE(parseJoinTarget("192.168.1.20.7", 7743).has_value());
    REQUIRE(parseJoinTarget("192.168.1.20", 7743).has_value());
    CHECK(parseJoinTarget("192.168.1.20", 7743)->host == "192.168.1.20");
}

// decision 2: a room on a hotspot this computer makes has no co-host (losing the host loses the network); a phone's hotspot is not this computer's
TEST_CASE("a hotspot this computer makes is told from a phone's", "[live][room-address][decision2]") {
    const auto ranked = hostAddressesRanked({{"Microsoft Wi-Fi Direct Virtual Adapter #2", "192.168.137.1"},
                                             {"Local Area Connection* 10", "192.168.49.1"},
                                             {"wlp2s0", "10.42.0.1"},
                                             {"Wi-Fi", "172.20.10.4"},
                                             {"Wi-Fi 2", "192.168.43.120"},
                                             {"Ethernet", "192.168.0.15"}});
    std::map<std::string, bool> own;
    for (const auto& a : ranked) own[a.address] = a.ownHotspot;
    CHECK(own["192.168.137.1"]);
    CHECK(own["192.168.49.1"]);
    CHECK(own["10.42.0.1"]);   // a Linux computer sharing its connection
    CHECK_FALSE(own["172.20.10.4"]);   // on an iPhone's hotspot
    CHECK_FALSE(own["192.168.43.120"]);   // on an Android phone's
    CHECK_FALSE(own["192.168.0.15"]);
}
