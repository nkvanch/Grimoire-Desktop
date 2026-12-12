#pragma once

#include <nlohmann/json.hpp>

#include <climits>
#include <cstdint>
#include <string>

namespace grimoire {

// ordered_json keeps object members in the order the file had them, so a save does not reshuffle a character the phone app wrote.
using OrderedJson = nlohmann::ordered_json;

// The one place a member of JSON someone else wrote is read (a character, a pack, a category, a frame from the network): the member, or the
// fallback when it is missing, of another kind, or `obj` is not an object at all. nlohmann's own value(key, default) throws on a member of
// another kind, so it is not for such data. Where a wrong kind must be reported, check it first.
inline std::string textMember(const OrderedJson& obj, const char* key, std::string fallback = std::string()) {
    if (!obj.is_object()) return fallback;
    const auto it = obj.find(key);
    return it != obj.end() && it->is_string() ? it->get<std::string>() : fallback;
}
inline bool flagMember(const OrderedJson& obj, const char* key, bool fallback) {
    if (!obj.is_object()) return fallback;
    const auto it = obj.find(key);
    return it != obj.end() && it->is_boolean() ? it->get<bool>() : fallback;
}
inline double numberMember(const OrderedJson& obj, const char* key, double fallback = 0) {
    if (!obj.is_object()) return fallback;
    const auto it = obj.find(key);
    return it != obj.end() && it->is_number() ? it->get<double>() : fallback;
}
// Any number, cut to a whole one (as nlohmann's get<int>() does), and held to what an int can carry.
inline int intMember(const OrderedJson& obj, const char* key, int fallback = 0) {
    if (!obj.is_object()) return fallback;
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_number()) return fallback;
    const double d = it->get<double>();
    return d >= static_cast<double>(INT_MAX) ? INT_MAX : d <= static_cast<double>(INT_MIN) ? INT_MIN : static_cast<int>(d);
}
// The same for a number that needs 64 bits (a time in milliseconds).
inline int64_t longMember(const OrderedJson& obj, const char* key, int64_t fallback = 0) {
    if (!obj.is_object()) return fallback;
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_number()) return fallback;
    if (it->is_number_integer()) return it->get<int64_t>();   // exact: a double carries 53 bits
    const double d = it->get<double>();
    return d >= 9.2e18 ? INT64_MAX : d <= -9.2e18 ? INT64_MIN : static_cast<int64_t>(d);
}

// An object or array member, or null when it is missing, of another kind, or `obj` is not an object.
inline const OrderedJson* objectMember(const OrderedJson& obj, const char* key) {
    if (!obj.is_object()) return nullptr;
    const auto it = obj.find(key);
    return it != obj.end() && it->is_object() ? &*it : nullptr;
}
inline const OrderedJson* arrayMember(const OrderedJson& obj, const char* key) {
    if (!obj.is_object()) return nullptr;
    const auto it = obj.find(key);
    return it != obj.end() && it->is_array() ? &*it : nullptr;
}

// The member whatever its kind, for data whose kind the caller checks itself: a pointer, or null when it is missing or `obj` is not an object;
// or the member itself, or a null value.
inline const OrderedJson* anyMember(const OrderedJson& obj, const char* key) {
    if (!obj.is_object()) return nullptr;
    const auto it = obj.find(key);
    return it != obj.end() ? &*it : nullptr;
}
inline const OrderedJson& memberOrNull(const OrderedJson& obj, const char* key) {
    static const OrderedJson none;
    const OrderedJson* m = anyMember(obj, key);
    return m ? *m : none;
}
// An array or object member to loop over: the member, or an empty one when it is missing, of another kind, or `obj` is not an object.
inline const OrderedJson& arrayOrEmpty(const OrderedJson& obj, const char* key) {
    static const OrderedJson none = OrderedJson::array();
    const OrderedJson* m = arrayMember(obj, key);
    return m ? *m : none;
}
inline const OrderedJson& objectOrEmpty(const OrderedJson& obj, const char* key) {
    static const OrderedJson none = OrderedJson::object();
    const OrderedJson* m = objectMember(obj, key);
    return m ? *m : none;
}

// JavaScript truthiness of an object's member, as the phone app reads `if (obj.key)`: missing, null, false, 0 and "" are false; anything else is true.
inline bool truthyMember(const OrderedJson& obj, const char* key) {
    auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) return false;
    if (it->is_boolean()) return it->get<bool>();
    if (it->is_number()) return it->get<double>() != 0;
    if (it->is_string()) return !it->get<std::string>().empty();
    return true;
}

} // namespace grimoire
