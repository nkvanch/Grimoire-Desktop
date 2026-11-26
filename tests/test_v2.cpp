// The v2 race and class shapes and the migration between v1 and v2, on records no shipped fixture contains: formula hit
// points, several casting systems, structured equipment, requirements, parents, player-chosen values. (Every real record is
// covered by the parity test in test_homebrew.cpp.)
#include "core/ruleset/dnd5e/homebrew/BuiltInCategories.h"
#include "core/homebrew/GenericPackage.h"
#include "core/storage/HomebrewLibrary.h"
#include "core/schema/ChoiceOutputs.h"
#include "core/ruleset/dnd5e/Dnd5eSchemasV2.h"
#include "core/schema/Mechanics.h"
#include "core/ruleset/dnd5e/Migration.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

struct World {
    FieldKindRegistry kinds;
    SchemaRegistry schemas{kinds};
    MechanicRegistry mechanics{schemas};
    World() {
        addBuiltinFieldKinds(kinds);
        kinds.freeze();
        REQUIRE(addBuiltinMechanicSchemas(schemas).has_value());
        REQUIRE(addDnd5eV2Schemas(schemas).has_value());
        REQUIRE(schemas.freeze().has_value());
        REQUIRE(addBuiltinMechanics(mechanics).has_value());
        REQUIRE(addDnd5eRequirementPredicates(mechanics).has_value());
        REQUIRE(mechanics.freeze().has_value());
    }

    Definition define(const char* type, const OrderedJson& record) const {
        Definition d;
        d.id = record.value("id", std::string());
        d.schemaId = dnd5eV2SchemaIdFor(type);
        d.properties = record;
        return d;
    }
    ValidationReport check(const char* type, const char* json, std::function<bool(const std::string&, const std::string&)> exists = nullptr) const {
        const OrderedJson record = OrderedJson::parse(json);
        return schemas.validateDefinition(define(type, record), std::move(exists), choiceLookupFor(record));
    }
};

std::string describe(const ValidationReport& report) {
    std::string out;
    for (const auto& i : report) out += "\n  " + i.path + ": " + i.message;
    return out.empty() ? " (no issues)" : out;
}

bool errorUnder(const ValidationReport& report, const std::string& prefix) {
    for (const auto& i : report)
        if (i.severity == Severity::Error && i.path.rfind(prefix, 0) == 0) return true;
    return false;
}

bool refused(const Result<OrderedJson>& r, const std::string& wordInMessage) {
    return !r.has_value() && r.error().message.find(wordInMessage) != std::string::npos;
}

} // namespace

TEST_CASE("hit points: a fixed number, a formula and nothing at all are three different statements", "[schema][v2][acceptance]") {
    World w;
    auto cls = [](const char* health) { return std::string(R"({"id":"c","name":"C","health":)") + health + "}"; };

    CHECK(w.check("class", cls(R"({"hitDie":8})").c_str()).empty());   // nothing: the app's own hit-point rule applies
    CHECK(w.check("class", cls(R"({"hitDie":8,"startingHp":{"fixed":12}})").c_str()).empty());
    CHECK(w.check("class", cls(R"({"hitDie":8,"startingHp":{"fixed":"8 + con_modifier"},"hpPerLevel":{"fixed":"1d8 + con_modifier"}})").c_str()).empty());

    auto report = w.check("class", cls(R"({"hitDie":8,"startingHp":{"fixed":"8 +"}})").c_str());
    INFO(describe(report));
    CHECK(errorUnder(report, "health.startingHp"));   // a formula that does not parse
    report = w.check("class", cls(R"({"hitDie":8,"hpPerLevel":{"fixed":"5 + wis_modifier"}})").c_str());
    INFO(describe(report));
    CHECK(errorUnder(report, "health.hpPerLevel"));   // a variable the formula may not use
    report = w.check("class", cls(R"({"hitDie":8,"startingHp":{"fixed":0}})").c_str());
    CHECK(errorUnder(report, "health.startingHp"));   // below the minimum
    report = w.check("class", cls(R"({"hitDie":"d8"})").c_str());
    CHECK(errorUnder(report, "health.hitDie"));

    // v1 has no way to say it, so v2 content that does cannot go back; and a v1 class never gains it
    const auto fixedHp = OrderedJson::parse(R"({"id":"c","name":"C","health":{"hitDie":8,"startingHp":{"fixed":12}}})");
    CHECK(refused(downgradeToV1("class", fixedHp), "hit-point mode"));
    const auto formulaHp = OrderedJson::parse(R"({"id":"c","name":"C","health":{"hitDie":8,"hpPerLevel":{"fixed":"1d8 + con_modifier"}}})");
    CHECK(refused(downgradeToV1("class", formulaHp), "hit-point mode"));
    const auto up = migrateToV2("class", OrderedJson::parse(R"({"id":"c","name":"C","hitDie":10,"hpAbility":"cha"})"));
    REQUIRE(up.has_value());
    CHECK(up->at("health") == OrderedJson::parse(R"({"hitDie":10,"hpAbility":"cha"})"));
}

