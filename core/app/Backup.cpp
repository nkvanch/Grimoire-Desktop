#include "core/app/Backup.h"
#include "core/ruleset/dnd5e/homebrew/Preview.h"
#include "core/io/JsonParse.h"

namespace grimoire {

std::string writeBackup(const BackupInput& input, int* charactersLeftOut) {
    PackageMeta meta;
    meta.appVersion = input.appVersion;
    meta.nowMs = input.nowMs;
    const OrderedJson package = parseJson(exportPackage(input.homebrew, meta));   // groups the records the way the phone does

    OrderedJson characters = OrderedJson::array();
    for (const auto& text : input.characterDocuments) {
        const OrderedJson doc = tryParseJson(text);
        if (doc.is_object() && doc.contains("entity")) characters.push_back(doc["entity"]);
    }
    if (charactersLeftOut) *charactersLeftOut = static_cast<int>(input.characterDocuments.size() - characters.size());
    OrderedJson profiles = OrderedJson::array();
    for (const auto& text : input.ruleProfiles) {
        const OrderedJson record = tryParseJson(text);
        if (record.is_object()) profiles.push_back(record);
    }

    OrderedJson desktop = OrderedJson::object();
    desktop["formatVersion"] = 1;
    desktop["campaigns"] = input.campaigns;
    desktop["ruleProfiles"] = profiles;
    desktop["genericDefinitions"] = package.value("genericDefinitions", OrderedJson::array());

    OrderedJson pack = OrderedJson::object();
    pack["formatVersion"] = 1;
    pack["packType"] = "backup";
    pack["createdAt"] = input.nowMs;
    pack["appVersion"] = input.appVersion;
    pack["deviceId"] = nullptr;
    pack["characters"] = characters;
    pack["homebrew"] = package.value("homebrew", OrderedJson::object());
    pack["desktop"] = desktop;
    return pack.dump(2);
}

namespace {
BackupContents readBackupChecked(const std::string& text);
}

BackupContents readBackup(const std::string& text) {
    try {
        return readBackupChecked(text);
    } catch (const std::exception&) {   // a member of the wrong type somewhere the checks below do not look
        BackupContents out;
        out.error = "That doesn't look like a Grimoire backup.";
        return out;
    }
}

namespace {

std::string stringAt(const OrderedJson& j, const char* key) {
    return j.is_object() && j.contains(key) && j[key].is_string() ? j[key].get<std::string>() : std::string();
}

BackupContents readBackupChecked(const std::string& text) {
    BackupContents out;
    const OrderedJson pack = tryParseJson(text);
    if (!pack.is_object() || !pack.contains("formatVersion") || !pack["formatVersion"].is_number()) {
        out.error = "That doesn't look like a Grimoire backup.";
        return out;
    }
    if (stringAt(pack, "packType") == "content-pack") {
        out.error = "This file is a content pack, not a backup. Import it from Homebrew.";
        return out;
    }
    if (pack["formatVersion"].get<int>() > 1) {
        out.error = "This backup was made by a newer version of Grimoire. Update the app to restore it.";
        return out;
    }
    if (stringAt(pack, "packType") != "backup") {
        out.error = "That doesn't look like a Grimoire backup.";
        return out;
    }
    if (!pack.contains("characters") || !pack["characters"].is_array()) {
        out.error = "Missing characters list \xE2\x80\x94 this file may be corrupted.";
        return out;
    }
    if (pack.contains("createdAt") && !pack["createdAt"].is_number()) {
        out.error = "That doesn't look like a Grimoire backup.";
        return out;
    }
    out.createdAtMs = longMember(pack, "createdAt");

    int index = 0;
    for (const auto& entity : pack["characters"]) {
        ++index;
        const std::string named = entity.is_object() && entity.contains("identity") ? stringAt(entity["identity"], "name") : std::string();
        const std::string label = named.empty() ? "character " + std::to_string(index) : named;
        if (!entity.is_object()) {
            out.characterProblems.push_back(label + ": not a character");
            continue;
        }
        const OrderedJson wrapped = {{"format", "grimoire-character"}, {"version", 1}, {"exportedAt", out.createdAtMs}, {"entity", entity}};
        auto parsed = CharacterDocument::parse(wrapped.dump());
        if (parsed.ok()) {
            completeCharacterShape(parsed.document->entity());   // a backup can come from anywhere, as a file can
            out.characters.push_back(std::move(*parsed.document));
        } else out.characterProblems.push_back(label + ": " + parsed.error);
    }

    // the homebrew part, as a package for the import review: the desktop's own records go back where the package reader looks for them
    OrderedJson package = pack;
    package.erase("desktop");
    package["characters"] = OrderedJson::array();
    const OrderedJson desktop = pack.value("desktop", OrderedJson::object());
    if (desktop.is_object()) {
        const OrderedJson generic = desktop.value("genericDefinitions", OrderedJson::array());
        if (generic.is_array() && !generic.empty()) package["genericDefinitions"] = generic;
        if (desktop.contains("campaigns") && desktop["campaigns"].is_object()) out.campaigns = desktop["campaigns"];
        if (desktop.contains("ruleProfiles") && desktop["ruleProfiles"].is_array()) {
            for (const auto& r : desktop["ruleProfiles"])
                if (r.is_object()) out.ruleProfiles.push_back(r);
        }
        for (const auto& f : arrayOrEmpty(desktop, "looseFights")) out.looseFights.push_back(textMember(f, "name", "a fight with no name"));
    }
    out.homebrewPackText = package.dump();
    return out;
}

} // namespace

} // namespace grimoire
