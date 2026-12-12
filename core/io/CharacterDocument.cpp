#include "core/io/CharacterDocument.h"
#include "core/io/JsonParse.h"

namespace grimoire {

CharacterDocument::ParseResult CharacterDocument::parse(const std::string& text) {
    ParseResult result;
    OrderedJson parsed;
    try {
        parsed = parseJson(text);
    } catch (const std::exception& e) {
        result.error = std::string("This is not valid JSON: ") + e.what();
        return result;
    }
    if (!parsed.is_object()) {
        result.error = "This is not a Grimoire character file.";
        return result;
    }
    const auto format = parsed.find("format");
    if (format == parsed.end() || !format->is_string() || format->get<std::string>() != "grimoire-character") {
        result.error = "This is not a Grimoire character file.";
        return result;
    }
    const auto version = parsed.find("version");
    if (version == parsed.end() || !version->is_number_integer()) {
        result.error = "This character file has no format version.";
        return result;
    }
    if (version->get<int>() != kSupportedVersion) {
        // A newer file must say so plainly rather than be half-read and written back damaged.
        result.error = "This character file is format version " + std::to_string(version->get<int>()) + "; this app reads version " +
                       std::to_string(kSupportedVersion) + ".";
        return result;
    }
    const auto entity = parsed.find("entity");
    if (entity == parsed.end() || !entity->is_object() || !entity->contains("id") || !(*entity)["id"].is_string()) {
        result.error = "This character file has no character in it.";
        return result;
    }
    CharacterDocument document;
    document.doc_ = std::move(parsed);
    result.document = std::move(document);
    return result;
}

std::string CharacterDocument::id() const { return entity().at("id").get<std::string>(); }

std::string CharacterDocument::name() const {
    const auto& e = entity();
    if (e.contains("identity") && e["identity"].is_object() && e["identity"].contains("name") && e["identity"]["name"].is_string()) {
        return e["identity"]["name"].get<std::string>();
    }
    return {};
}

int CharacterDocument::level() const {
    const auto& e = entity();
    if (e.contains("identity") && e["identity"].is_object() && e["identity"].contains("level") && e["identity"]["level"].is_number()) {
        return e["identity"]["level"].get<int>();
    }
    return 0;
}

std::string CharacterDocument::serialize(int indent) const { return doc_.dump(indent); }

} // namespace grimoire
