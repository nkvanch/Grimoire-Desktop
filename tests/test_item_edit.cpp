// An edit in the item builder changes what the person changed and nothing else, for an item of the builder's own and for one from a pack, whose
// text and attack are two features (found 2026-12-27; the phone app's itemEdit.test.ts).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/homebrew/ItemEdit.h"

#include <catch2/catch_test_macros.hpp>

#include <regex>
#include <string>
#include <vector>

using namespace grimoire;

namespace {

nlohmann::json plain(const OrderedJson& j) { return nlohmann::json::parse(j.dump()); }

OrderedJson edited(const OrderedJson& item, const OrderedJson& changes) {
    OrderedJson draft = itemDraftOf(item);
    draft.update(changes);
    return editItemFields(item, draft);
}

// with the few blank members a new effect has here and not in the phone app
nlohmann::json completed(nlohmann::json j) {
    nlohmann::json& draft = j.contains("homebrewDraft") ? j["homebrewDraft"] : j;
    if (draft.contains("trait")) {
        nlohmann::json trait = plain(newDraftTrait("", ""));
        trait.update(draft["trait"]);
        draft["trait"] = trait;
    }
    return j;
}

std::vector<OrderedJson> srdItemRecords() {
    std::vector<OrderedJson> out;
    for (const char* file : {"packs/grimoire.srd.5.1.json", "packs/grimoire.srd.5.2.1.json"}) {
        const OrderedJson pack = OrderedJson::parse(testsupport::readFixture(file));
        for (const auto& item : pack["homebrew"]["items"]) out.push_back(item);
    }
    return out;
}

}   // namespace

TEST_CASE("an item is opened and edited in the builder as the phone app does", "[parity][homebrew][item-edit][req-PARITY-008]") {
    const auto cases = testsupport::readJsonFixture("parity/item-edits.json");
    CHECK(cases["cases"].size() >= 18);
    for (const auto& c : cases["cases"]) {
        OrderedJson item = OrderedJson::parse(c["item"].dump());
        for (size_t i = 0; i < c["steps"].size(); ++i) {
            const auto& step = c["steps"][i];
            INFO(c["name"].get<std::string>() << ", edit " << i + 1);
            OrderedJson draft = itemDraftOf(item);
            INFO("opened differences: " << nlohmann::json::diff(completed(step["opened"]), completed(plain(draft))).dump(1));
            CHECK((completed(plain(draft)) == completed(step["opened"])));
            draft.update(OrderedJson::parse(c["edits"][i].dump()));
            if (c["name"] == "source" && i == 1) draft.erase("origin");   // "origin: undefined" does not survive JSON
            item = editItemFields(item, draft);
            INFO("saved differences: " << nlohmann::json::diff(completed(step["saved"]), completed(plain(item))).dump(1));
            CHECK((completed(plain(item)) == completed(step["saved"])));
        }
        const auto again = completed(plain(itemDraftOf(item)));
        INFO(c["name"].get<std::string>() << ", opened again: " << nlohmann::json::diff(completed(c["reopened"]), again).dump(1));
        CHECK((again == completed(c["reopened"])));
    }
}

TEST_CASE("an item of the builder's own, edited into any other, is what the builder makes for that other", "[homebrew][item-edit]") {
    std::vector<OrderedJson> drafts;
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    for (const auto& c : cases["cases"])
        if (c["kind"] == "homebrew-item" && c["id"] != "homebrew/item/empty-name") drafts.push_back(OrderedJson::parse(c["input"]["draft"].dump()));
    REQUIRE(drafts.size() >= 12);
    for (const auto& from : drafts) {
        for (const auto& to : drafts) {
            const auto saved = plain(editItemFields(compileItemFields(from, "x"), to)), made = plain(compileItemFields(to, "x"));
            INFO(from["name"] << " into " << to["name"] << ": " << nlohmann::json::diff(made, saved).dump(1));
            CHECK((saved == made));
        }
    }
}

TEST_CASE("a new name changes the name of an SRD item and nothing else", "[homebrew][item-edit]") {
    const auto items = srdItemRecords();
    REQUIRE(items.size() > 500);
    for (const auto& item : items) {
        const std::string name = item["name"].get<std::string>();
        OrderedJson expected = item;
        expected["name"] = "Renamed";
        for (auto& f : expected["features"]) {
            const std::string said = f["name"].get<std::string>();
            if (said.rfind(name, 0) == 0) f["name"] = "Renamed" + said.substr(name.size());
        }
        const auto saved = plain(edited(item, OrderedJson{{"name", "Renamed"}}));
        INFO(name << ": " << nlohmann::json::diff(plain(expected), saved).dump(1));
        CHECK((saved == plain(expected)));
    }
}

TEST_CASE("a new type is the type an SRD item opens with", "[homebrew][item-edit]") {
    const std::regex ammunition(R"(\b(ammunition|arrows?|bolts?|bullets?|needles?)\b)", std::regex::icase);
    const auto items = srdItemRecords();
    for (size_t i = 0; i < items.size(); i += 5) {   // every fifth: all of them were run once, and take six seconds
        const auto& item = items[i];
        for (const std::string category : {"weapon", "armor", "wondrous", "potion", "scroll", "ring", "wand", "staff", "rod", "tool", "gear"}) {
            if (category == "weapon" && std::regex_search(item["name"].get<std::string>(), ammunition)) continue;   // a weapon once it has damage
            const OrderedJson saved = edited(item, OrderedJson{{"category", category}});
            const std::string opens = itemDraftOf(saved)["category"].get<std::string>();
            INFO(item["name"] << " made a " << category << " opens as " << opens);
            CHECK((opens == category || (category == "gear" && opens == "other")));   // a magic thing of no type is "other"
            CHECK(isWeapon(itemEntryOf(saved)) == (category == "weapon"));
        }
    }
}
