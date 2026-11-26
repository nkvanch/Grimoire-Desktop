// Formulas, and fields where the author fixes a value or a player's choice supplies it.
#include "core/schema/Expression.h"
#include "core/schema/SchemaRegistry.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

bool parses(const std::string& text) { return Expression::parse(text).has_value(); }

ValidationReport checked(const std::string& text, const std::set<std::string>* vars = nullptr, bool dice = true) {
    auto e = Expression::parse(text);
    REQUIRE(e.has_value());
    return e->check(vars, dice);
}

struct Registries {
    FieldKindRegistry kinds;
    SchemaRegistry schemas{kinds};
    Registries() {
        addBuiltinFieldKinds(kinds);
        kinds.freeze();
        const char* text = R"({"id":"test.hero","rulesetId":"test","fields":[
            {"id":"hitDie","kind":"number","constraints":{"integer":true,"min":1}},
            {"id":"size","kind":"fixed_or_choice","constraints":{"valueKind":"enum","valueConstraints":{"options":["small","medium","large"]}}},
            {"id":"count","kind":"fixed_or_choice","constraints":{"valueKind":"number","valueConstraints":{"integer":true,"min":1,"max":4}}},
            {"id":"startingHp","kind":"fixed_or_choice","constraints":{"optional":true,"valueKind":"formula",
                "valueConstraints":{"variables":["con_modifier","proficiency_bonus"],"min":1}}},
            {"id":"label","kind":"expression","constraints":{"optional":true,"allowDice":false,"variables":["level"]}}]})";
        auto parsed = SchemaDefinition::fromJson(OrderedJson::parse(text));
        REQUIRE(parsed.has_value());
        REQUIRE(schemas.add(std::move(*parsed)).has_value());
        REQUIRE(schemas.freeze().has_value());
    }
};

// what the test "choices" produce
std::optional<ValueContract> choices(const std::string& id) {
    auto make = [](const char* kind, const char* constraints) { return ValueContract{kind, OrderedJson::parse(constraints)}; };
    if (id == "pick_size") return make("enum", R"({"options":["small","medium"]})");
    if (id == "pick_big") return make("enum", R"({"options":["small","colossal"]})");
    if (id == "pick_text") return make("text", "{}");
    if (id == "pick_few") return make("number", R"({"integer":true,"min":1,"max":3})");
    if (id == "pick_wide") return make("number", R"({"integer":true,"min":0,"max":9})");
    if (id == "pick_fraction") return make("number", R"({"min":1,"max":3})");
    if (id == "roll_hp") return make("expression", "{}");
    if (id == "pick_hp") return make("number", R"({"min":1})");
    return std::nullopt;
}

ValidationReport check(Registries& r, const char* json, bool withChoices = true) {
    Definition d;
    d.schemaId = "test.hero";
    d.properties = OrderedJson::parse(json);
    return r.schemas.validateDefinition(d, nullptr, withChoices ? ChoiceLookup(choices) : ChoiceLookup());
}

bool errorAt(const ValidationReport& report, const std::string& path, ValidationCategory category) {
    for (const auto& i : report)
        if (i.path == path && i.severity == Severity::Error && i.category == category) return true;
    return false;
}

const std::string kBase = R"("hitDie":8,"count":{"fixed":2})";

} // namespace

TEST_CASE("formulas parse into a tree and are written back the one standard way", "[values][expression]") {
    for (const char* text : {"8 + con_modifier", "2d6 + focus", "max(1, proficiency_bonus)", "d8", "-(3 + 4) * 2", "class.level * 2", "resource_max * 1.5",
                             "floor(level / 2) + 1", "10", "a - (b - c)", "a / (b * c)"}) {
        INFO(text);
        auto e = Expression::parse(text);
        REQUIRE(e.has_value());
        const std::string once = e->canonical();
        auto again = Expression::parse(once);
        REQUIRE(again.has_value());
        CHECK(again->canonical() == once);   // stable
    }
    CHECK(Expression::parse("8+con_modifier")->canonical() == "8 + con_modifier");
    CHECK(Expression::parse("a - (b - c)")->canonical() == "a - (b - c)");   // the brackets matter and are kept
    CHECK(Expression::parse("1d8")->canonical() == "d8");
    CHECK(Expression::parse("2d6 + focus + focus")->variables() == std::set<std::string>{"focus"});
    CHECK(Expression::parse("2d6 + 1")->hasDice());
    CHECK_FALSE(Expression::parse("8 + con_modifier")->hasDice());
    CHECK(Expression::parse("class.level")->variables() == std::set<std::string>{"class.level"});
    CHECK(Expression::parse("damage")->variables() == std::set<std::string>{"damage"});   // a name that starts with d is a name
}

