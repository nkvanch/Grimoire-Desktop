// What the D&D rules must know about their editions and the books' content is declared by the editions (Dnd5eRulesets.cpp) and read
// through Dnd5eFacts, never written into the rules (rules A-18 and A-20, backlog 3/06).
#include "core/app/AppSchemas.h"
#include "core/homebrew/GenericPackage.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"
#include "core/ruleset/dnd5e/rules/HeroicInspiration.h"
#include "tests/TestSupport.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;
using namespace grimoire::dnd5e;

TEST_CASE("the shipped declarations say the default, the suffixes and the 2024 rules", "[facts]") {
    CHECK(defaultRulesetId() == "dnd5e-2014");
    CHECK(rulesetOrDefault("") == "dnd5e-2014");
    CHECK(rulesetOrDefault("dnd5e-2024") == "dnd5e-2024");
    CHECK(baseRecordId("rogue_2024") == "rogue");
    CHECK(baseRecordId("rogue") == "rogue");
    CHECK(editionRecordId("longsword", "dnd5e-2024") == "longsword_2024");
    CHECK(editionRecordId("longsword_2024", "dnd5e-2024") == "longsword_2024");
    CHECK(editionRecordId("longsword_2024", "dnd5e-2014") == "longsword");
    CHECK(editionRule("dnd5e-2024", "exhaustionCostsSpeed"));
    CHECK_FALSE(editionRule("dnd5e-2014", "exhaustionCostsSpeed"));
    CHECK(editionRuleText("dnd5e-2014", "greatWeaponFighting") == "reroll_1_2");
    CHECK(editionRuleText("dnd5e-2024", "greatWeaponFighting") == "min_3");
    CHECK_FALSE(editionRule("no-such-ruleset", "exhaustionCostsSpeed"));
}

TEST_CASE("a declaration without facts reads as no facts", "[facts]") {
    const Dnd5eFacts facts = parseDnd5eFacts(OrderedJson{{"id", "starfall-1"}});
    CHECK_FALSE(facts.isDefault);
    CHECK(facts.idSuffix.empty());
    CHECK(facts.rules.empty());
}

TEST_CASE("a malformed facts block reads as no facts", "[facts]") {
    const Dnd5eFacts facts = parseDnd5eFacts(OrderedJson{{"id", "x"}, {"facts", {{"default", "yes"}, {"idSuffix", 3}, {"rules", "x"}}}});
    CHECK_FALSE(facts.isDefault);
    CHECK(facts.idSuffix.empty());
    CHECK(facts.rules.empty());
}

TEST_CASE("a document without a ruleset is the declared default edition", "[facts][edition]") {
    const OrderedJson none = OrderedJson::object();
    const OrderedJson classic = OrderedJson{{"rulesetId", "dnd5e-2014"}};
    const OrderedJson revised = OrderedJson{{"rulesetId", "dnd5e-2024"}};
    CHECK(showsHeroicInspiration(none) == showsHeroicInspiration(classic));
    CHECK_FALSE(showsHeroicInspiration(classic));
    CHECK(showsHeroicInspiration(revised));
}

TEST_CASE("edition record ids resolve as before", "[facts][edition]") {
    const ItemCatalog& catalog = testsupport::srdItems();
    const OrderedJson* revised = catalog.findCondition("poisoned", "dnd5e-2024");
    const OrderedJson* classic = catalog.findCondition("poisoned", "dnd5e-2014");
    const OrderedJson* none = catalog.findCondition("poisoned", "");
    REQUIRE(revised);
    REQUIRE(classic);
    CHECK(revised->value("rulesetId", std::string()) == "dnd5e-2024");
    CHECK(classic->value("rulesetId", std::string()) != "dnd5e-2024");
    CHECK(none == classic);
}

