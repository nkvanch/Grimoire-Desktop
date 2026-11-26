// The generic schema path: field kinds, the schema registry, and the stages of validation. Schemas here are plain data
// (JSON), which is the point: none of these categories exists in C++.
#include "core/schema/FieldKinds.h"
#include "core/schema/SchemaRegistry.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

SchemaDefinition schemaFrom(const char* text) {
    auto parsed = SchemaDefinition::fromJson(OrderedJson::parse(text));
    REQUIRE(parsed.has_value());
    return *parsed;
}

// a field-kind registry with the built-ins, frozen, and an empty schema registry on top of it
struct Registries {
    FieldKindRegistry kinds;
    SchemaRegistry schemas;
    Registries() : schemas((addBuiltinFieldKinds(kinds), kinds.freeze(), kinds)) {}
};

constexpr const char* kPart = R"({"id":"test.part","rulesetId":"test","fields":[
    {"id":"name","kind":"text"},
    {"id":"range","kind":"number","constraints":{"min":0,"integer":true}},
    {"id":"note","kind":"text","constraints":{"optional":true}}]})";

constexpr const char* kThing = R"({"id":"test.thing","rulesetId":"test","fields":[
    {"id":"name","kind":"text","constraints":{"maxLength":20}},
    {"id":"size","kind":"enum","constraints":{"options":["small","medium","large"]}},
    {"id":"tags","kind":"list","constraints":{"itemKind":"text"}},
    {"id":"parts","kind":"list","constraints":{"itemSchema":"test.part"}},
    {"id":"extra","kind":"opaque","constraints":{"optional":true}},
    {"id":"heart","kind":"object","constraints":{"schema":"test.part","optional":true}}]})";

Definition thing(const char* json) {
    Definition d;
    d.id = "t1";
    d.schemaId = "test.thing";
    d.properties = OrderedJson::parse(json);
    return d;
}

} // namespace

TEST_CASE("field kinds are registered once, by trusted code, then frozen", "[schema][kinds]") {
    FieldKindRegistry kinds;
    addBuiltinFieldKinds(kinds);
    CHECK(kinds.find("text") != nullptr);
    CHECK(kinds.find("opaque") != nullptr);
    CHECK(kinds.find("teleport") == nullptr);

    auto again = kinds.add("text", nullptr);
    REQUIRE_FALSE(again.has_value());
    CHECK(again.error().code == ErrorCode::InvalidSchema);

    kinds.freeze();
    CHECK(kinds.frozen());
    auto late = kinds.add("late", nullptr);
    REQUIRE_FALSE(late.has_value());
    CHECK(late.error().code == ErrorCode::InvalidOperation);
}

TEST_CASE("a schema is checked when it is added, and its links when the registry is frozen", "[schema][registry]") {
    Registries r;
    CHECK_FALSE(
        r.schemas.add(schemaFrom(R"({"id":"a","fields":[{"id":"x","kind":"text"},{"id":"x","kind":"number"}]})")).has_value());   // field declared twice
    CHECK_FALSE(r.schemas.add(schemaFrom(R"({"id":"b","fields":[{"id":"x","kind":"teleport"}]})")).has_value());                            // unknown kind
    CHECK_FALSE(r.schemas.add(schemaFrom(R"({"id":"c","fields":[{"id":"x","kind":"enum"}]})")).has_value());   // enum without options
    CHECK_FALSE(r.schemas.add(schemaFrom(R"({"id":"d","fields":[{"id":"x","kind":"list"}]})")).has_value());   // list without an item type
    CHECK_FALSE(r.schemas.add(schemaFrom(R"({"id":"e","fields":[{"id":"x","kind":"list","constraints":{"itemKind":"text","itemSchema":"s"}}]})")).has_value());
    CHECK_FALSE(r.schemas.add(schemaFrom(R"({"id":"f","fields":[{"id":"x","kind":"number","constraints":{"min":"low"}}]})")).has_value());
    CHECK(r.schemas.ids().empty());   // none of the broken ones got in

    REQUIRE(r.schemas.add(schemaFrom(kThing)).has_value());
    CHECK_FALSE(r.schemas.add(schemaFrom(kThing)).has_value());   // same id again

    // test.thing points at test.part, which is not there yet
    auto early = r.schemas.freeze();
    REQUIRE_FALSE(early.has_value());
    CHECK(early.error().code == ErrorCode::MissingReference);
    CHECK(early.error().message.find("test.part") != std::string::npos);
    CHECK_FALSE(r.schemas.frozen());

    REQUIRE(r.schemas.add(schemaFrom(kPart)).has_value());
    REQUIRE(r.schemas.freeze().has_value());
    CHECK(r.schemas.frozen());
    CHECK_FALSE(r.schemas.add(schemaFrom(R"({"id":"g","fields":[]})")).has_value());   // frozen

    FieldKindRegistry open;   // not frozen
    addBuiltinFieldKinds(open);
    SchemaRegistry tooSoon(open);
    REQUIRE_FALSE(tooSoon.freeze().has_value());
}

