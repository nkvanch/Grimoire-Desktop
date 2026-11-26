#pragma once

#include "core/io/JsonMembers.h"

#include <nlohmann/json.hpp>

#include <optional>
#include <string>

namespace grimoire {

// A character exactly as the apps exchange it: {"format":"grimoire-character","version":1,"exportedAt":...,"entity":{...}}
// (src/io/characterPortable.ts). The document is the authoritative serialization. The native engine reads and updates the fields it
// understands IN PLACE; everything else, at any depth, is carried through untouched, so a save never loses data the native app has
// not learned about yet.
class CharacterDocument {
public:
    static constexpr int kSupportedVersion = 1;

    struct ParseResult;
    static ParseResult parse(const std::string& text);

    const OrderedJson& envelope() const { return doc_; }
    OrderedJson& envelope() { return doc_; }
    const OrderedJson& entity() const { return doc_.at("entity"); }
    OrderedJson& entity() { return doc_.at("entity"); }

    std::string id() const;
    std::string name() const;
    int level() const;

    // Same members, same order as the file that was read; two-space indent like JSON.stringify(..., null, 2).
    std::string serialize(int indent = 2) const;

private:
    OrderedJson doc_;
};

struct [[nodiscard]] CharacterDocument::ParseResult {
    std::optional<CharacterDocument> document;
    std::string error;   // set when document is empty
    bool ok() const { return document.has_value(); }
};

} // namespace grimoire
