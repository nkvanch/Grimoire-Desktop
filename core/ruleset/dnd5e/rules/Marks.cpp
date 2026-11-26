#include "core/ruleset/dnd5e/rules/Marks.h"
#include "core/io/JsonMembers.h"

namespace grimoire {

namespace {

bool hasNumber(const OrderedJson& o, const char* key) {
    if (!o.is_object()) return false;
    const auto it = o.find(key);
    return it != o.end() && it->is_number();
}

int turnOf(const OrderedJson& entity) {
    const auto it = entity.find("turnCounter");
    return it != entity.end() && it->is_number() ? static_cast<int>(it->get<double>()) : 0;
}

bool due(const OrderedJson& entity, const OrderedJson& mark) {
    return hasNumber(mark, "dueTurn") && turnOf(entity) >= static_cast<int>(mark["dueTurn"].get<double>());
}

bool recording(const OrderedJson& entity, const OrderedJson& mark) {
    if (!flagMember(mark, "records", false)) return false;
    return !(hasNumber(mark, "recordsUntilTurn") && turnOf(entity) >= static_cast<int>(mark["recordsUntilTurn"].get<double>()));
}

std::string trimmed(const std::string& text) {
    const char* space = " \t\r\n";
    const auto first = text.find_first_not_of(space);
    if (first == std::string::npos) return {};
    return text.substr(first, text.find_last_not_of(space) - first + 1);
}

OrderedJson* find(OrderedJson& entity, const std::string& id) {
    const auto it = entity.find("trackedEffects");
    if (it == entity.end() || !it->is_array()) return nullptr;
    for (auto& mark : *it) {
        if (textMember(mark, "id") == id) return &mark;
    }
    return nullptr;
}

} // namespace

OrderedJson marksOf(const OrderedJson& entity) {
    OrderedJson out = OrderedJson::array();
    const auto it = entity.find("trackedEffects");
    if (it == entity.end() || !it->is_array()) return out;
    for (const auto& mark : *it) {
        if (!mark.is_object()) continue;
        OrderedJson row = OrderedJson::object();
        row["id"] = textMember(mark, "id");
        row["name"] = textMember(mark, "name");
        row["targetName"] = textMember(mark, "targetName");
        const bool isDue = due(entity, mark);
        row["status"] = isDue ? "due" : "active";
        const std::string endsOn = textMember(mark, "endsOn");
        if (endsOn == "long_rest") {
            row["endsText"] = "until a long rest";
        } else if (endsOn == "short_rest") {
            row["endsText"] = "until a short rest";
        } else if (hasNumber(mark, "dueTurn")) {
            const int left = static_cast<int>(mark["dueTurn"].get<double>()) - turnOf(entity);
            row["endsText"] = isDue ? "its time has come" : left >= 2 ? "until the end of your next turn" : "until the end of your turn";
        } else {
            row["endsText"] = "until you end it";
        }
        row["recording"] = recording(entity, mark);
        if (flagMember(mark, "records", false))
            row["recordedDamage"] = hasNumber(mark, "recordedDamage") ? static_cast<int>(mark["recordedDamage"].get<double>()) : 0;
        if (!textMember(mark, "note").empty()) row["note"] = textMember(mark, "note");
        out.push_back(row);
    }
    return out;
}

bool endMark(CharacterDocument& character, const std::string& id) {
    OrderedJson& entity = character.entity();
    const auto it = entity.find("trackedEffects");
    if (it == entity.end() || !it->is_array()) return false;
    OrderedJson kept = OrderedJson::array();
    bool removed = false;
    for (const auto& mark : *it) {
        if (textMember(mark, "id") == id) {   // every entry with this id, as the phone does: a hand-edited character may hold twins
            removed = true;
            continue;
        }
        kept.push_back(mark);
    }
    if (removed) entity["trackedEffects"] = kept;
    return removed;
}

bool setMarkTarget(CharacterDocument& character, const std::string& id, const std::string& targetName) {
    OrderedJson* mark = find(character.entity(), id);
    if (!mark) return false;
    const std::string name = trimmed(targetName);
    if (textMember(*mark, "targetName") == name) return false;   // nothing to change, so no step
    (*mark)["targetName"] = name;
    return true;
}

bool addMarkDamage(CharacterDocument& character, const std::string& id, int amount) {
    OrderedJson& entity = character.entity();
    OrderedJson* mark = find(entity, id);
    if (!mark || amount <= 0 || !recording(entity, *mark)) return false;
    const int before = hasNumber(*mark, "recordedDamage") ? static_cast<int>((*mark)["recordedDamage"].get<double>()) : 0;
    (*mark)["recordedDamage"] = before + amount;
    return true;
}

void endMarksAtRest(OrderedJson& entity, bool longRest) {
    const auto it = entity.find("trackedEffects");
    if (it == entity.end() || !it->is_array()) return;
    OrderedJson kept = OrderedJson::array();
    for (const auto& mark : *it) {
        const std::string endsOn = textMember(mark, "endsOn");
        const bool ends = endsOn == "short_rest" || (longRest && (endsOn == "long_rest" || (endsOn.empty() && hasNumber(mark, "dueTurn"))));
        if (!ends) kept.push_back(mark);
    }
    if (kept.size() != it->size()) entity["trackedEffects"] = kept;
}

} // namespace grimoire