TEST_CASE("a definition is checked against its schema with the path of every problem", "[schema][validate]") {
    Registries r;
    REQUIRE(r.schemas.add(schemaFrom(kPart)).has_value());
    REQUIRE(r.schemas.add(schemaFrom(kThing)).has_value());
    REQUIRE(r.schemas.freeze().has_value());

    const auto good = thing(R"({"name":"Kael","size":"medium","tags":["a","b"],
        "parts":[{"name":"arm","range":5},{"name":"eye","range":0,"note":"x"}],"extra":{"anything":[1,2,{"deep":true}]}})");
    CHECK(r.schemas.validateDefinition(good).empty());

    const auto bad = r.schemas.validateDefinition(thing(R"({"name":"Kael","size":"huge","tags":["a",7],
        "parts":[{"name":"arm","range":5},{"name":"eye","range":-1},{"range":2.5}]})"));
    REQUIRE(hasErrors(bad));
    auto has = [&](const std::string& path) {
        for (const auto& i : bad)
            if (i.path == path && i.severity == Severity::Error) return true;
        return false;
    };
    CHECK(has("size"));   // not one of the options
    CHECK(has("tags[1]"));   // a number in a list of text
    CHECK(has("parts[1].range"));   // below the minimum
    CHECK(has("parts[2].name"));   // required, missing
    CHECK(has("parts[2].range"));   // not a whole number
    for (const auto& i : bad) CHECK((i.category == ValidationCategory::Structure));

    // required fields, null, and the wrong top-level shape
    CHECK(hasErrors(r.schemas.validateDefinition(thing(R"({})"))));
    CHECK(hasErrors(r.schemas.validateDefinition(thing(R"({"name":null,"size":"small","tags":[],"parts":[]})"))));   // null is not "no value"
    CHECK_FALSE(hasErrors(r.schemas.validateDefinition(thing(R"({"name":"K","size":"small","tags":[],"parts":[],"extra":null})"))));   // opaque takes null
    CHECK(hasErrors(r.schemas.validateDefinition(thing(R"([1,2])"))));
    CHECK(hasErrors(r.schemas.validateDefinition(thing(R"({"name":"a name that is much too long","size":"small","tags":[],"parts":[]})"))));

    Definition orphan = good;
    orphan.schemaId = "test.nothing";
    const auto missing = r.schemas.validateDefinition(orphan);
    REQUIRE(missing.size() == 1);
    CHECK(missing[0].category == ValidationCategory::Reference);
    CHECK(missing[0].code == ErrorCode::MissingReference);
}

TEST_CASE("members a schema does not list are kept untouched and never interpreted", "[schema][validate][unknown]") {
    Registries r;
    REQUIRE(r.schemas.add(schemaFrom(kPart)).has_value());
    REQUIRE(r.schemas.add(schemaFrom(kThing)).has_value());
    REQUIRE(r.schemas.freeze().has_value());

    Definition d = thing(R"({"name":"K","size":"small","tags":[],"parts":[],"legacyMember":{"op":"teleport","to":"moon"}})");
    const std::string before = d.properties.dump();
    CHECK(r.schemas.validateDefinition(d).empty());   // preserved: not an error, not even a warning
    CHECK(d.properties.dump() == before);   // and validation changed nothing

    // a schema can ask to hear about them
    Registries strict;
    auto s = schemaFrom(R"({"id":"s","preserveUnknown":false,"fields":[{"id":"a","kind":"text"}]})");
    REQUIRE(strict.schemas.add(s).has_value());
    REQUIRE(strict.schemas.freeze().has_value());
    Definition e;
    e.schemaId = "s";
    e.properties = OrderedJson::parse(R"({"a":"x","stray":1})");
    const auto report = strict.schemas.validateDefinition(e);
    REQUIRE(report.size() == 1);
    CHECK(report[0].severity == Severity::Warning);
    CHECK(report[0].path == "stray");
    CHECK(e.properties.dump() == R"({"a":"x","stray":1})");
}

