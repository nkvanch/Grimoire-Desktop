// Infusions and class options people make (backlog 2/02, 2026-12-28): what the phone app saves for the same drafts, and play with the records of a pack it
// exported (tests/fixtures/synthetic/own-options.grimoire-pack), imported here.
#include "tests/TestSupport.h"
#include "core/app/AppSchemas.h"
#include "core/homebrew/GenericPackage.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/homebrew/BuiltInCategories.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Infusions.h"
#include "core/ruleset/dnd5e/rules/OptionLists.h"
#include "core/storage/HomebrewLibrary.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

std::string packText() { return testsupport::readFixture("synthetic/own-options.grimoire-pack"); }

PackagePreview imported() {
    const std::string text = packText();
    const AppGenericChecks checks = appGenericChecks(text, {}, buildAppSchemaBundle);
    return previewPackage(
        text, {"dnd5e-2014", "dnd5e-2024"}, [](const std::string&, const std::string&) -> std::optional<OrderedJson> { return std::nullopt; },
        [](const std::string&, const std::string&) { return false; }, checks.check, checks.described);
}

const ItemCatalog& withOwnOptions() {
    static const ItemCatalog catalog = [] {
        ItemCatalog c = testsupport::srdItems();
        c.addPack(OrderedJson::parse(testsupport::readJsonFixture("synthetic/infusion-test-pack.json").dump()));
        for (const auto& e : imported().entries) c.setHomebrew(e.type, e.item);
        return c;
    }();
    return catalog;
}

void runOp(CharacterDocument& doc, const nlohmann::json& op) {
    const std::string name = op["name"].get<std::string>();
    const auto text = [&](const char* key) { return op["args"].value(key, std::string()); };
    const ItemCatalog& catalog = withOwnOptions();
    if (name == "learn") (void)learnInfusion(doc, text("id"), &catalog);
    else if (name == "forget") (void)forgetInfusion(doc, text("id"), &catalog);
    else if (name == "infuse") (void)infuseItem(doc, text("instanceId"), text("id"), std::string(), &catalog);
    else if (name == "pick") (void)applyPoolChoice(doc, text("choiceId"), op["args"]["ids"].get<std::vector<std::string>>(), catalog);
    else if (name == "swapOption") (void)replacePoolOption(doc, text("choiceId"), text("from"), text("to"), catalog);
    else FAIL("unknown step " << name);
}

}   // namespace

TEST_CASE("an infusion or class option is saved as the phone app saves it", "[parity][homebrew][options]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "homebrew-own-option") continue;
        INFO(c["id"].get<std::string>());
        const std::string type = c["input"]["type"].get<std::string>(), id = c["input"]["id"].get<std::string>();
        const OrderedJson draft = OrderedJson::parse(c["input"]["draft"].dump());
        const nlohmann::json record = type == kInfusionRecord ? compileInfusionFields(draft, id) : compileOptionFields(draft, id);
        const nlohmann::json diff = nlohmann::json::diff(c["expected"]["record"]["record"], record);
        INFO("differences (phone -> desktop): " << diff.dump(1).substr(0, 3000));
        CHECK(diff.empty());
        CHECK(nlohmann::json(validateOwnOption(type, draft).errors) == c["expected"]["errors"]);
        ++checked;
    }
    CHECK(checked == 10);
}

TEST_CASE("a pack the phone exported with both comes in checked and goes out the same", "[parity][homebrew][options][import]") {
    const PackagePreview preview = imported();
    CHECK(preview.blocking.empty());
    CHECK(preview.issues.empty());
    CHECK(preview.entries.size() == 7);
    std::vector<HomebrewRecord> records;
    for (const auto& e : preview.entries) {
        HomebrewRecord r;
        r.type = e.type;
        r.id = e.id();
        r.name = textMember(e.item, "name");
        r.rulesetId = "dnd5e";
        r.json = e.item;
        records.push_back(r);
    }
    PackageMeta meta;
    meta.name = "Made at the table";
    auto sent = nlohmann::json::parse(packText())["genericDefinitions"], again = nlohmann::json::parse(exportPackage(records, meta))["genericDefinitions"];
    CHECK(again == sent);
}

TEST_CASE("infusions and options of one's own are learned, infused, picked and swapped as on the phone", "[parity][infusions][options]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "own-option-operations") continue;
        INFO(c["id"].get<std::string>());
        CharacterDocument doc = testsupport::loadCharacter(c["character"].get<std::string>());
        for (const auto& op : c["operations"]) runOp(doc, op);
        nlohmann::json after = nlohmann::json::parse(doc.serialize())["entity"];
        after.erase("actionCards");
        const nlohmann::json diff = nlohmann::json::diff(c["expected"]["entity"], after);
        INFO("differences (phone -> desktop): " << diff.dump(1).substr(0, 4000));
        CHECK(diff.empty());
        ++checked;
    }
    CHECK(checked == 5);
}

TEST_CASE("a swap offers an option of one's own, marked", "[options][choices]") {
    const CharacterDocument doc = testsupport::loadCharacter("synthetic/own-option-swap-in-and-out.json");
    int own = 0;
    for (const auto& row : poolOptionCandidates(doc, "ch_style", "", withOwnOptions())) own += row.value("homebrew", false) ? 1 : 0;
    CHECK(own == 3);
}

TEST_CASE("an option of one's own is shown among the list's own, marked, with the level it needs", "[options][choices]") {
    const CharacterDocument doc = testsupport::loadCharacter("synthetic/own-option-pick.json");
    const OrderedJson pending = describePendingChoices(doc, withOwnOptions());
    REQUIRE(pending.size() == 1);
    int own = 0;
    for (const auto& o : pending[0]["options"]) {
        if (!flagMember(o, "homebrew", false)) continue;
        ++own;
        CHECK(o["unmet"].size() == (textMember(o, "id") == "option_late_lesson" ? 1u : 0u));
    }
    CHECK(own == 3);
    // the character's own copy of a list it has not answered is as the book has it
    CHECK(testsupport::loadCharacter("synthetic/own-option-pick.json").entity()["choices"].back()["definition"]["pool"].size() == 6);
}

TEST_CASE("the lists of a class are named once, whatever number of levels asks from them", "[options]") {
    const auto list = [](const char* id, const char* prompt, const char* option) {
        return OrderedJson{{"kind", "feature_pool"}, {"id", id}, {"prompt", prompt}, {"pool", OrderedJson::array({OrderedJson{{"id", option}}})}};
    };
    const std::vector<OptionList> lists = optionListsOf({
        {"Duelist",
         OrderedJson{{"entries", OrderedJson::array({list("tricks_3", "Tricks: choose one.", "feint"), list("tricks_7", "Tricks: choose one.", "feint")})}}},
        {"Changer", OrderedJson::array({list("forms", "Choose a form.", "wild_form_wolf"), list("way", "Choose your way.", "north")})},
    });
    REQUIRE(lists.size() == 2);
    CHECK(lists[0].label == "Changer: Way");
    CHECK(lists[1].label == "Duelist: Tricks");
    CHECK(lists[1].ids == std::vector<std::string>{"tricks_3", "tricks_7"});
}
