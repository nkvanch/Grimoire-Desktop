#pragma once

#include "core/schema/Mechanics.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace grimoire {

// A user schema that was set aside, and why.
struct RejectedSchema {
    std::string id;
    std::string reason;
};

// What a ruleset ships with: the schemas and mechanics that are part of it (a person's schemas are added on top), and the ids a
// person may not take because the ruleset already uses them. The bundle itself knows no ruleset; the application that builds one
// supplies this (AppSchemas.h for the D&D 5e set).
struct SchemaBundleBuiltins {
    std::vector<std::string> reservedNamespaces;   // id prefixes only the ruleset may use, e.g. "dnd5e."
    std::vector<std::string> reservedIds;          // ids of the ruleset's own content types
    std::function<Result<void>(SchemaRegistry&)> addSchemas;       // called after the kernel's own mechanic schemas
    std::function<Result<void>(MechanicRegistry&)> addMechanics;   // called after the kernel's own mechanics
};

// Everything the application checks generic content with, built once and then frozen: the field kinds, the schemas (the
// ruleset's own and the std.* library, then the person's own), and the mechanics. Immutable once built; changing a schema
// means building a new bundle, so a check never sees a registry change halfway through.
//
// A person's schema is content, not code. It can only use field kinds and mechanics the application already has, and it is
// set aside (never half-applied) if it is malformed, reuses a built-in id or a reserved namespace, points at a schema that
// does not exist, or is excessive. Setting one aside never takes the rest down with it.
class SchemaBundle {
public:
    // Never fails: what cannot be used is listed in rejected(). `userSchemas` are schema JSON documents (SchemaDefinition).
    static std::shared_ptr<const SchemaBundle> build(const std::vector<OrderedJson>& userSchemas, const SchemaBundleBuiltins& builtins);

    const FieldKindRegistry& kinds() const { return kinds_; }
    const SchemaRegistry& schemas() const { return schemas_; }
    const MechanicRegistry& mechanics() const { return mechanics_; }

    const std::vector<RejectedSchema>& rejected() const { return rejected_; }
    // empty when the built-in set itself is sound (anything else is a bug in the application)
    const std::string& problem() const { return problem_; }

    // The person's accepted schemas, in the order given.
    const std::vector<std::string>& userSchemaIds() const { return userIds_; }
    bool isUserSchema(const std::string& id) const;
    const RejectedSchema* rejectionOf(const std::string& id) const;

    // The same checks a package import applies to a generic record: structure and references against its schema, the
    // record's own choices, and the mechanics it uses. Issue paths are inside the record.
    ValidationReport check(const std::string& schemaId, const OrderedJson& record,
                           std::function<bool(const std::string&, const std::string&)> definitionExists = nullptr) const;

    // Whether a schema id may be used by a person: lowercase letters, digits, '_', '-', '.'; not one of the ruleset's own content
    // types, not in a reserved namespace.
    static std::string idProblem(const std::string& id, const SchemaBundleBuiltins& builtins);

private:
    struct Private {};

public:
    explicit SchemaBundle(Private) : schemas_(kinds_), mechanics_(schemas_) {}

private:
    FieldKindRegistry kinds_;
    SchemaRegistry schemas_;
    MechanicRegistry mechanics_;
    std::vector<RejectedSchema> rejected_;
    std::vector<std::string> userIds_;
    std::string problem_;
};

} // namespace grimoire
