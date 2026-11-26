// Step 6A in the core: the application's schema bundle, requirement predicates that never run unless registered, the form
// document a generic editor works on, and the real import workflow for a category that exists only as data.
// A made-up "coc.occupation" category stands in for content the application has no code for.
#include "core/homebrew/GenericPackage.h"
#include "tests/TestSupport.h"
#include "core/storage/HomebrewLibrary.h"
#include "core/homebrew/ImportReview.h"
#include "core/ruleset/dnd5e/homebrew/BuiltInCategories.h"
#include "core/storage/HomebrewStoreRegistry.h"
#include "core/app/AppSchemas.h"
#include "core/ruleset/dnd5e/Dnd5eSchemasV2.h"
#include "core/schema/FormDocument.h"
#include "core/schema/Requirements.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

const char* const kCredit = R"({"id":"coc.credit","rulesetId":"coc7e","fields":[
    {"id":"min","kind":"number","constraints":{"integer":true,"min":0,"max":99}},
    {"id":"max","kind":"number","constraints":{"integer":true,"min":0,"max":99}}]})";
const char* const kPick = R"({"id":"coc.skill_pick","rulesetId":"coc7e","fields":[
    {"id":"skill","kind":"text"},
    {"id":"points","kind":"number","constraints":{"integer":true,"min":0,"max":100,"optional":true}}]})";
const char* const kOccupation = R"({"id":"coc.occupation","rulesetId":"coc7e","label":"Occupation","fields":[
    {"id":"name","kind":"text","label":"Name"},
    {"id":"era","kind":"enum","constraints":{"options":["1920s","modern"]}},
    {"id":"credit","kind":"object","constraints":{"schema":"coc.credit"}},
    {"id":"skills","kind":"list","constraints":{"itemSchema":"coc.skill_pick","uniqueBy":"skill","minItems":1}},
    {"id":"income","kind":"fixed_or_choice","constraints":{"valueKind":"number","valueConstraints":{"integer":true,"min":0},"optional":true}},
    {"id":"restricted","kind":"boolean","constraints":{"optional":true}},
    {"id":"notes","kind":"opaque","constraints":{"optional":true}},
    {"id":"formula","kind":"formula","constraints":{"optional":true}},
    {"id":"prerequisite","kind":"object","constraints":{"schema":"std.requirement","optional":true,"mechanicKind":"requirement_predicate",
        "mechanicOperatorKey":"predicate","mechanicChildrenKey":"children"}},
    {"id":"choices","kind":"list","constraints":{"itemSchema":"std.choice","uniqueBy":"id","optional":true}}]})";

std::vector<OrderedJson> cocSchemas() { return {OrderedJson::parse(kCredit), OrderedJson::parse(kPick), OrderedJson::parse(kOccupation)}; }

bool rejected(const SchemaBundle& b, const std::string& id) { return b.rejectionOf(id) != nullptr; }

bool errorAt(const ValidationReport& report, const std::string& path) {
    for (const auto& i : report)
        if (i.severity == Severity::Error && i.path == path) return true;
    return false;
}

// an error at the field or anywhere inside it
bool errorUnder(const ValidationReport& report, const std::string& prefix) {
    for (const auto& i : report)
        if (i.severity == Severity::Error && i.path.rfind(prefix, 0) == 0) return true;
    return false;
}

} // namespace

TEST_CASE("the application's schema bundle is sound without any user schema, and takes a person's schemas as data", "[app][schema][acceptance]") {
    const auto plain = buildAppSchemaBundle({});
    INFO(plain->problem());
    CHECK(plain->problem().empty());
    CHECK(plain->rejected().empty());
    CHECK(plain->schemas().frozen());
    CHECK(plain->mechanics().frozen());
    CHECK(plain->schemas().find("dnd5e.class.v2") != nullptr);
    CHECK(plain->schemas().find("dnd5e.class.v1") != nullptr);
    CHECK(plain->schemas().find("std.requirement") != nullptr);
    CHECK(plain->userSchemaIds().empty());

    const auto bundle = buildAppSchemaBundle(cocSchemas());
    CHECK(bundle->problem().empty());
    CHECK(bundle->rejected().empty());
    CHECK(bundle->userSchemaIds() == std::vector<std::string>{"coc.credit", "coc.skill_pick", "coc.occupation"});
    CHECK(bundle->isUserSchema("coc.occupation"));
    CHECK_FALSE(bundle->isUserSchema("dnd5e.class.v2"));
    CHECK(bundle->schemas().find("coc.occupation")->label == "Occupation");
    // built on the same frozen kinds the built-in schemas use: a user schema reaches std.* too (the prerequisite field)
    CHECK(bundle->schemas().find("coc.occupation") != nullptr);
}

