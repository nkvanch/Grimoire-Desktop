#pragma once

// The replica (decision 2 of 2026-11-25; CONTRACTS.md "The replica"): what a co-host keeps to take the room over if the host's computer goes.
// It holds no secret of anyone and no DM content: the room as the co-host already sees it, proofs of tokens (SHA-256, hex), the op numbering
// and the answers already given (ids and outcomes; why, only for the co-host's own). No resume keys: they open only the room they were made for.
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/live/SealedTransport.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace grimoire {

struct RoomReplica {
    OrderedJson state;                                          // the room as the co-host's own view shows it
    std::map<std::string, std::string> tokenProofs;             // participant -> sha256 hex of its token
    std::map<std::string, std::string> deviceIds;               // participant -> the device it said it is
    std::vector<std::string> entryOrder;                        // participants, in the order they entered
    std::map<std::string, int> nextSeq;                         // the op number the room takes next from each participant
    std::map<std::string, std::vector<OrderedJson>> answered;   // per participant, the latest answers: [{opId, status}], reason only for the co-host's
    int64_t revision = 0;                                       // the room's revision when it was made
};

inline constexpr int kReplicaFormat = 1;
inline constexpr size_t kReplicaAnsweredKept = 50;   // per participant: an op in flight when the host goes is one of the last few

OrderedJson replicaToJson(const RoomReplica& replica);
std::optional<RoomReplica> replicaFromJson(const OrderedJson& json);   // none for a malformed one

// Where the co-host can be reached, signed by the room every guest already trusts (CONTRACTS.md "The takeover"):
// {"type":"cohost","format":1,participantId,address,port,roomPublicKey,signature}. A guest that follows it trusts roomPublicKey for that connection.
// The signature covers the session too, so an announcement is good for one session only (found by the security review of 2026-11-26); a field
// with a line break is never accepted, since the signed text puts one field on each line.
OrderedJson signedCohostAnnouncement(const sealed::RoomKey& room, const std::string& sessionId, const std::string& participantId, const std::string& address,
                                     int port, const std::string& roomPublicKey);
// Whether a DM's app may send `dm.restore` to the room it is now in without asking (security review, 2026-11-26). Decided from what this device
// trusted before the takeover, never from what the new host claims: trustedRestoreHost names the announced co-host (signed by the old room) when
// it held `dm` in this device's own view then; restoreGoesToDm is true only when that one is known and is the one participant hosting now (never this device: a guest is not its own host).
[[nodiscard]] std::string trustedRestoreHost(const OrderedJson& viewBefore, const std::string& announcedCohost);
[[nodiscard]] bool restoreGoesToDm(const OrderedJson& viewNow, const std::string& selfId, const std::string& trustedHostId);
[[nodiscard]] bool checkCohostAnnouncement(const sealed::Key32& roomPublicKey, const std::string& sessionId, const OrderedJson& announcement);
// The old host's check that its room was taken over: the room answering a peek where the co-host said it would be is this very room (a
// peek_result naming `sessionId`, not ended). Anything else, a stale address or another room there now, is not (the phone's checkTakenOver).
[[nodiscard]] bool peekShowsRoom(const OrderedJson& peekAnswer, const std::string& sessionId);

}   // namespace grimoire
