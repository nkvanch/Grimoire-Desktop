#pragma once

#include "core/schema/SchemaRegistry.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace grimoire {

// Whether the engine can carry a mechanic out by itself. This is a capability, not a severity: a manual rule that is
// perfectly well formed is not a warning, and an automatic one that is malformed is still an error.
enum class MechanicSupport {
    Automatic,
    ManualOnly,
};

struct MechanicDescriptor {
    std::string operatorId;         // "grimoire.manual_instruction", "heal", "not_while_wearing_heavy_armor"
    std::string appliesToKind;      // the kind of place it may appear ("movement_condition"); "*" = anywhere
    MechanicSupport support = MechanicSupport::ManualOnly;
    std::string label;              // shown to the author, e.g. "table rule"
    std::string parameterSchemaId;  // schema its payload must satisfy; empty = no parameters beyond "type"
};

// What an executor hands back. Never a change to the game: the engine decides whether and when to apply a proposal, so a
// roll can be waited for, a player asked, or a GM's approval collected before anything is committed.
struct ProposedChange {
    std::string entityId;
    std::string operation;   // "set" | "increment" | "insert" | "remove"
    std::string path;
    OrderedJson value;
};
enum class ExecutionStatus {
    Completed,
    AwaitingInput,
    AwaitingApproval,
    Rejected,
};
struct MechanicOutcome {
    ExecutionStatus status = ExecutionStatus::Completed;
    std::vector<ProposedChange> proposed;
    ValidationReport diagnostics;
    OrderedJson trace = OrderedJson::object();   // why it came out this way
};
// Read-only view of the game an executor may look at. Provisional: grows with the action pipeline.
struct MechanicContext {
    const OrderedJson* entity = nullptr;
};

class IMechanicExecutor {
public:
    virtual ~IMechanicExecutor() = default;
    virtual Result<MechanicOutcome> evaluate(const OrderedJson& payload, const MechanicContext& context) const = 0;
};

// Which mechanics the engine knows. Instance-based and frozen before use, like the schema registry. Only trusted
// application code adds an Automatic mechanic (an executor is C++); a content package can only reference what is here.
class MechanicRegistry {
public:
    explicit MechanicRegistry(const SchemaRegistry& schemas) : schemas_(schemas) {}

    // Automatic needs an executor; ManualOnly must not have one.
    Result<void> add(MechanicDescriptor descriptor, std::unique_ptr<IMechanicExecutor> executor = nullptr);
    // Every parameter schema must exist (the schema registry must be frozen first).
    Result<void> freeze();
    bool frozen() const { return frozen_; }

    // Exact (kind, operator) first, then ("*", operator).
    const MechanicDescriptor* find(const std::string& appliesToKind, const std::string& operatorId) const;
    const IMechanicExecutor* executor(const std::string& appliesToKind, const std::string& operatorId) const;

    // Carries a mechanic out. ManualOnly never runs code: it comes back AwaitingInput with the rule as a diagnostic.
    // `operatorKey` is the member of the payload that names the operator.
    Result<MechanicOutcome> evaluate(const std::string& appliesToKind, const OrderedJson& payload, const MechanicContext& context,
                                     const std::string& operatorKey = "type") const;

    const SchemaRegistry& schemas() const { return schemas_; }

private:
    struct Entry {
        MechanicDescriptor descriptor;
        std::unique_ptr<IMechanicExecutor> executor;
    };
    const Entry* lookup(const std::string& kind, const std::string& op) const;

    const SchemaRegistry& schemas_;
    std::map<std::pair<std::string, std::string>, Entry> entries_;
    bool frozen_ = false;
};

// Where a mechanic turned up in a definition and what the engine can do with it.
struct MechanicUse {
    std::string path;
    std::string operatorId;
    std::string appliesToKind;
    MechanicSupport support;
    std::string label;
};
struct MechanicReport {
    ValidationReport issues;          // unknown operator, bad parameters
    std::vector<MechanicUse> uses;    // what is automatic and what is table-resolved
};

// Walks the fields a schema marks with a "mechanicKind" constraint (through nested objects and lists) and checks each
// operator payload: recognized, parameters valid. A field may also say which member names the operator
// ("mechanicOperatorKey", default "type") and which holds nested payloads of the same kind ("mechanicChildrenKey"), as a
// requirement tree does. Members the schema does not list are never visited, so legacy data can
// never be mistaken for something to execute.
MechanicReport checkMechanics(const Definition& definition, const SchemaRegistry& schemas, const MechanicRegistry& mechanics);

// The generic operator for rules no specific mechanic exists for: a recognized, deliberately manual instruction.
//   {"type":"grimoire.manual_instruction","description":"...","resolutionAuthority":"gm"|"player"|"table"}
Result<void> addBuiltinMechanicSchemas(SchemaRegistry& unfrozenSchemas);
Result<void> addBuiltinMechanics(MechanicRegistry& registry);

} // namespace grimoire
