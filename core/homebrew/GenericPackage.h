#pragma once

#include "core/homebrew/PackageImport.h"
#include "core/schema/Mechanics.h"
#include "core/schema/SchemaBundle.h"

namespace grimoire {

// A GenericCheck backed by a schema registry (and, if given, a mechanic registry). A generic record's `type` is the id of the
// schema that describes it; a type no schema describes is refused rather than imported unchecked. The record is checked for
// shape and references and, if mechanics are given, for the operators it uses. A `fixed_or_choice` field that points at a
// choice is resolved against the record's own `choices` list. The registries must outlive the check.
GenericCheck genericCheckFor(const SchemaRegistry& schemas, const MechanicRegistry* mechanics = nullptr);

// The kind of record that defines a category. Stored in the library, carried in a package's genericDefinitions, and read as a
// SchemaDefinition (the record's own JSON). Its id is the type its records have.
inline const char* const kSchemaRecordType = "schema";

// What an import applies to generic content: the schemas installed, plus the ones this very package brings (a package that
// defines a category and fills it must pass as a whole). Records of a described type are checked strictly; a schema that cannot
// be used is refused with the reason; a record of a type nothing describes is carried and preserved without being interpreted,
// with the preview's "not validated" warning. Nothing is evaluated either way.
struct AppGenericChecks {
    GenericCheck check;
    GenericDescribes described;
    std::shared_ptr<const SchemaBundle> bundle;   // what the checks use; keeps it alive as long as the checks are
};
// How the application builds its bundle from the person's schemas. The checks do not know which ruleset's schemas ship with it;
// buildAppSchemaBundle (AppSchemas.h) is the application's.
using SchemaBundleFactory = std::function<std::shared_ptr<const SchemaBundle>(const std::vector<OrderedJson>& userSchemas)>;
AppGenericChecks appGenericChecks(const std::string& packText, const std::vector<OrderedJson>& installedSchemas, const SchemaBundleFactory& buildBundle);

// The category definitions a package file carries (its genericDefinitions entries of type "schema"), as the schema JSON.
std::vector<OrderedJson> schemasInPackage(const std::string& packText);

} // namespace grimoire
