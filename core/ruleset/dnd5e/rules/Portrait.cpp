#include "core/ruleset/dnd5e/rules/Portrait.h"

namespace grimoire {

bool setPortrait(CharacterDocument& character, const std::string& uri) {
    OrderedJson& entity = character.entity();
    if (!entity.contains("identity") || !entity["identity"].is_object()) entity["identity"] = OrderedJson::object();
    OrderedJson& identity = entity["identity"];
    if (uri.empty()) {
        if (!identity.contains("portraitUri")) return false;
        identity.erase("portraitUri");
        return true;
    }
    if (uri.rfind("data:image/", 0) != 0) return false;
    if (identity.contains("portraitUri") && identity["portraitUri"] == uri) return false;
    identity["portraitUri"] = uri;
    return true;
}

} // namespace grimoire
