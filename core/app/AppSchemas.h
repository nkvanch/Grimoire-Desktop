#pragma once

#include "core/schema/SchemaBundle.h"

#include "core/homebrew/GenericPackage.h"

#include <memory>
#include <string>
#include <vector>

namespace grimoire {

// The application's composition root for schemas: what ships with it (the D&D 5e v1 and v2 schemas, their requirement predicates,
// and the ids and namespaces they take), handed to the kernel's SchemaBundle (SchemaBundle.h), which itself knows no ruleset.
const SchemaBundleBuiltins& appSchemaBuiltins();

// The bundle the application checks content with: the shipped schemas, then the person's own.
std::shared_ptr<const SchemaBundle> buildAppSchemaBundle(const std::vector<OrderedJson>& userSchemas);

// What an import applies to generic content in the real application (see GenericPackage.h), over buildAppSchemaBundle.
AppGenericChecks appGenericChecks(const std::string& packText, const std::vector<OrderedJson>& installedSchemas);

} // namespace grimoire
