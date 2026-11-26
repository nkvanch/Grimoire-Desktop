#include "core/homebrew/Pictures.h"

namespace grimoire {

std::size_t pictureBytes(const OrderedJson& json) {
    std::size_t total = 0;
    if (json.is_object()) {
        for (auto it = json.begin(); it != json.end(); ++it) {
            const bool picture = it.key() == "imageUri" || it.key() == "imageDetailUri" || it.key() == "portraitUri";
            if (picture && it->is_string()) total += it->get_ref<const std::string&>().size();
            else total += pictureBytes(*it);
        }
    } else if (json.is_array()) {
        for (const auto& v : json) total += pictureBytes(v);
    }
    return total;
}

std::size_t pictureBytesInText(const std::string& text) {
    std::size_t total = 0;
    for (const char* key : {"\"imageUri\"", "\"imageDetailUri\"", "\"portraitUri\""}) {
        const std::string needle = key;
        for (std::size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + needle.size())) {
            std::size_t i = at + needle.size();
            auto skipSpace = [&] {
                while (i < text.size() && (text[i] == ' ' || text[i] == '\n' || text[i] == '\r' || text[i] == '\t')) ++i;
            };
            skipSpace();
            if (i >= text.size() || text[i] != ':') continue;
            ++i;
            skipSpace();
            if (i >= text.size() || text[i] != '"') continue;   // not a string: no picture
            ++i;
            std::size_t length = 0;
            while (i < text.size() && text[i] != '"') {
                if (text[i] == '\\') ++i;   // an escaped character counts as one
                ++i;
                ++length;
            }
            total += length;
        }
    }
    return total;
}

std::string pictureWarning(std::size_t bytes) {
    if (bytes <= kPictureWarnBytes) return {};
    return "This carries " + std::to_string((bytes + 512 * 1024) / (1024 * 1024)) +
           " MB of pictures. It may be slow to share and to open, "
           "on the phone most of all.";
}

} // namespace grimoire