TEST_CASE("a content category nobody wrote C++ for loads from data and validates", "[schema][generic][acceptance]") {
    // Call of Cthulhu occupations: no class, no level, no hit points -- and none of it exists in the engine.
    Registries r;
    const char* occupation = R"({"id":"coc.occupation","rulesetId":"coc","version":1,"fields":[
        {"id":"name","label":"Occupation","kind":"text"},
        {"id":"creditRating","kind":"object","constraints":{"schema":"coc.range"}},
        {"id":"skillPoints","kind":"text","constraints":{"maxLength":40}},
        {"id":"skills","kind":"list","constraints":{"itemKind":"text","minItems":8,"maxItems":8}},
        {"id":"contacts","kind":"list","constraints":{"itemKind":"text"}}]})";
    const char* range = R"({"id":"coc.range","rulesetId":"coc","fields":[
        {"id":"min","kind":"number","constraints":{"min":0,"max":99,"integer":true}},
        {"id":"max","kind":"number","constraints":{"min":0,"max":99,"integer":true}}]})";
    // the schema text is parsed, registered and frozen exactly as the built-in ones are
    REQUIRE(r.schemas.add(schemaFrom(occupation)).has_value());
    REQUIRE(r.schemas.add(schemaFrom(range)).has_value());
    REQUIRE(r.schemas.freeze().has_value());

    Definition antiquarian;
    antiquarian.id = "antiquarian";
    antiquarian.schemaId = "coc.occupation";
    antiquarian.properties = OrderedJson::parse(R"({"name":"Antiquarian","creditRating":{"min":30,"max":70},
        "skillPoints":"EDU x4","skills":["Appraise","Art","History","Library Use","Other Language","Spot Hidden","Persuade","Accounting"],
        "contacts":[]})");
    CHECK(r.schemas.validateDefinition(antiquarian).empty());

    antiquarian.properties["creditRating"]["max"] = 150;
    antiquarian.properties["skills"].erase(antiquarian.properties["skills"].begin());
    const auto report = r.schemas.validateDefinition(antiquarian);
    auto has = [&](const std::string& path) {
        for (const auto& i : report)
            if (i.path == path) return true;
        return false;
    };
    CHECK(has("creditRating.max"));
    CHECK(has("skills"));   // seven where eight are needed
}

TEST_CASE("a schema that points at itself cannot run away on deep data", "[schema][validate][depth]") {
    Registries r;
    REQUIRE(r.schemas
                .add(schemaFrom(R"({"id":"node","fields":[
        {"id":"label","kind":"text"},
        {"id":"children","kind":"list","constraints":{"itemSchema":"node"}}]})"))
                .has_value());
    REQUIRE(r.schemas.freeze().has_value());

    auto chain = [](int levels) {
        OrderedJson node = OrderedJson{{"label", "leaf"}, {"children", OrderedJson::array()}};
        for (int i = 0; i < levels; ++i) node = OrderedJson{{"label", "n"}, {"children", OrderedJson::array({node})}};
        return node;
    };
    Definition shallow;
    shallow.schemaId = "node";
    shallow.properties = chain(3);
    CHECK(r.schemas.validateDefinition(shallow).empty());

    Definition deep;
    deep.schemaId = "node";
    deep.properties = chain(60);
    const auto report = r.schemas.validateDefinition(deep);
    REQUIRE(hasErrors(report));
    bool said = false;
    for (const auto& i : report) said = said || i.message.find("deeper") != std::string::npos;
    CHECK(said);
}