TEST_CASE("a schema that cannot be used is set aside with the reason and never takes the rest down", "[app][schema][acceptance]") {
    std::vector<OrderedJson> all = cocSchemas();
    all.push_back(OrderedJson::parse(R"({"id":"dnd5e.house","fields":[]})"));                                            // reserved namespace
    all.push_back(OrderedJson::parse(R"({"id":"class","fields":[]})"));                                                  // a built-in record type
    all.push_back(OrderedJson::parse(R"({"id":"Bad Id","fields":[]})"));                                                 // not a legal id
    all.push_back(OrderedJson::parse(R"({"id":"coc.alien","fields":[{"id":"x","kind":"hologram"}]})"));                  // a field kind nobody registered
    all.push_back(OrderedJson::parse(R"({"id":"coc.dangling","fields":[{"id":"x","kind":"list","constraints":{"itemSchema":"coc.nowhere"}}]})"));
    all.push_back(
        OrderedJson::parse(R"({"id":"coc.dependent","fields":[{"id":"d","kind":"object","constraints":{"schema":"coc.dangling"}}]})"));   // loses its target
    all.push_back(OrderedJson::parse(R"({"id":"coc.twice","fields":[]})"));
    all.push_back(OrderedJson::parse(R"({"id":"coc.twice","label":"Second","fields":[]})"));   // the later one replaces the earlier
    all.push_back(OrderedJson::parse(R"([1,2])"));   // not even an object
    all.push_back(OrderedJson::parse(R"({"id":"coc.nofields"})"));
    all.push_back(OrderedJson::parse(R"({"id":"coc.groups","requireAnyOf":[["ghost"]],"fields":[{"id":"a","kind":"text"}]})"));

    const auto bundle = buildAppSchemaBundle(all);
    INFO(bundle->problem());
    CHECK(bundle->problem().empty());
    CHECK(bundle->schemas().frozen());
    CHECK(rejected(*bundle, "dnd5e.house"));
    CHECK(rejected(*bundle, "class"));
    CHECK(rejected(*bundle, "Bad Id"));
    CHECK(rejected(*bundle, "coc.alien"));
    CHECK(rejected(*bundle, "coc.dangling"));
    CHECK(rejected(*bundle, "coc.dependent"));   // set aside because what it pointed at was set aside
    CHECK(rejected(*bundle, "coc.nofields"));
    CHECK(rejected(*bundle, "coc.groups"));
    CHECK(rejected(*bundle, "(no id)"));
    CHECK(bundle->rejectionOf("coc.alien")->reason.find("hologram") != std::string::npos);
    CHECK(bundle->rejectionOf("dnd5e.house")->reason.find("reserved") != std::string::npos);
    // the good ones are untouched, and the duplicate resolved to the later one
    CHECK(bundle->isUserSchema("coc.occupation"));
    CHECK(bundle->isUserSchema("coc.credit"));
    REQUIRE(bundle->schemas().find("coc.twice") != nullptr);
    CHECK(bundle->schemas().find("coc.twice")->label == "Second");
    CHECK(bundle->schemas().find("dnd5e.class.v2") != nullptr);   // and the built-ins

    // a person cannot shadow a built-in schema
    const auto shadow = buildAppSchemaBundle({OrderedJson::parse(R"({"id":"dnd5e.class.v2","fields":[]})")});
    CHECK(rejected(*shadow, "dnd5e.class.v2"));
    CHECK(shadow->schemas().find("dnd5e.class.v2")->fields.size() > 1);

    // size limits
    OrderedJson huge = OrderedJson::parse(R"({"id":"coc.huge","fields":[]})");
    for (int i = 0; i < 201; ++i) huge["fields"].push_back(OrderedJson::parse((R"({"id":"f)" + std::to_string(i) + R"(","kind":"text"})").c_str()));
    CHECK(rejected(*buildAppSchemaBundle({huge}), "coc.huge"));
}

