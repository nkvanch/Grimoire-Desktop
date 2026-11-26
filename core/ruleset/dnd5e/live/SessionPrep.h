#pragma once

#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/live/SealedTransport.h"
#include "core/schema/DmSide.h"
#include "core/schema/RulesetDeclaration.h"
#include "core/schema/Result.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>

namespace grimoire {

// Session prep (D7 Tasks 6 and 7; decision 3 of 2026-11-25): the DM's campaign as the DM holds it, handed to another device (sent through the
// room, or a file) so that it can run the next session. Built from the parts the campaign's ruleset declares (DmSide::prepParts); it names
// no game beyond that. The wire shapes are in docs/CONTRACTS.md ("Session prep").

// The payload: each declared part, by its name, and nothing else.
//   preparedFights: the campaign's saved fights (prepared and paused alike); quests; sessionLog; notes: the campaign's own members;
//   liveFight: `liveFight` (the fight under way as the DM sees it; left out when null); "category:<type>": `categories` at that key.
OrderedJson buildSessionPrep(const DmSide& side, const OrderedJson& campaign, const OrderedJson& liveFight,
                             const std::map<std::string, OrderedJson>& categories);

// The envelope a prep travels in. `revision` rises with each Update of the same campaign's prep, so a newer one replaces an older one.
// `view`: "full" (the receiver reads it, read-only, at once) or "blocked" (kept, shown only as locked until the device is the campaign's DM).
struct PrepEnvelope {
    std::string campaignId;
    std::string campaignName;
    std::string rulesetId;
    std::string rulesetRevision;
    int payloadFormat = kDmSidePayloadFormat;
    int64_t revision = 1;
    std::string view = "full";
    std::string fromDeviceId;
    std::string fromNickname;
    int64_t madeAt = 0;   // milliseconds since the epoch
    OrderedJson payload = OrderedJson::object();

    OrderedJson toJson() const;
    static Result<PrepEnvelope> fromJson(const OrderedJson& json);
};

// The preps a device keeps (CONTRACTS.md, "Session prep", point 4): one per campaign and sending device. `senderKey` is the base64 device
// key the box proved, empty for a file (which proves nothing).
struct KeptPrep {
    PrepEnvelope envelope;
    std::string senderKey;
};
enum class KeepOutcome {
    Added,          // the first for its campaign (or a file's own entry)
    Replaced,       // a higher revision from the same device
    IgnoredOlder,   // a lower or equal revision from the same device: nothing changes
    KeptBeside,     // from another device than the one kept for this campaign: kept beside it, never in its place
};
KeepOutcome keepPrep(std::vector<KeptPrep>& kept, const PrepEnvelope& envelope, const std::string& senderKey);
OrderedJson keptPrepsToJson(const std::vector<KeptPrep>& kept);
std::vector<KeptPrep> keptPrepsFromJson(const OrderedJson& json);   // an entry that does not read back is left out

// What the person is told of a prep that is malformed (PrepEnvelope::fromJson refuses it, or it carries a part its game does not declare);
// the phone's words. The reason fromJson gives is for the log.
inline constexpr const char* kUnreadablePrep = "This is not a session prep this app can read.";
// Why a prep cannot be opened here, in words; empty when it can: its ruleset unknown, a newer payload format, a ruleset with no DM side, or a
// part its ruleset does not declare.
std::string whyNotOpen(const PrepEnvelope& envelope, const RulesetCatalog& rulesets);

// A prep sealed by the sending device's long-lived key to the receiving device's, so that the room relaying it cannot read it, and so that the
// receiver knows which device sealed it (sealed::sealBox with the label "grimoire-prep-v1"; docs/CONTRACTS.md, "Session prep"). Opened only
// with the receiving device's secret; none for anything else.
std::string sealPrepToDevice(const std::string& text, const sealed::Key32& devicePublicKey, const sealed::KeyPair& sendingDevice);
std::optional<sealed::OpenedBox> openPrepFromDevice(const std::string& box, const sealed::Key32& deviceSecret);

}   // namespace grimoire
