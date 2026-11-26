#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/Versions.h"
#include "core/io/CharacterDocument.h"

#include <string>
#include <vector>

namespace grimoire {

// Which content packs a character needs, and what is wrong with it (phone features, Task 2; the phone's src/content/requiredPacks.ts and
// src/engine/validation.ts). A character remembers the id and the least version of every pack its content comes from (`requiredPacks`,
// the stored list only ever grows), so opening it where a pack is missing or too old says which, instead of quietly losing content.

struct RequiredPack {
    std::string id;
    std::string minVersion;   // empty: any
};

// The installed packs the character's species, classes, subclasses, background, feats, spells and items come from, each with its installed
// version as the least. Where several packs carry one id, the pack written for the character's own ruleset is the one it needs.
std::vector<RequiredPack> requiredPacksFor(const OrderedJson& entity, const ItemCatalog& catalog);

// `base` and `more` together, the higher least version kept for a pack named in both, sorted by id.
std::vector<RequiredPack> mergeRequiredPacks(const std::vector<RequiredPack>& base, const std::vector<RequiredPack>& more);

std::vector<RequiredPack> storedRequiredPacks(const OrderedJson& entity);

// Writes what the installed packs say the character uses into `requiredPacks`, merged with what was there. False when nothing changed.
bool recordRequiredPacks(OrderedJson& entity, const ItemCatalog& catalog);

struct PackShortfall {
    std::string id;
    std::string minVersion;
    std::string installedVersion;   // for "too_old"
    std::string problem;            // "missing" | "too_old"
    std::string text;               // "x is not installed", "x 1.0 is older than the 1.2 this needs"
};

// What is required but not installed, or installed too old. Nothing is reported when no pack is installed at all (the built-in catalog).
std::vector<PackShortfall> packShortfalls(const std::vector<RequiredPack>& required, const ItemCatalog& catalog);

struct Issue {
    std::string severity;   // "error" | "warning" | "info"
    std::string code;
    std::string message;
    std::string affectedId;
    std::string source;
    std::string suggestedFix;
};

// What can be checked about a character against the content installed now. Read-only: the character is never changed or refused.
std::vector<Issue> validateCharacter(const OrderedJson& entity, const ItemCatalog& catalog);

} // namespace grimoire
