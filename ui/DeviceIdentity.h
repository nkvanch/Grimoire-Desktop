#pragma once

#include "core/ruleset/dnd5e/live/SealedTransport.h"

#include <QString>

// This install's identity as a device (decision 3 of 2026-11-25; CONTRACTS.md, "Session prep and device identity"): a stable id (the same
// `session/peerId` the joining app has always used) and a long-lived X25519 key pair, made once and kept with it. A session prep is sealed to
// a device's public key and from its key pair. The secret stays on this computer, in the app's settings: blocked prep is kept out of sight by
// the app, not a safe (the contract says so).
namespace deviceidentity {
QString deviceId();
grimoire::sealed::KeyPair keyPair();
QString publicKeyText();   // base64, as `hello` carries it
}   // namespace deviceidentity