TEST_CASE("requirement predicates are checked against the registry, and an unregistered one is an error, not a note",
          "[app][mechanics][requirements][acceptance]") {
    const auto bundle = buildAppSchemaBundle({});
    auto cls = [](const char* requirement) {
        return OrderedJson::parse((std::string(R"({"id":"c","name":"C","health":{"hitDie":8},"entryRequirements":)") + requirement + "}").c_str());
    };
    // registered, but only as something a person confirms
    ValidationReport ok = bundle->check("dnd5e.class.v2", cls(R"({"predicate":"ability_score_at_least","parameters":{"ability":"str","score":13}})"));
    CHECK(ok.empty());
    // a manual instruction is accepted anywhere
    CHECK(bundle
              ->check("dnd5e.class.v2",
                      cls(R"({"predicate":"grimoire.manual_instruction","description":"Be recommended by a veteran.","resolutionAuthority":"gm"})"))
              .empty());
    // not registered: refused, wherever it sits in the tree
    ValidationReport unknown = bundle->check("dnd5e.class.v2", cls(R"({"predicate":"all_of","combine":"all","children":[
        {"predicate":"has_feature","parameters":{"id":"x"}},{"predicate":"is_a_wizard"}]})"));
    bool flagged = false;
    for (const auto& i : unknown) {
        flagged = flagged || (i.severity == Severity::Error && i.category == ValidationCategory::Mechanic && i.path == "entryRequirements.children[1]" &&
                              i.message.find("is_a_wizard") != std::string::npos);
        INFO(i.path << ": " << i.message);
    }
    CHECK(flagged);
    // the root itself
    CHECK(errorAt(bundle->check("dnd5e.class.v2", cls(R"({"predicate":"all_of"})")), "entryRequirements"));
    // a node with neither predicate nor children
    CHECK(errorAt(bundle->check("dnd5e.class.v2", cls(R"({"combine":"all"})")), "entryRequirements"));
}

namespace {

// a trusted, automatic predicate that counts how often it is run
class CountingPredicate : public IMechanicExecutor {
public:
    explicit CountingPredicate(int* runs, bool answer) : runs_(runs), answer_(answer) {}
    Result<MechanicOutcome> evaluate(const OrderedJson&, const MechanicContext&) const override {
        ++*runs_;
        MechanicOutcome out;
        out.trace["met"] = answer_;
        return out;
    }

private:
    int* runs_;
    bool answer_;
};

struct PredicateWorld {
    FieldKindRegistry kinds;
    SchemaRegistry schemas{kinds};
    MechanicRegistry mechanics{schemas};
    int runs = 0;
    PredicateWorld() {
        addBuiltinFieldKinds(kinds);
        kinds.freeze();
        REQUIRE(addBuiltinMechanicSchemas(schemas).has_value());
        auto params = SchemaDefinition::fromJson(OrderedJson::parse(R"({"id":"test.score_params","fields":[
            {"id":"type","kind":"text"},{"id":"score","kind":"number","constraints":{"integer":true,"min":1,"max":30}}]})"));
        REQUIRE(params.has_value());
        REQUIRE(schemas.add(std::move(*params)).has_value());
        REQUIRE(schemas.freeze().has_value());
        REQUIRE(addBuiltinMechanics(mechanics).has_value());
        REQUIRE(addDnd5eRequirementPredicates(mechanics).has_value());
        auto automatic = [&](const char* name, bool answer, const char* paramSchema = "") {
            MechanicDescriptor d;
            d.operatorId = name;
            d.appliesToKind = kRequirementPredicateKind;
            d.support = MechanicSupport::Automatic;
            d.parameterSchemaId = paramSchema;
            REQUIRE(mechanics.add(d, std::make_unique<CountingPredicate>(&runs, answer)).has_value());
        };
        automatic("always", true);
        automatic("never", false);
        automatic("score_is", true, "test.score_params");
        REQUIRE(mechanics.freeze().has_value());
    }
    Result<RequirementResult> run(const char* tree) { return evaluateRequirement(OrderedJson::parse(tree), mechanics, MechanicContext{}); }
};

}   // namespace

