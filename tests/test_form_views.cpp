// MIG-026 (ADR-008, UX-001 to UX-004): a field says which view first shows it; a view shows what it should and says what it hides; looking never changes
// the record. On an invented category (a starship's reactor) so that nothing here is D&D.
#include "core/app/AppSchemas.h"
#include "core/schema/FormDocument.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

const char* const kReactor = R"({"id":"star.reactor","rulesetId":"starfall","label":"Reactor","fields":[
    {"id":"name","kind":"text","label":"Name"},
    {"id":"output","kind":"number","constraints":{"integer":true,"min":0,"max":100}},
    {"id":"coolant","kind":"enum","constraints":{"options":["water","helium"],"level":"advanced"}},
    {"id":"overdrive","kind":"boolean","constraints":{"level":"advanced"}},
    {"id":"ceiling","kind":"number","constraints":{"integer":true,"min":1,"max":500,"level":"expert"}},
    {"id":"notes","kind":"text","constraints":{"optional":true,"level":"expert"}}]})";

FormDocument reactor(const OrderedJson& record) { return FormDocument(buildAppSchemaBundle({OrderedJson::parse(kReactor)}), "star.reactor", record); }

OrderedJson aBlank() {
    const auto bundle = buildAppSchemaBundle({OrderedJson::parse(kReactor)});
    auto blank = FormDocument::blankRecord(*bundle, "star.reactor", "r1");
    REQUIRE(blank.has_value());
    return *blank;
}

} // namespace

TEST_CASE("a field names the view it first appears in, and a wrong name is refused with the field", "[form][views][mig026]") {
    const auto bundle = buildAppSchemaBundle({OrderedJson::parse(kReactor)});
    REQUIRE_FALSE(bundle->rejectionOf("star.reactor"));
    const auto fields = reactor(aBlank()).fieldsOf("star.reactor");
    REQUIRE(fields.size() == 6);
    CHECK(fields[0].level == "basic");   // none said: basic
    CHECK(fields[2].level == "advanced");
    CHECK(fields[4].level == "expert");

    const auto wrong = buildAppSchemaBundle(
        {OrderedJson::parse(R"({"id":"star.bad","rulesetId":"starfall","fields":[{"id":"x","kind":"text","constraints":{"level":"wizard"}}]})")});
    REQUIRE(wrong->rejectionOf("star.bad") != nullptr);
    CHECK(wrong->rejectionOf("star.bad")->reason.find("level") != std::string::npos);
}

TEST_CASE("each view shows its own fields and those of the views before it", "[form][views][mig026]") {
    const auto fields = reactor(aBlank()).fieldsOf("star.reactor");
    auto shown = [&](const char* view) {
        std::vector<std::string> ids;
        for (const auto& f : fields)
            if (shownIn(f, view)) ids.push_back(f.id);
        return ids;
    };
    CHECK(shown("basic") == std::vector<std::string>{"name", "output"});
    CHECK(shown("advanced") == std::vector<std::string>{"name", "output", "coolant", "overdrive"});
    CHECK(shown("expert").size() == 6);   // all of them
    CHECK(shown("nonsense") == shown("basic"));   // a view nobody named is the plainest
}

TEST_CASE("a setting in use out of sight is reported by the view that hides it, and by no other", "[form][views][mig026]") {
    OrderedJson record = aBlank();
    CHECK(reactor(record).hiddenInUse("basic").empty());   // a blank record hides nothing that is set

    record["overdrive"] = true;
    record["coolant"] = "helium";
    record["notes"] = "ran hot in the trial";
    FormDocument form = reactor(record);
    CHECK(form.hiddenInUse("basic") == std::vector<std::string>{"coolant", "overdrive", "notes"});
    CHECK(form.hiddenInUse("advanced") == std::vector<std::string>{"notes"});
    CHECK(form.hiddenInUse("expert").empty());

    // looking changes nothing, in any order, and the values are as they were (UX-003)
    const std::string before = form.record().dump();
    for (const char* view : {"basic", "expert", "advanced", "basic"}) (void)form.hiddenInUse(view);
    CHECK(form.record().dump() == before);
}

TEST_CASE("a hidden field still counts in the record's problems, so a simple view cannot hide that the record is wrong", "[form][views][mig026]") {
    OrderedJson record = aBlank();
    record["ceiling"] = 9999;   // an expert field, out of its own limit
    FormDocument form = reactor(record);
    bool ceilingProblem = false;
    for (const auto& issue : form.check()) ceilingProblem = ceilingProblem || (issue.severity == Severity::Error && issue.path.rfind("ceiling", 0) == 0);
    CHECK(ceilingProblem);   // validation is the same whatever the view (UX-002)
    CHECK(form.hiddenInUse("basic") == std::vector<std::string>{"ceiling"});
}
