#include "core/schema/RulesetDeclaration.h"

#include <algorithm>
#include <set>

namespace grimoire {

namespace {

std::string stringIn(const OrderedJson& o, const char* key) {
    if (!o.is_object()) return std::string();
    const auto it = o.find(key);
    return (it != o.end() && it->is_string()) ? it->get<std::string>() : std::string();
}

Result<std::map<std::string, std::string>> stringMap(const OrderedJson& o, const char* key, const std::string& path) {
    std::map<std::string, std::string> out;
    if (!o.contains(key)) return out;
    if (!o[key].is_object()) return fail(ErrorCode::InvalidSchema, std::string(key) + " must be an object of words", path + "/" + key);
    for (const auto& [name, value] : o[key].items()) {
        if (!value.is_string()) return fail(ErrorCode::InvalidSchema, "\"" + name + "\" must be a word", path + "/" + key + "/" + name);
        out[name] = value.get<std::string>();
    }
    return out;
}

} // namespace

std::string RulesetDeclaration::term(const std::string& key, const std::string& fallback) const {
    const auto it = terminology.find(key);
    return it == terminology.end() ? fallback : it->second;
}

Result<RulesetDeclaration> RulesetDeclaration::fromJson(const OrderedJson& json) {
    if (!json.is_object()) return fail(ErrorCode::InvalidSchema, "a ruleset declaration must be an object");
    RulesetDeclaration out;
    out.id = stringIn(json, "id");
    if (out.id.empty()) return fail(ErrorCode::InvalidSchema, "a ruleset needs an id", "/id");
    out.label = stringIn(json, "label");
    if (out.label.empty()) return fail(ErrorCode::InvalidSchema, "ruleset \"" + out.id + "\" needs a label", "/label");
    out.gameId = stringIn(json, "gameId");
    if (out.gameId.empty()) return fail(ErrorCode::InvalidSchema, "ruleset \"" + out.id + "\" needs the game it belongs to", "/gameId");
    out.gameLabel = stringIn(json, "gameLabel");
    if (out.gameLabel.empty()) out.gameLabel = out.gameId;
    out.description = stringIn(json, "description");
    out.revision = stringIn(json, "revision").empty() ? std::string("1") : stringIn(json, "revision");
    out.accent = stringIn(json, "accent");
    out.playable = !json.contains("playable") || !json["playable"].is_boolean() || json["playable"].get<bool>();

    auto words = stringMap(json, "terminology", "");
    if (!words) return tl::unexpected<Error>(words.error());
    out.terminology = *words;

    if (json.contains("abilities")) {
        if (!json["abilities"].is_array()) return fail(ErrorCode::InvalidSchema, "abilities must be a list", "/abilities");
        std::set<std::string> seen;
        for (const auto& a : json["abilities"]) {
            if (!a.is_string() || a.get<std::string>().empty()) return fail(ErrorCode::InvalidSchema, "an ability is named by a word", "/abilities");
            if (!seen.insert(a.get<std::string>()).second)
                return fail(ErrorCode::InvalidSchema, "the ability \"" + a.get<std::string>() + "\" is listed twice", "/abilities");
            out.abilities.push_back(a.get<std::string>());
        }
    }
    if (json.contains("standardArray")) {
        if (!json["standardArray"].is_array()) return fail(ErrorCode::InvalidSchema, "standardArray must be a list", "/standardArray");
        for (const auto& v : json["standardArray"]) {
            if (!v.is_number_integer()) return fail(ErrorCode::InvalidSchema, "a score of the standard array is a whole number", "/standardArray");
            out.standardArray.push_back(v.get<int>());
        }
    }
    if (json.contains("maxLevel")) {
        if (!json["maxLevel"].is_number_integer() || json["maxLevel"].get<int>() < 1)
            return fail(ErrorCode::InvalidSchema, "maxLevel is a whole number from 1", "/maxLevel");
        out.maxLevel = json["maxLevel"].get<int>();
    }
    if (json.contains("facts")) {
        if (!json["facts"].is_object()) return fail(ErrorCode::InvalidSchema, "facts must be an object", "/facts");
        out.facts = json["facts"];
    }
    if (json.contains("dmSide")) {
        auto side = DmSide::fromJson(json["dmSide"]);
        if (!side) return tl::unexpected(side.error());
        out.dmSide = std::move(*side);
    }

    if (json.contains("creationStages")) {
        if (!json["creationStages"].is_array()) return fail(ErrorCode::InvalidSchema, "creationStages must be a list", "/creationStages");
        std::set<std::string> seen;
        size_t index = 0;
        for (const auto& s : json["creationStages"]) {
            const std::string at = "/creationStages/" + std::to_string(index++);
            if (!s.is_object()) return fail(ErrorCode::InvalidSchema, "a creation stage must be an object", at);
            CreationStage stage;
            stage.id = stringIn(s, "id");
            if (stage.id.empty()) return fail(ErrorCode::InvalidSchema, "a creation stage needs an id", at + "/id");
            if (!seen.insert(stage.id).second) return fail(ErrorCode::InvalidSchema, "the stage \"" + stage.id + "\" is listed twice", at + "/id");
            stage.label = stringIn(s, "label");
            if (stage.label.empty()) return fail(ErrorCode::InvalidSchema, "the stage \"" + stage.id + "\" needs a label", at + "/label");
            stage.group = stringIn(s, "group");
            stage.accent = stringIn(s, "accent");
            stage.title = stringIn(s, "title");
            stage.intro = stringIn(s, "intro");
            stage.when = stringIn(s, "when");
            auto variants = stringMap(s, "introWhen", at);
            if (!variants) return tl::unexpected<Error>(variants.error());
            stage.introWhen = *variants;
            out.creationStages.push_back(std::move(stage));
        }
    }
    return out;
}

OrderedJson RulesetDeclaration::toJson() const {
    OrderedJson out = OrderedJson::object();
    out["id"] = id;
    out["label"] = label;
    out["gameId"] = gameId;
    out["gameLabel"] = gameLabel;
    out["description"] = description;
    out["revision"] = revision;
    out["accent"] = accent;
    out["playable"] = playable;
    OrderedJson words = OrderedJson::object();
    for (const auto& [key, value] : terminology) words[key] = value;
    out["terminology"] = words;
    if (!abilities.empty()) out["abilities"] = abilities;
    if (!standardArray.empty()) out["standardArray"] = standardArray;
    if (maxLevel > 0) out["maxLevel"] = maxLevel;
    if (!facts.empty()) out["facts"] = facts;
    if (dmSide) out["dmSide"] = dmSide->toJson();
    OrderedJson stages = OrderedJson::array();
    for (const auto& s : creationStages) {
        OrderedJson stage = OrderedJson::object();
        stage["id"] = s.id;
        stage["label"] = s.label;
        if (!s.group.empty()) stage["group"] = s.group;
        if (!s.accent.empty()) stage["accent"] = s.accent;
        if (!s.title.empty()) stage["title"] = s.title;
        if (!s.intro.empty()) stage["intro"] = s.intro;
        if (!s.when.empty()) stage["when"] = s.when;
        if (!s.introWhen.empty()) {
            OrderedJson variants = OrderedJson::object();
            for (const auto& [rule, line] : s.introWhen) variants[rule] = line;
            stage["introWhen"] = variants;
        }
        stages.push_back(stage);
    }
    out["creationStages"] = stages;
    return out;
}

Result<void> RulesetCatalog::add(RulesetDeclaration declaration) {
    if (find(declaration.id)) return fail(ErrorCode::StateConflict, "the ruleset \"" + declaration.id + "\" is already declared", "/id");
    declarations_.push_back(std::move(declaration));
    return {};
}

const RulesetDeclaration* RulesetCatalog::find(const std::string& id) const {
    for (const auto& d : declarations_) {
        if (d.id == id) return &d;
    }
    return nullptr;
}

std::vector<std::pair<std::string, std::string>> RulesetCatalog::games() const {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& d : declarations_) {
        const bool known = std::any_of(out.begin(), out.end(), [&](const auto& g) { return g.first == d.gameId; });
        if (!known) out.emplace_back(d.gameId, d.gameLabel);
    }
    return out;
}

} // namespace grimoire