TEST_CASE("an unchecked requirement predicate is never executed, and nothing runs before the whole tree is vetted",
          "[app][requirements][mechanics][acceptance]") {
    PredicateWorld w;

    // trusted predicates run, and the tree combines them
    auto met = w.run(R"({"predicate":"always"})");
    REQUIRE(met.has_value());
    CHECK(met->status == RequirementStatus::Met);
    CHECK(w.runs == 1);
    CHECK(w.run(R"({"predicate":"never"})")->status == RequirementStatus::NotMet);
    CHECK(w.run(R"({"combine":"all","children":[{"predicate":"always"},{"predicate":"never"}]})")->status == RequirementStatus::NotMet);
    CHECK(w.run(R"({"combine":"any","children":[{"predicate":"never"},{"predicate":"always"}]})")->status == RequirementStatus::Met);
    CHECK(w.run(R"({"combine":"not","children":[{"predicate":"never"}]})")->status == RequirementStatus::Met);

    // a manual predicate is never run: a person confirms it
    w.runs = 0;
    auto manual = w.run(R"({"combine":"all","children":[{"predicate":"always"},{"predicate":"has_feature","parameters":{"id":"x"}}]})");
    REQUIRE(manual.has_value());
    CHECK(manual->status == RequirementStatus::NeedsConfirmation);
    REQUIRE(manual->pending.size() == 1);
    CHECK(manual->pending[0].find("children[1]") != std::string::npos);
    CHECK(w.runs == 1);   // only the trusted one
    // ...and it does not decide an "any" that something else already settles
    CHECK(w.run(R"({"combine":"any","children":[{"predicate":"has_feature"},{"predicate":"always"}]})")->status == RequirementStatus::Met);
    CHECK(w.run(R"({"combine":"all","children":[{"predicate":"has_feature"},{"predicate":"never"}]})")->status == RequirementStatus::NotMet);

    // an unregistered predicate anywhere refuses the whole tree BEFORE any predicate ran, even one listed earlier
    w.runs = 0;
    auto refused = w.run(R"({"combine":"all","children":[{"predicate":"always"},{"predicate":"always"},{"predicate":"is_a_wizard"}]})");
    REQUIRE_FALSE(refused.has_value());
    CHECK(refused.error().code == ErrorCode::UnsupportedCapability);
    CHECK(refused.error().message.find("is_a_wizard") != std::string::npos);
    CHECK(refused.error().path == "children[2].predicate");
    CHECK(w.runs == 0);

    // so do bad parameters, a node that says nothing, an unknown combiner, and nesting past the limit
    CHECK_FALSE(w.run(R"({"predicate":"score_is","score":99})").has_value());
    CHECK(w.run(R"({"predicate":"score_is","score":12})").has_value());
    CHECK_FALSE(w.run(R"({"combine":"all"})").has_value());
    CHECK_FALSE(w.run(R"({"predicate":"always","combine":"xor"})").has_value());
    CHECK_FALSE(w.run(R"({"combine":"not","children":[{"predicate":"always"},{"predicate":"never"}]})").has_value());
    CHECK_FALSE(w.run(R"([1])").has_value());
    std::string deep = R"({"predicate":"always"})";
    for (int i = 0; i < 40; ++i) deep = R"({"combine":"all","children":[)" + deep + "]}";
    w.runs = 0;
    CHECK_FALSE(w.run(deep.c_str()).has_value());
    CHECK(w.runs == 0);
}