TEST_CASE("a fixed value and a player's choice are checked against the same contract", "[schema][v2][acceptance]") {
    World w;
    auto cls = [](const char* ability, const char* choices) {
        return std::string(R"({"id":"c","name":"C","health":{"hitDie":8},"casting":[{"id":"a","ability":)") + ability + "}]," + choices + "}";
    };
    const char* pick = R"("choices":[{"id":"pick","output":{"kind":"enum","constraints":{"options":["int","wis"]}}}])";

    CHECK(w.check("class", cls(R"({"fixed":"wis"})", R"("choices":[])").c_str()).empty());
    CHECK(w.check("class", cls(R"({"choiceId":"pick"})", pick).c_str()).empty());

    // fixed value outside the field's own vocabulary
    CHECK(errorUnder(w.check("class", cls(R"({"fixed":"luck"})", R"("choices":[])").c_str()), "casting[0].ability"));
    // the choice does not exist
    auto report = w.check("class", cls(R"({"choiceId":"nope"})", pick).c_str());
    INFO(describe(report));
    CHECK(errorUnder(report, "casting[0].ability"));
    CHECK(errorUnder(w.check("class", cls(R"({"choiceId":"pick"})", R"("choices":[])").c_str()), "casting[0].ability"));
    // it exists but could hand back something the field does not accept
    const char* tooWide = R"("choices":[{"id":"pick","output":{"kind":"enum","constraints":{"options":["int","luck"]}}}])";
    const char* wrongKind = R"("choices":[{"id":"pick","output":{"kind":"text"}}])";
    const char* numeric = R"("choices":[{"id":"pick","output":{"kind":"number"}}])";
    CHECK(errorUnder(w.check("class", cls(R"({"choiceId":"pick"})", tooWide).c_str()), "casting[0].ability"));
    CHECK(errorUnder(w.check("class", cls(R"({"choiceId":"pick"})", wrongKind).c_str()), "casting[0].ability"));
    CHECK(errorUnder(w.check("class", cls(R"({"choiceId":"pick"})", numeric).c_str()), "casting[0].ability"));
    // both at once, or neither
    CHECK(errorUnder(w.check("class", cls(R"({"fixed":"wis","choiceId":"pick"})", pick).c_str()), "casting[0].ability"));
    CHECK(errorUnder(w.check("class", cls(R"({})", pick).c_str()), "casting[0].ability"));

    // the same holds for a race's size and languages
    const char* race = R"({"id":"r","name":"R","features":[],"size":{"choiceId":"s"},"choices":[
        {"id":"s","output":{"kind":"enum","constraints":{"options":["Small","Medium"]}}}]})";
    CHECK(w.check("race", race).empty());
    const char* raceBad = R"({"id":"r","name":"R","features":[],"size":{"choiceId":"s"},"choices":[
        {"id":"s","output":{"kind":"enum","constraints":{"options":["Small","Colossal"]}}}]})";
    CHECK(errorUnder(w.check("race", raceBad), "size"));
    CHECK(w.check("race", R"({"id":"r","name":"R","features":[],"size":{"fixed":"Large"},"languages":{"fixed":["Common","Elvish"]}})").empty());
    CHECK(errorUnder(w.check("race", R"({"id":"r","name":"R","features":[],"size":{"fixed":"Colossal"}})"), "size"));
    CHECK(errorUnder(w.check("race", R"({"id":"r","name":"R","features":[],"languages":{"fixed":"Common"}})"), "languages"));
}

