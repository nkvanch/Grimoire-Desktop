// CRE-01: the abilities a multiclass character needs. The SRD asks for 13 in the key ability of the class a character leaves and of the class it enters: Strength
// for a barbarian, Dexterity for a rogue, and so on; a fighter takes Strength or Dexterity, a monk and a ranger need both Dexterity and Wisdom, a paladin both
// Strength and Charisma. The figures here are written out apart from the rule, from the SRD.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/DependencyLockRules.h"
#include "core/ruleset/dnd5e/SpellProgression.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/MulticlassRules.h"
#include "core/ruleset/dnd5e/rules/RuleProfiles.h"

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <set>

using namespace grimoire;

namespace {

using testsupport::srdItems;

// the 2014 human adds one to every score, so these base scores are one under what the character has
using Scores = std::map<std::string, int>;

CharacterDocument made(const std::string& classId, const Scores& base, bool is2024 = false, std::vector<ExtraClass> extra = {}, int level = 3) {
    CharacterSpec s;
    s.id = "mc-" + classId;
    s.name = "Multi";
    s.rulesetId = is2024 ? "dnd5e-2024" : "dnd5e-2014";
    s.classId = classId;
    s.raceId = is2024 ? "human_2024" : "human";
    s.backgroundId = is2024 ? "acolyte_2024" : "acolyte";
    s.stats = base;
    s.level = level;
    s.extraClasses = extra;
    CreationResult r = createCharacter(s, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(r.character.has_value());
    return std::move(*r.character);
}

const Scores kLow = {{"str", 9}, {"dex", 9}, {"con", 13},
                     {"int", 9}, {"wis", 9}, {"cha", 9}};   // 10 to 14 after the human: only Constitution is at 14, nothing is 13
Scores with(Scores s, const std::string& ability, int base) {
    s[ability] = base;
    return s;
}

std::set<std::string> lackedClasses(const CharacterDocument& doc, const std::string& adding) {
    std::set<std::string> out;
    for (const auto& l : multiclassLacks(doc, adding, srdItems())) out.insert(l.classId);
    return out;
}

}   // namespace

TEST_CASE("each class's requirement is the SRD's, with a fighter taking Strength or Dexterity", "[multiclass][prerequisites][cre-01]") {
    // a fighter with Strength 13 (base 12): a second class is judged by its own requirement, so each pair below shows the requirement of the class added
    struct Row {
        const char* cls;
        const char* ability;
    };
    for (const Row& row : {Row{"barbarian", "str"}, Row{"bard", "cha"}, Row{"cleric", "wis"}, Row{"druid", "wis"}, Row{"rogue", "dex"}, Row{"sorcerer", "cha"},
                           Row{"warlock", "cha"}, Row{"wizard", "int"}}) {
        INFO(row.cls);
        // the fighter itself is satisfied through the ability that is not the one being tested
        const Scores strong = with(kLow, std::string(row.ability) == "dex" ? "str" : "dex", 12);
        CharacterDocument doc = made("fighter", strong);
        CHECK(lackedClasses(doc, row.cls).count(row.cls) == 1);   // 10 in the key ability: not enough
        CharacterDocument ready = made("fighter", with(strong, row.ability, 12));
        CHECK(lackedClasses(ready, row.cls).empty());   // 13: enough
    }
}

TEST_CASE("a monk and a ranger need both Dexterity and Wisdom, a paladin both Strength and Charisma", "[multiclass][prerequisites][cre-01]") {
    for (auto [cls, a, b] : {std::tuple<const char*, const char*, const char*>{"monk", "dex", "wis"}, {"ranger", "dex", "wis"}, {"paladin", "str", "cha"}}) {
        INFO(cls);
        // the fighter is satisfied through an ability that is neither of the two being tested
        const Scores fighterOk = with(kLow, (std::string(a) == "str" || std::string(b) == "str") ? "dex" : "str", 12);
        CHECK(lackedClasses(made("fighter", with(fighterOk, a, 12)), cls).count(cls) == 1);   // one of the two is not enough
        CHECK(lackedClasses(made("fighter", with(fighterOk, b, 12)), cls).count(cls) == 1);
        CHECK(lackedClasses(made("fighter", with(with(fighterOk, a, 12), b, 12)), cls).empty());
    }
}

TEST_CASE("a fighter is satisfied by Strength or by Dexterity", "[multiclass][prerequisites][cre-01]") {
    const Scores wizardOk = with(kLow, "int", 12);
    CHECK(lackedClasses(made("wizard", with(wizardOk, "str", 12)), "fighter").empty());
    CHECK(lackedClasses(made("wizard", with(wizardOk, "dex", 12)), "fighter").empty());
    CHECK(lackedClasses(made("wizard", wizardOk), "fighter").count("fighter") == 1);
}

TEST_CASE("the class a character leaves is held to its requirement too", "[multiclass][prerequisites][cre-01]") {
    // Intelligence 13 for the wizard added, but the barbarian it leaves has only Strength 10
    const Scores s = with(kLow, "int", 12);
    CharacterDocument doc = made("barbarian", s);
    const auto lacks = lackedClasses(doc, "wizard");
    CHECK(lacks.count("barbarian") == 1);
    CHECK(lacks.count("wizard") == 0);
    // the words say which class needs what
    bool told = false;
    for (const auto& l : multiclassLacks(doc, "wizard", srdItems()))
        told = told || (l.classId == "barbarian" && l.text.find("Strength 13") != std::string::npos);
    CHECK(told);
}

TEST_CASE("a character with one class and nothing being added is not asked anything", "[multiclass][prerequisites][cre-01]") {
    CHECK(multiclassLacks(made("barbarian", kLow), "", srdItems()).empty());
    CHECK(multiclassLacks(made("barbarian", kLow), "barbarian", srdItems()).empty());   // the class it already has
}

TEST_CASE("the scores that count are the character's own, with its species and effects", "[multiclass][prerequisites][cre-01]") {
    // base 12 is 13 for the 2014 human; the 2024 human adds nothing, so the same base is 12 and not enough
    const Scores s = with(with(kLow, "str", 12), "int", 12);
    CHECK(lackedClasses(made("fighter", s, false), "wizard").empty());
    CharacterDocument is2024 = made("fighter_2024", s, true);
    CHECK(lackedClasses(is2024, "wizard_2024").count("wizard_2024") == 1);
    CHECK(lackedClasses(is2024, "fighter_2024").empty());
}

TEST_CASE("a class the table knows nothing of asks for nothing", "[multiclass][prerequisites][cre-01]") {
    CHECK(lackedClasses(made("fighter", with(kLow, "str", 12)), "a-homebrew-class").empty());
}

TEST_CASE("a level in a new class is refused when the abilities are short, and nothing is changed", "[multiclass][prerequisites][cre-01]") {
    CharacterDocument doc = made("fighter", with(kLow, "str", 12));
    const std::string before = doc.serialize();
    const LevelUpResult refused = levelUpClass(doc, testsupport::ids(), "wizard", srdItems(), LevelRules{});
    CHECK_FALSE(refused.done);
    CHECK(refused.note.find("Intelligence 13") != std::string::npos);
    CHECK(doc.serialize() == before);
    // the class it has goes on, whatever its scores
    CHECK(levelUpClass(doc, testsupport::ids(), "fighter", srdItems(), LevelRules{}).done);

    CharacterDocument able = made("fighter", with(with(kLow, "str", 12), "int", 12));
    CHECK(levelUpClass(able, testsupport::ids(), "wizard", srdItems(), LevelRules{}).done);
}

TEST_CASE("a table can turn the requirement off", "[multiclass][prerequisites][cre-01]") {
    LevelRules off;
    off.multiclassPrerequisites = false;
    CharacterDocument doc = made("fighter", with(kLow, "str", 12));
    CHECK(levelUpClass(doc, testsupport::ids(), "wizard", srdItems(), off).done);
}

TEST_CASE("a character made with a second class is told what it lacks and is not refused", "[multiclass][prerequisites][cre-01]") {
    CharacterDocument doc = made("fighter", with(kLow, "str", 12), false, {{"wizard", 2, ""}});
    CHECK(lackedClasses(doc, "").count("wizard") == 1);   // made, and the Builder can say so
}

TEST_CASE("the requirement is a profile rule that is on unless the table says otherwise", "[multiclass][prerequisites][cre-01]") {
    CHECK(EffectiveRules{}.multiclassPrerequisites);
    CHECK(LevelRules{}.multiclassPrerequisites);
    RuleProfile off;
    off.id = "off";
    off.baseRulesetId = "dnd5e-2014";
    off.rules = OrderedJson::object();
    off.rules["multiclassPrerequisites"] = false;
    RuleProfile silent = off;
    silent.id = "silent";
    silent.rules = OrderedJson::object();
    const std::vector<RuleProfile> profiles = {off, silent};
    CHECK_FALSE(effectiveRulesFor("off", "dnd5e-2014", profiles, "fixed").multiclassPrerequisites);
    CHECK(effectiveRulesFor("silent", "dnd5e-2014", profiles, "fixed").multiclassPrerequisites);
    CHECK_FALSE(toLevelRules(effectiveRulesFor("off", "dnd5e-2014", profiles, "fixed")).multiclassPrerequisites);

    ProfileEdit edit;
    edit.hpMode = "fixed";
    edit.multiclassPrerequisites = false;
    CHECK(editedProfileRules(OrderedJson::object(), edit)["multiclassPrerequisites"] == false);
    ProfileEdit quiet;
    quiet.hpMode = "fixed";
    CHECK_FALSE(editedProfileRules(OrderedJson::object(), quiet).contains("multiclassPrerequisites"));
}

TEST_CASE("a character pinned before the requirement went on without it, and one pinned after is held to it", "[multiclass][prerequisites][cre-01][mig018]") {
    auto levelsInto = [](std::optional<int> pinnedRevision) {
        CharacterDocument doc = made("fighter", with(kLow, "str", 12));
        if (pinnedRevision) {
            DependencyLock pins;
            pins.rulesetId = "dnd5e-2014";
            pins.operations["dnd5e.level_up"] = *pinnedRevision;
            attachLock(doc, pins);
        }
        const LevelRules rules = levelRulesFor(doc.entity(), EffectiveRules{});
        return levelUpClass(doc, testsupport::ids(), "wizard", srdItems(), rules, std::nullopt).done;
    };
    CHECK_FALSE(levelsInto(std::nullopt));
    CHECK_FALSE(levelsInto(kMulticlassPrerequisiteRevision));
    CHECK(levelsInto(1));
    CHECK(levelsInto(kMulticlassPrerequisiteRevision - 1));
}

// ── a homebrew class declares its own requirement ────────────────────────────────────────────────────────────────────────

namespace {

OrderedJson runesmith(const std::vector<std::string>& needs, int minimum, bool any) {
    OrderedJson draft = OrderedJson::object();
    draft["name"] = "Runesmith";
    draft["hitDie"] = 10;
    draft["isCaster"] = false;
    draft["levelFeatures"] = OrderedJson::array();
    if (!needs.empty()) {
        draft["multiclassNeeds"] = needs;
        draft["multiclassNeedsMinimum"] = minimum;
        draft["multiclassNeedsAny"] = any;
    }
    return compileClassFields(draft, "runesmith");
}

ItemCatalog withClass(const OrderedJson& record) {
    ItemCatalog c = srdItems();
    c.setHomebrew("class", record);
    return c;
}

}   // namespace

TEST_CASE("a class draft that names abilities compiles to the requirement, all of them or any one", "[multiclass][prerequisites][homebrew][cre-01]") {
    const OrderedJson both = runesmith({"int", "wis"}, 14, false);
    REQUIRE(both.contains("multiclassPrerequisites"));
    CHECK(both["multiclassPrerequisites"] == OrderedJson::parse(R"([[{"ability":"int","minimum":14},{"ability":"wis","minimum":14}]])"));
    const OrderedJson either = runesmith({"int", "wis"}, 14, true);
    CHECK(either["multiclassPrerequisites"] == OrderedJson::parse(R"([[{"ability":"int","minimum":14}],[{"ability":"wis","minimum":14}]])"));
    // nothing named: no requirement, and the record is as it always was
    CHECK_FALSE(runesmith({}, 13, false).contains("multiclassPrerequisites"));
    // a minimum that makes no sense is the book's 13; something that is not an ability is let go
    CHECK(runesmith({"str"}, 0, false)["multiclassPrerequisites"] == OrderedJson::parse(R"([[{"ability":"str","minimum":13}]])"));
    CHECK(runesmith({"luck", "str"}, 13, false)["multiclassPrerequisites"] == OrderedJson::parse(R"([[{"ability":"str","minimum":13}]])"));
    CHECK_FALSE(runesmith({"luck"}, 13, false).contains("multiclassPrerequisites"));
}

TEST_CASE("a homebrew class is held to the requirement it declares, as the class entered and as the class left",
          "[multiclass][prerequisites][homebrew][cre-01]") {
    const ItemCatalog all = withClass(runesmith({"int", "wis"}, 14, false));   // 14 in both: human 13 + 1 base 13 would be 14
    CharacterDocument fighter = made("fighter", with(kLow, "str", 12));   // Intelligence 10, Wisdom 10
    std::set<std::string> lacked;
    std::string text;
    for (const auto& l : multiclassLacks(fighter, "runesmith", all)) {
        lacked.insert(l.classId);
        if (l.classId == "runesmith") text = l.text;
    }
    CHECK(lacked.count("runesmith") == 1);
    CHECK(text == "Runesmith needs Intelligence 14 and Wisdom 14");

    // met: nothing lacking
    CharacterDocument able = made("fighter", with(with(with(kLow, "str", 12), "int", 13), "wis", 13));
    CHECK(multiclassLacks(able, "runesmith", all).empty());

    // one that is enough when any one suffices
    const ItemCatalog either = withClass(runesmith({"int", "wis"}, 14, true));
    CharacterDocument oneOnly = made("fighter", with(with(kLow, "str", 12), "int", 13));
    CHECK(multiclassLacks(oneOnly, "runesmith", either).empty());
    CHECK(multiclassLacks(oneOnly, "runesmith", all).size() == 1);

    // a character that holds the homebrew class and takes another is held to the homebrew class's requirement as well
    CharacterSpec spec;
    spec.id = "mc-hb";
    spec.name = "Hb";
    spec.rulesetId = "dnd5e-2014";
    spec.classId = "runesmith";
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.stats = kLow;
    spec.level = 2;
    CreationResult made2 = createCharacter(spec, testsupport::ids(), all, LevelRules{});
    REQUIRE(made2.character.has_value());
    bool leftHeld = false;
    for (const auto& l : multiclassLacks(*made2.character, "fighter", all)) leftHeld = leftHeld || l.classId == "runesmith";
    CHECK(leftHeld);
}

TEST_CASE("a level in a class whose declared requirement is not met is refused", "[multiclass][prerequisites][homebrew][cre-01]") {
    const ItemCatalog all = withClass(runesmith({"int"}, 15, false));
    CharacterDocument fighter = made("fighter", with(kLow, "str", 12));
    const LevelUpResult refused = levelUpClass(fighter, testsupport::ids(), "runesmith", all, LevelRules{}, std::nullopt);
    CHECK_FALSE(refused.done);
    CHECK(refused.note.find("Runesmith needs Intelligence 15") != std::string::npos);
    LevelRules off;
    off.multiclassPrerequisites = false;
    CHECK(levelUpClass(fighter, testsupport::ids(), "runesmith", all, off, std::nullopt).done);
}
