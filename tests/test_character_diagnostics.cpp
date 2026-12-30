// Content packs a character needs, and what is wrong with it (phone features, Task 2; the phone's requiredPacks.ts and validation.ts).
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/CharacterDiagnostics.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

ItemCatalog catalogWith(const std::string& packId, const std::string& version, const std::string& ruleset = "dnd5e-2014") {
    ItemCatalog c;
    c.addPack(OrderedJson::parse(R"({"manifest":{"id":")" + packId + R"(","version":")" + version + R"(","name":"Test Pack","ruleset":")" + ruleset + R"("},
        "homebrew":{"races":[{"id":"elf_t","name":"Elf T"}],"classes":[{"id":"wiz_t","name":"Wizard T","hitDie":6}],"backgrounds":[{"id":"bg_t","name":"Bg T"}],
                    "spells":[{"id":"fb_t","name":"Fire Bolt T","level":0}],"items":[{"id":"sword_t","name":"Sword T"}],"feats":[{"id":"feat_t","name":"Feat T"}]}})"));
    return c;
}

OrderedJson character() {
    return OrderedJson::parse(R"({"kind":"character","rulesetId":"dnd5e-2014",
        "identity":{"raceId":"elf_t","classId":"wiz_t","level":1,"backgroundId":"bg_t"},
        "spellcasting":{"cantrips":["fb_t"],"known":[],"prepared":[]},
        "inventory":{"equipped":[],"carried":[{"itemId":"sword_t"}]},
        "features":[{"id":"f1","source":{"kind":"feat","refId":"feat_t"}}],"choices":[],"skills":{"skills":{}}})");
}

std::string codes(const std::vector<Issue>& issues) {
    std::string out;
    for (const auto& i : issues) out += (out.empty() ? "" : ",") + i.code;
    return out;
}

} // namespace

TEST_CASE("the packs a character's content comes from are listed with the installed version", "[diagnostics]") {
    const ItemCatalog catalog = catalogWith("pk1", "1.2.0");
    const auto needed = requiredPacksFor(character(), catalog);
    REQUIRE(needed.size() == 1);
    CHECK(needed[0].id == "pk1");
    CHECK(needed[0].minVersion == "1.2.0");
    CHECK(requiredPacksFor(character(), ItemCatalog{}).empty());   // no pack installed: nothing to name
}

TEST_CASE("merging keeps the higher least version, sorted by id", "[diagnostics]") {
    const auto merged = mergeRequiredPacks({{"b", "1.0"}, {"a", "2.0"}}, {{"b", "1.10"}, {"c", ""}, {"a", "1.0"}});
    REQUIRE(merged.size() == 3);
    CHECK(merged[0].id == "a");
    CHECK(merged[0].minVersion == "2.0");
    CHECK(merged[1].id == "b");
    CHECK(merged[1].minVersion == "1.10");   // 1.10 is higher than 1.0, not lower
    CHECK(merged[2].id == "c");
}

TEST_CASE("versions compare by number, not by text", "[diagnostics]") {
    CHECK(compareVersions("1.10.0", "1.9.0") > 0);
    CHECK(compareVersions("1.2", "1.2.0") == 0);
    CHECK(compareVersions("0.9", "1.0") < 0);
    CHECK(compareVersions("", "0") == 0);
}

TEST_CASE("a pack that is gone or too old is named", "[diagnostics]") {
    const ItemCatalog catalog = catalogWith("pk1", "1.0.0");
    const auto none = packShortfalls({{"pk1", "1.0.0"}}, catalog);
    CHECK(none.empty());
    const auto gone = packShortfalls({{"pk2", "2.0"}}, catalog);
    REQUIRE(gone.size() == 1);
    CHECK(gone[0].problem == "missing");
    CHECK(gone[0].text == "pk2 2.0+ is not installed");
    const auto old = packShortfalls({{"pk1", "1.2.0"}}, catalog);
    REQUIRE(old.size() == 1);
    CHECK(old[0].problem == "too_old");
    CHECK(old[0].text == "pk1 1.0.0 is older than the 1.2.0 this needs");
    CHECK(packShortfalls({{"pk2", ""}}, ItemCatalog{}).empty());   // the built-in catalog has no packs to compare with
}

TEST_CASE("what a character needs is remembered when the pack goes away", "[diagnostics]") {
    OrderedJson entity = character();
    REQUIRE(recordRequiredPacks(entity, catalogWith("pk1", "1.2.0")));
    CHECK_FALSE(recordRequiredPacks(entity, catalogWith("pk1", "1.2.0")));   // nothing new
    CHECK(entity["requiredPacks"][0].value("id", std::string()) == "pk1");
    // the pack is removed and another installed: the list is kept, and names what is missing
    const ItemCatalog other = catalogWith("pk9", "1.0.0");
    const auto kept = storedRequiredPacks(entity);
    REQUIRE(kept.size() == 1);
    const auto shortfalls = packShortfalls(mergeRequiredPacks(kept, requiredPacksFor(entity, other)), other);
    REQUIRE(shortfalls.size() == 1);
    CHECK(shortfalls[0].id == "pk1");
    CHECK(shortfalls[0].problem == "missing");
}

