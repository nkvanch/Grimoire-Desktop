// CRE-01: a character can be made at any level, so every class is made at the first, fifth, eleventh and twentieth level in both rulesets and checked against
// the class tables, which are written out here apart from the rules under test: hit points, hit dice, proficiency bonus, spell slots, the improvements
// waiting, the subclass. A second case settles every choice such a character is left with, to show none of them is a dead end.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace grimoire;

namespace {

using testsupport::srdItems;

struct ClassRow {
    std::string id;      // the class's id in its ruleset
    int hitDie;
    char casting;        // 'f' full, 'h' half, 'p' pact (warlock), 'n' none
    std::vector<int> improvementLevels;
};

const std::vector<int> kStandardImprovements = {4, 8, 12, 16, 19};

std::vector<ClassRow> classes(bool is2024) {
    const std::string s = is2024 ? "_2024" : "";
    std::vector<int> fighter = {4, 6, 8, 12, 14, 16, 19};
    std::vector<int> rogue = {4, 8, 10, 12, 16, 19};
    return {
        {"barbarian" + s, 12, 'n', kStandardImprovements},
        {"bard" + s, 8, 'f', kStandardImprovements},
        {"cleric" + s, 8, 'f', kStandardImprovements},
        {"druid" + s, 8, 'f', kStandardImprovements},
        {"fighter" + s, 10, 'n', fighter},
        {"monk" + s, 8, 'n', kStandardImprovements},
        {"paladin" + s, 10, 'h', kStandardImprovements},
        {"ranger" + s, 10, 'h', kStandardImprovements},
        {"rogue" + s, 8, 'n', rogue},
        {"sorcerer" + s, 6, 'f', kStandardImprovements},
        {"warlock" + s, 8, 'p', kStandardImprovements},
        {"wizard" + s, 6, 'f', kStandardImprovements},
    };
}

int proficiencyBonus(int level) { return 2 + (level - 1) / 4; }

// the spell slots of a full caster and of a half caster at these levels, by slot level, from the SRD class tables
const std::map<int, std::vector<int>> kFullSlots = {{1, {2}}, {5, {4, 3, 2}}, {11, {4, 3, 3, 3, 2, 1}}, {20, {4, 3, 3, 3, 3, 2, 2, 1, 1}}};
const std::map<int, std::vector<int>> kHalfSlots2014 = {{1, {}}, {5, {4, 2}}, {11, {4, 3, 3}}, {20, {4, 3, 3, 3, 2}}};
const std::map<int, std::vector<int>> kHalfSlots2024 = {{1, {2}}, {5, {4, 2}}, {11, {4, 3, 3}}, {20, {4, 3, 3, 3, 2}}};
// the warlock's pact slots: how many, and at what level
const std::map<int, std::pair<int, int>> kPact = {{1, {1, 1}}, {5, {2, 3}}, {11, {3, 5}}, {20, {4, 5}}};

CharacterSpec specFor(const ClassRow& row, bool is2024, int level) {
    CharacterSpec s;
    s.id = "matrix-" + row.id + "-" + std::to_string(level);
    s.name = "Matrix";
    s.rulesetId = is2024 ? "dnd5e-2024" : "dnd5e-2014";
    s.classId = row.id;
    s.raceId = is2024 ? "human_2024" : "human";
    s.backgroundId = is2024 ? "acolyte_2024" : "acolyte";
    s.stats = {{"str", 10}, {"dex", 12}, {"con", 14}, {"int", 13}, {"wis", 15}, {"cha", 11}};
    s.level = level;
    // the first subclass of the class, once the class offers one
    const OrderedJson* record = srdItems().findClass(row.id);
    if (record && subclassUnlockLevel(*record) > 0 && subclassUnlockLevel(*record) <= level) {
        const auto subclasses = srdItems().subclassesOf(row.id);
        if (!subclasses.empty()) s.subclassId = subclasses.front()->value("id", std::string());
    }
    return s;
}

int slotTotal(const OrderedJson& block, int slotLevel) {
    const std::string key = std::to_string(slotLevel);
    return block.contains(key) ? block[key].value("total", 0) : 0;
}

} // namespace