TEST_CASE("a declared casting entry gives a class the books do not have its style and table", "[facts][classes]") {
    const Dnd5eFacts facts = parseDnd5eFacts(OrderedJson{{"id", "x"}, {"facts", {{"casting", {{"hexsmith", {{"style", "pact"}, {"table", "pact_slow"}}}}}}}});
    REQUIRE(facts.casting.count("hexsmith") == 1);
    CHECK(facts.casting.at("hexsmith").style == "pact");
    CHECK(facts.casting.at("hexsmith").table == "pact_slow");
}

TEST_CASE("the books' classes cast as before", "[facts][classes]") {
    REQUIRE(declaredCasting("wizard"));
    CHECK(declaredCasting("wizard")->style == "full");
    CHECK_FALSE(declaredCasting("hexsmith"));
    CHECK_FALSE(isDeclaredThirdCaster("fighter", "champion"));
    CHECK(preparesAsHalfCaster("paladin_2024"));
    CHECK_FALSE(preparesAsHalfCaster("cleric"));
}

TEST_CASE("the books' features are declared", "[facts][features]") {
    const auto classic = declaredMartialArts("martial_arts");
    REQUIRE(classic);
    CHECK(classic->classId == "monk");
    CHECK(martialArtsDie(*classic, 5) == "1d6");
    CHECK(martialArtsDie(*classic, 1) == "1d4");
    const auto revised = declaredMartialArts("monk_2024_martial_arts");
    REQUIRE(revised);
    CHECK(martialArtsDie(*revised, 5) == "1d8");
    CHECK(martialArtsDie(*revised, 17) == "1d12");
    CHECK_FALSE(declaredMartialArts("flurry_of_blows"));
    CHECK(givesExtraAction("action_surge"));
    CHECK(givesExtraAction("fighter_2024_action_surge"));
    CHECK_FALSE(givesExtraAction("second_wind"));
    CHECK(isArmouredDefenceStyle("fighting_style_defense_armored"));
    CHECK(isWildShapeClass("druid_2024"));
    CHECK(isWildShapeClass("druid"));
    CHECK_FALSE(isWildShapeClass("ranger"));
    CHECK(ammunitionLaunchers("arrows") == std::vector<std::string>{"longbow", "shortbow"});
    CHECK(cardKindNames("healing") == std::vector<std::string>{"heal", "cure", "restoration"});
}

namespace {

const VocabularyEntry* entryIn(const std::vector<VocabularyEntry>& list, const std::string& id) {
    for (const auto& e : list) {
        if (e.id == id) return &e;
    }
    return nullptr;
}

} // namespace

TEST_CASE("a pack adds a skill, a tool, a language and a weapon type", "[facts][vocabulary]") {
    ItemCatalog catalog = testsupport::srdItems();
    catalog.setHomebrew("dnd5e.skill", OrderedJson{{"id", "astrology"}, {"name", "Astrology"}, {"ability", "int"}});
    catalog.setHomebrew("dnd5e.tool", OrderedJson{{"id", "astrolabe"}, {"name", "Astrolabe"}, {"group", "other"}});
    catalog.setHomebrew("dnd5e.language", OrderedJson{{"id", "starspeech"}, {"name", "Starspeech"}, {"group", "exotic"}});
    catalog.setHomebrew("dnd5e.weapon_type", OrderedJson{{"id", "star_lance"}, {"name", "Star Lance"}, {"martial", true}, {"ranged", false}});
    const Vocabulary vocabulary = dnd5eVocabulary(catalog);
    const Vocabulary& books = bookVocabulary();
    REQUIRE(vocabulary.skills.size() == books.skills.size() + 1);
    CHECK(vocabulary.skills.back().id == "astrology");
    CHECK(vocabulary.skills.back().ability == "int");
    REQUIRE(vocabulary.tools.size() == books.tools.size() + 1);
    CHECK(vocabulary.tools.back().group == "other");
    REQUIRE(vocabulary.languages.size() == books.languages.size() + 1);
    CHECK(vocabulary.languages.back().name == "Starspeech");
    REQUIRE(vocabulary.weaponTypes.size() == books.weaponTypes.size() + 1);
    CHECK(vocabulary.weaponTypes.back().martial);
    CHECK_FALSE(vocabulary.weaponTypes.back().ranged);
}