TEST_CASE("a pack for the character's own ruleset is the one it needs", "[diagnostics]") {
    ItemCatalog catalog = catalogWith("srd-2014", "1.0.0", "dnd5e-2014");
    catalog.addPack(OrderedJson::parse(
        R"({"manifest":{"id":"srd-2024","version":"2.0.0","name":"T","ruleset":"dnd5e-2024"},"homebrew":{"races":[{"id":"elf_t","name":"Elf T"}]}})"));
    OrderedJson entity = character();
    entity["rulesetId"] = "dnd5e-2024";
    const auto needed = requiredPacksFor(entity, catalog);
    bool race2024 = false;
    for (const auto& p : needed) race2024 = race2024 || p.id == "srd-2024";
    CHECK(race2024);
}

TEST_CASE("a record is from the pack its rules get it from", "[diagnostics]") {
    ItemCatalog catalog = catalogWith("srd", "1.0.0", "dnd5e-2014");
    catalog.addPack(OrderedJson::parse(R"({"manifest":{"id":"mine","version":"1.0.0","name":"My pack","ruleset":"dnd5e-2014"},
        "homebrew":{"races":[{"id":"elf_t","name":"Elf T"}],"monsters":[{"id":"mossling","name":"Mossling"}],"conditions":[{"id":"soaked","name":"Soaked"}]}})"));
    catalog.addPack(OrderedJson::parse(
        R"({"manifest":{"id":"new","version":"1.0.0","name":"New rules","ruleset":"dnd5e-2024"},"homebrew":{"races":[{"id":"elf_t","name":"Elf T"}]}})"));
    const auto from = [&](const char* type, const char* id, const char* ruleset) {
        const auto* pack = catalog.packOf(type, id, ruleset);
        return pack ? pack->id : std::string("none");
    };
    CHECK(from("race", "elf_t", "dnd5e-2014") == "mine");   // the later pack's record is the one read
    CHECK(from("race", "elf_t", "dnd5e-2024") == "new");
    CHECK(from("class", "wiz_t", "dnd5e-2014") == "srd");
    CHECK(from("class", "wiz_t", "dnd5e-2024") == "none");
    CHECK(from("monster", "mossling", "dnd5e-2014") == "mine");
    CHECK(from("condition", "soaked", "dnd5e-2014") == "mine");
    CHECK(from("monster", "nobody", "dnd5e-2014") == "none");
}

TEST_CASE("a clean character has no issues", "[diagnostics]") { CHECK(validateCharacter(character(), catalogWith("pk1", "1.0.0")).empty()); }

TEST_CASE("content that is gone is reported with the phone's codes and severities", "[diagnostics]") {
    ItemCatalog empty = catalogWith("pk1", "1.0.0");
    OrderedJson entity = character();
    entity["identity"]["raceId"] = "no_race";
    entity["identity"]["classId"] = "no_class";
    entity["identity"]["backgroundId"] = "no_bg";
    entity["spellcasting"]["cantrips"] = OrderedJson::array({"no_spell"});
    entity["inventory"]["carried"] = OrderedJson::array({OrderedJson{{"itemId", "no_item"}}});
    const auto issues = validateCharacter(entity, empty);
    CHECK(codes(issues) == "missing_race,missing_class,missing_background,missing_spell,missing_item");
    CHECK(issues[0].severity == "error");
    CHECK(issues[3].severity == "warning");
    CHECK(issues[0].message == "Race \"no_race\" isn't in the current content library.");
}

TEST_CASE("a monster or companion is not checked", "[diagnostics]") {
    OrderedJson entity = character();
    entity["kind"] = "monster";
    entity["identity"]["raceId"] = "no_race";
    CHECK(validateCharacter(entity, catalogWith("pk1", "1.0.0")).empty());
}

TEST_CASE("answers that point at gone content or a lost skill are reported", "[diagnostics]") {
    OrderedJson entity = character();
    auto answered = [](const char* id, const char* kind, const char* pick) {
        return OrderedJson{{"id", id}, {"resolved", true}, {"definition", OrderedJson{{"kind", kind}}}, {"selections", OrderedJson::array({pick})}};
    };
    entity["choices"] = OrderedJson::array({answered("c1", "feat", "no_feat"), answered("c2", "spell", "no_spell"), answered("c3", "tool", "no_tool"),
                                            answered("c4", "language", "no_lang"), answered("c5", "expertise", "stealth"), answered("c6", "feat", "feat_t")});
    entity["skills"]["skills"] = OrderedJson{{"stealth", OrderedJson{{"trained", false}}}};
    const auto issues = validateCharacter(entity, catalogWith("pk1", "1.0.0"));
    CHECK(codes(issues) == "orphaned_choice_selection,orphaned_choice_selection,missing_tool_definition,missing_language_definition,invalid_expertise_target");
}

