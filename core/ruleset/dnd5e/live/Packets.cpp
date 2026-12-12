#include "core/ruleset/dnd5e/live/Packets.h"

#include <set>

namespace grimoire {

bool isBaselinePacket(const std::string& type) {
    static const std::set<std::string> baseline = {"hello", "welcome", "error", "peek", "peek_result", "op", "result", "event", "snapshot", "resync"};
    return baseline.count(type) > 0;
}

const std::map<std::string, int>& packetFormatsThisAppReads() {
    static const std::map<std::string, int> formats = {
        {"peek_result", 2},   // 2 shows only what is needed to choose a room
        {"secure_hello", 1},      // the sealed transport: a peer's public key
        {"secure_welcome", 1},    // the room's public key, its own key and a signature
        {"sealed", 1},            // any packet, sealed
        {"prep", 1},              // a session prep sealed to this device (decision 3, CONTRACTS.md)
        {"replica", 1},           // the room as a co-host keeps it, to take over (decision 2)
        {"cohost", 1},            // the co-host's part: ready, unready, and the takeover (decision 2)
        {"dm_challenge", 1},      // the campaign's DM device asked to prove its key (CONTRACTS.md "The campaign's DM device")
        {"dm_answer", 1},         // and its answer, which a room reads
    };
    return formats;
}

OrderedJson announcedPackets() {
    OrderedJson out = OrderedJson::object();
    for (const auto& [type, format] : packetFormatsThisAppReads()) {
        if (format > 1 || !isBaselinePacket(type)) out[type] = format;
    }
    return out;
}

int PacketFormats::highestOf(const std::string& type) const {
    const auto it = listed.find(type);
    if (it != listed.end()) return it->second;
    return isBaselinePacket(type) ? 1 : 0;
}

std::optional<PacketFormats> readPacketFormats(const OrderedJson& message, std::string* problem) {
    PacketFormats out;
    if (!message.is_object() || !message.contains("packets")) return out;
    const OrderedJson& table = message["packets"];
    const auto fail = [&](const char* why) -> std::optional<PacketFormats> {
        if (problem) *problem = why;
        return std::nullopt;
    };
    if (!table.is_object()) return fail("packets must be an object of packet types");
    for (auto it = table.begin(); it != table.end(); ++it) {
        if (it.key().empty() || it.key().size() > 40) return fail("a packet type is a short name");
        const OrderedJson& format = it.value();
        if (!format.is_number_integer() || format.get<int64_t>() < 1 || format.get<int64_t>() > 1000000)
            return fail("a packet format is a whole number from 1");
        out.listed[it.key()] = static_cast<int>(format.get<int64_t>());
    }
    return out;
}

} // namespace grimoire
