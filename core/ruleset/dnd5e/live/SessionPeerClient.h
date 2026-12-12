#pragma once

#include "core/ruleset/dnd5e/live/Packets.h"
#include "core/ruleset/dnd5e/live/RoomReplica.h"
#include "core/ruleset/dnd5e/live/SealedTransport.h"
#include "core/io/CharacterDocument.h"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace grimoire {

// The joining side of a live session (G21): the same wire protocol core/ruleset/dnd5e/live/SessionHost.h speaks, so this device
// can join another Grimoire -- or the phone app's own host -- the same way a phone joins one. No sockets inside
// (the window gives it a TCP connection), matching SessionHost's own split, so the protocol state machine is
// testable without a network at all. Mirrors src/session/peer.ts: part 1 was the connection/sync half (hello,
// welcome, snapshot, a revision-gapped event stream with a single resync request until it catches up); part 2a
// adds attaching a character and responding to a DM's change request -- building an op, tracking it unacked until
// a result or a reconnect-replay, and draining the changes an accepted/modified request approves so the caller can
// apply them to a real character. Part 2b adds the rest of peer.ts's player-facing surface: a counter-proposed
// "modify" response (including resending after a staleness refusal), a Public Persona, rule suggestions, and
// Rewards -- the DM side of all four (core/ruleset/dnd5e/live/SessionHost.cpp, ui/qml/RoomTools.qml) already existed.
class SessionPeerClient {
public:
    enum class Status {
        Disconnected,
        Connecting,
        Connected,
    };

    struct Config {
        std::string participantId;
        std::string nickname;
        std::vector<std::string> requestedCapabilities = {"player"};
        std::optional<std::string> token;        // a token kept from a prior join, for a clean rejoin under the same identity
        std::optional<std::string> characterId;  // the local character this join plays, or none (a read-only seat)
        bool sealed = true;   // open the sealed transport first (LIVE-SEC-003); a room that has none is joined plain, unless it once did (knownRoomKey)
        std::string
            resumeSecret;   // a secret this app chose once and keeps (16 characters or more); never sent. A key made from it and the room's own key is sent to
        // that room, only inside the sealed hello, to prove who the app is if the room's welcome was lost (LIVE-FAULT-001)
        // the number of the last operation this app sent to a room, kept between runs by whoever owns the storage, by the room's session: the room remembers the operations it
        // answered, and an app that starts counting again would have its new actions taken for old ones
        std::function<int(const std::string& sessionId)> keptOpCounter;
        std::function<void(const std::string& sessionId, int counter)> keepOpCounter;
        bool allowPlain = true;   // false: a room that does not seal is not joined at all, and nothing of this app (its name, its token) is sent to it
        std::optional<std::string>
            knownRoomKey;   // the public key (base64) this room had when it was last joined, to notice a changed key or a room that stopped sealing
        // which device this is and its long-lived public key (base64), sent in hello when set (decision 3): the DM seals a session prep to it
        std::string deviceId;
        std::string devicePublicKey;
        // opens a dm_challenge box with this device's secret and gives the nonce, for the room this connection verified (answerToDmChallenge, DmChallenge.h);
        // unset: this device never answers one. The secret stays with whoever set it (CONTRACTS.md "The campaign's DM device").
        std::function<std::optional<std::string>(const std::string& box, const std::string& roomKey)> answerDmChallenge;
        // a look at the room and nothing more (a co-host left alone, CONTRACTS.md "The takeover", point 7): a peek, sent through the seal, never a hello; a
        // room that does not seal is not looked at. Its answer is peekAnswer().
        bool peekOnly = false;
    };

    // a session prep the room relayed to this device, still sealed: who sent it (a participant id) and the box (opened with the device's secret)
    struct ReceivedPrep {
        std::string from;
        std::string sealedBox;
    };
    // hands out each prep received since the last call, once
    std::vector<ReceivedPrep> drainReceivedPreps();
    // the latest replica the room sent this app while it is co-host (CONTRACTS.md "The replica"); none before, and none once it is not co-host
    const std::optional<RoomReplica>& replica() const { return replica_; }
    // where the co-host can be reached if the host goes, as the room last said and signed (CONTRACTS.md "The takeover"); none when it said none
    const std::optional<OrderedJson>& cohostAnnouncement() const { return announcement_; }
    // what the room answered to a look (Config::peekOnly), through the seal; none before, and none from a room that was not the one this app knew
    const std::optional<OrderedJson>& peekAnswer() const { return peekAnswer_; }
    // the host is gone: trust the co-host's announced key for the next connection, and say where to connect (none when no co-host was announced).
    // The caller then connects there and calls connecting() and openingFrame() as on any reconnect; the token and the actions not yet answered go along.
    std::optional<std::pair<std::string, int>> followCohost();
    // cohost.ready saying where this app can be reached if it takes the room over
    std::string cohostReadyFrame(const std::string& address, int port, const std::string& roomPublicKey) {
        return buildOp(OrderedJson{{"kind", "cohost.ready"}, {"address", address}, {"port", port}, {"roomPublicKey", roomPublicKey}});
    }

