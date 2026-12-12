#pragma once

#include "core/ruleset/dnd5e/live/SealedTransport.h"

#include <optional>
#include <string>

namespace grimoire {

// The campaign's DM device seated on proof of its key (CONTRACTS.md "The campaign's DM device", decision of 2026-11-29). The room seals a
// challenge to the key the campaign keeps for its DM's device; only that device opens it, and it answers only for the room it is connected to.

// The challenge's box: {"nonce": <nonce>, "room": <roomKey>} sealed with the label "grimoire-dm-challenge" to `dmDeviceKey`, from a key pair made
// for this box alone. `nonce` is base64 of 32 random bytes; `roomKey` is base64 of the room's Ed25519 public key (the hostKey of its secure_welcome).
std::string sealDmChallenge(const std::string& nonce, const std::string& roomKey, const sealed::Key32& dmDeviceKey);

// The device's side: the nonce to answer with, when `box` opens with this device's secret as a challenge and names the room this very connection
// verified (a room that passed another room's challenge along has another key); none for anything else.
std::optional<std::string> answerToDmChallenge(const std::string& box, const std::string& roomKeyOfThisConnection, const sealed::Key32& deviceSecret);

}   // namespace grimoire
