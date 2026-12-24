// What the D&D rules must know about their editions and the books' content is declared by the editions (Dnd5eRulesets.cpp) and read
// through Dnd5eFacts, never written into the rules (rules A-18 and A-20, backlog 3/06).
#include "core/app/AppSchemas.h"
#include "core/homebrew/GenericPackage.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/HeroicInspiration.h"
#include "core/ruleset/dnd5e/rules/Hitpoints.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"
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
    const auto jack = declaredHalfProficiency("jack_of_all_trades");
    REQUIRE(jack);
    CHECK(jack->initiative);
    CHECK_FALSE(jack->roundUp);
    const auto athlete = declaredHalfProficiency("remarkable_athlete");
    REQUIRE(athlete);
    CHECK(athlete->roundUp);
    CHECK(athlete->abilities == std::vector<std::string>{"str", "dex", "con"});
    const auto jack2024 = declaredHalfProficiency("bard_2024_jack_of_all_trades");
    REQUIRE(jack2024);
    CHECK_FALSE(jack2024->initiative);
    CHECK_FALSE(declaredHalfProficiency("bardic_inspiration"));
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

// Backlog item "a pack's skill or weapon type does not reach everywhere", part 1, as the phone app does: a skill a pack adds is given its
// entry on the sheet when the character is given the skill, and its bonus is its ability's
TEST_CASE("a skill a pack adds is on the sheet of a character given it, with its ability's bonus", "[facts][vocabulary][skills]") {
    ItemCatalog catalog = testsupport::srdItems();
    catalog.setHomebrew("dnd5e.skill", OrderedJson{{"id", "astrology"}, {"name", "Astrology"}, {"ability", "int"}});
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-wizard-L1.json");
    const OrderedJson def{{"id", "star_pick"},
                          {"kind", "skill"},
                          {"count", 1},
                          {"pool", OrderedJson::array({OrderedJson{{"id", "astrology"}, {"value", "astrology"}, {"label", "Astrology"}}})},
                          {"grants", OrderedJson::array()},
                          {"required", true}};
    doc.entity()["choices"].push_back(OrderedJson{{"id", "star_pick"}, {"definition", def}, {"grantedAt", 1}, {"resolved", false}});
    REQUIRE(resolveChoice(doc, testsupport::ids(), "star_pick", {"astrology"}, catalog).done);

    const OrderedJson& skills = doc.entity()["skills"]["skills"];
    REQUIRE(skills.contains("astrology"));
    CHECK(skills["astrology"]["ability"] == "int");
    CHECK(skills["astrology"]["trained"] == true);
    const NativeDerived d = recomputeDerived(doc, &catalog);
    REQUIRE(d.skillChecks.contains("astrology"));
    const int score = d.abilityScores.value("int", 10);
    const int intMod = score >= 10 ? (score - 10) / 2 : -((11 - score) / 2);
    CHECK(d.skillChecks["astrology"]["bonus"] == intMod + 2);   // proficient at level 1
}

// Part 2: an item named after a weapon type a pack adds is that kind of weapon, given the vocabulary (the phone app's classifyWeaponByName:
// the books' names first, then the packs' types, the longest, then words like "sword")
TEST_CASE("an item named after a pack's weapon type is classed as that weapon", "[facts][vocabulary][items]") {
    ItemCatalog catalog = testsupport::srdItems();
    catalog.setHomebrew("dnd5e.weapon_type", OrderedJson{{"id", "starshard"}, {"name", "Starshard"}, {"martial", true}, {"ranged", false}});
    catalog.setHomebrew("dnd5e.weapon_type", OrderedJson{{"id", "comet_thrower"}, {"name", "Comet Thrower"}, {"martial", false}, {"ranged", true}});
    catalog.setHomebrew("item", OrderedJson{{"id", "dawn_lance"}, {"name", "Starshard of Dawn"}, {"rulesetId", "dnd5e-2024"}, {"properties", {"magic item"}}});
    const Vocabulary vocabulary = dnd5eVocabulary(catalog);
    const ItemEntry lance = itemEntryOf(*catalog.find("dawn_lance"));
    CHECK_FALSE(isWeapon(lance));   // the books alone do not know it
    CHECK(isWeapon(lance, &vocabulary));
    CHECK(isMartialWeapon(lance, &vocabulary));
    CHECK_FALSE(isRangedWeapon(lance, &vocabulary));
    const ItemEntry sling{"Comet Thrower +1", {}, false, ""};
    CHECK(isRangedWeapon(sling, &vocabulary));
    CHECK_FALSE(isMartialWeapon(sling, &vocabulary));
    ItemConstraint martialMelee;
    martialMelee.category = "weapon";
    martialMelee.weaponClass = "martial";
    martialMelee.weaponRange = "melee";
    CHECK(itemMatchesConstraint(lance, martialMelee, &vocabulary));
    bool offered = false;
    for (const OrderedJson* item : catalog.itemsMatching("dnd5e-2024", martialMelee)) offered = offered || item->value("id", std::string()) == "dawn_lance";
    CHECK(offered);   // a starting-equipment pick of "a martial melee weapon" offers it
    CHECK_FALSE(isMartialWeapon(ItemEntry{"Elven Starshard Shortbow", {}, false, ""}, &vocabulary));   // the books' name first: a shortbow
}

