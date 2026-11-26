// The mechanic registry: which operators the engine knows, which it can run, and what happens to everything else.
#include "core/schema/Mechanics.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

// proposes one change to the entity's hit points; never touches the entity
class HealExecutor : public IMechanicExecutor {
public:
    mutable int calls = 0;
    Result<MechanicOutcome> evaluate(const OrderedJson& payload, const MechanicContext& context) const override {
        ++calls;
        MechanicOutcome out;
        ProposedChange change;
        change.entityId = context.entity ? context.entity->value("id", std::string()) : std::string();
        change.operation = "increment";
        change.path = "hp.current";
        change.value = payload.value("amount", 0);
        out.proposed.push_back(change);
        out.trace["rolled"] = false;
        return out;
    }
};

// kinds -> schemas -> mechanics, each frozen before the next is built on it
struct World {
    FieldKindRegistry kinds;
    SchemaRegistry schemas{kinds};
    MechanicRegistry mechanics{schemas};
    HealExecutor* heal = nullptr;

    World() {
        addBuiltinFieldKinds(kinds);
        kinds.freeze();
        REQUIRE(addBuiltinMechanicSchemas(schemas).has_value());
        const char* texts[] = {
            R"({"id":"test.movement","fields":[
                {"id":"type","kind":"enum","constraints":{"options":["fly","swim","climb","burrow"]}},
                {"id":"speed","kind":"number"},
                {"id":"condition","kind":"opaque","constraints":{"optional":true,"mechanicKind":"movement_condition"}}]})",
            R"({"id":"test.aura","fields":[
                {"id":"radius","kind":"number"},
                {"id":"effects","kind":"opaque","constraints":{"optional":true,"mechanicKind":"aura_effect"}}]})",
            R"({"id":"test.creature","fields":[
                {"id":"name","kind":"text"},
                {"id":"movements","kind":"list","constraints":{"itemSchema":"test.movement","optional":true}},
                {"id":"aura","kind":"object","constraints":{"schema":"test.aura","optional":true}},
                {"id":"rules","kind":"opaque","constraints":{"optional":true,"mechanicKind":"creature_rule"}}]})",
        };
        for (const char* t : texts) {
            auto parsed = SchemaDefinition::fromJson(OrderedJson::parse(t));
            REQUIRE(parsed.has_value());
            REQUIRE(schemas.add(std::move(*parsed)).has_value());
        }
        REQUIRE(schemas.freeze().has_value());
        REQUIRE(addBuiltinMechanics(mechanics).has_value());

        MechanicDescriptor heavyArmor;   // a real rule the engine does not automate
        heavyArmor.operatorId = "not_while_wearing_heavy_armor";
        heavyArmor.appliesToKind = "movement_condition";
        heavyArmor.support = MechanicSupport::ManualOnly;
        heavyArmor.label = "table rule";
        REQUIRE(mechanics.add(heavyArmor).has_value());

        MechanicDescriptor healing;
        healing.operatorId = "heal";
        healing.appliesToKind = "aura_effect";
        healing.support = MechanicSupport::Automatic;
        healing.label = "automatic";
        auto exec = std::make_unique<HealExecutor>();
        heal = exec.get();
        REQUIRE(mechanics.add(healing, std::move(exec)).has_value());
        REQUIRE(mechanics.freeze().has_value());
    }
};

Definition creature(const char* json) {
    Definition d;
    d.id = "c1";
    d.schemaId = "test.creature";
    d.properties = OrderedJson::parse(json);
    return d;
}

bool hasIssueAt(const MechanicReport& r, const std::string& path, ValidationCategory category = ValidationCategory::Mechanic) {
    for (const auto& i : r.issues)
        if (i.path == path && i.severity == Severity::Error && i.category == category) return true;
    return false;
}

} // namespace

