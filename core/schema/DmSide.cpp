#include "core/schema/DmSide.h"
#include "core/io/JsonMembers.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>

namespace grimoire {

namespace {

const std::vector<std::string>& prepPartNames() {
    static const std::vector<std::string> names = {"preparedFights", "quests", "sessionLog", "notes", "liveFight"};
    return names;
}
bool isCategoryKey(const std::string& s) { return s.size() > 9 && s.compare(0, 9, "category:") == 0; }
std::string text(const OrderedJson& j) { return j.is_string() ? j.get<std::string>() : std::string(); }
// a member, or null when there is none (the object is not changed)
const OrderedJson& member(const OrderedJson& o, const std::string& key) {
    static const OrderedJson none;
    if (!o.is_object()) return none;
    const auto it = o.find(key);
    return it == o.end() ? none : *it;
}
std::string shown(const OrderedJson& j) { return j.is_string() ? j.get<std::string>() : j.dump(); }   // as the phone's String(v)
std::string maxFieldOf(const std::string& field) {
    if (field.empty()) return "max";
    return "max" + std::string(1, static_cast<char>(std::toupper(static_cast<unsigned char>(field[0])))) + field.substr(1);
}

}   // namespace

DmSide DmSide::d20Template() {
    DmSide side;
    side.hidden["combatant"] = {{"hp", "band", 0.5}, {"ac", "hidden", 0.5}, {"initBonus", "hidden", 0.5}};
    side.standIn = {{"name", "Name", "text", {{"default", ""}}},
                    {"level", "Level", "number", {{"default", 1}}},
                    {"hp", "Hit points", "number", {{"default", 10}}},
                    {"ac", "Armor class", "number", {{"default", 10}}},
                    {"initBonus", "Initiative bonus", "number", {{"default", 0}}}};
    side.prepParts = prepPartNames();
    return side;
}

Result<DmSide> DmSide::fromJson(const OrderedJson& v) {
    const std::string at = "/dmSide";
    if (!v.is_object()) return fail(ErrorCode::InvalidSchema, "the DM side must be an object", at);
    DmSide out;
    if (v.contains("hidden")) {
        if (!v["hidden"].is_object()) return fail(ErrorCode::InvalidSchema, "hidden must be an object of lists", at + "/hidden");
        for (const auto& [kind, list] : v["hidden"].items()) {
            const std::string where = at + "/hidden/" + kind;
            // a category is keyed as in prepParts (agreed with the phone 2026-11-25)
            if (kind != "combatant" && kind != "reward" && kind != "roll" && !isCategoryKey(kind))
                return fail(ErrorCode::InvalidSchema, "the kind \"" + kind + "\" is not combatant, reward, roll or category:<type>", where);
            if (!list.is_array()) return fail(ErrorCode::InvalidSchema, "hidden must be an object of lists", where);
            std::set<std::string> seen;
            std::vector<FieldVisibility> fields;
            for (size_t i = 0; i < list.size(); ++i) {
                const OrderedJson& e = list[i];
                const std::string entry = where + "/" + std::to_string(i);
                if (!e.is_object() || text(member(e, "field")).empty()) return fail(ErrorCode::InvalidSchema, "each entry needs a field", entry);
                FieldVisibility f;
                f.field = text(e["field"]);
                if (!seen.insert(f.field).second) return fail(ErrorCode::InvalidSchema, "the field \"" + f.field + "\" is listed twice", entry);
                const OrderedJson level = e.contains("level") ? e["level"] : OrderedJson();
                f.level = text(level);
                if (f.level != "hidden" && f.level != "shown" && f.level != "band")
                    return fail(ErrorCode::InvalidSchema,
                                "the level \"" + (level.is_null() ? std::string("undefined") : shown(level)) + "\" is not hidden, shown or band",
                                entry + "/level");
                if (f.level == "band" && e.contains("band")) {
                    const OrderedJson& b = e["band"];
                    if (!b.is_number() || b.get<double>() <= 0 || b.get<double>() >= 1)
                        return fail(ErrorCode::InvalidSchema, "a band must be a number above 0 and below 1", entry + "/band");
                    f.band = b.get<double>();
                }
                fields.push_back(f);
            }
            out.hidden[kind] = fields;
        }
    }
    std::set<std::string> numberFields;
    if (v.contains("standIn")) {
        if (!v["standIn"].is_array()) return fail(ErrorCode::InvalidSchema, "the stand-in must be a list of fields", at + "/standIn");
        std::set<std::string> seen;
        for (size_t i = 0; i < v["standIn"].size(); ++i) {
            const OrderedJson& f = v["standIn"][i];
            const std::string where = at + "/standIn/" + std::to_string(i);
            if (!f.is_object() || text(member(f, "id")).empty()) return fail(ErrorCode::InvalidSchema, "a stand-in field needs an id", where);
            SchemaField field;
            field.id = text(f["id"]);
            if (!seen.insert(field.id).second) return fail(ErrorCode::InvalidSchema, "the stand-in field \"" + field.id + "\" is listed twice", where);
            field.label = textMember(f, "label");
            field.kind = textMember(f, "kind");
            if (field.kind != "number" && field.kind != "text") return fail(ErrorCode::InvalidSchema, "a stand-in field is a number or text", where + "/kind");
            if (f.contains("constraints") && f["constraints"].is_object()) {
                field.constraints = f["constraints"];
                if (field.constraints.contains("default")) {
                    const OrderedJson& d = field.constraints["default"];
                    if (field.kind == "number" ? !d.is_number() : !d.is_string())
                        return fail(ErrorCode::InvalidSchema, "the default of \"" + field.id + "\" must be " + (field.kind == "number" ? "a number" : "text"),
                                    where + "/constraints/default");
                }
            }
            if (field.kind == "number") numberFields.insert(field.id);
            out.standIn.push_back(field);
        }
    }
    if (v.contains("prepParts")) {
        if (!v["prepParts"].is_array()) return fail(ErrorCode::InvalidSchema, "the prep parts must be a list", at + "/prepParts");
        for (size_t i = 0; i < v["prepParts"].size(); ++i) {
            const OrderedJson& p = v["prepParts"][i];
            const std::string part = text(p);
            const auto& known = prepPartNames();
            if (!p.is_string() || (std::find(known.begin(), known.end(), part) == known.end() && !isCategoryKey(part)))
                return fail(ErrorCode::InvalidSchema, "the prep part \"" + shown(p) + "\" is not one the app knows", at + "/prepParts/" + std::to_string(i));
            out.prepParts.push_back(part);
        }
    }
    if (v.contains("initiativeDie")) {
        const std::string die = text(v["initiativeDie"]);
        bool ok = die.size() >= 2 && die.size() <= 4 && die[0] == 'd' &&
                  std::all_of(die.begin() + 1, die.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; });
        if (ok) {
            const int sides = std::stoi(die.substr(1));
            ok = sides >= 2 && sides <= 100;
        }
        if (!ok) return fail(ErrorCode::InvalidSchema, "the initiative die must be d2 to d100", at + "/initiativeDie");
        out.initiativeDie = die;
    }
    if (v.contains("initiativeField")) {
        const OrderedJson& f = v["initiativeField"];
        if (!numberFields.empty() && !(f.is_string() && numberFields.count(f.get<std::string>())))
            return fail(ErrorCode::InvalidSchema, "the initiative field \"" + shown(f) + "\" is not a number field of the stand-in", at + "/initiativeField");
        if (f.is_string()) out.initiativeField = f.get<std::string>();
    }
    if (v.contains("payloadFormat")) {
        const OrderedJson& f = v["payloadFormat"];
        if (!f.is_number_integer() || f.get<int>() != kDmSidePayloadFormat)
            return fail(ErrorCode::InvalidSchema, "payload format " + shown(f) + " is not one this app reads", at + "/payloadFormat");
        out.payloadFormat = f.get<int>();
    }
    return out;
}