// Part 3: the homebrew compiler, given the vocabulary, knows a pack's skills and tools: it labels them by name, accepts them in a pool,
// takes a pack's tool group as a category, and reopens such a pool as the category it was written as. Without it, the books' alone.
TEST_CASE("the homebrew compiler knows a pack's skills and tools when given the vocabulary", "[facts][vocabulary][homebrew]") {
    ItemCatalog catalog = testsupport::srdItems();
    catalog.setHomebrew("dnd5e.skill", OrderedJson{{"id", "astrology"}, {"name", "Astrology"}, {"ability", "int"}});
    catalog.setHomebrew("dnd5e.tool", OrderedJson{{"id", "astrolabe"}, {"name", "Astrolabe"}, {"group", "optics"}});
    const Vocabulary vocabulary = dnd5eVocabulary(catalog);
    const OrderedJson tool{{"localId", "t"}, {"kind", "tool"}, {"count", "1"}, {"poolMode", "restricted"}, {"restrictedIds", {"astrolabe"}}};
    CHECK_FALSE(validateDraftChoice(tool).empty());   // the books alone: "Unknown ids in restricted pool"
    CHECK(validateDraftChoice(tool, vocabulary).empty());
    CHECK(draftChoiceToDefinition(tool, "x_", {}, vocabulary)["pool"][0]["label"] == "Astrolabe");
    const OrderedJson skill{{"localId", "s"}, {"kind", "skill"}, {"count", "1"}, {"poolMode", "restricted"}, {"restrictedIds", {"astrology", "arcana"}}};
    const OrderedJson skillPool = draftChoiceToDefinition(skill, "x_", {}, vocabulary)["pool"];
    CHECK(skillPool[0]["label"] == "Astrology");
    CHECK(draftChoiceToDefinition(skill, "x_")["pool"][0]["label"] == "astrology");   // the books alone show it by its id

    const OrderedJson group{{"localId", "g"}, {"kind", "tool"}, {"count", "1"}, {"poolMode", "category"}, {"categories", {"optics"}}};
    CHECK(validateDraftChoice(group, vocabulary).empty());
    const OrderedJson compiled = compileChoiceDefinitions(OrderedJson::array({group}), "x_", {}, vocabulary);
    REQUIRE(compiled.is_array());
    REQUIRE(compiled[0]["pool"].size() == 1);
    CHECK(compiled[0]["pool"][0]["id"] == "astrolabe");
    const auto reopened = definitionToDraftChoice(compiled[0], "x_", vocabulary);
    REQUIRE(reopened.has_value());
    CHECK((*reopened)["poolMode"] == "category");
    CHECK((*reopened)["categories"] == OrderedJson::array({"optics"}));
}

// ── the review's deferred findings of 2026-11-25 ──────────────────────────────────────────────────────────────────────────────

