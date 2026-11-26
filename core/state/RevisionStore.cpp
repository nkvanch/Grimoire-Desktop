#include "core/state/RevisionStore.h"

#include "core/io/Sha256.h"

namespace grimoire {

namespace {
const std::string kPrefix = "sha256:";
}

bool isRevisionKey(const std::string& key) {
    if (key.size() != kPrefix.size() + 64 || key.compare(0, kPrefix.size(), kPrefix) != 0) return false;
    for (size_t i = kPrefix.size(); i < key.size(); ++i) {
        const char c = key[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

std::string revisionKeyOf(const std::string& text) { return kPrefix + sha256Hex(text); }

RevisionLookup RevisionStore::get(const std::string& key) const {
    RevisionLookup out;
    if (!isRevisionKey(key)) {
        out.status = RevisionStatus::Invalid;
        out.message = "\"" + key + "\" is not a revision key";
        return out;
    }
    const std::optional<std::string> stored = readStored(key);
    if (!stored) {
        out.status = RevisionStatus::Missing;
        out.message = "no revision " + key.substr(0, kPrefix.size() + 12) + " is kept";
        return out;
    }
    if (revisionKeyOf(*stored) != key) {
        out.status = RevisionStatus::Invalid;
        out.message = "what is kept under " + key.substr(0, kPrefix.size() + 12) + " does not match its hash";
        return out;
    }
    out.status = RevisionStatus::Found;
    out.text = *stored;
    return out;
}

std::string MemoryRevisionStore::put(const std::string& text) {
    const std::string key = revisionKeyOf(text);
    texts_.emplace(key, text);   // already kept: left as it is
    return key;
}

std::optional<std::string> MemoryRevisionStore::readStored(const std::string& key) const {
    const auto it = texts_.find(key);
    if (it == texts_.end()) return std::nullopt;
    return it->second;
}

} // namespace grimoire