    explicit SessionPeerClient(Config config);

    // call once right after the socket connects (and again on every reconnect)
    void connecting();
    // the first thing to send after connecting: a secure_hello when this app seals, else the plain hello. Then send every frame through wire().
    std::string openingFrame();
    // a frame ready for the wire: sealed once the channel is, otherwise as it is. Empty (nothing to send) while the channel is still being settled and once the connection is
    // broken: nothing but the opening frame leaves before the room has answered, so an action taken at that moment cannot go out in the clear. An action (an op) is also
    // empty until the room has welcomed this app; it stays waiting and is sent at the welcome.
    std::string wire(const std::string& frame);
    std::string helloFrame() const;
    std::string resyncFrame() const;

    // An op this participant sends: assigns "pid:seq", keeps it unacked until a matching "result" frame or a fresh
    // welcome's replay, and returns the frame to send now.
    std::string buildOp(const OrderedJson& body);
    // decision: "accept" | "reject" | "modify". modified is used only for "modify". acknowledgeStale resends a
    // decision after the host already refused it once with a staleness flag (the character changed since the DM
    // saw it) -- mirrors peer.ts's respond(requestId, decision, {modified?, acknowledgeStale?}) exactly.
    std::string respondFrame(const std::string& requestId, const std::string& decision, const OrderedJson& modified = nullptr, bool acknowledgeStale = false);
    // bumps this client's own tracked character revision and reports it -- the one mobile calls a materialFingerprint;
    // this is a simpler local counter, not a content hash, a disclosed simplification of the same staleness idea.
    // `rulesetId`: the character's rules version, sent when known so the DM is told of one the campaign does not play (CONTRACTS.md, optional)
    // `notAllowed`: [{type, id, name}] the character holds that the room's campaign does not allow (decision 8), sent when not null
    std::string reportCharacterFrame(const OrderedJson& summary, const OrderedJson& vitals = nullptr, const std::string& rulesetId = std::string(),
                                     const OrderedJson& notAllowed = nullptr);
    // Public Persona (player.set_persona) -- what OTHER players see instead of this device's real character
    // summary. Refused server-side unless a character has already been reported at least once.
    std::string setPersonaFrame(bool enabled, const std::string& name, int hp, int maxHp, int ac);
    // the co-host's readiness (decision 2): ready is said again every 10 seconds while this device could take the room over, unready when it no longer can
    std::string cohostReadyFrame() { return buildOp(OrderedJson{{"kind", "cohost.ready"}}); }
    std::string cohostUnreadyFrame() { return buildOp(OrderedJson{{"kind", "cohost.unready"}}); }
    // player.suggest_rule -- mints its own domain id (distinct from buildOp's own opId counter), mirroring how a
    // DM-granted reward's id is already client-minted the same way on the DM side (RoomTools.qml).
    std::string suggestRuleFrame(const std::string& rule, const std::string& proposedValue, const std::string& note);
    // player.respond_reward. note is required (non-empty) by the host when decision=="modify" -- the caller
    // validates that before calling, same as every other UI-side precondition in this codebase.
    std::string respondRewardFrame(const std::string& rewardId, const std::string& decision, const std::string& note = std::string());

    // feeds one received line; returns every frame to send right back (a resync for a revision gap, or the replay
    // of still-unacked ops right after a fresh welcome), in order -- usually empty
    std::vector<std::string> onFrame(const std::string& frame);
    // the socket closed; status becomes Disconnected (the view, token and unacked ops are kept, for a clean rejoin)
    void closed();