TEST_CASE("a pack entry with a books' id keeps what it leaves out as the books have it", "[facts][vocabulary]") {
    ItemCatalog catalog = testsupport::srdItems();
    catalog.setHomebrew("dnd5e.skill", OrderedJson{{"id", "stealth"}, {"name", "Sneaking"}});   // no ability
    catalog.setHomebrew("dnd5e.tool", OrderedJson{{"id", "thieves_tools"}, {"name", "Lockpicks"}});   // no group
    catalog.setHomebrew("dnd5e.weapon_type", OrderedJson{{"id", "longbow"}, {"name", "Great Bow"}});   // neither martial nor ranged said
    const Vocabulary vocabulary = dnd5eVocabulary(catalog);
    const auto* stealth = entryIn(vocabulary.skills, "stealth");
    REQUIRE(stealth);
    CHECK(stealth->name == "Sneaking");
    CHECK(stealth->ability == "dex");
    const auto* tools = entryIn(vocabulary.tools, "thieves_tools");
    REQUIRE(tools);
    CHECK(tools->name == "Lockpicks");
    CHECK(tools->group == entryIn(bookVocabulary().tools, "thieves_tools")->group);
    const auto* bow = entryIn(vocabulary.weaponTypes, "longbow");
    REQUIRE(bow);
    CHECK(bow->martial);
    CHECK(bow->ranged);
    // what a record does say still wins
    catalog.setHomebrew("dnd5e.skill", OrderedJson{{"id", "stealth"}, {"name", "Sneaking"}, {"ability", "wis"}});
    CHECK(entryIn(dnd5eVocabulary(catalog).skills, "stealth")->ability == "wis");
}

TEST_CASE("the Martial Arts die is the one for the highest level reached, whatever order the steps are declared in", "[facts]") {
    MartialArts shuffled;
    shuffled.dieByLevel = {{11, "1d8"}, {1, "1d4"}, {5, "1d6"}};
    CHECK(martialArtsDie(shuffled, 1) == "1d4");
    CHECK(martialArtsDie(shuffled, 6) == "1d6");
    CHECK(martialArtsDie(shuffled, 12) == "1d8");
    CHECK(martialArtsDie(shuffled, 0).empty());
}

TEST_CASE("which conditions incapacitate, and the builder's first pick for a condition immunity, are declared by the editions", "[facts]") {
    for (const char* id : {"unconscious", "paralyzed", "stunned", "petrified", "incapacitated"}) CHECK(conditionIncapacitates(id));
    CHECK_FALSE(conditionIncapacitates("poisoned"));
    CHECK_FALSE(conditionIncapacitates(""));
    CHECK(blankTraitConditionImmunity() == "poisoned");
}

// Being Incapacitated ends Concentration under the 2014 rules too (SRD 5.1, Concentration); it was 2024 only, on the phone as well until its audit
// of 2026-12-08, 17c.
TEST_CASE("becoming Incapacitated ends Concentration in both editions", "[facts][conditions]") {
    for (const char* ruleset : {"dnd5e-2014", "dnd5e-2024"}) {
        INFO(ruleset);
        CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-wizard-L1.json");
        doc.entity()["rulesetId"] = ruleset;
        doc.entity()["spellcasting"]["concentrating"] = "bless";
        doc.entity()["conditionMonitor"]["flags"]["concentrating"] = true;
        applyConditionTo(doc.entity(), "stunned", "test", OrderedJson::array(), nullptr);
        CHECK(doc.entity()["spellcasting"]["concentrating"].is_null());
        CHECK(doc.entity()["conditionMonitor"]["flags"]["concentrating"] == false);
    }
}

// A weapon is a thing each copy of keeps its own state for (equipped, attuned, its own choices): one named after a pack's weapon type is a
// weapon too, so a second copy is a second copy, not a stack of two (itemMechanics.ts isStatefulItem)
TEST_CASE("a weapon named after a pack's weapon type is carried as separate copies", "[facts][vocabulary][items]") {
    ItemCatalog catalog = testsupport::srdItems();
    catalog.setHomebrew("dnd5e.weapon_type", OrderedJson{{"id", "starshard"}, {"name", "Starshard"}, {"martial", true}, {"ranged", false}});
    catalog.setHomebrew("item", OrderedJson{{"id", "dawn_shard"}, {"name", "Starshard of Dawn"}, {"rulesetId", "dnd5e-2024"}, {"properties", {"magic item"}}});
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e24-fighter_2024-L8.json");
    REQUIRE(addItem(doc, testsupport::ids(), "dawn_shard", &catalog).changed);
    REQUIRE(addItem(doc, testsupport::ids(), "dawn_shard", &catalog).changed);
    int copies = 0;
    for (const auto& i : doc.entity()["inventory"]["carried"])
        if (i.value("itemId", std::string()) == "dawn_shard") {
            ++copies;
            CHECK(i.value("quantity", 0) == 1);
        }
    CHECK(copies == 2);
}