TEST_CASE("a rule nobody wrote an operator for is representable as a manual instruction", "[mechanics][manual][acceptance]") {
    World w;
    const auto d = creature(R"({"name":"Moth","rules":{"type":"grimoire.manual_instruction",
        "description":"During a lunar eclipse, flying creatures must land.","resolutionAuthority":"gm"}})");
    const MechanicReport r = checkMechanics(d, w.schemas, w.mechanics);
    CHECK(r.issues.empty());
    REQUIRE(r.uses.size() == 1);
    CHECK(r.uses[0].operatorId == "grimoire.manual_instruction");
    CHECK(r.uses[0].support == MechanicSupport::ManualOnly);
    CHECK(r.uses[0].path == "rules");

    // it works anywhere a mechanic may appear (the "*" registration), not only where it was first used
    const auto moving = creature(R"({"name":"Moth","movements":[{"type":"fly","speed":30,
        "condition":{"type":"grimoire.manual_instruction","description":"Not in daylight.","resolutionAuthority":"table"}}]})");
    const MechanicReport m = checkMechanics(moving, w.schemas, w.mechanics);
    CHECK(m.issues.empty());
    REQUIRE(m.uses.size() == 1);
    CHECK(m.uses[0].path == "movements[0].condition");
}

TEST_CASE("an operator the engine does not know is an error, never quietly treated as manual", "[mechanics][unknown][acceptance]") {
    World w;
    // not registered at all
    auto r = checkMechanics(creature(R"({"name":"X","movements":[{"type":"fly","speed":30,"condition":{"type":"only_at_night"}}]})"), w.schemas, w.mechanics);
    CHECK(hasIssueAt(r, "movements[0].condition"));
    CHECK(r.uses.empty());

    // registered, but for a different kind of place
    r = checkMechanics(creature(R"({"name":"X","rules":{"type":"not_while_wearing_heavy_armor"}})"), w.schemas, w.mechanics);
    CHECK(hasIssueAt(r, "rules"));

    // known, in its own place: fine, and reported as table-resolved
    r = checkMechanics(creature(R"({"name":"X","movements":[{"type":"fly","speed":30,"condition":{"type":"not_while_wearing_heavy_armor"}}]})"), w.schemas,
                       w.mechanics);
    CHECK(r.issues.empty());
    REQUIRE(r.uses.size() == 1);
    CHECK(r.uses[0].support == MechanicSupport::ManualOnly);
    CHECK(r.uses[0].label == "table rule");

    // malformed payloads
    CHECK(hasIssueAt(checkMechanics(creature(R"({"name":"X","rules":"fly"})"), w.schemas, w.mechanics), "rules"));
    CHECK(hasIssueAt(checkMechanics(creature(R"({"name":"X","rules":{"speed":3}})"), w.schemas, w.mechanics), "rules.type"));
    CHECK(hasIssueAt(checkMechanics(creature(R"({"name":"X","rules":{"type":""}})"), w.schemas, w.mechanics), "rules.type"));
}

TEST_CASE("a mechanic's parameters are checked against its own schema", "[mechanics][parameters]") {
    World w;
    const MechanicReport r = checkMechanics(creature(R"({"name":"X","rules":{"type":"grimoire.manual_instruction",
        "description":"x","resolutionAuthority":"wizard"}})"),
                                            w.schemas, w.mechanics);
    CHECK(hasIssueAt(r, "rules.resolutionAuthority"));
    CHECK(r.uses.empty());   // invalid parameters: not counted as something usable

    const MechanicReport missing = checkMechanics(creature(R"({"name":"X","rules":{"type":"grimoire.manual_instruction"}})"), w.schemas, w.mechanics);
    CHECK(hasIssueAt(missing, "rules.description"));
    CHECK(hasIssueAt(missing, "rules.resolutionAuthority"));
}

TEST_CASE("legacy members are never visited, so they cannot gain executable meaning", "[mechanics][unknown-fields]") {
    World w;
    // "legacyRules" is not in test.creature, so nothing in it is looked at -- not even something that names a real operator
    const auto d = creature(R"({"name":"Old","legacyRules":{"type":"heal","amount":50},"movements":[{"type":"fly","speed":30,"extra":{"type":"teleport"}}]})");
    const MechanicReport r = checkMechanics(d, w.schemas, w.mechanics);
    CHECK(r.issues.empty());
    CHECK(r.uses.empty());
    CHECK(d.properties.contains("legacyRules"));   // and the data is still there, untouched

    // nested and listed places are found by following the schema
    const MechanicReport nested =
        checkMechanics(creature(R"({"name":"N","aura":{"radius":10,"effects":[{"type":"heal","amount":3},{"type":"smite"}]}})"), w.schemas, w.mechanics);
    CHECK(hasIssueAt(nested, "aura.effects[1]"));
    REQUIRE(nested.uses.size() == 1);
    CHECK(nested.uses[0].path == "aura.effects[0]");
    CHECK(nested.uses[0].support == MechanicSupport::Automatic);
}