TEST_CASE("every class is made correctly at levels 1, 5, 11 and 20, in both rulesets", "[creation][cre-01]") {
    for (const bool is2024 : {false, true}) {
        for (const ClassRow& row : classes(is2024)) {
            for (const int level : {1, 5, 11, 20}) {
                INFO((is2024 ? "2024 " : "2014 ") << row.id << " level " << level);
                const CharacterSpec spec = specFor(row, is2024, level);
                const CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules{});
                INFO(made.error);
                REQUIRE(made.character.has_value());
                const OrderedJson& e = made.character->entity();

                // who it is
                CHECK(e["identity"]["level"] == level);
                CHECK(e["identity"]["classId"] == row.id);
                REQUIRE(e["identity"]["classes"].size() == 1);
                CHECK(e["identity"]["classes"][0]["level"] == level);
                if (!spec.subclassId.empty()) CHECK(e["identity"]["subclassId"] == spec.subclassId);

                // the die, and one for each level
                CHECK(e["resources"]["hitDice"]["die"] == row.hitDie);
                CHECK(e["resources"]["hitDice"]["total"] == level);
                CHECK(e["resources"]["hitDice"]["remaining"] == level);

                // hit points: the whole die at the first level, the average at each after, and Constitution 14 is +2 at every level
                // (a subclass that raises the maximum, as the Draconic sorcerer's resilience does by one a level, is recorded as a bonus on top)
                const int bonus = e["resources"]["hp"].value("bonusApplied", 0);
                const bool draconic = is2024 ? row.id == "sorcerer_2024" && level >= 3 : row.id == "sorcerer";   // the 2024 subclass comes at the third level
                CHECK(bonus == (draconic ? level : 0));
                // the barbarian's twentieth level raises Constitution by 4 (18: +4), which counts at every level (2026-11-15: max hit points follow Constitution)
                const int con = (row.id == "barbarian" || row.id == "barbarian_2024") && level == 20 ? 4 : 2;
                const int hp = row.hitDie + con + (level - 1) * (row.hitDie / 2 + 1 + con);
                CHECK(e["resources"]["hp"]["maximum"] == hp + bonus);
                CHECK(e["resources"]["hp"]["current"] == hp + bonus);

                // the proficiency bonus
                CHECK(e["derived"]["proficiencyBonus"] == proficiencyBonus(level));

                // spell slots
                const OrderedJson& sc = e.contains("spellcasting") ? e["spellcasting"] : OrderedJson::object();
                std::vector<int> expected;
                if (row.casting == 'f') expected = kFullSlots.at(level);
                else if (row.casting == 'h') expected = (is2024 ? kHalfSlots2024 : kHalfSlots2014).at(level);
                for (int slotLevel = 1; slotLevel <= 9; ++slotLevel) {
                    const int want = slotLevel <= static_cast<int>(expected.size()) ? expected[slotLevel - 1] : 0;
                    INFO("slot level " << slotLevel);
                    CHECK(slotTotal(sc.contains("slots") ? sc["slots"] : OrderedJson::object(), slotLevel) == want);
                }
                if (row.casting == 'p') {
                    const auto [count, slotLevel] = kPact.at(level);
                    for (int l = 1; l <= 9; ++l) {
                        INFO("pact slot level " << l);
                        CHECK(slotTotal(sc.contains("pactSlots") ? sc["pactSlots"] : OrderedJson::object(), l) == (l == slotLevel ? count : 0));
                    }
                }

                // the improvements waiting: one at each level the class gives one, up to this level
                int expectedImprovements = 0;
                for (int at : row.improvementLevels) expectedImprovements += at <= level ? 1 : 0;
                int improvements = 0;
                for (const auto& c : describePendingChoices(*made.character, srdItems())) improvements += c.value("kind", std::string()) == "asi" ? 1 : 0;
                CHECK(improvements == expectedImprovements);
            }
        }
    }
}

// ── no choice is a dead end ──────────────────────────────────────────────────────────────────────────────────────────────