TEST_CASE("a class may have several casting systems, each with its own stable id", "[schema][v2]") {
    World w;
    const char* two = R"({"id":"c","name":"C","health":{"hitDie":8},"casting":[
        {"id":"arcane","style":"full","ability":{"fixed":"int"},"learningModel":"spellbook_prepared","startLevel":1},
        {"id":"pact","style":"pact","ability":{"fixed":"cha"},"learningModel":"known","ritualCasting":"known"}]})";
    const auto report = w.check("class", two);
    INFO(describe(report));
    CHECK(report.empty());

    const char* clash = R"({"id":"c","name":"C","health":{"hitDie":8},"casting":[{"id":"x"},{"id":"x"}]})";
    CHECK(errorUnder(w.check("class", clash), "casting[1].id"));
    CHECK(errorUnder(w.check("class", R"({"id":"c","name":"C","health":{"hitDie":8},"casting":[{"style":"full"}]})"), "casting[0].id"));
    CHECK(errorUnder(w.check("class", R"({"id":"c","name":"C","health":{"hitDie":8},"casting":[{"id":"x","style":"third"}]})"), "casting[0].style"));

    // v1 holds one unnamed system
    CHECK(refused(downgradeToV1("class", OrderedJson::parse(two)), "exactly one casting system"));
    CHECK(refused(downgradeToV1("class", OrderedJson::parse(R"({"id":"c","name":"C","health":{"hitDie":8},"casting":[{"id":"arcane"}]})")), "primary"));
}

TEST_CASE("a learning model the app does not implement can only be written down, never pretended", "[schema][v2][mechanics][acceptance]") {
    World w;
    auto cls = [](const char* learning) {
        return std::string(R"({"id":"c","name":"C","health":{"hitDie":8},"casting":[{"id":"primary","learningModel":"custom","customLearning":)") + learning +
               "}]}";
    };
    const OrderedJson manual =
        OrderedJson::parse(cls(R"({"type":"grimoire.manual_instruction","description":"Spells are learned from dreams.","resolutionAuthority":"gm"})").c_str());
    CHECK(w.schemas.validateDefinition(w.define("class", manual)).empty());
    const MechanicReport ok = checkMechanics(w.define("class", manual), w.schemas, w.mechanics);
    CHECK(ok.issues.empty());
    REQUIRE(ok.uses.size() == 1);
    CHECK(ok.uses[0].support == MechanicSupport::ManualOnly);
    CHECK(ok.uses[0].path == "casting[0].customLearning");

    // an operator nobody registered is an error, not a note
    const OrderedJson unknown = OrderedJson::parse(cls(R"({"type":"learn_from_dreams"})").c_str());
    const MechanicReport bad = checkMechanics(w.define("class", unknown), w.schemas, w.mechanics);
    REQUIRE_FALSE(bad.issues.empty());
    CHECK(bad.issues.front().severity == Severity::Error);
    CHECK(bad.issues.front().category == ValidationCategory::Mechanic);

    CHECK(refused(downgradeToV1("class", manual), "custom learning model"));
}

