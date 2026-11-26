#include "core/io/CanonicalJson.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <vector>

namespace grimoire {

namespace {

// UTF-8 -> UTF-16 code units, enough to order keys the way JavaScript does (by UTF-16 code unit, not by UTF-8 byte).
std::u16string toUtf16(const std::string& s) {
    std::u16string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        uint32_t cp = 0;
        int extra = 0;
        if (c < 0x80) {
            cp = c;
        } else if ((c >> 5) == 0x6) {
            cp = c & 0x1f;
            extra = 1;
        } else if ((c >> 4) == 0xe) {
            cp = c & 0x0f;
            extra = 2;
        } else if ((c >> 3) == 0x1e) {
            cp = c & 0x07;
            extra = 3;
        } else {
            cp = 0xfffd;
        }
        ++i;
        for (int k = 0; k < extra && i < s.size(); ++k, ++i) cp = (cp << 6) | (static_cast<unsigned char>(s[i]) & 0x3f);
        if (cp >= 0x10000) {
            cp -= 0x10000;
            out.push_back(static_cast<char16_t>(0xd800 + (cp >> 10)));
            out.push_back(static_cast<char16_t>(0xdc00 + (cp & 0x3ff)));
        } else {
            out.push_back(static_cast<char16_t>(cp));
        }
    }
    return out;
}

void appendCanonical(const nlohmann::json& v, std::string& out) {
    using value_t = nlohmann::json::value_t;
    switch (v.type()) {
    case value_t::null: out += "null"; break;
    case value_t::boolean: out += v.get<bool>() ? "true" : "false"; break;
    case value_t::string: out += jsQuote(v.get<std::string>()); break;
    case value_t::number_integer: out += std::to_string(v.get<int64_t>()); break;
    case value_t::number_unsigned: out += std::to_string(v.get<uint64_t>()); break;
    case value_t::number_float: out += jsNumber(v.get<double>()); break;
    case value_t::array: {
        out.push_back('[');
        bool first = true;
        for (const auto& item : v) {
            if (!first) out.push_back(',');
            first = false;
            appendCanonical(item, out);
        }
        out.push_back(']');
        break;
    }
    case value_t::object: {
        std::vector<std::pair<std::u16string, const std::string*>> keys;
        keys.reserve(v.size());
        for (auto it = v.begin(); it != v.end(); ++it) keys.emplace_back(toUtf16(it.key()), &it.key());
        std::sort(keys.begin(), keys.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        out.push_back('{');
        bool first = true;
        for (const auto& [utf16, key] : keys) {
            (void)utf16;
            if (!first) out.push_back(',');
            first = false;
            out += jsQuote(*key);
            out.push_back(':');
            appendCanonical(v.at(*key), out);
        }
        out.push_back('}');
        break;
    }
    default: out += "null"; break;   // binary / discarded never occur in parsed JSON
    }
}

} // namespace

std::string jsQuote(const std::string& s) {
    static const char* kHex = "0123456789abcdef";
    std::string out;
    out.reserve(s.size() + 2);
    out.push_back('"');
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                out += "\\u00";
                out.push_back(kHex[c >> 4]);
                out.push_back(kHex[c & 0xf]);
            } else {
                out.push_back(static_cast<char>(c));   // everything else, including non-ASCII and '/', is written as is
            }
        }
    }
    out.push_back('"');
    return out;
}

std::string jsNumber(double value) {
    if (value == 0) return "0";   // also -0, which JavaScript writes as "0"
    if (!std::isfinite(value)) return "null";   // JSON.stringify writes null for NaN and Infinity
    const double magnitude = std::fabs(value);
    char buffer[64];
    if (magnitude >= 1e-6 && magnitude < 1e21) {
        auto r = std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::fixed);
        return std::string(buffer, r.ptr);
    }
    // exponent form, JavaScript style: 1e+21, 1.5e-7
    auto r = std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::scientific);
    std::string s(buffer, r.ptr);
    const size_t e = s.find('e');
    if (e == std::string::npos) return s;
    std::string mantissa = s.substr(0, e);
    std::string exponent = s.substr(e + 1);
    char sign = '+';
    if (!exponent.empty() && (exponent[0] == '+' || exponent[0] == '-')) {
        sign = exponent[0];
        exponent.erase(0, 1);
    }
    while (exponent.size() > 1 && exponent[0] == '0') exponent.erase(0, 1);
    return mantissa + "e" + sign + exponent;
}

std::string canonicalJson(const nlohmann::json& value) {
    std::string out;
    appendCanonical(value, out);
    return out;
}

} // namespace grimoire
