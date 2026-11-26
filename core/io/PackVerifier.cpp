#include "core/io/PackVerifier.h"

#include "core/io/CanonicalJson.h"
#include "core/io/Sha256.h"

extern "C" {
#include <monocypher-ed25519.h>
}

#include <cctype>

namespace grimoire {

namespace {

bool fromHex(const std::string& hex, std::vector<uint8_t>& out) {
    if (hex.empty() || hex.size() % 2 != 0) return false;
    out.clear();
    out.reserve(hex.size() / 2);
    auto nibble = [](char c, int& v) {
        if (c >= '0' && c <= '9') v = c - '0';
        else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
        else return false;
        return true;
    };
    for (size_t i = 0; i < hex.size(); i += 2) {
        int hi = 0, lo = 0;
        if (!nibble(hex[i], hi) || !nibble(hex[i + 1], lo)) return false;
        out.push_back(static_cast<uint8_t>(hi * 16 + lo));
    }
    return true;
}

std::string stringOr(const nlohmann::json& obj, const char* key) {
    auto it = obj.find(key);
    return (it != obj.end() && it->is_string()) ? it->get<std::string>() : std::string();
}

} // namespace

const std::vector<TrustedKey>& trustedPackKeys() {
    static const std::vector<TrustedKey> keys = {
        {"grimoire-2026-1", "eae27109d5a18778437110f63044d9f0545d24062d042019657220a7aa2df429"},
    };
    return keys;
}

std::string packHashInput(const nlohmann::json& pack) {
    nlohmann::json subject = nlohmann::json::object();
    if (pack.contains("homebrew")) subject["homebrew"] = pack["homebrew"];
    // `pack.rules ?? null`: absent or null both hash as null
    subject["rules"] = (pack.contains("rules") && !pack["rules"].is_null()) ? pack["rules"] : nlohmann::json(nullptr);
    return canonicalJson(subject);
}

std::string signingPayload(const nlohmann::json& manifest) {
    nlohmann::json rest = manifest;
    rest.erase("signature");
    return "grimoire-pack-signature-v1\n" + canonicalJson(rest);
}

SignatureStatus verifyManifestSignature(const nlohmann::json& manifest, const std::vector<TrustedKey>& trusted, std::string* keyId) {
    if (!manifest.is_object()) return SignatureStatus::Unsigned;
    auto sigIt = manifest.find("signature");
    if (sigIt == manifest.end() || sigIt->is_null()) return SignatureStatus::Unsigned;
    const nlohmann::json& sig = *sigIt;
    const std::string id = sig.is_object() ? stringOr(sig, "keyId") : std::string();
    if (keyId) *keyId = id;
    if (!sig.is_object() || stringOr(sig, "alg") != "ed25519" || id.empty() || stringOr(sig, "value").empty()) {
        return SignatureStatus::Invalid;
    }
    const TrustedKey* key = nullptr;
    for (const auto& k : trusted) {
        if (k.keyId == id) {
            key = &k;
            break;
        }
    }
    if (!key) return SignatureStatus::UnknownKey;

    std::vector<uint8_t> signature, publicKey;
    if (!fromHex(stringOr(sig, "value"), signature) || signature.size() != 64) return SignatureStatus::Invalid;
    if (!fromHex(key->publicKeyHex, publicKey) || publicKey.size() != 32) return SignatureStatus::Invalid;
    const std::string payload = signingPayload(manifest);
    const int rc = crypto_ed25519_check(signature.data(), publicKey.data(), reinterpret_cast<const uint8_t*>(payload.data()), payload.size());
    return rc == 0 ? SignatureStatus::Valid : SignatureStatus::Invalid;
}

PackCheck verifyPack(const nlohmann::json& pack, const std::vector<TrustedKey>& trusted) {
    PackCheck result;
    if (!pack.is_object() || !pack.contains("manifest") || !pack["manifest"].is_object()) {
        result.problems.push_back("The file has no manifest.");
        return result;
    }
    const nlohmann::json& manifest = pack["manifest"];
    result.packId = stringOr(manifest, "id");
    result.packVersion = stringOr(manifest, "version");
    result.contentHash = stringOr(manifest, "contentHash");
    result.computedHash = sha256Hex(packHashInput(pack));
    result.contentHashMatches = !result.contentHash.empty() && result.computedHash == result.contentHash;
    if (!result.contentHashMatches) {
        result.problems.push_back("The pack's content does not match its content hash, so it was changed or damaged.");
    }
    result.signature = verifyManifestSignature(manifest, trusted, &result.keyId);
    if (result.signature == SignatureStatus::Invalid) {
        result.problems.push_back("The pack's signature does not match its manifest, so it was changed or forged.");
    }
    return result;
}

} // namespace grimoire