// Tidy-up: the armour table is the editions' declaration, and a pack can add an armour type (dnd5e.armor_type) as it adds a weapon type: an
// item named after it is that armour, worn with its class
TEST_CASE("an item named after a pack's armour type is that armour, worn with its AC", "[facts][vocabulary][items]") {
    ItemCatalog catalog = testsupport::srdItems();
    catalog.setHomebrew("dnd5e.armor_type", OrderedJson{{"id", "lamellar"}, {"name", "Lamellar"}, {"weight", "heavy"}, {"ac", 15}, {"dexCap", 0}});
    catalog.setHomebrew("item",
                        OrderedJson{{"id", "north_lamellar"}, {"name", "Lamellar of the North"}, {"rulesetId", "dnd5e-2014"}, {"properties", {"armor"}}});
    const Vocabulary vocabulary = dnd5eVocabulary(catalog);
    REQUIRE(vocabulary.armorTypes.size() == bookVocabulary().armorTypes.size() + 1);
    const OrderedJson& item = *catalog.find("north_lamellar");
    CHECK(armorWeightOf(itemEntryOf(item)) == ArmorWeight::None);   // the books alone do not know it
    CHECK(armorWeightOf(itemEntryOf(item), &vocabulary) == ArmorWeight::Heavy);
    const auto stated = statedArmorAc(item, "", std::nullopt, &vocabulary);
    REQUIRE(stated.has_value());
    CHECK((*stated)["value"] == 15);
    CHECK_FALSE(stated->contains("formulaAbilities"));   // heavy: no Dexterity

    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-wizard-L1.json");
    REQUIRE(addItem(doc, testsupport::ids(), "north_lamellar", &catalog).changed);
    std::string copy;
    for (const auto& i : doc.entity()["inventory"]["carried"])
        if (i.value("itemId", std::string()) == "north_lamellar") copy = i.value("id", std::string());
    REQUIRE(equipItem(doc, testsupport::ids(), "north_lamellar", copy, &catalog).changed);
    CHECK(recomputeDerived(doc, &catalog).derived.value("ac", 0) == 15);   // worn, the character's class is the armour's

    // the books' table, now declared, still gives a breastplate its class
    const OrderedJson breastplate{{"id", "bp_plus_1"}, {"name", "Breastplate +1"}, {"properties", {"armor"}}};
    const auto books = statedArmorAc(breastplate);
    REQUIRE(books.has_value());
    CHECK((*books)["value"] == 15);
    CHECK((*books)["formulaAbilityCap"]["dex"] == 2);
}

// Audit of 2026-12-07, finding 11: both SRD packs give Poisoned its disadvantage with the target "ability checks", which no skill row read, so the
// sheet and the roller showed a straight roll.
TEST_CASE("a condition's disadvantage on ability checks reaches every skill row", "[facts][conditions]") {
    const ItemCatalog& catalog = testsupport::srdItems();
    for (const char* ruleset : {"dnd5e-2014", "dnd5e-2024"}) {   // each pack's own record of the condition
        INFO(ruleset);
        const OrderedJson* poisoned = catalog.findCondition("poisoned", ruleset);
        REQUIRE(poisoned);
        CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-wizard-L1.json");
        applyConditionTo(doc.entity(), "poisoned", "test", arrayOrEmpty(*poisoned, "features"), nullptr);
        const NativeDerived d = recomputeDerived(doc, &catalog);
        for (const char* skill : {"stealth", "arcana"}) {
            INFO(skill);
            REQUIRE(d.skillChecks.contains(skill));
            CHECK(d.skillChecks[skill]["state"] == "disadvantage");
        }
    }
}

// SRD 5.1 and 5.2.1, Concentration: half the damage taken, at least 10; the 2024 rules stop it at 30 (audit of 2026-12-24, 14).
TEST_CASE("a concentration check is against half the damage, at least 10, and at most 30 in the 2024 rules", "[facts][hitpoints]") {
    for (const char* ruleset : {"dnd5e-2014", "dnd5e-2024"}) {
        CHECK(concentrationSaveDc(5, ruleset) == 10);
        CHECK(concentrationSaveDc(41, ruleset) == 20);
        CHECK(concentrationSaveDc(60, ruleset) == 30);
    }
    CHECK(concentrationSaveDc(80, "dnd5e-2014") == 40);
    CHECK(concentrationSaveDc(80, "dnd5e-2024") == 30);
}