namespace {

// takes the first options of one waiting choice; "" when it was taken, otherwise why not
std::string settleOne(CharacterDocument& doc, const OrderedJson& choice) {
    const std::string id = choice.value("id", std::string());
    const std::string mode = choice.value("mode", std::string());
    const std::string kind = choice.value("kind", std::string());
    const int count = choice.value("count", 1);
    std::vector<std::string> candidates;
    if (choice.contains("options") && choice["options"].is_array()) {
        for (const auto& o : choice["options"]) {
            const bool blocked = (o.contains("unmet") && o["unmet"].is_array() && !o["unmet"].empty()) || o.value("alreadyTrained", false);
            if (!blocked) candidates.push_back(o.value("id", std::string()));
        }
    }
    if (kind == "equipment") return skipEquipmentChoice(doc, id, srdItems()).done ? std::string() : "equipment could not be given up";
    if (mode == "asi") {
        const ChoiceResult r = applyAsi(doc, id, {{"str", 1}, {"dex", 1}}, std::nullopt, srdItems());
        return r.done ? std::string() : r.note;
    }
    // a person who is refused picks something else: take the options a window at a time until one set is accepted. (An option already held through an
    // earlier choice is refused, and the list still shows it.)
    std::string lastWhy = "no option to take (" + std::to_string(choice.contains("options") && choice["options"].is_array() ? choice["options"].size() : 0) +
                          " listed, " + std::to_string(candidates.size()) + " open); " + choice.value("reason", std::string());
    const int step = 1;
    for (size_t start = 0; start == 0 || start + static_cast<size_t>(count) <= candidates.size(); start += step) {
        std::vector<std::string> picks;
        for (size_t i = start; i < candidates.size() && static_cast<int>(picks.size()) < count; ++i) picks.push_back(candidates[i]);
        if (picks.empty()) break;
        ChoiceResult r;
        if (mode == "pick") r = resolveChoice(doc, testsupport::ids(), id, picks, srdItems());
        else if (mode == "pool") r = applyPoolChoice(doc, id, picks, srdItems());
        else if (mode == "spell") r = applySpellChoice(doc, id, picks, srdItems());
        else if (mode == "expertise") r = applyExpertise(doc, id, picks, srdItems());
        else if (mode == "tool" || mode == "language") r = applyProficiencyChoice(doc, id, mode, picks, srdItems());
        else if (mode == "subclass") r = applySubclass(doc, testsupport::ids(), id, picks[0], "", srdItems());
        else return "no way to take a choice of mode \"" + mode + "\"";
        if (r.done) return std::string();
        lastWhy = r.note;
        if (start + static_cast<size_t>(count) >= candidates.size() + 1) break;
    }
    return lastWhy;
}

}   // namespace

TEST_CASE("every choice a created character is left with can be taken", "[creation][cre-01]") {
    std::vector<std::string> problems;
    for (const bool is2024 : {false, true}) {
        for (const ClassRow& row : classes(is2024)) {
            for (const int level : {1, 5, 11, 20}) {
                CreationResult made = createCharacter(specFor(row, is2024, level), testsupport::ids(), srdItems(), LevelRules{});
                REQUIRE(made.character.has_value());
                CharacterDocument& doc = *made.character;
                // a few passes: taking one choice can open another
                for (int pass = 0; pass < 6; ++pass) {
                    const OrderedJson waiting = describePendingChoices(doc, srdItems());
                    if (waiting.empty()) break;
                    for (const auto& choice : waiting) {
                        if (choice.value("mode", std::string()) == "unsupported") continue;   // said to be unsupported, with its reason
                        std::string why = settleOne(doc, choice);
                        std::replace(why.begin(), why.end(), static_cast<char>(10), ' ');
                        if (!why.empty() && pass == 5)
                            problems.push_back(std::string(is2024 ? "2024 " : "2014 ") + row.id + " L" + std::to_string(level) + " " +
                                               choice.value("id", std::string()) + ": " + why);
                    }
                }
                for (const auto& choice : describePendingChoices(doc, srdItems())) {
                    // nothing is left that the native app says it cannot take: an "unsupported" choice would leave a class half made
                    problems.push_back(std::string(is2024 ? "2024 " : "2014 ") + row.id + " L" + std::to_string(level) +
                                       " left: " + choice.value("id", std::string()) + " (" + choice.value("mode", std::string()) + ")");
                }
            }
        }
    }
    for (const auto& p : problems) UNSCOPED_INFO(p);
    CHECK(problems.empty());
}