TEST_CASE("starting equipment can carry quantities, packages, alternatives and starting wealth", "[schema][v2]") {
    World w;
    const char* rich = R"({"id":"c","name":"C","health":{"hitDie":8},"startingEquipment":{
        "fixed":[{"item":"dagger","qty":2},{"item":"torch","qty":1}],
        "packages":[{"id":"burglar","label":"Burglar's pack","items":[{"item":"lantern","qty":1},{"item":"ball_bearings","qty":1}]}],
        "alternatives":[{"id":"weapon","label":"A weapon","choose":1,"options":[
            {"id":"a","items":[{"item":"rapier","qty":1}]},{"id":"b","items":[{"item":"shortsword","qty":1}]}]}],
        "wealth":"5d4 * 10"}})";
    const auto report = w.check("class", rich);
    INFO(describe(report));
    CHECK(report.empty());

    CHECK(errorUnder(w.check("class", R"({"id":"c","name":"C","health":{"hitDie":8},"startingEquipment":{"fixed":[{"item":"dagger","qty":0}]}})"),
                     "startingEquipment.fixed[0].qty"));
    const char* lonely = R"({"id":"c","name":"C","health":{"hitDie":8},"startingEquipment":{"alternatives":[
        {"id":"w","options":[{"id":"a","items":[]}]}]}})";
    CHECK(errorUnder(w.check("class", lonely), "startingEquipment.alternatives[0].options"));   // a choice of one is no choice
    CHECK(errorUnder(w.check("class", R"({"id":"c","name":"C","health":{"hitDie":8},"startingEquipment":{"wealth":"5d4 *"}})"), "startingEquipment.wealth"));

    CHECK(refused(downgradeToV1("class", OrderedJson::parse(rich)), "startingEquipment"));
    CHECK(refused(
        downgradeToV1("class", OrderedJson::parse(R"({"id":"c","name":"C","health":{"hitDie":8},"startingEquipment":{"fixed":[{"item":"dagger","qty":2}]}})")),
        "no quantities"));
}

TEST_CASE("requirements are a tree, and a parent must exist", "[schema][v2]") {
    World w;
    const char* tree = R"({"id":"c","name":"C","health":{"hitDie":8},"entryRequirements":{"predicate":"all_of","combine":"all","children":[
        {"predicate":"ability_score_at_least","parameters":{"ability":"str","score":13}},
        {"predicate":"any_of","combine":"any","children":[{"predicate":"has_feature","parameters":{"id":"a"}},{"predicate":"has_feature","parameters":{"id":"b"}}]}]},
        "multiclassEntryRequirements":{"predicate":"ability_score_at_least","parameters":{"ability":"dex","score":13}}})";
    const auto report = w.check("class", tree);
    INFO(describe(report));
    CHECK(report.empty());

    const char* noPredicate = R"({"id":"c","name":"C","health":{"hitDie":8},"entryRequirements":{"predicate":"all_of","children":[{"parameters":{}}]}})";
    CHECK(errorUnder(w.check("class", noPredicate), "entryRequirements.children[0]"));   // neither a predicate nor children: says nothing
    CHECK(errorUnder(w.check("class", R"({"id":"c","name":"C","health":{"hitDie":8},"entryRequirements":{"predicate":"p","combine":"xor"}})"),
                     "entryRequirements.combine"));

    // a requirement tree nested past the limit is refused, not followed
    std::string deep = R"({"predicate":"leaf"})";
    for (int i = 0; i < 40; ++i) deep = R"({"predicate":"p","children":[)" + deep + "]}";
    CHECK(errorUnder(w.check("class", (R"({"id":"c","name":"C","health":{"hitDie":8},"entryRequirements":)" + deep + "}").c_str()), "entryRequirements"));

    const char* variant = R"({"id":"c2","name":"C2","health":{"hitDie":8},"parentClass":"c"})";
    CHECK(w.check("class", variant).empty());   // no way to look: shape only
    auto knows = [](const std::string& schema, const std::string& id) { return schema == "dnd5e.class.v2" && id == "c"; };
    CHECK(w.check("class", variant, knows).empty());
    CHECK(errorUnder(w.check("class", R"({"id":"c2","name":"C2","health":{"hitDie":8},"parentClass":"ghost"})", knows), "parentClass"));
    auto knowsRace = [](const std::string& schema, const std::string& id) { return schema == "dnd5e.race.v2" && id == "r1"; };
    CHECK(errorUnder(w.check("race", R"({"id":"r2","name":"R2","features":[],"parentRace":"ghost"})", knowsRace), "parentRace"));
    CHECK(errorUnder(w.check("race", R"({"id":"r2","name":"R2","features":[],"parentRace":"c"})", knows), "parentRace"));   // a class is not a race
    CHECK(w.check("race", R"({"id":"r2","name":"R2","features":[],"parentRace":"r1","creatureType":"fey","ageMechanics":{"maturity":18}})", knowsRace).empty());
}