TEST_CASE("a malformed formula is refused with where it went wrong", "[values][expression]") {
    for (const char* text : {"", "8 +", "(3", "3 4", "2d", "foo(", "foo(1,", "3 +* 4", ")", "1..2", "5x", "2d0", "2000d6", "$x"}) {
        INFO("'" << text << "'");
        auto e = Expression::parse(text);
        REQUIRE_FALSE(e.has_value());
        CHECK(e.error().message.find("position") != std::string::npos);
    }
    CHECK(parses("d"));   // a bare d is a name; only d followed by digits is a die
    CHECK_FALSE(parses(std::string(Expression::kMaxLength + 1, '1')));
    std::string deep;
    for (int i = 0; i < 200; ++i) deep += "(";
    deep += "1";
    for (int i = 0; i < 200; ++i) deep += ")";
    CHECK_FALSE(parses(deep));   // nesting is limited, so hostile text cannot exhaust the stack
}

TEST_CASE("a formula is checked for what it uses", "[values][expression]") {
    const std::set<std::string> known = {"con_modifier", "level"};
    CHECK(checked("8 + con_modifier", &known).empty());
    CHECK(checked("anything_goes + 1").empty());   // no list: any name
    CHECK_FALSE(checked("8 + wisdom", &known).empty());
    CHECK(checked("2d6 + 1", &known, true).empty());
    CHECK_FALSE(checked("2d6 + 1", &known, false).empty());
    CHECK_FALSE(checked("floor()").empty());
    CHECK_FALSE(checked("floor(1, 2)").empty());
    CHECK_FALSE(checked("max(1)").empty());
    CHECK(checked("max(1, 2, 3)").empty());
    CHECK_FALSE(checked("bar(1)").empty());
    CHECK_FALSE(checked("level / 0").empty());
    CHECK_FALSE(checked("level / (2 - 2)").empty());
    CHECK_FALSE(checked("level / max(0, -1)").empty());
    CHECK(checked("level / 2").empty());
    for (const auto& issue : checked("8 + wisdom", &known)) CHECK((issue.category == ValidationCategory::Semantic));
}

TEST_CASE("a field takes either a fixed value or a choice, never both and never neither", "[values][choice][acceptance]") {
    Registries r;
    CHECK(check(r, (R"({)" + kBase + R"(,"size":{"fixed":"medium"}})").c_str()).empty());
    CHECK(check(r, (R"({)" + kBase + R"(,"size":{"choiceId":"pick_size"}})").c_str()).empty());   // both forms meet the same contract

    CHECK(errorAt(check(r, (R"({)" + kBase + R"(,"size":{"fixed":"medium","choiceId":"pick_size"}})").c_str()), "size", ValidationCategory::Structure));
    CHECK(errorAt(check(r, (R"({)" + kBase + R"(,"size":{}})").c_str()), "size", ValidationCategory::Structure));
    CHECK(errorAt(check(r, (R"({)" + kBase + R"(,"size":"medium"})").c_str()), "size", ValidationCategory::Structure));
    CHECK(errorAt(check(r, (R"({)" + kBase + R"(,"size":{"fixed":"medium","note":"x"}})").c_str()), "size.note", ValidationCategory::Structure));
    CHECK(errorAt(check(r, (R"({)" + kBase + R"(,"size":{"fixed":"colossal"}})").c_str()), "size.fixed",
                  ValidationCategory::Structure));   // the fixed value meets the same contract
    CHECK(errorAt(check(r, (R"({)" + kBase + R"(,"size":{"choiceId":""}})").c_str()), "size.choiceId", ValidationCategory::Structure));
    CHECK(errorAt(check(r, R"({"hitDie":8,"size":{"fixed":"small"}})"), "count", ValidationCategory::Structure));   // required
}

TEST_CASE("a choice that is missing or produces the wrong thing is an error before any character exists", "[values][choice][acceptance]") {
    Registries r;
    auto with = [&](const char* sizeJson, const char* countJson = R"({"fixed":2})") {
        return check(r, (std::string(R"({"hitDie":8,"size":)") + sizeJson + R"(,"count":)" + countJson + "}").c_str());
    };
    auto missing = with(R"({"choiceId":"nobody"})");
    CHECK(errorAt(missing, "size.choiceId", ValidationCategory::Reference));
    for (const auto& i : missing)
        if (i.path == "size.choiceId") CHECK(i.code == ErrorCode::MissingReference);

    CHECK(errorAt(with(R"({"choiceId":"pick_big"})"), "size.choiceId", ValidationCategory::Semantic));      // can produce "colossal"
    CHECK(errorAt(with(R"({"choiceId":"pick_text"})"), "size.choiceId", ValidationCategory::Semantic));     // wrong kind
    CHECK(errorAt(with(R"({"fixed":"small"})", R"({"choiceId":"pick_wide"})"), "count.choiceId", ValidationCategory::Semantic));    // may exceed 4
    CHECK(errorAt(with(R"({"fixed":"small"})", R"({"choiceId":"pick_fraction"})"), "count.choiceId", ValidationCategory::Semantic)); // may be a fraction
    CHECK(with(R"({"fixed":"small"})", R"({"choiceId":"pick_few"})").empty());   // 1 to 3, whole: fits 1 to 4

    // without a way to find choices, only the shape is checked (as references are)
    CHECK(check(r, R"({"hitDie":8,"size":{"choiceId":"nobody"},"count":{"fixed":2}})", false).empty());
}

