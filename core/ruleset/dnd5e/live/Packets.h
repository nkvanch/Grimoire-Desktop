#pragma once

#include "core/io/CharacterDocument.h"

#include <map>
#include <optional>
#include <string>

namespace grimoire {

// Compatibility in live play is decided by packet, not by app version (LIVE-SEC-001): what matters is whether a peer can read the packets it is sent.
// Every kind of packet has a format number. The packets both apps spoke before there were numbers are format 1 (the baseline); a packet that changes
// or is new gets a higher number or a new type. A peer says in its hello and peek which formats it reads beyond the baseline, and the other side sends
// each packet in a format both read. An app is told to update only when a packet it is sent is in a format it cannot read, and which packet that is.

// The packet types that exist in format 1: everything the phone app sends today.
bool isBaselinePacket(const std::string& type);

// The highest format of each kind of packet this app reads and writes (the baseline is 1 unless raised here).
const std::map<std::string, int>& packetFormatsThisAppReads();

// What this app announces in a hello or peek: only what is above the baseline (a higher format, or a type that is not in it).
OrderedJson announcedPackets();

// What a peer reads, from the `packets` table of its message. A packet type it does not list is read in format 1 when it is in the baseline and not at all otherwise.
struct PacketFormats {
    std::map<std::string, int> listed;
    int highestOf(const std::string& type) const;
    bool reads(const std::string& type, int format) const { return highestOf(type) >= format; }
};

// A message's table; nothing listed when it has none. None, with the reason, when `packets` is there and is not an object of packet types with whole-number formats from 1.
std::optional<PacketFormats> readPacketFormats(const OrderedJson& message, std::string* problem = nullptr);

}   // namespace grimoire