TEST_CASE("a form edits a record through its schema and leaves everything else exactly as it was", "[app][form][schema][acceptance]") {
    const auto bundle = buildAppSchemaBundle(cocSchemas());
    auto blank = FormDocument::blankRecord(*bundle, "coc.occupation", "antiquarian");
    REQUIRE(blank.has_value());
    CHECK(blank->at("id") == "antiquarian");
    CHECK(blank->contains("name"));
    CHECK(blank->at("era") == "1920s");   // first option
    CHECK(blank->at("credit") == OrderedJson::parse(R"({"min":0,"max":0})"));
    CHECK(blank->at("skills") == OrderedJson::parse("[]"));
    CHECK_FALSE(blank->contains("income"));   // optional: starts absent
    CHECK_FALSE(blank->contains("restricted"));
    CHECK(FormDocument::blankRecord(*bundle, "nothing.here", "x").has_value() == false);

    // a record that holds members the schema does not list, at the top and inside
    OrderedJson record = *blank;
    record["futureMember"] = OrderedJson::parse(R"({"a":[1,2,{"b":null}],"c":1.50})");
    record["credit"]["house"] = "kept";
    FormDocument form(bundle, "coc.occupation", record);
    CHECK(form.extraMemberCount() == 1);
    CHECK(form.labelOf("coc.occupation") == "Occupation");

    // describing
    const auto fields = form.fieldsOf("coc.occupation");
    REQUIRE(fields.size() == 10);
    CHECK(fields[0].id == "name");
    CHECK(fields[0].label == "Name");
    CHECK(fields[1].label == "era");   // no label: the id
    CHECK(fields[1].constraints["options"].size() == 2);
    CHECK(fields[4].optional);
    REQUIRE(form.fieldAt("credit.max").has_value());
    CHECK(form.fieldAt("credit.max")->kind == "number");
    CHECK_FALSE(form.fieldAt("credit.nope").has_value());
    CHECK_FALSE(form.fieldAt("futureMember").has_value());   // not part of the form: it cannot be edited through it

    // writing scalars
    REQUIRE(form.set("name", "Antiquarian").has_value());
    REQUIRE(form.set("era", "modern").has_value());
    REQUIRE(form.setNumberText("credit.min", "30").has_value());
    REQUIRE(form.setNumberText("credit.max", "70").has_value());
    CHECK(form.textAt("credit.max") == "70");
    CHECK(form.at("credit.max")->is_number_integer());
    CHECK_FALSE(form.set("nope", "x").has_value());
    CHECK_FALSE(form.set("credit.min.deeper", "x").has_value());
    CHECK_FALSE(form.set("skills[3]", "x").has_value());

    // text that is not a number is not stored, is remembered, and blocks until fixed
    auto bad = form.setNumberText("credit.min", "thirty");
    REQUIRE_FALSE(bad.has_value());
    CHECK(form.textAt("credit.min") == "30");
    CHECK(form.pendingTextAt("credit.min") == "thirty");
    CHECK(errorAt(form.check(), "credit.min"));
    REQUIRE(form.setNumberText("credit.min", "31").has_value());
    CHECK(form.pendingTextAt("credit.min").empty());
    CHECK_FALSE(errorAt(form.check(), "credit.min"));
    CHECK_FALSE(form.setNumberText("credit.min", "").has_value());   // required: cannot be blanked
    CHECK(form.textAt("credit.min") == "31");

    // lists: add, edit, uniqueness, remove, reorder; the schema's own limits show up as diagnostics at the field
    CHECK(errorAt(form.check(), "skills"));   // minItems 1
    REQUIRE(form.append("skills").has_value());
    REQUIRE(form.append("skills").has_value());
    CHECK(form.sizeAt("skills") == 2);
    REQUIRE(form.set("skills[0].skill", "Library Use").has_value());
    REQUIRE(form.set("skills[1].skill", "Library Use").has_value());
    CHECK(errorAt(form.check(), "skills[1].skill"));   // duplicate
    REQUIRE(form.set("skills[1].skill", "History").has_value());
    REQUIRE(form.add("skills[1].points").has_value());
    REQUIRE(form.setNumberText("skills[1].points", "250").has_value());
    CHECK(errorAt(form.check(), "skills[1].points"));   // max 100
    REQUIRE(form.setNumberText("skills[1].points", "").has_value());   // optional: blanking removes it
    CHECK_FALSE(form.at("skills[1].points") != nullptr);
    REQUIRE(form.move("skills", 1, 0).has_value());
    CHECK(form.textAt("skills[0].skill") == "History");
    REQUIRE(form.erase("skills[0]").has_value());
    CHECK(form.sizeAt("skills") == 1);

    // optional members: add a blank one, then take it away
    REQUIRE(form.add("restricted").has_value());
    CHECK(form.at("restricted")->is_boolean());
    CHECK_FALSE(form.add("restricted").has_value());   // already there
    REQUIRE(form.set("restricted", true).has_value());
    REQUIRE(form.erase("restricted").has_value());
    CHECK(form.at("restricted") == nullptr);

    // fixed or choice: both forms, the record's own choices
    REQUIRE(form.add("income").has_value());
    CHECK(form.at("income")->contains("fixed"));
    REQUIRE(form.set("income.fixed", 40).has_value());
    CHECK(form.check().empty());
    REQUIRE(form.set("income", OrderedJson::parse(R"({"choiceId":"pay"})")).has_value());
    CHECK(errorUnder(form.check(), "income"));
    CHECK(form.choiceIds().empty());
    REQUIRE(form.append("choices").has_value());
    REQUIRE(form.set("choices[0].id", "pay").has_value());
    REQUIRE(form.set("choices[0].output.kind", "number").has_value());
    REQUIRE(form.set("choices[0].output.constraints", OrderedJson::parse(R"({"integer":true,"min":0,"max":9})")).has_value());
    CHECK(form.choiceIds() == std::vector<std::string>{"pay"});
    CHECK(form.check().empty());
    REQUIRE(form.set("choices[0].output.constraints", OrderedJson::parse(R"({"integer":true,"min":-5})")).has_value());
    CHECK(errorUnder(form.check(), "income"));

    // opaque: any JSON, or a clear refusal that leaves the stored value alone
    REQUIRE(form.add("notes").has_value());
    REQUIRE(form.setRaw("notes", R"({"free":["form",1]})").has_value());
    CHECK(*form.at("notes") == OrderedJson::parse(R"({"free":["form",1]})"));
    REQUIRE_FALSE(form.setRaw("notes", "{oops").has_value());
    CHECK(*form.at("notes") == OrderedJson::parse(R"({"free":["form",1]})"));
    CHECK(errorAt(form.check(), "notes"));
    REQUIRE(form.setRaw("notes", "null").has_value());
    CHECK_FALSE(errorAt(form.check(), "notes"));

    // a formula field keeps numbers as numbers and expressions as text
    REQUIRE(form.add("formula").has_value());
    REQUIRE(form.setNumberText("formula", "12").has_value());
    CHECK(form.at("formula")->is_number_integer());
    REQUIRE(form.setNumberText("formula", "2d6 + 3").has_value());
    CHECK(form.at("formula")->is_string());
    REQUIRE(form.setNumberText("formula", "2d6 +").has_value());
    CHECK(errorAt(form.check(), "formula"));   // stored as typed; the check says what is wrong
    REQUIRE(form.erase("formula").has_value());

    // a requirement tree the schema marks as mechanics: unknown predicates are caught here too
    REQUIRE(form.add("prerequisite").has_value());
    REQUIRE(form.set("prerequisite.predicate", "is_a_wizard").has_value());
    CHECK(errorAt(form.check(), "prerequisite"));
    REQUIRE(form.set("prerequisite.predicate", "has_feature").has_value());
    CHECK_FALSE(errorAt(form.check(), "prerequisite"));

    // and through all of that the members the form does not know are byte for byte what they were
    CHECK(form.record().at("futureMember").dump() == record.at("futureMember").dump());
    CHECK(form.record().at("credit").at("house") == "kept");
    CHECK(form.extraMemberCount() == 1);
}

