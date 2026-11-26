#include "core/ruleset/dnd5e/live/SealedTransport.h"

#include <monocypher-ed25519.h>
#include <monocypher.h>

#include <algorithm>
#include <cstring>
#include <random>

namespace grimoire::sealed {

namespace {

const char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

void randomBytes(uint8_t* out, size_t size) {
    std::random_device source;   // the system's own source, as the room's tokens use
    for (size_t i = 0; i < size; ++i) out[i] = static_cast<uint8_t>(source());
}

std::vector<uint8_t> bytesOf(const std::string& text) { return std::vector<uint8_t>(text.begin(), text.end()); }

// the associated data of every packet: the label and the direction byte
std::vector<uint8_t> associatedData(Direction direction) {
    std::vector<uint8_t> ad = bytesOf(kLabel);
    ad.push_back(static_cast<uint8_t>(direction));
    return ad;
}

std::vector<uint8_t> handshakeMessage(const Key32& clientPublic, const Key32& hostPublic) {
    std::vector<uint8_t> m = bytesOf(std::string(kLabel) + "/handshake");
    m.insert(m.end(), clientPublic.begin(), clientPublic.end());
    m.insert(m.end(), hostPublic.begin(), hostPublic.end());
    return m;
}

} // namespace

std::string base64Encode(const uint8_t* data, size_t size) {
    std::string out;
    out.reserve((size + 2) / 3 * 4);
    for (size_t i = 0; i < size; i += 3) {
        const uint32_t chunk =
            (static_cast<uint32_t>(data[i]) << 16) | (i + 1 < size ? static_cast<uint32_t>(data[i + 1]) << 8 : 0) | (i + 2 < size ? data[i + 2] : 0);
        out += kAlphabet[(chunk >> 18) & 63];
        out += kAlphabet[(chunk >> 12) & 63];
        out += i + 1 < size ? kAlphabet[(chunk >> 6) & 63] : '=';
        out += i + 2 < size ? kAlphabet[chunk & 63] : '=';
    }
    return out;
}

std::string base64Encode(const std::vector<uint8_t>& bytes) { return base64Encode(bytes.data(), bytes.size()); }

std::optional<std::vector<uint8_t>> base64Decode(const std::string& text) {
    if (text.size() % 4 != 0) return std::nullopt;
    std::vector<uint8_t> out;
    out.reserve(text.size() / 4 * 3);
    for (size_t i = 0; i < text.size(); i += 4) {
        uint32_t chunk = 0;
        int padding = 0;
        for (size_t k = 0; k < 4; ++k) {
            const char c = text[i + k];
            uint32_t v;
            if (c == '=') {
                if (i + 4 != text.size() || k < 2) return std::nullopt;   // padding only at the very end, and never in the first two places
                ++padding;
                v = 0;
            } else {
                if (padding) return std::nullopt;   // nothing follows padding
                const char* found = std::char_traits<char>::find(kAlphabet, 64, c);
                if (!found) return std::nullopt;
                v = static_cast<uint32_t>(found - kAlphabet);
            }
            chunk = (chunk << 6) | v;
        }
        out.push_back(static_cast<uint8_t>(chunk >> 16));
        if (padding < 2) out.push_back(static_cast<uint8_t>(chunk >> 8));
        if (padding < 1) out.push_back(static_cast<uint8_t>(chunk));
    }
    return out;
}

std::optional<Key32> key32FromBase64(const std::string& text) {
    auto bytes = base64Decode(text);
    if (!bytes) return std::nullopt;
    std::optional<Key32> key;
    if (bytes->size() == 32) {
        key.emplace();
        std::copy(bytes->begin(), bytes->end(), key->begin());
    }
    wipe(bytes->data(), bytes->size());
    return key;
}

void wipe(void* data, size_t size) { crypto_wipe(data, size); }

bool sameSecret(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    volatile unsigned char difference = 0;   // every byte is looked at, whatever the first difference
    for (size_t i = 0; i < a.size(); ++i)
        difference = static_cast<unsigned char>(difference | (static_cast<unsigned char>(a[i]) ^ static_cast<unsigned char>(b[i])));
    return difference == 0;
}

KeyPair keyPairFromSecret(const Key32& secret) {
    KeyPair pair;
    pair.secret = secret;
    crypto_x25519_public_key(pair.publicKey.data(), pair.secret.data());
    return pair;
}

KeyPair freshKeyPair() {
    Key32 secret;
    randomBytes(secret.data(), secret.size());
    KeyPair pair = keyPairFromSecret(secret);
    wipe(secret.data(), secret.size());
    return pair;
}

Key32 freshSeed() {
    Key32 seed;
    randomBytes(seed.data(), seed.size());
    return seed;
}

RoomKey roomKeyFromSeed(const Key32& seed) {
    RoomKey key;
    key.seed = seed;
    uint8_t secret[64];
    Key32 seedCopy = seed;   // crypto_ed25519_key_pair wipes the seed it is given
    crypto_ed25519_key_pair(secret, key.publicKey.data(), seedCopy.data());
    crypto_wipe(secret, sizeof secret);
    return key;
}

std::optional<DirectionKeys> deriveKeys(const Key32& ownSecret, const Key32& peerPublic, const Key32& clientPublic, const Key32& hostPublic) {
    Key32 shared;
    crypto_x25519(shared.data(), ownSecret.data(), peerPublic.data());
    static const Key32 zero{};
    if (crypto_verify32(shared.data(), zero.data()) == 0) {
        crypto_wipe(shared.data(), shared.size());
        return std::nullopt;
    }
    std::vector<uint8_t> material(shared.begin(), shared.end());
    material.insert(material.end(), clientPublic.begin(), clientPublic.end());
    material.insert(material.end(), hostPublic.begin(), hostPublic.end());
    const std::vector<uint8_t> label = bytesOf(kLabel);
    material.insert(material.end(), label.begin(), label.end());
    uint8_t okm[64];
    crypto_blake2b(okm, sizeof okm, material.data(), material.size());
    DirectionKeys keys;
    std::copy(okm, okm + 32, keys.clientToHost.begin());
    std::copy(okm + 32, okm + 64, keys.hostToClient.begin());
    crypto_wipe(okm, sizeof okm);
    crypto_wipe(shared.data(), shared.size());
    crypto_wipe(material.data(), material.size());   // it begins with the shared secret
    return keys;
}

std::string deriveResumeKey(const std::string& secret, const Key32& roomPublicKey) {
    std::vector<uint8_t> material = bytesOf("grimoire-session-resume-1");
    std::vector<uint8_t> own = bytesOf(secret);
    material.insert(material.end(), own.begin(), own.end());
    material.insert(material.end(), roomPublicKey.begin(), roomPublicKey.end());
    uint8_t hash[32];
    crypto_blake2b(hash, sizeof hash, material.data(), material.size());
    std::string key = base64Encode(hash, sizeof hash);
    crypto_wipe(own.data(), own.size());
    crypto_wipe(material.data(), material.size());
    crypto_wipe(hash, sizeof hash);
    return key;
}

Signature signHandshake(const RoomKey& room, const Key32& clientPublic, const Key32& hostPublic) {
    uint8_t secret[64];
    Key32 seedCopy = room.seed;
    Key32 publicKey;
    crypto_ed25519_key_pair(secret, publicKey.data(), seedCopy.data());
    const auto message = handshakeMessage(clientPublic, hostPublic);
    Signature signature;
    crypto_ed25519_sign(signature.data(), secret, message.data(), message.size());
    crypto_wipe(secret, sizeof secret);
    return signature;
}

bool checkHandshake(const Key32& roomPublicKey, const Signature& signature, const Key32& clientPublic, const Key32& hostPublic) {
    const auto message = handshakeMessage(clientPublic, hostPublic);
    return crypto_ed25519_check(signature.data(), roomPublicKey.data(), message.data(), message.size()) == 0;
}

Signature signWithRoom(const RoomKey& room, const std::string& message) {
    uint8_t secret[64];
    Key32 seedCopy = room.seed;
    Key32 publicKey;
    crypto_ed25519_key_pair(secret, publicKey.data(), seedCopy.data());
    Signature signature;
    crypto_ed25519_sign(signature.data(), secret, reinterpret_cast<const uint8_t*>(message.data()), message.size());
    crypto_wipe(secret, sizeof secret);
    return signature;
}

bool checkRoomSignature(const Key32& roomPublicKey, const Signature& signature, const std::string& message) {
    return crypto_ed25519_check(signature.data(), roomPublicKey.data(), reinterpret_cast<const uint8_t*>(message.data()), message.size()) == 0;
}

std::array<uint8_t, 24> nonceFor(Direction direction, uint64_t counter) {
    std::array<uint8_t, 24> nonce{};
    nonce[0] = static_cast<uint8_t>(direction);
    for (int i = 0; i < 8; ++i) nonce[static_cast<size_t>(1 + i)] = static_cast<uint8_t>(counter >> (8 * i));
    return nonce;
}

std::vector<uint8_t> xchachaPoly1305Seal(const Key32& key, const std::array<uint8_t, 24>& nonce, const std::vector<uint8_t>& ad, const std::string& plain) {
    std::vector<uint8_t> out(plain.size() + 16);
    crypto_aead_lock(out.data(), out.data() + plain.size(), key.data(), nonce.data(), ad.data(), ad.size(), reinterpret_cast<const uint8_t*>(plain.data()),
                     plain.size());
    return out;
}

namespace {
// the box's key: BLAKE2b-256 of the label, both X25519 shared secrets and the three public keys; none when either shared secret is all zeros
std::optional<Key32> boxKey(const std::string& label, const Key32& sharedEphemeral, const Key32& sharedStatic, const Key32& senderPublic,
                            const Key32& ephemeralPublic, const Key32& recipientPublic) {
    static const Key32 zero{};
    if (crypto_verify32(sharedEphemeral.data(), zero.data()) == 0 || crypto_verify32(sharedStatic.data(), zero.data()) == 0) return std::nullopt;
    std::vector<uint8_t> material(label.begin(), label.end());
    for (const Key32* part : {&sharedEphemeral, &sharedStatic, &senderPublic, &ephemeralPublic, &recipientPublic})
        material.insert(material.end(), part->begin(), part->end());
    Key32 key;
    crypto_blake2b(key.data(), key.size(), material.data(), material.size());
    crypto_wipe(material.data(), material.size());
    return key;
}
}   // namespace

std::string sealBox(const std::string& label, const std::string& plain, const Key32& recipientPublic, const KeyPair& sender) {
    const KeyPair fresh = freshKeyPair();
    std::array<uint8_t, 24> nonce;
    randomBytes(nonce.data(), nonce.size());
    return sealBoxWith(label, plain, recipientPublic, sender, fresh.secret, nonce);
}

std::string sealBoxWith(const std::string& label, const std::string& plain, const Key32& recipientPublic, const KeyPair& sender, const Key32& ephemeralSecret,
                        const std::array<uint8_t, 24>& nonce) {
    const KeyPair ephemeral = keyPairFromSecret(ephemeralSecret);
    Key32 sharedEphemeral, sharedStatic;
    crypto_x25519(sharedEphemeral.data(), ephemeral.secret.data(), recipientPublic.data());
    crypto_x25519(sharedStatic.data(), sender.secret.data(), recipientPublic.data());
    auto key = boxKey(label, sharedEphemeral, sharedStatic, sender.publicKey, ephemeral.publicKey, recipientPublic);
    wipe(sharedEphemeral.data(), sharedEphemeral.size());
    wipe(sharedStatic.data(), sharedStatic.size());
    if (!key) return std::string();
    const std::vector<uint8_t> ad(label.begin(), label.end());
    const std::vector<uint8_t> cipher = xchachaPoly1305Seal(*key, nonce, ad, plain);
    wipe(key->data(), key->size());
    std::vector<uint8_t> out(sender.publicKey.begin(), sender.publicKey.end());
    out.insert(out.end(), ephemeral.publicKey.begin(), ephemeral.publicKey.end());
    out.insert(out.end(), nonce.begin(), nonce.end());
    out.insert(out.end(), cipher.begin(), cipher.end());
    return base64Encode(out);
}

std::optional<OpenedBox> openBox(const std::string& label, const std::string& box, const Key32& recipientSecret) {
    const auto bytes = base64Decode(box);
    constexpr size_t head = 32 + 32 + 24;
    if (!bytes || bytes->size() < head + 16) return std::nullopt;
    Key32 senderPublic, ephemeralPublic;
    std::copy(bytes->begin(), bytes->begin() + 32, senderPublic.begin());
    std::copy(bytes->begin() + 32, bytes->begin() + 64, ephemeralPublic.begin());
    std::array<uint8_t, 24> nonce;
    std::copy(bytes->begin() + 64, bytes->begin() + head, nonce.begin());
    const KeyPair recipient = keyPairFromSecret(recipientSecret);
    Key32 sharedEphemeral, sharedStatic;
    crypto_x25519(sharedEphemeral.data(), recipient.secret.data(), ephemeralPublic.data());
    crypto_x25519(sharedStatic.data(), recipient.secret.data(), senderPublic.data());
    auto key = boxKey(label, sharedEphemeral, sharedStatic, senderPublic, ephemeralPublic, recipient.publicKey);
    wipe(sharedEphemeral.data(), sharedEphemeral.size());
    wipe(sharedStatic.data(), sharedStatic.size());
    if (!key) return std::nullopt;
    const size_t size = bytes->size() - head - 16;
    const std::vector<uint8_t> ad(label.begin(), label.end());
    OpenedBox out;
    out.text.assign(size, ' ');
    const int rc = crypto_aead_unlock(reinterpret_cast<uint8_t*>(out.text.data()), bytes->data() + head + size, key->data(), nonce.data(), ad.data(), ad.size(),
                                      bytes->data() + head, size);
    wipe(key->data(), key->size());
    if (rc != 0) return std::nullopt;
    out.senderPublicKey = senderPublic;
    return out;
}

std::vector<uint8_t> sealBytes(const Key32& key, Direction direction, uint64_t counter, const std::string& plain) {
    return xchachaPoly1305Seal(key, nonceFor(direction, counter), associatedData(direction), plain);
}

std::optional<std::string> openBytes(const Key32& key, Direction direction, uint64_t counter, const std::vector<uint8_t>& cipherAndTag) {
    if (cipherAndTag.size() < 16) return std::nullopt;
    const size_t size = cipherAndTag.size() - 16;
    const auto nonce = nonceFor(direction, counter);
    const auto ad = associatedData(direction);
    std::string plain(size, '\0');
    const int rc = crypto_aead_unlock(reinterpret_cast<uint8_t*>(plain.data()), cipherAndTag.data() + size, key.data(), nonce.data(), ad.data(), ad.size(),
                                      cipherAndTag.data(), size);
    if (rc != 0) return std::nullopt;
    return plain;
}

std::string Channel::seal(const std::string& plain) {
    const Direction direction = side_ == Side::Client ? Direction::ClientToHost : Direction::HostToClient;
    const Key32& key = side_ == Side::Client ? keys_.clientToHost : keys_.hostToClient;
    const uint64_t n = sent_++;
    return OrderedJson{{"type", "sealed"}, {"n", n}, {"c", base64Encode(sealBytes(key, direction, n, plain))}}.dump();
}

std::optional<std::string> Channel::open(const OrderedJson& packet) {
    if (broken_) return std::nullopt;
    const auto fail = [&]() -> std::optional<std::string> {
        broken_ = true;
        return std::nullopt;
    };
    if (!packet.is_object() || !packet.contains("n") || !packet["n"].is_number_unsigned() || !packet.contains("c") || !packet["c"].is_string()) return fail();
    if (packet["n"].get<uint64_t>() != received_) return fail();   // a repeat, a gap or a reorder
    const auto cipher = base64Decode(packet["c"].get<std::string>());
    if (!cipher) return fail();
    const Direction direction = side_ == Side::Client ? Direction::HostToClient : Direction::ClientToHost;   // what the other end sent
    const Key32& key = side_ == Side::Client ? keys_.hostToClient : keys_.clientToHost;
    const auto plain = openBytes(key, direction, received_, *cipher);
    if (!plain) return fail();
    ++received_;
    return plain;
}

} // namespace grimoire::sealed
