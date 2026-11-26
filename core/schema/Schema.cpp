#include "core/schema/Schema.h"

namespace grimoire {

Result<SchemaDefinition> SchemaDefinition::fromJson(const OrderedJson& json) {
    if (!json.is_object()) return fail(ErrorCode::InvalidSchema, "a schema must be an object");
    SchemaDefinition schema;
    if (!json.contains("id") || !json["id"].is_string() || json["id"].get<std::string>().empty()) {
        return fail(ErrorCode::InvalidSchema, "a schema needs a text id", "id");
    }
    schema.id = json["id"].get<std::string>();
    // a member of the wrong kind is said, not read as its default (and never thrown: this is a file someone else wrote)
    if (json.contains("rulesetId") && !json["rulesetId"].is_string()) return fail(ErrorCode::InvalidSchema, "rulesetId must be text", "rulesetId");
    if (json.contains("version") && !json["version"].is_number_integer()) return fail(ErrorCode::InvalidSchema, "version must be a whole number", "version");
    if (json.contains("preserveUnknown") && !json["preserveUnknown"].is_boolean()) {
        return fail(ErrorCode::InvalidSchema, "preserveUnknown must be true or false", "preserveUnknown");
    }
    schema.rulesetId = textMember(json, "rulesetId");
    if (json.contains("label")) {
        if (!json["label"].is_string()) return fail(ErrorCode::InvalidSchema, "label must be text", "label");
        schema.label = json["label"].get<std::string>();
    }
    if (json.contains("part")) {
        if (!json["part"].is_boolean()) return fail(ErrorCode::InvalidSchema, "part must be true or false", "part");
        schema.part = json["part"].get<bool>();
    }
    schema.version = intMember(json, "version", 1);
    if (json.contains("requireAnyOf")) {
        const OrderedJson& groups = json["requireAnyOf"];
        if (!groups.is_array()) return fail(ErrorCode::InvalidSchema, "requireAnyOf must be a list of groups", "requireAnyOf");
        size_t g = 0;
        for (const auto& group : groups) {
            const std::string where = "requireAnyOf[" + std::to_string(g++) + "]";
            if (!group.is_array() || group.empty()) return fail(ErrorCode::InvalidSchema, "a group must be a non-empty list of member names", where);
            std::vector<std::string> names;
            for (const auto& name : group) {
                if (!name.is_string()) return fail(ErrorCode::InvalidSchema, "a member name must be text", where);
                names.push_back(name.get<std::string>());
            }
            schema.requireAnyOf.push_back(std::move(names));
        }
    }
    schema.preserveUnknown = flagMember(json, "preserveUnknown", true);
    if (!json.contains("fields") || !json["fields"].is_array()) return fail(ErrorCode::InvalidSchema, "a schema needs a fields list", "fields");
    size_t i = 0;
    for (const auto& f : json["fields"]) {
        const std::string where = "fields[" + std::to_string(i++) + "]";
        if (!f.is_object()) return fail(ErrorCode::InvalidSchema, "a field must be an object", where);
        SchemaField field;
        if (!f.contains("id") || !f["id"].is_string()) return fail(ErrorCode::InvalidSchema, "a field needs a text id", where + ".id");
        if (!f.contains("kind") || !f["kind"].is_string()) return fail(ErrorCode::InvalidSchema, "a field needs a text kind", where + ".kind");
        field.id = f["id"].get<std::string>();
        field.kind = f["kind"].get<std::string>();
        if (f.contains("label") && !f["label"].is_string()) return fail(ErrorCode::InvalidSchema, "label must be text", where + ".label");
        field.label = textMember(f, "label");
        if (f.contains("constraints")) {
            if (!f["constraints"].is_object()) return fail(ErrorCode::InvalidSchema, "constraints must be an object", where + ".constraints");
            field.constraints = f["constraints"];
        }
        schema.fields.push_back(std::move(field));
    }
    return schema;
}

OrderedJson SchemaDefinition::toJson() const {
    OrderedJson out = OrderedJson::object();
    out["id"] = id;
    out["rulesetId"] = rulesetId;
    if (!label.empty()) out["label"] = label;
    if (part) out["part"] = true;
    out["version"] = version;
    out["preserveUnknown"] = preserveUnknown;
    if (!requireAnyOf.empty()) {
        OrderedJson groups = OrderedJson::array();
        for (const auto& group : requireAnyOf) groups.push_back(group);
        out["requireAnyOf"] = groups;
    }
    OrderedJson list = OrderedJson::array();
    for (const auto& f : fields) {
        OrderedJson one = OrderedJson::object();
        one["id"] = f.id;
        one["label"] = f.label;
        one["kind"] = f.kind;
        one["constraints"] = f.constraints;
        list.push_back(one);
    }
    out["fields"] = list;
    return out;
}

const SchemaField* SchemaDefinition::field(const std::string& fieldId) const {
    for (const auto& f : fields)
        if (f.id == fieldId) return &f;
    return nullptr;
}

} // namespace grimoire
