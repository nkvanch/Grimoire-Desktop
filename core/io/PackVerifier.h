#pragma once

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace grimoire {

// Mirrors the TypeScript app's SignatureStatus (src/content/packSigning.ts).
enum class SignatureStatus {
    Valid,
    Unsigned,
    UnknownKey,
    Invalid,
};

struct TrustedKey {
    std::string keyId;
    std::string publicKeyHex;
};

// The keys the app accepts. Must match src/content/trustedKeys.ts.
const std::vector<TrustedKey>& trustedPackKeys();

struct PackCheck {
    // Does the manifest's contentHash equal the SHA-256 of the canonical text of the pack's records and rules?
    bool contentHashMatches = false;
    SignatureStatus signature = SignatureStatus::Unsigned;
    std::string keyId;
    std::string contentHash;   // the one the pack declares
    std::string computedHash;  // the one just computed
    std::string packId;
    std::string packVersion;
    std::vector<std::string> problems;

    // Safe to install without asking: the content is intact and a trusted key signed it.
    bool trusted() const { return problems.empty() && contentHashMatches && signature == SignatureStatus::Valid; }
};

// The text a pack's content hash is taken over: {homebrew, rules} in canonical form, rules null when absent.
std::string packHashInput(const nlohmann::json& pack);

// The text that is signed: the manifest without its signature, behind the version line.
std::string signingPayload(const nlohmann::json& manifest);

// Checks a parsed pack file exactly the way the TypeScript app's previewOfficialPack does for hash and signature.
PackCheck verifyPack(const nlohmann::json& pack, const std::vector<TrustedKey>& trusted = trustedPackKeys());

// Lower-level pieces, exposed for tests.
SignatureStatus verifyManifestSignature(const nlohmann::json& manifest, const std::vector<TrustedKey>& trusted, std::string* keyId = nullptr);

} // namespace grimoire