    // the accepted/modified requests targeting me that have not been drained yet: {requestId, changes}, each
    // returned at most once (mirrors peer.ts's afterViewChange -- driven by server truth, not the local click)
    std::vector<std::pair<std::string, OrderedJson>> drainAcceptedRequests();

    Status status() const { return status_; }
    const OrderedJson& view() const { return view_; }   // {} before the first welcome/snapshot
    std::string lastError() const { return lastError_; }
    // the connection cannot go on (a packet did not verify, the room's key changed, a room that used to seal stopped): the caller closes it and does not retry on its own
    bool broken() const { return broken_; }
    bool keyChanged() const { return keyChanged_; }
    // whether this connection is sealed, and the room's public key (base64) once it is; the caller keeps the key to notice a change next time
    bool sealedChannel() const { return stage_ == Stage::Sealed; }
    std::string roomKey() const { return roomKey_; }
    std::optional<std::string> token() const { return token_; }
    // which packet formats the room reads: what its welcome listed, and format 1 of every baseline packet when it listed nothing (the phone app's host)
    const PacketFormats& roomPackets() const { return roomPackets_; }

    // What became of each operation this app sent (LIVE-FAULT-001): the room's answer, by operation id, for those it has answered; the others are still waiting, to be sent
    // again when the connection is back. The person can tell an action that was accepted from one that was refused (and why) from one that has not reached the room yet.
    struct OpOutcome {
        std::string status;   // "applied" | "rejected" | "forbidden" | "stale" (the thing acted on has changed since this app last saw it)
        std::string reason;   // why not, from the room; empty when applied
        bool duplicate = false;   // the room had already answered this very operation and said so again
        int seq = 0;   // the operation's number, so the latest can be told from the rest
    };
    const std::map<std::string, OpOutcome>& outcomes() const { return outcomes_; }
    const std::string& participantId() const { return config_.participantId; }
    size_t pendingOps() const { return unacked_.size(); }

private:
    enum class Stage {
        Plain,
        AwaitingSecure,
        Sealed,
    };
    std::vector<std::string> fail(const std::string& why);
    std::vector<std::string> handleFrame(const std::string& frame);   // onFrame, before its guard against a frame of the wrong shape
    std::vector<std::string> finishHandshake(const OrderedJson& welcome);
    std::vector<std::string> fallBackToPlain();
    void adoptView(const OrderedJson& newView);
    void forgetReplicaUnlessCohost();
    std::string nextId(const std::string& prefix);

    Config config_;
    Status status_ = Status::Disconnected;
    OrderedJson view_ = OrderedJson::object();
    std::optional<std::string> token_;
    std::optional<OrderedJson> peekAnswer_;
    PacketFormats roomPackets_;
    int revision_ = 0;
    std::map<int, OrderedJson> bufferedEvents_;   // revision -> event body, held until a gap is resolved
    bool resyncRequested_ = false;   // at most one resync in flight per gap, mirrors peer.ts

    int opCounter_ = 0;
    std::map<std::string, OpOutcome> outcomes_;
    std::string copyId_;   // chosen at random for this copy of the app: part of every id it makes
    int domainIdCounter_ = 0;   // how many ids this copy has made
    std::string sessionId_;   // the room's session, from its first welcome
    bool welcomed_ = false;   // this copy of the app has been welcomed by a room
    void renumberPendingFrom(int floor);
    std::map<std::string, OrderedJson> unacked_;   // opId -> the whole op {opId, seq, body}, replayed (in seq order) after a fresh welcome
    int characterRevision_ = 0;   // bumped by reportCharacterFrame; sent back as a staleness check
    std::vector<std::string> drainedRequestIds_;
    std::vector<ReceivedPrep>
        receivedPreps_;   // at most a few: a room that floods them loses the oldest   // already-handed-out accepted requests, never re-drained

    std::string lastError_;

    Stage stage_ = Stage::Plain;
    std::optional<sealed::KeyPair> ephemeral_;   // this connection's X25519 key pair, while the handshake is open
    std::optional<sealed::Channel> channel_;
    std::string roomKey_;
    std::optional<RoomReplica> replica_;
    std::optional<OrderedJson> announcement_;
    // the last actions the room answered, kept whole: the co-host's replica may be a second behind, so a takeover room may not have them;
    // after following the co-host they are sent again, and the new room answers each from what it holds or applies it once
    std::vector<OrderedJson> recentlyAnswered_;
    bool broken_ = false;
    bool keyChanged_ = false;
};

}   // namespace grimoire
