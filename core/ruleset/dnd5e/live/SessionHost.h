#pragma once

#include "core/ruleset/dnd5e/live/Packets.h"
#include "core/ruleset/dnd5e/live/RoomReplica.h"
#include "core/ruleset/dnd5e/live/SealedTransport.h"

#include "core/io/CharacterDocument.h"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace grimoire {

// The host of a live session: the same wire protocol the phone app's host (src/session/host.ts) speaks, so a phone joins this one the
// same way it joins a phone. Frames are JSON, one per line, handled here without any sockets; the window gives it a TCP listener.
//
// What this host does: room peek, joining and rejoining with a token, the participants and their capabilities, the encounter (turn order,
// round, combatants, what each viewer may know of them), the characters players report, retries and ordering of ops, effects, change
// requests, rewards, rule suggestions, the session log and campaign linking. Any op this host does not know is refused outright, never
// half-applied. The parity fixture (tests/fixtures/parity/session.json) is the real host driven through a scripted session, and this must
// send the same frames back.

// What the wire accepts, so that a stranger who connects (no login is needed to) cannot make a host or a client hold unbounded data: one frame, a line,
// is at most this many bytes; an id or a nickname at most this many characters.
constexpr size_t kMaxFrameBytes = 4 * 1024 * 1024;
constexpr size_t kMaxIdentityChars = 100;
constexpr int kMaxConnections = 64;   // connections a host serves at once: a table is a handful of people
constexpr int kMaxConnectionsPerAddress = 8;   // from one remote address: a person's phones and tablet, not a table
constexpr int kMaxKnownParticipants = 32;   // devices a room remembers, connected or not (the phone's MAX_KNOWN_PARTICIPANTS)
constexpr int kMaxWaitingSuggestions = 20;   // a player's rule suggestions not yet answered
constexpr int kMaxOpsHeldAhead = 32;   // operations kept waiting for an earlier one; one numbered further ahead than this is refused

struct Outbound {
    std::string conn;                 // which connection the frame goes to
    std::string frame;                // one JSON message
    bool close = false;               // the connection is to be closed after (frame is empty then)
};

class SessionHost {
public:
    // The sealed transport (LIVE-SEC-003): Off (a secure_hello is answered as a room that has no such packet would), Optional (a peer that seals is sealed, one
    // that does not, the phone app today, is let in plain) or Required (a peer that is not sealed is turned away, naming the sealed packet).
    enum class Sealing {
        Off,
        Optional,
        Required,
    };
    // Who may be the DM: asked of the host each time (Manual), the first to ask (AutoFirst), or nobody who joins (Never).
    enum class DmPolicy {
        Manual,
        AutoFirst,
        Never,
    };
    // The words these have on the wire and in a written scenario ("off" | "optional" | "required"; "manual" | "auto-first" | "never"). A word that is none
    // of them is nothing: it is refused where it is read, and cannot stand for a room less protected than was meant.
    static std::optional<Sealing> sealingNamed(const std::string& word);
    static std::optional<DmPolicy> dmPolicyNamed(const std::string& word);
    static const char* nameOf(Sealing sealing);

    struct Options {
        std::string sessionId;
        // the lowest format of a kind of packet this room still sends (LIVE-SEC-001): {type: format}. A peer that cannot read it is turned away, naming the packet.
        // Raised only when a change to a packet means an older format cannot be kept safe or correct; empty (every packet readable in format 1) today.
        std::map<std::string, int> minPacketFormats;
        Sealing sealed = Sealing::Optional;
        std::optional<std::string> roomName;
        std::optional<int> maxParticipants;
        DmPolicy dmPolicy = DmPolicy::Manual;
        std::function<int64_t()> now;   // milliseconds; defaults to the clock
        std::function<std::string()> newToken;   // defaults to random
        size_t ledgerLimit = 500;
        // a room kept by toPersisted(): who was in it, their tokens, what was said. No one is connected after a restore.
        std::optional<OrderedJson> restoreFrom;
        // the host is the network (a hotspot): losing it loses the room's network, so no one is made co-host (decision 2)
        bool hostIsNetwork = false;
        // a room taken over from the replica its co-host kept (decision 2, CONTRACTS.md "The takeover"): the replica's room, numbering and answers;
        // tokens are checked against their proofs. The caller then registers itself with registerLocalHost, keeping its own capabilities.
        std::optional<RoomReplica> takeOverFrom;
        // the seed of the room's key: the one the co-host announced, for a room taken over (else a fresh one, or the restored room's)
        std::optional<sealed::Key32> roomSeed;
        // how long a guest waits for this host before following its co-host, in seconds, told in the announcement (a phone host that may sleep asks for more)
        int graceSeconds = 5;
    };

    explicit SessionHost(Options options);