TEST_CASE("references are checked against the definitions that exist when a lookup is given", "[schema][validate][reference]") {
    Registries r;
    REQUIRE(r.schemas
                .add(schemaFrom(R"({"id":"has.ref","fields":[
        {"id":"parent","kind":"reference","constraints":{"schema":"has.ref","optional":true}},
        {"id":"friends","kind":"reference_list","constraints":{"schema":"has.ref"}}]})"))
                .has_value());
    REQUIRE(r.schemas.freeze().has_value());

    Definition d;
    d.schemaId = "has.ref";
    d.properties = OrderedJson::parse(R"({"parent":"ghost","friends":["real","ghost"]})");
    auto exists = [](const std::string& schema, const std::string& id) { return schema == "has.ref" && id == "real"; };

    CHECK(r.schemas.validateDefinition(d).empty());   // no lookup: shape only
    const auto report = r.schemas.validateDefinition(d, exists);
    REQUIRE(report.size() == 2);
    CHECK(report[0].category == ValidationCategory::Reference);
    CHECK(report[0].code == ErrorCode::MissingReference);
    CHECK(report[0].path == "parent");
    CHECK(report[1].path == "friends[1]");
}

TEST_CASE("a schema survives a round trip through its JSON form, and a malformed one is refused", "[schema][json]") {
    const SchemaDefinition one = schemaFrom(kThing);
    const SchemaDefinition two = schemaFrom(one.toJson().dump().c_str());
    CHECK(two.toJson().dump() == one.toJson().dump());
    CHECK(two.fields.size() == 6);

    CHECK_FALSE(SchemaDefinition::fromJson(OrderedJson::parse("[]")).has_value());
    CHECK_FALSE(SchemaDefinition::fromJson(OrderedJson::parse(R"({"fields":[]})")).has_value());   // no id
    CHECK_FALSE(SchemaDefinition::fromJson(OrderedJson::parse(R"({"id":"x"})")).has_value());   // no fields
    CHECK_FALSE(SchemaDefinition::fromJson(OrderedJson::parse(R"({"id":"x","fields":[{"id":"a"}]})")).has_value());   // no kind
    CHECK_FALSE(SchemaDefinition::fromJson(OrderedJson::parse(R"({"id":"x","fields":[{"id":"a","kind":"text","constraints":3}]})")).has_value());
}

// a category is a file someone else wrote: what is wrong in it is said when it is declared, never thrown and never met later while a record is checked
TEST_CASE("a declaration with a member of the wrong kind is refused with a reason", "[schema][registry][untrusted]") {
    for (const char* text : {R"({"id":"job","version":"2","fields":[]})", R"({"id":"job","rulesetId":7,"fields":[]})",
                             R"({"id":"job","preserveUnknown":"yes","fields":[]})", R"({"id":"job","fields":[{"id":"a","kind":"text","label":5}]})"}) {
        INFO(text);
        Result<SchemaDefinition> parsed = fail(ErrorCode::InvalidSchema, "not run");
        REQUIRE_NOTHROW(parsed = SchemaDefinition::fromJson(OrderedJson::parse(text)));
        CHECK_FALSE(parsed.has_value());
    }
    for (const char* text : {R"({"id":"job","fields":[{"id":"tags","kind":"list","constraints":{"itemKind":"enum"}}]})",
                             R"({"id":"job","fields":[{"id":"rows","kind":"list","constraints":{"itemKind":"list"}}]})",
                             R"({"id":"job","fields":[{"id":"tags","kind":"list","constraints":{"itemKind":"enum","itemConstraints":[]}}]})",
                             R"({"id":"job","fields":[{"id":"a","kind":"text","constraints":{"optional":"yes"}}]})",
                             R"({"id":"job","fields":[{"id":"n","kind":"number","constraints":{"integer":"yes"}}]})"}) {
        INFO(text);
        Registries r;
        CHECK_FALSE(r.schemas.add(schemaFrom(text)).has_value());
    }
    Registries r;   // and the same list, declared whole, is accepted and checks its items
    REQUIRE(
        r.schemas
            .add(schemaFrom(R"({"id":"job","fields":[{"id":"tags","kind":"list","constraints":{"itemKind":"enum","itemConstraints":{"options":["a","b"]}}}]})"))
            .has_value());
}