TEST_CASE("a fixed number and a formula keep their meaning, and a formula is never mistaken for a choice", "[values][formula][acceptance]") {
    Registries r;
    auto hp = [&](const char* json) { return check(r, (std::string(R"({)") + kBase + R"(,"size":{"fixed":"small"},"startingHp":)" + json + "}").c_str()); };

    CHECK(hp(R"({"fixed":10})").empty());
    CHECK(hp(R"({"fixed":"8 + con_modifier"})").empty());
    CHECK(hp(R"({"fixed":"max(1, proficiency_bonus) + 2d4"})").empty());
    CHECK(errorAt(hp(R"({"fixed":0})"), "startingHp.fixed", ValidationCategory::Structure));   // below the minimum, as a literal
    CHECK(errorAt(hp(R"({"fixed":"8 +"})"), "startingHp.fixed", ValidationCategory::Structure));   // not a formula
    CHECK(errorAt(hp(R"({"fixed":"8 + wisdom"})"), "startingHp.fixed", ValidationCategory::Semantic));   // unknown variable
    CHECK(errorAt(hp(R"({"fixed":true})"), "startingHp.fixed", ValidationCategory::Structure));
    CHECK(errorAt(hp(R"({"choiceId":"8 + con_modifier"})"), "startingHp.choiceId", ValidationCategory::Reference));   // a formula is not a choice id
    CHECK(hp(R"({"choiceId":"roll_hp"})").empty());   // a choice producing a formula
    CHECK(hp(R"({"choiceId":"pick_hp"})").empty());   // a choice producing a number

    // which one the author wrote survives: a number stays a number and a formula stays text
    Definition d;
    d.schemaId = "test.hero";
    d.properties = OrderedJson::parse(R"({"hitDie":8,"size":{"fixed":"small"},"count":{"fixed":2},"startingHp":{"fixed":10}})");
    CHECK(r.schemas.validateDefinition(d).empty());
    CHECK(d.properties["startingHp"]["fixed"].is_number());
    d.properties["startingHp"]["fixed"] = "10";   // the text "10" is a formula that happens to be constant -- a different thing
    CHECK(r.schemas.validateDefinition(d).empty());
    CHECK(d.properties["startingHp"]["fixed"].is_string());

    // a plain expression field
    Definition label;
    label.schemaId = "test.hero";
    label.properties = OrderedJson::parse(R"({"hitDie":8,"size":{"fixed":"small"},"count":{"fixed":2},"label":"level * 2"})");
    CHECK(r.schemas.validateDefinition(label).empty());
    label.properties["label"] = "1d6 + level";
    CHECK(errorAt(r.schemas.validateDefinition(label), "label", ValidationCategory::Semantic));   // this field allows no dice
    label.properties["label"] = 4;
    CHECK(errorAt(r.schemas.validateDefinition(label), "label", ValidationCategory::Structure));   // an expression field takes text
}

TEST_CASE("a fixed-or-choice or formula field that is declared badly is refused when the schema is added", "[values][schema]") {
    Registries r;
    auto add = [&](const char* fields) {
        static int n = 0;
        auto parsed = SchemaDefinition::fromJson(OrderedJson::parse(std::string(R"({"id":"bad)") + std::to_string(++n) + R"(","fields":[)" + fields + "]}"));
        REQUIRE(parsed.has_value());
        SchemaRegistry fresh(r.kinds);
        return fresh.add(std::move(*parsed)).has_value();
    };
    CHECK_FALSE(add(R"({"id":"x","kind":"fixed_or_choice"})"));   // no valueKind
    CHECK_FALSE(add(R"({"id":"x","kind":"fixed_or_choice","constraints":{"valueKind":"teleport"}})"));   // not a kind
    CHECK_FALSE(add(R"({"id":"x","kind":"fixed_or_choice","constraints":{"valueKind":"fixed_or_choice"}})"));   // itself
    CHECK_FALSE(add(R"({"id":"x","kind":"fixed_or_choice","constraints":{"valueKind":"enum"}})"));   // the inner kind's own rules apply: enum needs options
    CHECK_FALSE(add(R"({"id":"x","kind":"formula","constraints":{"variables":"con"}})"));
    CHECK_FALSE(add(R"({"id":"x","kind":"expression","constraints":{"allowDice":"no"}})"));
    CHECK(add(R"({"id":"x","kind":"fixed_or_choice","constraints":{"valueKind":"text"}})"));
}