namespace {

struct Libraries {
    HomebrewStore from{":memory:"};
    HomebrewStore to{":memory:"};
};

HomebrewRecord recordOf(const char* type, const OrderedJson& json, const char* ruleset = "coc7e") {
    HomebrewRecord r;
    r.type = type;
    r.id = json.value("id", std::string());
    r.name = json.value("name", r.id);
    r.rulesetId = ruleset;
    r.json = json;
    return r;
}

const char* const kGood = R"({"id":"antiquarian","name":"Antiquarian","era":"1920s","credit":{"min":30,"max":70},
    "skills":[{"skill":"Library Use","points":40},{"skill":"History"}],"unlisted":{"keep":["me",1.50]}})";

PackagePreview previewWith(const std::string& text, const std::vector<OrderedJson>& installed, bool useChecks = true) {
    auto nothingLocal = [](const std::string&, const std::string&) -> std::optional<OrderedJson> { return std::nullopt; };
    auto nobody = [](const std::string&, const std::string&) { return false; };
    if (!useChecks) return previewPackage(text, {"dnd5e-2014"}, nothingLocal, nobody);
    const AppGenericChecks checks = appGenericChecks(text, installed);
    return previewPackage(text, {"dnd5e-2014"}, nothingLocal, nobody, checks.check, checks.described);
}

std::string exportOf(const std::vector<HomebrewRecord>& records) {
    PackageMeta meta;
    meta.name = "Mixed";
    meta.nowMs = 1700000000000;
    return exportPackage(records, meta);
}

std::string schemaRecordsPack(const std::vector<const char*>& schemaJson, const std::vector<HomebrewRecord>& more) {
    std::vector<HomebrewRecord> all;
    for (const char* s : schemaJson) {
        const OrderedJson j = OrderedJson::parse(s);
        all.push_back(recordOf(kSchemaRecordType, j));
    }
    for (const auto& r : more) all.push_back(r);
    return exportOf(all);
}

}   // namespace

TEST_CASE("a package that defines a new category and fills it passes the real import checks as a whole", "[app][import][schema][acceptance]") {
    const std::string pack = schemaRecordsPack({kCredit, kPick, kOccupation}, {recordOf("coc.occupation", OrderedJson::parse(kGood))});

    const PackagePreview preview = previewWith(pack, {});
    CHECK(preview.blocking.empty());
    CHECK(preview.entries.size() == 4);
    for (const auto& issue : preview.issues) CHECK(issue.code != "package_unchecked_generic");   // it WAS checked

    // the record breaks the schema the package itself brings: refused, with the path
    const char* broken = R"({"id":"bad","name":"Bad","era":"1890s","credit":{"min":30,"max":170},"skills":[]})";
    const PackagePreview refused = previewWith(schemaRecordsPack({kCredit, kPick, kOccupation}, {recordOf("coc.occupation", OrderedJson::parse(broken))}), {});
    REQUIRE_FALSE(refused.blocking.empty());
    std::string all;
    for (const auto& line : refused.blocking) all += line + "\n";
    INFO(all);
    CHECK(all.find("era") != std::string::npos);
    CHECK(all.find("credit.max") != std::string::npos);
    CHECK(all.find("skills") != std::string::npos);

    // the same record against the schema already installed (the package carries only the record)
    const std::string recordsOnly = exportOf({recordOf("coc.occupation", OrderedJson::parse(kGood))});
    CHECK(previewWith(recordsOnly, cocSchemas()).blocking.empty());
    CHECK_FALSE(previewWith(exportOf({recordOf("coc.occupation", OrderedJson::parse(broken))}), cocSchemas()).blocking.empty());

    // a schema that cannot be used blocks the import, and so do the records that depended on it
    const char* alien = R"({"id":"coc.alien","rulesetId":"coc7e","fields":[{"id":"x","kind":"hologram"}]})";
    const PackagePreview alienPack =
        previewWith(schemaRecordsPack({alien}, {recordOf("coc.alien", OrderedJson::parse(R"({"id":"a1","name":"A1","x":1})"))}), {});
    REQUIRE_FALSE(alienPack.blocking.empty());
    std::string alienText;
    for (const auto& line : alienPack.blocking) alienText += line + "\n";
    CHECK(alienText.find("hologram") != std::string::npos);

    // a package cannot ship a schema over a built-in one
    const PackagePreview shadow = previewWith(schemaRecordsPack({R"({"id":"dnd5e.class.v2","fields":[]})"}, {}), {});
    CHECK_FALSE(shadow.blocking.empty());
}

