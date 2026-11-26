#include "core/app/AppSchemas.h"
#include "core/io/JsonMembers.h"

#include "core/app/AppRulesets.h"
#include "core/ruleset/dnd5e/Dnd5eSchemas.h"
#include "core/ruleset/dnd5e/Dnd5eSchemasV2.h"

namespace grimoire {

const SchemaBundleBuiltins& appSchemaBuiltins() {
    static const SchemaBundleBuiltins builtins = [] {
        SchemaBundleBuiltins b;
        b.reservedNamespaces = {"dnd5e."};
        b.reservedIds = {"item", "spell", "feat", "race", "subrace", "class", "subclass", "background", "feature", "monster", "condition", kRulesetRecordType};
        b.addSchemas = [](SchemaRegistry& schemas) -> Result<void> {
            if (auto r = addDnd5eV1Schemas(schemas); !r) return r;
            return addDnd5eV2Schemas(schemas);
        };
        b.addMechanics = [](MechanicRegistry& mechanics) { return addDnd5eRequirementPredicates(mechanics); };
        return b;
    }();
    return builtins;
}

std::shared_ptr<const SchemaBundle> buildAppSchemaBundle(const std::vector<OrderedJson>& userSchemas) {
    return SchemaBundle::build(userSchemas, appSchemaBuiltins());
}

AppGenericChecks appGenericChecks(const std::string& packText, const std::vector<OrderedJson>& installedSchemas) {
    AppGenericChecks out = appGenericChecks(packText, installedSchemas, &buildAppSchemaBundle);
    // a record that declares a ruleset is checked as a declaration, and cannot take the id of one this build ships
    const GenericCheck schemaChecks = out.check;
    out.check = [schemaChecks](const std::string& type, const OrderedJson& record) {
        if (type != kRulesetRecordType) return schemaChecks(type, record);
        std::vector<std::string> lines;
        auto parsed = RulesetDeclaration::fromJson(record);
        if (!parsed) {
            lines.push_back("ruleset \"" + (record.is_object() ? textMember(record, "id") : std::string()) + "\": " + parsed.error().message +
                            (parsed.error().path.empty() ? std::string() : " (" + parsed.error().path + ")") + ".");
        } else if (buildAppRulesetCatalog({}).find(parsed->id)) {
            lines.push_back("ruleset \"" + parsed->id + "\": this build already has a ruleset with that id, which a declaration cannot replace.");
        }
        return lines;
    };
    const GenericDescribes categories = out.described;
    out.described = [categories](const std::string& type) { return type == kRulesetRecordType || categories(type); };
    return out;
}

} // namespace grimoire
