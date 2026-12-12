#include "core/homebrew/GenericPackage.h"

#include "core/schema/ChoiceOutputs.h"
#include "core/io/JsonParse.h"

namespace grimoire {

GenericCheck genericCheckFor(const SchemaRegistry& schemas, const MechanicRegistry* mechanics) {
    return [&schemas, mechanics](const std::string& type, const OrderedJson& record) {
        std::vector<std::string> lines;
        const std::string id = record.is_object() ? textMember(record, "id") : std::string();
        const std::string who = "generic \"" + type + "\" \"" + id + "\": ";
        if (!schemas.find(type)) {
            lines.push_back(who + "no schema describes this content type, so it cannot be checked.");
            return lines;
        }
        Definition definition;
        definition.id = id;
        definition.schemaId = type;
        definition.name = record.is_object() ? textMember(record, "name") : std::string();
        definition.properties = record;
        auto add = [&](const ValidationReport& report) {
            for (const auto& issue : report) {
                if (issue.severity != Severity::Error) continue;
                lines.push_back(who + (issue.path.empty() ? std::string() : issue.path + ": ") + issue.message);
            }
        };
        add(schemas.validateDefinition(definition, nullptr, choiceLookupFor(record)));
        if (mechanics) add(checkMechanics(definition, schemas, *mechanics).issues);
        return lines;
    };
}

std::vector<OrderedJson> schemasInPackage(const std::string& packText) {
    std::vector<OrderedJson> out;
    try {
        const OrderedJson pack = parseJson(packText);
        if (!pack.is_object() || !pack.contains("genericDefinitions") || !pack["genericDefinitions"].is_array()) return out;
        for (const auto& entry : pack["genericDefinitions"]) {
            if (entry.is_object() && textMember(entry, "type") == kSchemaRecordType && entry.contains("record") && entry["record"].is_object()) {
                out.push_back(entry["record"]);
            }
        }
    } catch (const std::exception&) {
        // not a readable package: the preview reports that itself
    }
    return out;
}

AppGenericChecks appGenericChecks(const std::string& packText, const std::vector<OrderedJson>& installedSchemas, const SchemaBundleFactory& buildBundle) {
    std::vector<OrderedJson> all = installedSchemas;
    for (auto& incoming : schemasInPackage(packText)) all.push_back(std::move(incoming));   // the package's own wins
    AppGenericChecks out;
    out.bundle = buildBundle(all);
    std::shared_ptr<const SchemaBundle> bundle = out.bundle;

    out.check = [bundle](const std::string& type, const OrderedJson& record) {
        std::vector<std::string> lines;
        const std::string id = record.is_object() ? textMember(record, "id") : std::string();
        if (type == kSchemaRecordType) {
            if (const RejectedSchema* rejected = bundle->rejectionOf(id)) {
                lines.push_back("category \"" + id + "\" cannot be used: " + rejected->reason + ".");
            }
            return lines;
        }
        if (const RejectedSchema* rejected = bundle->rejectionOf(type)) {
            lines.push_back("generic \"" + type + "\" \"" + id + "\": its category cannot be used: " + rejected->reason + ".");
            return lines;
        }
        if (!bundle->schemas().find(type)) return lines;   // nothing describes it: carried as it is, and the preview says so
        return genericCheckFor(bundle->schemas(), &bundle->mechanics())(type, record);
    };
    out.described = [bundle](const std::string& type) { return type == kSchemaRecordType || bundle->schemas().find(type) != nullptr; };
    return out;
}

} // namespace grimoire