// ── a choice open to any skill ───────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("the 2014 bard can choose any three skills", "[creation][cre-01]") {
    CharacterSpec spec = specFor(ClassRow{"bard", 8, 'f', kStandardImprovements}, false, 1);
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    CharacterDocument& doc = *made.character;

    OrderedJson skills;
    for (const auto& c : describePendingChoices(doc, srdItems())) {
        if (c.value("kind", std::string()) == "skill") skills = c;
    }
    REQUIRE(skills.is_object());
    // it is a choice the native app can take, from every skill there is
    CHECK(skills["mode"] == "pick");
    CHECK(skills["count"] == 3);
    CHECK(skills["options"].size() == 18);
    // the skills the background already gave are marked, so that they are not chosen twice
    int held = 0;
    for (const auto& o : skills["options"]) held += o.value("alreadyTrained", false) ? 1 : 0;
    CHECK(held == 2);   // the acolyte's Insight and Religion

    // three the character lacks are taken
    std::vector<std::string> picks;
    for (const auto& o : skills["options"]) {
        if (!o.value("alreadyTrained", false) && picks.size() < 3) picks.push_back(o.value("id", std::string()));
    }
    REQUIRE(picks.size() == 3);
    const ChoiceResult r = resolveChoice(doc, testsupport::ids(), skills.value("id", std::string()), picks, srdItems());
    CHECK(r.done);
    for (const auto& id : picks) CHECK(doc.entity()["skills"]["skills"][id].value("trained", false));

    // a skill that does not exist is refused, and so is a wrong number
    CharacterDocument again = *createCharacter(spec, testsupport::ids(), srdItems(), LevelRules{}).character;
    CHECK_FALSE(resolveChoice(again, testsupport::ids(), skills.value("id", std::string()), {"not-a-skill", picks[1], picks[2]}, srdItems()).done);
    CHECK_FALSE(resolveChoice(again, testsupport::ids(), skills.value("id", std::string()), {picks[0], picks[1]}, srdItems()).done);
}

// ── what a new character has from the pack's records alone ───────────────────────────────────────────────────────────────────

TEST_CASE("a new High Elf wizard acolyte speaks its race's languages, holds its spellbook, and is asked for what the rules leave to choose",
          "[creation][content]") {
    CharacterSpec spec = specFor(ClassRow{"wizard", 6, 'f', kStandardImprovements}, false, 1);
    spec.raceId = "elf";
    spec.subraceId = "high_elf";
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    CharacterDocument& doc = *made.character;

    // the languages every elf speaks are the character's, without a choice
    std::set<std::string> languages;
    for (const auto& l : doc.entity()["proficiencies"]["languages"]) languages.insert(l.get<std::string>());
    CHECK(languages == std::set<std::string>{"common", "elvish"});

    // the gear the class gives with no choice is in the bag
    int spellbooks = 0;
    for (const auto& item : doc.entity()["inventory"]["carried"]) spellbooks += item.value("itemId", std::string()) == "spellbook" ? 1 : 0;
    CHECK(spellbooks == 1);

    // the languages left to choose: the High Elf's one and the Acolyte's two, neither offering what the elf already speaks; and the High Elf's cantrip
    int languagePicks = 0;
    bool cantrip = false;
    for (const auto& c : describePendingChoices(doc, srdItems())) {
        const std::string id = c.value("id", std::string());
        if (c.value("mode", std::string()) == "language") {
            languagePicks += c.value("count", 0);
            for (const auto& o : c["options"]) CHECK_FALSE(languages.count(o.value("id", std::string())));
        }
        if (id.find("high_elf_cantrip") != std::string::npos) {
            cantrip = true;
            CHECK(c.value("mode", std::string()) != "unsupported");
            CHECK(c["options"].size() > 5);
        }
    }
    CHECK(languagePicks == 3);
    CHECK(cantrip);
}

TEST_CASE("the SRD 5.1 pack describes every item its classes start with, chosen or fixed", "[creation][content]") {
    const OrderedJson pack = OrderedJson::parse(testsupport::readFixture("packs/grimoire.srd.5.1.json"));
    std::set<std::string> missing;
    int named = 0;
    const auto want = [&](const OrderedJson& value) {
        if (!value.is_string()) return;
        std::string id = value.get<std::string>();
        id = id.substr(0, id.find('*'));   // "parchment*10" is ten of one item
        ++named;
        if (!srdItems().find(id)) missing.insert(id);
    };
    for (const auto& cls : pack["homebrew"]["classes"]) {
        for (const auto& entry : cls["rawProgression"]["entries"]) {
            for (const auto& grant : entry["grants"]) {
                if (grant.value("kind", std::string()) == "starting_item") want(grant["value"]);
            }
            for (const auto& choice : entry["choices"]) {
                if (choice.value("kind", std::string()) != "equipment" || !choice["pool"].is_array()) continue;
                for (const auto& option : choice["pool"]) {
                    if (option.contains("value") && option["value"].is_array())
                        for (const auto& v : option["value"]) want(v);
                }
            }
        }
    }
    CHECK(named > 60);
    for (const auto& id : missing) UNSCOPED_INFO("not in the pack: " << id);
    CHECK(missing.empty());
}