TEST_CASE("a type no schema describes is carried untouched and disclosed, as before", "[app][import][generic]") {
    const std::string pack = exportOf(
        {recordOf("playbook", OrderedJson::parse(R"({"id":"hb_trickster","name":"The Trickster","moves":["bluff"],"future":{"x":1}})"), "dnd5e-2014")});
    const PackagePreview preview = previewWith(pack, cocSchemas());
    CHECK(preview.blocking.empty());
    REQUIRE(preview.entries.size() == 1);
    bool disclosed = false;
    for (const auto& i : preview.issues) disclosed = disclosed || i.code == "package_unchecked_generic";
    CHECK(disclosed);
    CHECK(preview.entries[0].item.at("future") == OrderedJson::parse(R"({"x":1})"));   // preserved, never interpreted
}

TEST_CASE("a new category is created, saved, reopened, exported and imported with no code for it", "[app][form][import][acceptance]") {
    Libraries libs;
    // the category is a record in the library, like any other content
    libs.from.save(kSchemaRecordType, OrderedJson::parse(kCredit));
    libs.from.save(kSchemaRecordType, OrderedJson::parse(kPick));
    libs.from.save(kSchemaRecordType, OrderedJson::parse(kOccupation));
    auto installedSchemas = [](HomebrewStore& store) {
        std::vector<OrderedJson> out;
        for (const auto& r : store.list(kSchemaRecordType)) out.push_back(r.json);
        return out;
    };
    const auto bundle = buildAppSchemaBundle(installedSchemas(libs.from));
    REQUIRE(bundle->rejected().empty());

    // create: a blank record, filled in through the form, checked clean, saved
    auto blank = FormDocument::blankRecord(*bundle, "coc.occupation", "dilettante");
    REQUIRE(blank.has_value());
    OrderedJson seeded = *blank;
    seeded["unlisted"] = OrderedJson::parse(R"({"keep":["me",1.50]})");
    FormDocument form(bundle, "coc.occupation", seeded);
    REQUIRE(form.set("name", "Dilettante").has_value());
    REQUIRE(form.setNumberText("credit.min", "50").has_value());
    REQUIRE(form.setNumberText("credit.max", "99").has_value());
    REQUIRE(form.append("skills").has_value());
    REQUIRE(form.set("skills[0].skill", "Charm").has_value());
    CHECK(form.check().empty());
    libs.from.save("coc.occupation", form.record());

    // reopen from the library: identical
    const auto reopened = libs.from.load("coc.occupation", "dilettante");
    REQUIRE(reopened.has_value());
    CHECK(reopened->json.dump() == form.record().dump());
    FormDocument again(bundle, "coc.occupation", reopened->json);
    REQUIRE(again.setNumberText("credit.min", "55").has_value());
    libs.from.save("coc.occupation", again.record());
    CHECK(libs.from.load("coc.occupation", "dilettante")->json.at("credit").at("min") == 55);
    CHECK(libs.from.load("coc.occupation", "dilettante")->json.at("unlisted") == OrderedJson::parse(R"({"keep":["me",1.50]})"));

    // export: the category and its record travel together, in genericDefinitions
    const std::string pack = exportPackage(libs.from.list(), PackageMeta{});
    const auto doc = nlohmann::json::parse(pack);
    REQUIRE(doc.contains("genericDefinitions"));
    CHECK(doc["genericDefinitions"].size() == 4);
    CHECK_FALSE(doc["homebrew"].contains("coc.occupation"));

    // import into a library that has never heard of the category, through the real review
    HomebrewStoreRegistry registry(
        libs.to, [](const std::string&, const std::string&) { return false; },
        [](const std::string&, const std::string&) { return std::vector<std::string>{}; });
    const AppGenericChecks checks = appGenericChecks(pack, installedSchemas(libs.to));
    ImportReview review(pack, {"dnd5e-2014"}, registry, testsupport::copyIds(), checks.check, checks.described);
    CHECK(review.preview().blocking.empty());
    const auto done = review.confirm();
    CHECK(done.outcome == ImportReview::Outcome::Committed);
    CHECK(libs.to.list(kSchemaRecordType).size() == 3);
    const auto arrived = libs.to.load("coc.occupation", "dilettante");
    REQUIRE(arrived.has_value());
    CHECK(arrived->json.dump() == libs.from.load("coc.occupation", "dilettante")->json.dump());   // byte for byte, unknown member included

    // and the destination now opens it with the same form
    const auto destination = buildAppSchemaBundle(installedSchemas(libs.to));
    CHECK(destination->rejected().empty());
    FormDocument opened(destination, "coc.occupation", arrived->json);
    CHECK(opened.check().empty());
    CHECK(opened.textAt("name") == "Dilettante");
}

