#pragma once

#include "core/io/JsonMembers.h"

#include <stdexcept>
#include <string>
#include <string_view>

namespace grimoire {

// How deep the lists and objects of JSON text may sit inside one another. The deepest text the app writes itself has about 20 levels (a content
// pack, a room). The library reads any depth, but copying a value, or writing it out, uses the stack once per level: ten thousand levels (20 KB
// of text) end the program, and no catch stops that.
inline constexpr int kMaxJsonDepth = 64;

// False when the text opens more than kMaxJsonDepth lists and objects inside one another. Text that is not JSON may be counted wrongly: the
// parser refuses it anyway.
inline bool jsonDepthAllowed(std::string_view text) {
    int depth = 0;
    bool inString = false;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (inString) {
            if (c == '\\') ++i;   // the character after a backslash never ends the string
            else if (c == '"') inString = false;
        } else if (c == '"') {
            inString = true;
        } else if (c == '[' || c == '{') {
            if (++depth > kMaxJsonDepth) return false;
        } else if (c == ']' || c == '}') {
            --depth;
        }
    }
    return true;
}

// The one way JSON text is read (a file, a frame from the network, a row of the database): OrderedJson::parse is not called elsewhere, except on
// text written in the source. Throws what the library throws for text that is not JSON, and std::length_error for text nested too deep.
inline OrderedJson parseJson(std::string_view text) {
    if (!jsonDepthAllowed(text)) throw std::length_error("JSON nested deeper than " + std::to_string(kMaxJsonDepth) + " levels");
    return OrderedJson::parse(text);
}

// The same for a caller that tests is_discarded() instead of catching.
inline OrderedJson tryParseJson(std::string_view text) {
    return jsonDepthAllowed(text) ? OrderedJson::parse(text, nullptr, false) : OrderedJson(OrderedJson::value_t::discarded);
}

}   // namespace grimoire