    // The device of the linked campaign's DM (decision 2; Campaign::dmDeviceId and dmDeviceKey): a hello that claims it is marked as asking for dm while
    // no one holds dm (unless the policy is never), for the host to allow. A claimed id is not proof, so it seats no one by itself; with the device's key
    // too, a hello that claims it on a sealed connection is sent a challenge sealed to that key, and the device that answers it is seated at once
    // (CONTRACTS.md "The campaign's DM device"). Empty: none.
    void setCampaignDmDevice(const std::string& deviceId, const std::string& deviceKey = std::string()) {
        campaignDmDevice_ = deviceId;
        campaignDmKey_ = deviceKey;
    }
    // the device a participant said it is in its hello, and its key; none when it said none (never shown to others)
    std::optional<std::string> deviceIdOf(const std::string& participantId) const;
    std::optional<std::string> deviceKeyOf(const std::string& participantId) const;

    // The co-host (decision 2, CONTRACTS.md "The co-host"): who is ready to take the room over, none when no one can. checkCohost re-applies the rule
    // for readiness that lapsed (call it every few seconds); everything else that changes it re-applies it by itself.
    std::optional<std::string> cohostId() const;
    // also sends the co-host the replica when the room changed since the last: call it every second (replicas are sent at most that often)
    std::vector<Outbound> checkCohost();
    // what the co-host keeps to take the room over (CONTRACTS.md "The replica"): its own view, proofs of tokens, the numbering, the answers given
    RoomReplica replica() const;
    // where the room last told its guests the co-host can be reached; none when it told them nothing (CONTRACTS.md "The takeover")
    std::optional<OrderedJson> lastAnnouncement() const;
    // whether this participant could be co-host now: connected, sealed, reads the co-host packets, ready, and not the host
    bool canCohost(const std::string& participantId);

    // The Host device's own participant (it is the only one that ever holds the host capability). Returns its token. `present`: it takes part
    // without a connection of its own (the desktop), so it is shown connected from the start; a phone's host joins its room from its own app.
    std::string registerLocalHost(const std::string& id, const std::string& nickname, const std::vector<std::string>& extra = {}, bool present = false);

    // Frames to send and connections to close as a result of each call, in the order the phone app's host sends them.
    std::vector<Outbound> receive(const std::string& conn, const std::string& frame);
    std::vector<Outbound> closed(const std::string& conn);   // the other end went away

    // The DM's own actions from this device: an op as if the local participant had sent it. The participant must have been registered
    // with registerLocalHost (extra {"dm"}). Returns the result frames and every event it caused.
    std::vector<Outbound> localOp(const std::string& participantId, const OrderedJson& body);

    // Everything the room needs to be taken up again after the program was closed (the state, the tokens, the op ledger and sequence
    // numbers), as the phone app's host persists it.
    OrderedJson toPersisted() const;

    // For the window: who is here, and the encounter as the DM sees it.
    OrderedJson participants() const;
    const OrderedJson& state() const { return state_; }
    // What this participant may see of the room: the snapshot they are sent. A DM sees it whole; a player a filtered view; a computer that only hosts the
    // participants, the campaign and the session's state and none of the DM's fights, effects, asks, rewards, recap or characters (LIVE-AUTH-004).
    OrderedJson projectState(const std::string& viewerId) const;
    int connectedCount() const;
    // How many of the people connected are not on a sealed connection: what the host's page says when the room is not fully protected.
    int unprotectedCount() const;
    // The room's long-lived public key (base64): a peer keeps it to notice a room whose key has changed. Made the first time a room is opened and kept with it.
    std::string roomPublicKey() const;
    // whether this connection has joined (said hello and been taken in), as against one that is only connected: a listener making room evicts those first
    bool joined(const std::string& conn) const { return bound_.count(conn) > 0; }

private:
    std::string campaignDmDevice_;
    std::string campaignDmKey_;   // base64 of the campaign DM device's key, as the campaign keeps it
    std::map<std::string, std::string> dmChallenges_;   // connection -> the nonce it was challenged with, until it answers once or goes
    void onDmAnswer(const std::string& conn, const OrderedJson& msg);
    std::string cohostByHand_;   // the co-host the host chose, kept while it can take over
    struct Entry {
        std::optional<std::string> conn;
        // what the device said of itself in its hello (decision 3): never put in the participant record players are sent; the DM's view lists the key
        std::string deviceId;
        std::string devicePublicKey;
        bool readsPrep = false;   // it announced it reads the `prep` packet
        bool readsCohost = false;   // it announced it reads `replica` 1 and `cohost` 1 (decision 2)
        int64_t readyAt = 0;   // when it last said cohost.ready; 0 when it never did, said unready, or left
        // where it can be reached if it takes the room over, as its last cohost.ready said; empty when it said none
        std::string standbyAddress;
        int standbyPort = 0;
        std::string standbyKey;
    };

