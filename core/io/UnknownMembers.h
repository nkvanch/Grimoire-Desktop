#pragma once

#include "core/io/CharacterDocument.h"

#include <initializer_list>
#include <string>

namespace grimoire {

// Members of a stored record this version does not know (written by a newer version, or by another tool) are kept with the record and
// written back with it, so a campaign, a saved fight or a live encounter is not made smaller by being opened and saved (DATA-007, CAMP-054).

// The members of `source` that are not in `known`, as an object; null when there are none.
inline OrderedJson unknownMembersOf(const OrderedJson& source, std::initializer_list<const char*> known) {
    OrderedJson extra = nullptr;
    if (!source.is_object()) return extra;
    for (const auto& [key, value] : source.items()) {
        bool isKnown = false;
        for (const char* name : known) {
            if (key == name) {
                isKnown = true;
                break;
            }
        }
        if (isKnown) continue;
        if (extra.is_null()) extra = OrderedJson::object();
        extra[key] = value;
    }
    return extra;
}

// The entries of the array member `key` that `isExpected` does not accept (a list of ids holding something that is not a string), as an
// array in their order; null when there are none.
template <class Accepts> inline OrderedJson unknownEntriesOf(const OrderedJson& source, const char* key, Accepts isExpected) {
    OrderedJson kept = nullptr;
    if (!source.is_object() || !source.contains(key) || !source[key].is_array()) return kept;
    for (const auto& entry : source[key]) {
        if (isExpected(entry)) continue;
        if (kept.is_null()) kept = OrderedJson::array();
        kept.push_back(entry);
    }
    return kept;
}

// Appends the kept entries to the array member `key` of `out`.
inline void restoreUnknownEntries(OrderedJson& out, const char* key, const OrderedJson& kept) {
    if (!kept.is_array() || !out.contains(key) || !out[key].is_array()) return;
    for (const auto& entry : kept) out[key].push_back(entry);
}

// Writes the kept members back onto `out`; a member the record now writes itself is not overwritten.
inline void restoreUnknownMembers(OrderedJson& out, const OrderedJson& extra) {
    if (!extra.is_object()) return;
    for (const auto& [key, value] : extra.items()) {
        if (!out.contains(key)) out[key] = value;
    }
}

} // namespace grimoire