TEST_CASE("v1 to v2 refuses what it cannot represent instead of guessing", "[schema][migration][acceptance]") {
    auto up = [](const char* type, const char* record) { return migrateToV2(type, OrderedJson::parse(record)); };

    // the casting members: a list of allowed abilities becomes a player choice, and comes back as the same list
    const auto picked = up("class", R"({"id":"c","name":"C","hitDie":8,"spellcastingStyle":"half","spellcastingAbilityOptions":["int","wis"],
        "spellPreparationPolicy":"known","ritualCastingPolicy":"prepared","spellcastingStartLevel":2,"spellListSource":{"kind":"class","classId":"cleric"},
        "startingEquipment":["dagger","dagger"],"customMember":{"x":[1,2]}})");
    REQUIRE(picked.has_value());
    CHECK(picked->at("casting")[0].at("ability") == OrderedJson::parse(R"({"choiceId":"primary.ability"})"));
    CHECK(picked->at("choices")[0].at("output").at("constraints").at("options") == OrderedJson::parse(R"(["int","wis"])"));
    CHECK(picked->at("startingEquipment").at("fixed").size() == 2);
    CHECK(picked->at("customMember") == OrderedJson::parse(R"({"x":[1,2]})"));   // unknown members ride along untouched
    const auto back = downgradeToV1("class", *picked);
    REQUIRE(back.has_value());
    CHECK(nlohmann::json::parse(back->dump()) == nlohmann::json::parse(OrderedJson::parse(R"({"id":"c","name":"C","hitDie":8,"spellcastingStyle":"half",
        "spellcastingAbilityOptions":["int","wis"],"spellPreparationPolicy":"known","ritualCastingPolicy":"prepared","spellcastingStartLevel":2,
        "spellListSource":{"kind":"class","classId":"cleric"},"startingEquipment":["dagger","dagger"],"customMember":{"x":[1,2]}})")
                                                                           .dump()));

    CHECK(refused(up("class", R"({"id":"c","name":"C","hitDie":8,"spellcastingAbility":"wis","spellcastingAbilityOptions":["int","wis"]})"),
                  "which one applies"));
    CHECK(refused(up("class", R"({"id":"c","name":"C","hitDie":"d8"})"), "hitDie"));
    CHECK(refused(up("class", R"({"id":"c","name":"C"})"), "hitDie"));
    CHECK(refused(up("class", R"({"id":"c","name":"C","hitDie":8,"spellPreparationPolicy":"whenever"})"), "spellPreparationPolicy"));
    CHECK(refused(up("class", R"({"id":"c","name":"C","hitDie":8,"spellcastingAbilityOptions":[]})"), "spellcastingAbilityOptions"));
    CHECK(refused(up("class", R"({"id":"c","name":"C","hitDie":8,"startingEquipment":["a",3]})"), "item id"));
    CHECK(refused(up("class", R"({"id":"c","name":"C","hitDie":8,"health":{"mine":true}})"), "overwrite"));
    CHECK(refused(up("race", R"({"id":"r","name":"R","features":[],"size":"Colossal"})"), "size"));
    CHECK(refused(up("race", R"({"id":"r","name":"R","features":[],"languages":"Common"})"), "languages"));
    CHECK(refused(up("race", R"({"id":"r","name":"R","features":[],"choices":[]})"), "overwrite"));
    CHECK(refused(up("monster", R"({"id":"m"})"), "only race and class"));
    CHECK(refused(up("class", "[1]"), "object"));

    // going back is refused for anything v1 cannot hold
    CHECK(refused(downgradeToV1("class", OrderedJson::parse(R"({"id":"c","name":"C","health":{"hitDie":8},"parentClass":"p"})")), "parentClass"));
    CHECK(refused(downgradeToV1("class", OrderedJson::parse(R"({"id":"c","name":"C","health":{"hitDie":8},"entryRequirements":{"predicate":"p"}})")),
                  "entryRequirements"));
    CHECK(refused(downgradeToV1("class", OrderedJson::parse(R"({"id":"c","name":"C","health":{"hitDie":8},"choices":[{"id":"x","output":{"kind":"text"}}]})")),
                  "choices"));
    CHECK(refused(downgradeToV1("class", OrderedJson::parse(
                                             R"({"id":"c","name":"C","health":{"hitDie":8},"casting":[{"id":"primary","ability":{"choiceId":"other"}}]})")),
                  "choice"));
    CHECK(refused(downgradeToV1("race", OrderedJson::parse(R"({"id":"r","name":"R","features":[],"size":{"choiceId":"s"}})")), "chosen by the player"));
    CHECK(refused(downgradeToV1("race", OrderedJson::parse(R"({"id":"r","name":"R","features":[],"creatureType":"fey"})")), "creatureType"));
    CHECK(refused(downgradeToV1("race", OrderedJson::parse(R"({"id":"r","name":"R","features":[],"parentRace":"x"})")), "parentRace"));

    // a race round trips too
    const auto race = up("race", R"({"id":"r","name":"R","features":[{"id":"f"}],"size":"Small","languages":["Common"],"age":"matures at 20","srd":true})");
    REQUIRE(race.has_value());
    CHECK(race->at("size") == OrderedJson::parse(R"({"fixed":"Small"})"));
    CHECK(race->at("languages") == OrderedJson::parse(R"({"fixed":["Common"]})"));
    const auto raceBack = downgradeToV1("race", *race);
    REQUIRE(raceBack.has_value());
    CHECK(*raceBack ==
          OrderedJson::parse(R"({"id":"r","name":"R","features":[{"id":"f"}],"size":"Small","languages":["Common"],"age":"matures at 20","srd":true})"));
}