    void send(const std::string& conn, const OrderedJson& message);
    void commit(const OrderedJson& body, const std::optional<std::string>& actorId, const OrderedJson* audit, const std::string& exceptConn = {});
    void sendSnapshot(const std::string& participantId);
    void onPeek(const std::string& conn, const OrderedJson& msg);
    void onSecureHello(const std::string& conn, const OrderedJson& msg);
    OrderedJson packetsAnnounced() const;
    void onHello(const std::string& conn, const OrderedJson& msg);
    // the two ways onHello takes a participant in, each giving its token; false when it was refused (told, and the connection closed)
    bool resumeParticipant(const std::string& conn, const OrderedJson& msg, const std::string& pid, const std::string& nickname, const std::string& resumeKey,
                           std::string& token);
    bool admitParticipant(const std::string& conn, const OrderedJson& msg, const std::string& pid, const std::string& nickname, const std::string& resumeKey,
                          std::string& token);
    bool holdsDm();   // someone in the room holds dm
    std::optional<std::string> idleParticipant() const;   // the earliest gone device that did nothing here, which a full room may forget
    bool forgetIdle();   // forgets it, and sends every device its view again; false when there is none
    bool characterHeldByAnother(const std::string& pid, const std::string& characterId) const;   // a connected player other than pid has it
    bool claimsCampaignDm(const OrderedJson& msg);   // the hello names the campaign's DM device, and dm is free to ask for
    void onOp(const std::string& participantId, const std::string& conn, const OrderedJson& op);
    void processInOrder(const std::string& participantId, const std::string& conn, const OrderedJson& op);
    OrderedJson execute(const std::string& participantId, const OrderedJson& op);
    // execute's answer to an operation, read when it is made (so it carries the revision the operation left)
    class Reply {
    public:
        Reply(const OrderedJson& op, const OrderedJson& state);
        OrderedJson operator()(const std::string& status, const std::string& reason = {}) const;

    private:
        const OrderedJson& op_;
        const OrderedJson& room_;
    };
    // execute hands an operation to each job in turn: one answers for its kinds, the others say nullopt
    using Handled = std::optional<OrderedJson>;
    Handled executeEncounterTurns(const std::string& pid, const std::string& kind, const OrderedJson& body, const Reply& done);
    Handled executeCombatants(const std::string& pid, const std::string& kind, const OrderedJson& body, const Reply& done);
    Handled executeSession(const std::string& pid, const std::string& kind, const OrderedJson& body, const Reply& done);
    Handled executeEffectsAdded(const std::string& pid, const std::string& kind, const OrderedJson& body, const Reply& done);
    Handled executeEffectsChanged(const std::string& pid, const std::string& kind, const OrderedJson& body, const Reply& done);
    Handled executeRequests(const std::string& pid, const std::string& kind, const OrderedJson& body, const Reply& done);
    Handled executePersonaAndSuggestions(const std::string& pid, const std::string& kind, const OrderedJson& body, const Reply& done);
    Handled executeRewards(const std::string& pid, const std::string& kind, const OrderedJson& body, const Reply& done);
    OrderedJson* activeEncounter(const OrderedJson& body);
    std::string nicknameOf(const std::string& id);
    OrderedJson effectAudit(const OrderedJson& def, const std::vector<std::string>& targets, const std::string& verb, const std::string& auditKind);
    bool isPlayer(const std::string& id);
    void resyncEveryone();
    void supersedePriorTier(const std::string& pid, const OrderedJson& reward, const OrderedJson& audienceScope);
    void onClose(const std::string& conn);
    void repickCohost();
    void announceCohost();   // tells every sealed guest where the co-host can be reached, when that changed
    OrderedJson cohostAnnouncement() const;
    std::string announced_;   // the last announcement sent, so the same one is not sent again
    // a room taken over: each participant's first op may skip ahead (the numbers between were answered by the old room after its last replica)
    std::set<std::string> mayJump_;
    std::set<std::string> restorers_;   // a room taken over: who held dm in the replica, each may restore once
    std::map<std::string, std::string> tokenProofs_;   // a room taken over: participant -> sha256 of the token it held in the old room
    void sendReplica();   // to the co-host, on its sealed connection, if it reads the packet
    bool replicaDirty_ = false;   // the room changed since the co-host was last sent a replica
    void closeConnection(const std::string& conn);

    std::vector<std::string> capabilitiesOf(const std::string& participantId) const;
    OrderedJson projectEvent(const OrderedJson& event, const std::string& viewerId) const;
    std::string newToken();
    int64_t now();

    Options options_;
    OrderedJson state_;
    std::map<std::string, std::string> tokens_;
    std::map<std::string, std::string> resumeKeys_;   // participant -> the secret its app chose and sent in its first hello (see onHello)
    std::map<std::string, std::vector<OrderedJson>> ledger_;
    std::map<std::string, int> nextSeq_;
    std::map<std::string, std::map<int, OrderedJson>> held_;
    std::vector<std::string> entryOrder_;   // participants, in the order they first had an entry
    std::map<std::string, Entry> entries_;
    std::map<std::string, std::string> bound_;   // connection -> participant
    std::set<std::string> dead_;   // connections the host closed
    std::map<std::string, sealed::Channel> sealedConns_;   // connections that settled a sealed channel: all that is sent on them is sealed
    sealed::Key32 roomSeed_{};   // the seed of the room's Ed25519 key
    std::vector<Outbound> out_;
    int tokenCounter_ = 0;
};

// The 7-character code a room is joined with: the host's IPv4 address in a 32-letter alphabet with no look-alikes.
std::string encodeRoomCode(const std::string& ipv4);   // throws std::invalid_argument for a bad address
std::optional<std::string> decodeRoomCode(const std::string& code);   // the IPv4 address, or none for a bad code

}   // namespace grimoire