// ── what the functions that take a choice or a level refuse by themselves, whoever calls them (review, 2026-11-16) ─────────────────────────────

namespace {

CharacterDocument fixtureCharacter(const char* file) { return *CharacterDocument::parse(testsupport::readFixture(file)).document; }

}   // namespace

TEST_CASE("a choice takes only what belongs to it, and no more than it gives", "[choices][limits]") {
    CharacterDocument fighter = fixtureCharacter("synthetic/choices-5e-fighter-L8.json");
    REQUIRE(srdItems().findSubclass("", "life_domain"));

    // a subclass: of this class, and through the choice of a subclass
    CHECK_FALSE(applySubclass(fighter, testsupport::ids(), "fighter:martial_archetype_choice_3", "life_domain", "", srdItems()).done);
    CHECK_FALSE(applySubclass(fighter, testsupport::ids(), "fighter:fighter_asi_4_4", "champion", "", srdItems()).done);
    CHECK(textMember(fighter.entity()["identity"], "subclassId").empty());
    CHECK(applySubclass(fighter, testsupport::ids(), "fighter:martial_archetype_choice_3", "champion", "", srdItems()).done);

    // a list to pick one from does not give two
    std::vector<std::string> styles;
    for (const auto& c : fighter.entity()["choices"]) {
        if (c["id"] != "fighter:fighter_fighting_style_1") continue;
        for (const auto& option : c["definition"]["pool"]) styles.push_back(option["id"].get<std::string>());
    }
    REQUIRE(styles.size() >= 2);
    CHECK_FALSE(applyPoolChoice(fighter, "fighter:fighter_fighting_style_1", {styles[0], styles[1]}, srdItems()).done);
    CHECK(applyPoolChoice(fighter, "fighter:fighter_fighting_style_1", {styles[0]}, srdItems()).done);

    // an improvement that names an ability twice is still held to the cap: trimmed to it before revision 3, asked about from it (decision 10)
    const int strength = recomputeDerived(fighter, &srdItems()).abilityScores["str"].get<int>();
    const int written = fighter.entity()["stats"]["str"].get<int>();
    CharacterDocument trimmed = fighter;
    REQUIRE(applyAsi(trimmed, "fighter:fighter_asi_4_4", {{"str", 1}, {"str", 1}}, strength + 1, srdItems(), true, false).done);
    CHECK(trimmed.entity()["stats"]["str"].get<int>() == written + 1);
    const ChoiceResult asked = applyAsi(fighter, "fighter:fighter_asi_4_4", {{"str", 1}, {"str", 1}}, strength + 1, srdItems());
    CHECK_FALSE(asked.done);
    CHECK_FALSE(asked.blockedBy.empty());
    CHECK(fighter.entity()["stats"]["str"].get<int>() == written);

    // spells: no more than the choice gives, none twice; fewer is taken
    CharacterDocument wizard = fixtureCharacter("synthetic/choices-5e-wizard-L1.json");
    CHECK_FALSE(applySpellChoice(wizard, "wizard:wizard_cantrips_1_1", {"firebolt", "light", "mage_hand", "prestidigitation"}, srdItems()).done);
    CHECK_FALSE(applySpellChoice(wizard, "wizard:wizard_cantrips_1_1", {"firebolt", "firebolt"}, srdItems()).done);
    CHECK(applySpellChoice(wizard, "wizard:wizard_cantrips_1_1", {"firebolt", "light", "mage_hand"}, srdItems()).done);
}