TEST_CASE("a v2 class travels in a package as a generic definition and is checked on the way in", "[schema][v2][package][generic]") {
    World w;
    auto packageWith = [](const char* record) {
        HomebrewRecord r;
        r.type = "dnd5e.class.v2";   // a generic definition's type is the id of the schema that describes it
        r.id = "hb_seer";
        r.name = "Seer";
        r.rulesetId = "dnd5e-2014";
        r.json = OrderedJson::parse(record);
        PackageMeta meta;
        meta.name = "Seer pack";
        meta.nowMs = 1700000000000;
        return exportPackage({r}, meta);
    };
    auto nothingLocal = [](const std::string&, const std::string&) -> std::optional<OrderedJson> { return std::nullopt; };
    auto nothingOfficial = [](const std::string&, const std::string&) { return false; };
    auto read = [&](const std::string& text) {
        return previewPackage(text, {"dnd5e-2014", "dnd5e-2024"}, nothingLocal, nothingOfficial, genericCheckFor(w.schemas, &w.mechanics));
    };

    const char* good = R"({"id":"hb_seer","name":"Seer","health":{"hitDie":6,"startingHp":{"fixed":"6 + con_modifier"}},
        "casting":[{"id":"sight","style":"full","ability":{"choiceId":"stat"}}],
        "choices":[{"id":"stat","output":{"kind":"enum","constraints":{"options":["int","wis"]}}}]})";
    const PackagePreview accepted = read(packageWith(good));
    INFO((accepted.blocking.empty() ? std::string("none") : accepted.blocking.front()));
    CHECK(accepted.blocking.empty());
    REQUIRE(accepted.entries.size() == 1);
    CHECK(accepted.entries[0].type == "dnd5e.class.v2");

    // the record's own choices are consulted: this one points at a choice that does not exist
    const char* dangling = R"({"id":"hb_seer","name":"Seer","health":{"hitDie":6},"casting":[{"id":"sight","ability":{"choiceId":"stat"}}]})";
    const PackagePreview refusedPack = read(packageWith(dangling));
    REQUIRE_FALSE(refusedPack.blocking.empty());
    CHECK(refusedPack.blocking.front().find("casting[0].ability") != std::string::npos);
}