TEST_CASE("a pack entry with a books' id does not add a second entry", "[facts][vocabulary]") {
    ItemCatalog catalog = testsupport::srdItems();
    catalog.setHomebrew("dnd5e.skill", OrderedJson{{"id", "stealth"}, {"name", "Sneaking"}, {"ability", "dex"}});
    const Vocabulary vocabulary = dnd5eVocabulary(catalog);
    CHECK(vocabulary.skills.size() == bookVocabulary().skills.size());
    const auto* stealth = entryIn(vocabulary.skills, "stealth");
    REQUIRE(stealth);
    CHECK(stealth->name == "Sneaking");
    CHECK(stealth - vocabulary.skills.data() == entryIn(bookVocabulary().skills, "stealth") - bookVocabulary().skills.data());   // in place
}

TEST_CASE("new groups come after the books' groups", "[facts][vocabulary]") {
    ItemCatalog catalog = testsupport::srdItems();
    catalog.setHomebrew("dnd5e.tool", OrderedJson{{"id", "lens_kit"}, {"name", "Lens Kit"}, {"group", "optics"}});
    catalog.setHomebrew("dnd5e.language", OrderedJson{{"id", "whalesong"}, {"name", "Whalesong"}, {"group", "beast"}});
    const Vocabulary vocabulary = dnd5eVocabulary(catalog);
    std::vector<std::string> tools = bookVocabulary().toolGroups;
    tools.push_back("optics");
    CHECK(vocabulary.toolGroups == tools);
    std::vector<std::string> languages = bookVocabulary().languageGroups;
    languages.push_back("beast");
    CHECK(vocabulary.languageGroups == languages);
    std::vector<std::string> selectable = bookVocabulary().selectableLanguageGroups;
    selectable.push_back("beast");   // a pack's new language group is one a choice may offer; only the books' secret group is left out
    CHECK(vocabulary.selectableLanguageGroups == selectable);
}

TEST_CASE("the books' skills say their abilities", "[facts][vocabulary]") {
    const auto* athletics = entryIn(bookVocabulary().skills, "athletics");
    REQUIRE(athletics);
    CHECK(athletics->ability == "str");
    REQUIRE(bookVocabulary().skills.size() == 18);
    for (const auto& s : bookVocabulary().skills) CHECK_FALSE(s.ability.empty());
    const auto* longbow = entryIn(bookVocabulary().weaponTypes, "longbow");
    REQUIRE(longbow);
    CHECK(longbow->martial);
    CHECK(longbow->ranged);
}

TEST_CASE("a pack's vocabulary records are checked against their schemas", "[facts][vocabulary]") {
    const AppGenericChecks checks = appGenericChecks("{}", {});
    for (const char* type : {"dnd5e.skill", "dnd5e.tool", "dnd5e.language", "dnd5e.weapon_type"}) CHECK(checks.described(type));
    CHECK(checks.check("dnd5e.skill", OrderedJson{{"id", "astrology"}, {"name", "Astrology"}, {"ability", "int"}}).empty());
    CHECK_FALSE(checks.check("dnd5e.skill", OrderedJson{{"id", "astrology"}, {"name", "Astrology"}, {"ability", "luck"}}).empty());
    CHECK(checks.check("dnd5e.weapon_type", OrderedJson{{"id", "star_lance"}, {"name", "Star Lance"}, {"martial", true}, {"ranged", false}}).empty());
}

TEST_CASE("an empty ruleset id reads the declared default edition's facts", "[facts][edition]") {
    CHECK(editionRuleText("", "greatWeaponFighting") == editionRuleText(defaultRulesetId(), "greatWeaponFighting"));
    CHECK(editionRuleText("", "greatWeaponFighting") == "reroll_1_2");
    CHECK(editionSuffix("") == editionSuffix(defaultRulesetId()));
    CHECK(editionRecordId("longsword_2024", "") == "longsword");
}