TEST_CASE("a level is not taken past the twentieth, nor with a roll the die cannot give, and a refused subclass stops creation", "[leveling][limits]") {
    const ClassRow fighterRow = classes(false)[4];
    REQUIRE(fighterRow.id == "fighter");
    CreationResult made = createCharacter(specFor(fighterRow, false, 20), testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    const LevelUpResult past = levelUpClass(*made.character, testsupport::ids(), "fighter", srdItems(), LevelRules{}, std::nullopt);
    CHECK_FALSE(past.done);
    CHECK(made.character->entity()["identity"]["level"] == 20);
    LevelRules anyClass;
    anyClass.multiclassPrerequisites = false;
    CHECK_FALSE(levelUpClass(*made.character, testsupport::ids(), "wizard", srdItems(), anyClass, std::nullopt).done);   // nor into another class

    CharacterDocument eighth = fixtureCharacter("synthetic/choices-5e-fighter-L8.json");
    LevelRules rolled;
    rolled.hpMode = "rolled";
    CHECK_FALSE(levelUpClass(eighth, testsupport::ids(), "fighter", srdItems(), rolled, 99).done);
    CHECK_FALSE(levelUpClass(eighth, testsupport::ids(), "fighter", srdItems(), rolled, 0).done);
    CHECK(levelUpClass(eighth, testsupport::ids(), "fighter", srdItems(), rolled, 7).done);

    CharacterSpec wrong = specFor(fighterRow, false, 3);
    wrong.subclassId = "life_domain";   // a cleric's
    const CreationResult refused = createCharacter(wrong, testsupport::ids(), srdItems(), LevelRules{});
    CHECK_FALSE(refused.character.has_value());
    CHECK_FALSE(refused.error.empty());
}

TEST_CASE("a spell cast as a bonus action or a reaction is carded as one, however the pack writes it", "[cards][limits]") {
    CharacterDocument druid = fixtureCharacter("synthetic/choices-5e24-druid_2024-L8.json");
    for (const char* list : {"known", "prepared"}) {
        druid.entity()["spellcasting"][list].push_back("barkskin");   // "Bonus Action" in the 5.2.1 pack
        druid.entity()["spellcasting"][list].push_back("feather_fall");   // "Reaction, which you take when ..."
    }
    std::map<std::string, std::string> types;
    const CardSet set = generateActionCards(druid, &srdItems());
    for (const auto& card : set.cards) {
        const std::string text = card.dump();
        for (const char* spell : {"barkskin", "feather_fall"}) {
            if (text.find(spell) != std::string::npos && card.contains("activation") && card["activation"].contains("actionType")) {
                types[spell] = card["activation"]["actionType"].get<std::string>();
            }
        }
    }
    CHECK(types["barkskin"] == "bonus_action");
    CHECK(types["feather_fall"] == "reaction");
}

// backlog "choices accept ids that do not exist" (found 2026-11-16): a pick is refused unless it is something the choice could have offered
TEST_CASE("a choice refuses a spell, a language or an ability that does not exist", "[choices][limits][ids]") {
    CharacterDocument wizard = fixtureCharacter("synthetic/choices-5e-wizard-L1.json");
    const ChoiceResult spell = applySpellChoice(wizard, "wizard:wizard_cantrips_1_1", {"firebolt", "light", "not_a_spell"}, srdItems());
    CHECK_FALSE(spell.done);
    CHECK(spell.note.find("not_a_spell") != std::string::npos);
    REQUIRE(applySpellChoice(wizard, "wizard:wizard_cantrips_1_1", {"firebolt", "light", "mage_hand"}, srdItems()).done);
    CHECK_FALSE(replaceSpellChoiceSelection(wizard, "wizard:wizard_cantrips_1_1", "light", "not_a_spell", srdItems()).done);

    CharacterDocument fighter = fixtureCharacter("synthetic/choices-5e-fighter-L1.json");
    CHECK_FALSE(applyProficiencyChoice(fighter, "race_choice_human_extra_language_0", "language", {"not_a_language"}, srdItems()).done);
    CHECK(applyProficiencyChoice(fighter, "race_choice_human_extra_language_0", "language", {"dwarvish"}, srdItems()).done);

    CharacterDocument modern = fixtureCharacter("synthetic/choices-5e24-fighter_2024-L8.json");
    FeatPick pick;
    pick.featId = "grappler_2024";
    pick.ability = "luck";   // no such ability
    CHECK_FALSE(applyFeat(modern, "fighter_2024:fighter_2024_asi_4_4", pick, 20, srdItems()).done);
    pick.ability = "con";   // an ability, but not one this feat raises (Strength or Dexterity)
    CHECK_FALSE(applyFeat(modern, "fighter_2024:fighter_2024_asi_4_4", pick, 20, srdItems()).done);
    pick.ability = "str";
    CHECK(applyFeat(modern, "fighter_2024:fighter_2024_asi_4_4", pick, 20, srdItems()).done);
}
