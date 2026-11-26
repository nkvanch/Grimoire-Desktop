#pragma once

#include "core/io/CharacterDocument.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace grimoire::sealed {

// The sealed transport of the live session (LIVE-SEC-003; docs/CONTRACTS.md, "Sealed transport"). Two devices settle a secret in their first packets, with nothing typed
// by anyone, and from then on every packet is a `sealed` packet. The wire format is fixed here and pinned by test vectors (tests/fixtures/parity/session-sealed.json)
// so that the phone app can implement exactly the same bytes: X25519 for the key exchange, BLAKE2b-512 to derive one key per direction, XChaCha20-Poly1305 for the
// packets, Ed25519 for the room's key.

constexpr const char* kLabel = "grimoire-session-secure-1";

using Key32 = std::array<uint8_t, 32>;
using Signature = std::array<uint8_t, 64>;

std::string base64Encode(const uint8_t* data, size_t size);
std::string base64Encode(const std::vector<uint8_t>& bytes);
std::optional<std::vector<uint8_t>> base64Decode(const std::string& text);   // standard alphabet with padding; none for anything else
std::optional<Key32> key32FromBase64(const std::string& text);

// Overwrites a buffer that held a secret, in a way the compiler does not take out (Monocypher's crypto_wipe).
void wipe(void* data, size_t size);
// Whether two secrets (a token, a resume key) are the same, taking as long whichever byte they first differ at; the length is not secret. Backlog
// "sealed connection secrets are not wiped" (found 2026-11-16): they were compared with ==, which stops at the first difference.
bool sameSecret(const std::string& a, const std::string& b);

// An X25519 key pair for one connection. `fresh` draws the secret from the system's random source; `fromSecret` is for test vectors.
// Each struct below that holds a secret wipes it when it goes, so no copy of it is left behind in memory.
struct KeyPair {
    Key32 secret{};
    Key32 publicKey{};
    ~KeyPair() { wipe(secret.data(), secret.size()); }
};
KeyPair freshKeyPair();
KeyPair keyPairFromSecret(const Key32& secret);

// A room's long-lived Ed25519 key, made from a 32-byte seed the room keeps with itself.
struct RoomKey {
    Key32 seed{};
    Key32 publicKey{};
    ~RoomKey() { wipe(seed.data(), seed.size()); }
};
Key32 freshSeed();
RoomKey roomKeyFromSeed(const Key32& seed);

// One key for each direction: BLAKE2b-512 over the X25519 shared secret, the client's and the room's public keys and the label, split in two. None when the
// shared secret is all zero (a peer that sent a point of small order).
struct DirectionKeys {
    Key32 clientToHost{};
    Key32 hostToClient{};
    ~DirectionKeys() {
        wipe(clientToHost.data(), clientToHost.size());
        wipe(hostToClient.data(), hostToClient.size());
    }
};
std::optional<DirectionKeys> deriveKeys(const Key32& ownSecret, const Key32& peerPublic, const Key32& clientPublic, const Key32& hostPublic);

// The resume key an app sends to one room (LIVE-FAULT-001): BLAKE2b-256 of a label, the app's own secret and that room's public key, in base64. A different room gets a
// different key, so no room learns one that opens another; the secret itself never leaves the app.
std::string deriveResumeKey(const std::string& secret, const Key32& roomPublicKey);

// The room signs the two public keys, so a `secure_welcome` made for one connection cannot be replayed to another.
Signature signHandshake(const RoomKey& room, const Key32& clientPublic, const Key32& hostPublic);
[[nodiscard]] bool checkHandshake(const Key32& roomPublicKey, const Signature& signature, const Key32& clientPublic, const Key32& hostPublic);
// The room's Ed25519 signature over any message it vouches for (the co-host announcement), and its check
Signature signWithRoom(const RoomKey& room, const std::string& message);
[[nodiscard]] bool checkRoomSignature(const Key32& roomPublicKey, const Signature& signature, const std::string& message);

enum class Direction : uint8_t {
    ClientToHost = 0,
    HostToClient = 1,
};

// The 24-byte nonce of a packet: the direction, then the counter as 8 bytes little-endian, then zeros.
std::array<uint8_t, 24> nonceFor(Direction direction, uint64_t counter);
// XChaCha20-Poly1305 as the standard defines it (draft-irtf-cfrg-xchacha), the ciphertext followed by the 16-byte tag; exposed so that the standard's own test vector can be checked.
std::vector<uint8_t> xchachaPoly1305Seal(const Key32& key, const std::array<uint8_t, 24>& nonce, const std::vector<uint8_t>& associatedData,
                                         const std::string& plain);
// A box sealed by one device's long-lived X25519 key to another's, for something relayed through others (a session prep sent to a device). It
// proves both ends: only the recipient opens it, and it opens only as sealed by the sender's key it names. `box` = base64(senderPublic[32]
// || ephemeralPublic[32] || nonce[24] || ciphertext || tag); the key is BLAKE2b-256 of `label`, X25519(ephemeral, recipient),
// X25519(sender, recipient), the sender's, the ephemeral and the recipient's public keys; XChaCha20-Poly1305 with `label` as associated data.
// `openBox` gives the text and the proven sender, or none for anything else (another key or label, a changed byte, not base64).
struct OpenedBox {
    std::string text;
    Key32 senderPublicKey{};
};
std::string sealBox(const std::string& label, const std::string& plain, const Key32& recipientPublic, const KeyPair& sender);
// The same with the ephemeral secret and the nonce given, for test vectors only (a box must never reuse either).
std::string sealBoxWith(const std::string& label, const std::string& plain, const Key32& recipientPublic, const KeyPair& sender, const Key32& ephemeralSecret,
                        const std::array<uint8_t, 24>& nonce);
std::optional<OpenedBox> openBox(const std::string& label, const std::string& box, const Key32& recipientSecret);
// The same for a packet: the associated data being the label and the direction byte.
std::vector<uint8_t> sealBytes(const Key32& key, Direction direction, uint64_t counter, const std::string& plain);
std::optional<std::string> openBytes(const Key32& key, Direction direction, uint64_t counter, const std::vector<uint8_t>& cipherAndTag);

// One end of a sealed connection. Counters rise by exactly one in each direction: a repeat, a gap or a reorder breaks the channel, as does any packet that does not
// verify. A broken channel opens nothing more.
class Channel {
public:
    enum class Side {
        Client,
        Host,
    };
    Channel(Side side, const DirectionKeys& keys) : side_(side), keys_(keys) {}

    // The `sealed` packet (JSON text) for one packet of plain text.
    std::string seal(const std::string& plain);
    // The plain text inside a `sealed` packet, or none (and the channel is broken) when its counter, encoding or tag is not right.
    [[nodiscard]] std::optional<std::string> open(const OrderedJson& packet);
    bool broken() const { return broken_; }

private:
    Side side_;
    DirectionKeys keys_;
    uint64_t sent_ = 0;
    uint64_t received_ = 0;
    bool broken_ = false;
};

}   // namespace grimoire::sealed
