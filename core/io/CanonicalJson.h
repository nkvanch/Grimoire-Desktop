#pragma once

#include <nlohmann/json.hpp>

#include <string>

namespace grimoire {

// The same text the TypeScript app's canonicalJson() (src/engine/contentPackManifest.ts) produces for the same value: object keys
// sorted by UTF-16 code unit (JavaScript's default sort), no whitespace, strings escaped as JSON.stringify does, numbers written
// the way JavaScript writes them. A pack's content hash and signature are taken over this text, so the two apps must agree on it
// byte for byte.
std::string canonicalJson(const nlohmann::json& value);

// JSON.stringify for a string: quotes and escapes only what JavaScript escapes.
std::string jsQuote(const std::string& utf8);

// JavaScript's Number-to-string for a finite double.
std::string jsNumber(double value);

} // namespace grimoire