TEST_CASE("a waiting choice with no picker is told, others are not", "[diagnostics]") {
    OrderedJson entity = character();
    auto waiting = [](const char* id, const char* kind) {
        return OrderedJson{
            {"id", id}, {"resolved", false}, {"definition", OrderedJson{{"kind", kind}, {"prompt", "Pick"}}}, {"selections", OrderedJson::array()}};
    };
    entity["choices"] = OrderedJson::array({waiting("c1", "custom"), waiting("c2", "feature_pool"), waiting("c3", "allocate")});
    const auto issues = validateCharacter(entity, catalogWith("pk1", "1.0.0"));
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].code == "unresolved_choice_kind");
    CHECK(issues[0].severity == "info");
    CHECK(issues[0].affectedId == "c1");
}

TEST_CASE("a pack list written elsewhere is kept as it is, and only added to", "[diagnostics]") {
    OrderedJson entity = character();
    entity["requiredPacks"] = OrderedJson::array(
        {OrderedJson{{"id", "Zeta"}, {"minVersion", "3.0.0"}, {"note", "from the phone"}}, OrderedJson{{"id", "pk1"}, {"minVersion", "1.2.0"}}});
    const OrderedJson before = entity["requiredPacks"];
    CHECK_FALSE(recordRequiredPacks(entity, catalogWith("pk1", "1.2.0")));   // everything it needs is named: not rewritten, not re-sorted
    CHECK(entity["requiredPacks"] == before);
    REQUIRE(recordRequiredPacks(entity, catalogWith("pk1", "1.3.0")));       // a higher least version is written into the row that is there
    CHECK(entity["requiredPacks"][0] == before[0]);
    CHECK(entity["requiredPacks"][1].value("minVersion", std::string()) == "1.3.0");
}

TEST_CASE("versions compare major, minor and patch only, and a long part is not zero", "[diagnostics]") {
    CHECK(compareVersions("1.0.0.5", "1.0.0") == 0);
    CHECK(compareVersions("1.999999999999", "1.5") > 0);
    CHECK(compareVersions("1.2.0-beta", "1.2.0") == 0);
}

TEST_CASE("a subclass is looked up under its own class, and a subrace needs a race", "[diagnostics]") {
    ItemCatalog c;
    c.addPack(OrderedJson::parse(R"({"manifest":{"id":"pk","version":"1.0.0","name":"P","ruleset":"dnd5e-2014"},
        "homebrew":{"classes":[{"id":"cls_a","name":"A","hitDie":8},{"id":"cls_b","name":"B","hitDie":8}],
                    "subclasses":[{"id":"sub_of_a","name":"Sub","classId":"cls_a","entries":[]}],"races":[{"id":"elf_t","name":"Elf"}]}})"));
    OrderedJson entity = OrderedJson::parse(
        R"({"kind":"character","rulesetId":"dnd5e-2014","identity":{"raceId":"elf_t","classId":"cls_b","subclassId":"sub_of_a","level":3}})");
    CHECK(codes(validateCharacter(entity, c)).find("missing_subclass") != std::string::npos);   // it exists, but under another class
    entity["identity"]["classId"] = "cls_a";
    CHECK(codes(validateCharacter(entity, c)).find("missing_subclass") == std::string::npos);
    OrderedJson noRace =
        OrderedJson::parse(R"({"kind":"character","rulesetId":"dnd5e-2014","identity":{"raceId":"","subRaceId":"ghost","classId":"cls_a","level":1}})");
    CHECK(codes(validateCharacter(noRace, c)).find("missing_subrace") == std::string::npos);
}

TEST_CASE("a flag stored as something other than a boolean is read, not thrown at", "[diagnostics]") {
    OrderedJson entity = character();
    entity["choices"] = OrderedJson::array(
        {OrderedJson{{"id", "c1"}, {"resolved", "yes"}, {"definition", OrderedJson{{"kind", "expertise"}}}, {"selections", OrderedJson::array({"arcana"})}},
         OrderedJson{{"id", "c2"}, {"resolved", 0}, {"definition", OrderedJson{{"kind", "mystery"}, {"prompt", "p"}}}}});
    entity["skills"]["skills"]["arcana"] = OrderedJson{{"trained", "true"}};
    std::vector<Issue> issues;
    CHECK_NOTHROW(issues = validateCharacter(entity, catalogWith("pk1", "1.0.0")));
    CHECK(codes(issues).find("unresolved_choice_kind") != std::string::npos);   // c2 is not resolved (0), and has no picker
}