TEST_CASE("exporting a record of a defined category carries its definition, and the shapes the definition uses", "[app][export][schema]") {
    HomebrewStore store(":memory:");
    OrderedJson credit = OrderedJson::parse(kCredit), pick = OrderedJson::parse(kPick), occupation = OrderedJson::parse(kOccupation);
    credit["part"] = true;
    pick["part"] = true;
    store.save(kSchemaRecordType, credit);
    store.save(kSchemaRecordType, pick);
    store.save(kSchemaRecordType, occupation);
    store.save("coc.occupation", OrderedJson::parse(kGood));
    auto local = [&](const std::string& type, const std::string& id) -> std::optional<OrderedJson> {
        auto r = store.load(type, id);
        return r ? std::optional<OrderedJson>(r->json) : std::nullopt;
    };
    // asking for the one record brings the category and both shapes, tagged as dependencies, and warns about nothing
    const ExportPlan plan = planExport({{"coc.occupation", "antiquarian"}}, local, nullptr);
    CHECK(plan.selected.size() == 1);
    REQUIRE(plan.dependencies.size() == 3);
    std::set<std::string> ids;
    for (const auto& [type, id] : plan.dependencies) {
        CHECK(type == kSchemaRecordType);
        ids.insert(id);
    }
    CHECK(ids == std::set<std::string>{"coc.credit", "coc.skill_pick", "coc.occupation"});
    CHECK(plan.warnings.empty());   // std.* and dnd5e.* schemas are the application's own and are never asked for
    // a record whose category was deleted says so
    store.remove(kSchemaRecordType, "coc.occupation");
    const ExportPlan orphan = planExport({{"coc.occupation", "antiquarian"}}, local, nullptr);
    CHECK_FALSE(orphan.warnings.empty());
}

// ── MIG-019: a package can declare a ruleset ─────────────────────────────────────────────────────────────────────────────────

namespace {

const char* const kStarfall = R"({"id":"starfall-1","label":"Starfall","gameId":"starfall","gameLabel":"Starfall RPG","accent":"rules",
    "terminology":{"origin":"Homeworld","origins":"homeworlds"},"creationStages":[{"id":"basics","label":"Crew member"}]})";

std::string blockingText(const PackagePreview& p) {
    std::string all;
    for (const auto& line : p.blocking) all += line + "\n";
    return all;
}

}   // namespace

TEST_CASE("a package can declare a ruleset, and the declaration is checked as one", "[app][import][ruleset][mig019]") {
    const PackagePreview good = previewWith(exportOf({recordOf("ruleset", OrderedJson::parse(kStarfall), "")}), {});
    CHECK(good.blocking.empty());
    REQUIRE(good.entries.size() == 1);
    CHECK(good.entries[0].type == "ruleset");
    for (const auto& issue : good.issues) CHECK(issue.code != "package_unchecked_generic");   // it was checked, not just carried

    // what the declaration needs: said with the field
    const PackagePreview noLabel = previewWith(exportOf({recordOf("ruleset", OrderedJson::parse(R"({"id":"starfall-2","gameId":"starfall"})"), "")}), {});
    REQUIRE_FALSE(noLabel.blocking.empty());
    CHECK(blockingText(noLabel).find("label") != std::string::npos);
    const PackagePreview badStage = previewWith(
        exportOf({recordOf("ruleset", OrderedJson::parse(R"({"id":"starfall-3","label":"S","gameId":"g","creationStages":[{"label":"No id"}]})"), "")}), {});
    CHECK_FALSE(badStage.blocking.empty());

    // a declaration cannot take the id of a ruleset this build ships
    const PackagePreview hijack =
        previewWith(exportOf({recordOf("ruleset", OrderedJson::parse(R"({"id":"dnd5e-2014","label":"Not D&D","gameId":"dnd"})"), "")}), {});
    REQUIRE_FALSE(hijack.blocking.empty());
    CHECK(blockingText(hijack).find("dnd5e-2014") != std::string::npos);

    // and a category cannot be called "ruleset"
    const PackagePreview category = previewWith(schemaRecordsPack({R"({"id":"ruleset","fields":[]})"}, {}), {});
    CHECK_FALSE(category.blocking.empty());
}