TEST_CASE("the registry refuses what cannot be honest", "[mechanics][registry]") {
    FieldKindRegistry kinds;
    addBuiltinFieldKinds(kinds);
    kinds.freeze();
    SchemaRegistry unfrozen(kinds);
    MechanicRegistry early(unfrozen);
    CHECK_FALSE(early.freeze().has_value());   // schemas first

    SchemaRegistry schemas(kinds);
    REQUIRE(schemas.freeze().has_value());
    MechanicRegistry m(schemas);

    MechanicDescriptor automatic;
    automatic.operatorId = "do_thing";
    automatic.appliesToKind = "k";
    automatic.support = MechanicSupport::Automatic;
    CHECK_FALSE(m.add(automatic).has_value());                                  // claims to run, has nothing that runs

    MechanicDescriptor manual = automatic;
    manual.support = MechanicSupport::ManualOnly;
    CHECK_FALSE(m.add(manual, std::make_unique<HealExecutor>()).has_value());   // manual yet carries code
    REQUIRE(m.add(manual).has_value());
    CHECK_FALSE(m.add(manual).has_value());                                     // twice
    CHECK(m.find("k", "do_thing") != nullptr);
    CHECK(m.find("other", "do_thing") == nullptr);

    MechanicDescriptor needsSchema = manual;
    needsSchema.operatorId = "needs";
    needsSchema.parameterSchemaId = "nowhere";
    REQUIRE(m.add(needsSchema).has_value());
    auto frozen = m.freeze();
    REQUIRE_FALSE(frozen.has_value());
    CHECK(frozen.error().code == ErrorCode::MissingReference);
    CHECK_FALSE(m.frozen());
}

TEST_CASE("an automatic mechanic proposes changes and leaves the game untouched; a manual one waits for a person", "[mechanics][execute][acceptance]") {
    World w;
    const OrderedJson entity = OrderedJson::parse(R"({"id":"hero","hp":{"current":4,"max":10}})");
    const std::string before = entity.dump();
    MechanicContext context;
    context.entity = &entity;

    auto healed = w.mechanics.evaluate("aura_effect", OrderedJson::parse(R"({"type":"heal","amount":3})"), context);
    REQUIRE(healed.has_value());
    CHECK(healed->status == ExecutionStatus::Completed);
    REQUIRE(healed->proposed.size() == 1);
    CHECK(healed->proposed[0].entityId == "hero");
    CHECK(healed->proposed[0].path == "hp.current");
    CHECK(healed->proposed[0].value == 3);
    CHECK(entity.dump() == before);   // a proposal, not a change
    CHECK(w.heal->calls == 1);

    auto manual = w.mechanics.evaluate("movement_condition", OrderedJson::parse(R"({"type":"not_while_wearing_heavy_armor"})"), context);
    REQUIRE(manual.has_value());
    CHECK(manual->status == ExecutionStatus::AwaitingInput);
    CHECK(manual->proposed.empty());
    CHECK(manual->trace["support"] == "manual");

    auto instruction = w.mechanics.evaluate(
        "anything", OrderedJson::parse(R"({"type":"grimoire.manual_instruction","description":"The tide turns.","resolutionAuthority":"gm"})"), context);
    REQUIRE(instruction.has_value());
    CHECK(instruction->status == ExecutionStatus::AwaitingInput);
    REQUIRE(instruction->diagnostics.size() == 1);
    CHECK(instruction->diagnostics[0].message.find("The tide turns.") != std::string::npos);
    CHECK(w.heal->calls == 1);   // manual rules never ran code

    auto unknown = w.mechanics.evaluate("aura_effect", OrderedJson::parse(R"({"type":"smite"})"), context);
    REQUIRE_FALSE(unknown.has_value());
    CHECK(unknown.error().code == ErrorCode::UnsupportedCapability);
}
