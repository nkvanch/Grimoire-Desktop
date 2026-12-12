#include "core/ruleset/dnd5e/rules/Exploration.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/io/JsonParse.h"

namespace grimoire {

namespace {

const char* kSensesId = "manual_senses";
const char* kMovementId = "manual_movement";

const OrderedJson* featureById(const OrderedJson& entity, const std::string& id) {
    if (!entity.contains("features") || !entity["features"].is_array()) return nullptr;
    for (const auto& f : entity["features"])
        if (textMember(f, "id") == id) return &f;
    return nullptr;
}

// the feature replaced (or removed, for no effects) at the end of the list, as the phone's writeManualSenses does
void putManualFeature(OrderedJson& entity, const std::string& id, const std::string& name, const std::string& description, const OrderedJson& effects) {
    OrderedJson features = OrderedJson::array();
    if (entity.contains("features") && entity["features"].is_array()) {
        for (const auto& f : entity["features"])
            if (textMember(f, "id") != id) features.push_back(f);
    }
    if (!effects.empty()) {
        OrderedJson f = OrderedJson::object();
        f["id"] = id;
        f["name"] = name;
        f["description"] = description;
        f["source"] = {{"kind", "campaign"}, {"refId", id}};
        f["level"] = nullptr;
        f["effects"] = effects;
        f["actions"] = OrderedJson::array();
        f["choices"] = OrderedJson::array();
        f["passive"] = true;
        f["isActive"] = true;
        features.push_back(f);
    }
    entity["features"] = features;
}

std::vector<std::string> stringsOf(const OrderedJson& j, const char* key) {
    std::vector<std::string> out;
    if (j.contains(key) && j[key].is_array())
        for (const auto& s : j[key])
            if (s.is_string()) out.push_back(s.get<std::string>());
    return out;
}

} // namespace

std::vector<ManualSense> manualSensesOf(const OrderedJson& entity) {
    std::vector<ManualSense> out;
    const OrderedJson* f = featureById(entity, kSensesId);
    if (!f || !f->contains("effects") || !(*f)["effects"].is_array()) return out;
    for (const auto& e : (*f)["effects"]) {
        if (textMember(e, "type") != "grant_sense" || !e.contains("senseType") || !e["senseType"].is_string()) continue;
        const OrderedJson range = e.value("senseRange", OrderedJson(0));
        out.push_back({e["senseType"].get<std::string>(), range.is_number() ? range.get<int>() : 0, textMember(e, "senseNote")});
    }
    return out;
}

std::vector<ManualMove> manualMovementOf(const OrderedJson& entity) {
    std::vector<ManualMove> out;
    const OrderedJson* f = featureById(entity, kMovementId);
    if (!f || !f->contains("effects") || !(*f)["effects"].is_array()) return out;
    for (const auto& e : (*f)["effects"]) {
        if (textMember(e, "type") != "grant_movement" || !e.contains("movementType") || !e["movementType"].is_string()) continue;
        const OrderedJson range = e.value("movementRange", OrderedJson(0));
        out.push_back({e["movementType"].get<std::string>(), range.is_number() ? range.get<int>() : 0});
    }
    return out;
}

void setManualSenses(CharacterDocument& character, const std::vector<ManualSense>& senses, const ItemCatalog* items) {
    OrderedJson effects = OrderedJson::array();
    for (const auto& s : senses) {
        OrderedJson e = {{"type", "grant_sense"}, {"target", "senses"},  {"operation", "add"},   {"value", nullptr},
                         {"condition", nullptr},  {"senseType", s.type}, {"senseRange", s.range}};
        if (!s.note.empty()) e["senseNote"] = s.note;
        effects.push_back(e);
    }
    putManualFeature(character.entity(), kSensesId, "Senses", "Player-set senses.", effects);
    reconcileEntity(character, items);
}

void setManualMovement(CharacterDocument& character, const std::vector<ManualMove>& moves, const ItemCatalog* items) {
    OrderedJson effects = OrderedJson::array();
    for (const auto& m : moves) {
        effects.push_back({{"type", "grant_movement"},
                           {"target", "movement"},
                           {"operation", "add"},
                           {"value", nullptr},
                           {"condition", nullptr},
                           {"movementType", m.type},
                           {"movementRange", m.range}});
    }
    putManualFeature(character.entity(), kMovementId, "Movement", "Player-set movement speeds.", effects);
    reconcileEntity(character, items);
}

bool toggleExplorationTag(CharacterDocument& character, const std::string& featureId) {
    OrderedJson& entity = character.entity();
    if (!entity.contains("features") || !entity["features"].is_array()) return false;
    for (auto& f : entity["features"]) {
        if (textMember(f, "id") != featureId) continue;
        f["explorationTag"] = !truthyMember(f, "explorationTag");
        return true;
    }
    return false;
}

ExplorationNotes explorationNotesOf(const OrderedJson& entity) {
    ExplorationNotes out;
    if (!entity.contains("explorationNotes") || !entity["explorationNotes"].is_string()) return out;
    const std::string text = entity["explorationNotes"].get<std::string>();
    if (text.empty()) return out;
    const OrderedJson parsed = tryParseJson(text);
    if (!parsed.is_object()) {
        out.scratch = text;
        return out;
    }
    out.scratch = parsed.contains("scratch") && parsed["scratch"].is_string() ? parsed["scratch"].get<std::string>() : std::string();
    out.objectives = stringsOf(parsed, "objectives");
    out.npcs = stringsOf(parsed, "npcs");
    out.clues = stringsOf(parsed, "clues");
    out.locations = stringsOf(parsed, "locations");
    return out;
}

void setExplorationNotes(CharacterDocument& character, const ExplorationNotes& notes) {
    OrderedJson j = OrderedJson::object();
    j["scratch"] = notes.scratch;
    j["objectives"] = notes.objectives;
    j["npcs"] = notes.npcs;
    j["clues"] = notes.clues;
    j["locations"] = notes.locations;
    character.entity()["explorationNotes"] = j.dump();
}

} // namespace grimoire