OrderedJson DmSide::toJson() const {
    OrderedJson out = OrderedJson::object();
    OrderedJson h = OrderedJson::object();
    for (const auto& [kind, fields] : hidden) {
        OrderedJson list = OrderedJson::array();
        for (const auto& f : fields) {
            OrderedJson e = {{"field", f.field}, {"level", f.level}};
            if (f.level == "band") e["band"] = f.band;
            list.push_back(e);
        }
        h[kind] = list;
    }
    out["hidden"] = h;
    OrderedJson s = OrderedJson::array();
    for (const auto& f : standIn) s.push_back({{"id", f.id}, {"label", f.label}, {"kind", f.kind}, {"constraints", f.constraints}});
    out["standIn"] = s;
    out["prepParts"] = prepParts;
    out["initiativeDie"] = initiativeDie;
    out["initiativeField"] = initiativeField;
    out["payloadFormat"] = payloadFormat;
    return out;
}

OrderedJson playersView(const OrderedJson& thing, const std::string& kind, const DmSide& side) {
    OrderedJson out = thing;
    const auto it = side.hidden.find(kind);
    if (it == side.hidden.end() || !out.is_object()) return out;
    for (const auto& v : it->second) {
        if (v.level == "shown") continue;
        if (v.level == "hidden") {
            out.erase(v.field);
            continue;
        }
        const OrderedJson value = member(thing, v.field);
        const OrderedJson max = member(thing, maxFieldOf(v.field));
        out.erase(maxFieldOf(v.field));
        if (value.is_number() && max.is_number() && max.get<double>() > 0) {
            const double now = value.get<double>();
            out[v.field] = now <= 0 ? "down" : now <= std::floor(max.get<double>() * v.band + 1e-9) ? "bloodied" : "healthy";
        } else {
            out.erase(v.field);
        }
    }
    return out;
}

}   // namespace grimoire
