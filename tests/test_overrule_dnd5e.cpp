// MIG-015 / CRE: overruling in the 5e rules. Where a rule stops an attempt, the person may go ahead anyway: cast with no slot, surge with no Action Surge left, use
// an ability the turn has no action for, attune to one item too many, take a class the abilities do not allow. The mechanic is core/mechanics/Overrule.h; these
// tests are the 5e meaning of "anyway", written out apart from the code.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/Restrictions.h"
#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Hitpoints.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;
using mechanics::OverruleSet;

namespace {

using testsupport::srdItems;

CharacterDocument load(const std::string& relative) {
    auto result = CharacterDocument::parse(testsupport::readFixture(relative));
    REQUIRE(result.ok());
    return *result.document;
}

// the fixture wizard, who has the spell: prepared or not
CharacterDocument wizardWith(const std::string& spellId, bool prepared) {
    CharacterDocument doc = load("characters/TEST-Wizard-5.json");
    grantEntitlement(doc.entity(), OrderedJson{{"kind", "spell_access"}, {"key", spellId}, {"sourceKind", "manual"}}, &srdItems());
    if (prepared) doc.entity()["spellcasting"]["prepared"].push_back(spellId);
    reconcileEntity(doc, &srdItems());
    return doc;
}

void spendEverySlot(CharacterDocument& doc) {
    for (auto& [tier, slot] : doc.entity()["spellcasting"]["slots"].items()) slot["used"] = slot.value("total", 0);
}

CardUse cast(const std::string& spellId, std::vector<std::string> overrule = {}) {
    CardUse use;
    use.featureId = spellId;
    use.overrule = OverruleSet::of(overrule);
    use.payment = SlotOption{SlotOption::Kind::Normal, "1"};   // a wizard with several levels of slot is asked which pays
    return use;
}

std::set<std::string> idsOf(const std::vector<mechanics::Restriction>& v) {
    std::set<std::string> out;
    for (const auto& r : v) out.insert(r.id);
    return out;
}

int slotsUsed(const CharacterDocument& doc) {
    int n = 0;
    for (const auto& [tier, slot] : doc.entity()["spellcasting"]["slots"].items()) n += slot.value("used", 0);
    return n;
}

CharacterDocument fighterWithActionSurge() {
    CharacterSpec s;
    s.id = "surge";
    s.name = "Surge";
    s.rulesetId = "dnd5e-2014";
    s.classId = "fighter";
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 15}, {"dex", 13}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 8}};
    s.level = 2;
    CreationResult r = createCharacter(s, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(r.character.has_value());
    return std::move(*r.character);
}

int surgeLeft(const CharacterDocument& doc) {
    for (const auto& r : doc.entity()["resources"]["custom"])
        if (r.value("id", std::string()) == "action_surge_pool") return r.value("current", -1);
    return -99;
}

}   // namespace

// ── an ability's resource ──────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("an Action Surge used up is refused, naming the restriction, and changes nothing", "[overrule][dnd5e]") {
    CharacterDocument doc = fighterWithActionSurge();
    CardUse use;
    use.featureId = "action_surge";
    REQUIRE(useActionCard(doc, use, &srdItems()).used);
    REQUIRE(surgeLeft(doc) == 0);

    const std::string before = doc.serialize();
    const CardUseResult again = useActionCard(doc, use, &srdItems());
    CHECK_FALSE(again.used);
    CHECK(idsOf(again.blockedBy) == std::set<std::string>({restriction::kNoResource}));
    CHECK(again.note.find("Action Surge") != std::string::npos);
    CHECK(doc.serialize() == before);
}

TEST_CASE("an Action Surge used up can be overruled: it is used, and what is left is spent, never below none", "[overrule][dnd5e]") {
    CharacterDocument doc = fighterWithActionSurge();
    CardUse use;
    use.featureId = "action_surge";
    REQUIRE(useActionCard(doc, use, &srdItems()).used);

    use.overrule = OverruleSet::of({restriction::kNoResource});
    const CardUseResult again = useActionCard(doc, use, &srdItems());
    REQUIRE(again.used);
    CHECK(idsOf(again.overruled) == std::set<std::string>({restriction::kNoResource}));
    CHECK(again.blockedBy.empty());
    CHECK(surgeLeft(doc) == 0);   // not minus one
}

TEST_CASE("overruling something else does not overrule the resource", "[overrule][dnd5e]") {
    CharacterDocument doc = fighterWithActionSurge();
    CardUse use;
    use.featureId = "action_surge";
    REQUIRE(useActionCard(doc, use, &srdItems()).used);
    use.overrule = OverruleSet::of({restriction::kNotPrepared, restriction::kNoSpellSlot});
    const CardUseResult again = useActionCard(doc, use, &srdItems());
    CHECK_FALSE(again.used);
    CHECK(idsOf(again.blockedBy) == std::set<std::string>({restriction::kNoResource}));
}

// ── spells ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a spell that is refused for want of a chosen slot leaves the turn's action unspent", "[cards][dnd5e]") {
    CharacterDocument doc = wizardWith("magic_missile", true);
    doc.entity()["turnState"] = OrderedJson{{"actionUsed", false}, {"bonusActionUsed", false}, {"reactionUsed", false}};
    CardUse use = cast("magic_missile");
    use.payment.reset();   // a fifth-level wizard has three levels of slot that could pay, and none was named
    const std::string before = doc.serialize();
    const CardUseResult asked = useActionCard(doc, use, &srdItems());
    CHECK_FALSE(asked.used);
    CHECK(asked.note == "Choose which slot to spend");
    CHECK(doc.serialize() == before);   // the action used to be marked spent before the refusal, so the second try was "already used your action"
    CHECK(useActionCard(doc, cast("magic_missile"), &srdItems()).used);
}

TEST_CASE("a spell with no slot left is refused, and cast anyway it spends no slot", "[overrule][dnd5e]") {
    CharacterDocument doc = wizardWith("magic_missile", true);
    spendEverySlot(doc);
    const int spent = slotsUsed(doc);

    const std::string before = doc.serialize();
    const CardUseResult refused = useActionCard(doc, cast("magic_missile"), &srdItems());
    CHECK_FALSE(refused.used);
    CHECK(idsOf(refused.blockedBy) == std::set<std::string>({restriction::kNoSpellSlot}));
    CHECK(doc.serialize() == before);

    const CardUseResult anyway = useActionCard(doc, cast("magic_missile", {restriction::kNoSpellSlot}), &srdItems());
    REQUIRE(anyway.used);
    CHECK(idsOf(anyway.overruled) == std::set<std::string>({restriction::kNoSpellSlot}));
    CHECK(slotsUsed(doc) == spent);   // nothing was taken from an empty pool, and nothing went below it
}

TEST_CASE("a spell that is not prepared is refused, and cast anyway it spends its slot", "[overrule][dnd5e]") {
    CharacterDocument doc = wizardWith("magic_missile", false);
    const CardUseResult refused = useActionCard(doc, cast("magic_missile"), &srdItems());
    CHECK_FALSE(refused.used);
    CHECK(idsOf(refused.blockedBy) == std::set<std::string>({restriction::kNotPrepared}));
    CHECK(slotsUsed(doc) == 0);

    const CardUseResult anyway = useActionCard(doc, cast("magic_missile", {restriction::kNotPrepared}), &srdItems());
    REQUIRE(anyway.used);
    CHECK(slotsUsed(doc) == 1);   // an overruled preparation does not excuse the slot
}

TEST_CASE("a spell cast when the turn's action is spent is refused, and cast anyway the action stays spent", "[overrule][dnd5e]") {
    CharacterDocument doc = wizardWith("magic_missile", true);
    doc.entity()["turnState"] = OrderedJson{{"actionUsed", true}, {"bonusActionUsed", false}, {"reactionUsed", false}};
    const CardUseResult refused = useActionCard(doc, cast("magic_missile"), &srdItems());
    CHECK_FALSE(refused.used);
    CHECK(idsOf(refused.blockedBy) == std::set<std::string>({restriction::kActionEconomy}));

    const CardUseResult anyway = useActionCard(doc, cast("magic_missile", {restriction::kActionEconomy}), &srdItems());
    REQUIRE(anyway.used);
    CHECK(doc.entity()["turnState"].value("actionUsed", false));
    CHECK(slotsUsed(doc) == 1);
}

TEST_CASE("every restriction in the way is told at once, and every one must be overruled", "[overrule][dnd5e]") {
    CharacterDocument doc = wizardWith("magic_missile", false);
    spendEverySlot(doc);
    doc.entity()["turnState"] = OrderedJson{{"actionUsed", true}, {"bonusActionUsed", false}, {"reactionUsed", false}};

    const CardUseResult refused = useActionCard(doc, cast("magic_missile"), &srdItems());
    CHECK_FALSE(refused.used);
    CHECK(idsOf(refused.blockedBy) == std::set<std::string>({restriction::kActionEconomy, restriction::kNoSpellSlot, restriction::kNotPrepared}));

    const CardUseResult partial = useActionCard(doc, cast("magic_missile", {restriction::kActionEconomy, restriction::kNoSpellSlot}), &srdItems());
    CHECK_FALSE(partial.used);
    CHECK(idsOf(partial.blockedBy) == std::set<std::string>({restriction::kNotPrepared}));

    const CardUseResult all =
        useActionCard(doc, cast("magic_missile", {restriction::kActionEconomy, restriction::kNoSpellSlot, restriction::kNotPrepared}), &srdItems());
    CHECK(all.used);
    CHECK(idsOf(all.overruled) == std::set<std::string>({restriction::kActionEconomy, restriction::kNoSpellSlot, restriction::kNotPrepared}));
}

TEST_CASE("an ability used at 0 hit points is refused, and the old flag and the new decision say the same thing", "[overrule][dnd5e]") {
    CharacterDocument doc = fighterWithActionSurge();
    doc.entity()["resources"]["hp"]["current"] = 0;
    CardUse use;
    use.featureId = "action_surge";
    const CardUseResult refused = useActionCard(doc, use, &srdItems());
    CHECK_FALSE(refused.used);
    CHECK(idsOf(refused.blockedBy) == std::set<std::string>({restriction::kIncapacitated}));

    CharacterDocument viaDecision = doc;
    use.overrule = OverruleSet::of({restriction::kIncapacitated});
    CHECK(useActionCard(viaDecision, use, &srdItems()).used);

    CharacterDocument viaFlag = doc;
    CardUse legacy;
    legacy.featureId = "action_surge";
    legacy.bypassIncapacitated = true;
    CHECK(useActionCard(viaFlag, legacy, &srdItems()).used);
    CHECK(viaDecision.serialize() == viaFlag.serialize());
}

TEST_CASE("a card that cannot be used for an overrulable reason says so, and one that cannot at all does not", "[overrule][dnd5e]") {
    CharacterDocument doc = wizardWith("magic_missile", false);
    spendEverySlot(doc);
    const CardSet set = generateActionCards(doc, &srdItems());
    const OrderedJson* card = nullptr;
    for (const auto& c : set.cards) {
        if (c.value("featureId", std::string()) == "magic_missile") card = &c;
    }
    REQUIRE(card != nullptr);
    CHECK_FALSE(card->value("available", true));
    REQUIRE(card->contains("blockedBy"));
    std::set<std::string> ids;
    for (const auto& r : (*card)["blockedBy"]) ids.insert(r.value("id", std::string()));
    CHECK(ids == std::set<std::string>({restriction::kNoSpellSlot, restriction::kNotPrepared}));
    for (const auto& r : (*card)["blockedBy"]) CHECK_FALSE(r.value("reason", std::string()).empty());

    // a character who is dead has nothing to go ahead with
    CharacterDocument dead = wizardWith("magic_missile", true);
    dead.entity()["resources"]["hp"]["current"] = 0;
    dead.entity()["resources"]["deathSaves"]["failures"] = 3;
    const CardSet deadSet = generateActionCards(dead, &srdItems());
    for (const auto& c : deadSet.cards) {
        if (c.value("featureId", std::string()) != "magic_missile") continue;
        CHECK_FALSE(c.value("available", true));
        CHECK_FALSE(c.contains("blockedBy"));
    }
    const CardUseResult deadUse =
        useActionCard(dead, cast("magic_missile", {restriction::kIncapacitated, restriction::kNoSpellSlot, restriction::kNotPrepared}), &srdItems());
    CHECK_FALSE(deadUse.used);
}

// ── attunement ─────────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("attuning to one item too many is refused, and attuned anyway it goes past the limit", "[overrule][dnd5e]") {
    CharacterDocument doc = load("characters/TEST-Wizard-5.json");
    for (int i = 0; i < 4; ++i) REQUIRE(addItem(doc, testsupport::ids(), "quarterstaff", &srdItems()).changed);
    // four separate copies are not stacked for a stateful item; attune the first three
    std::vector<std::string> ids;
    for (const auto& inst : doc.entity()["inventory"]["carried"]) ids.push_back(inst.value("id", std::string()));
    REQUIRE(ids.size() >= 4);
    for (int i = 0; i < 3; ++i) REQUIRE(toggleAttunement(doc, "quarterstaff", ids[i], &srdItems()).changed);
    REQUIRE(countAttuned(doc.entity()) == 3);

    const SheetResult refused = toggleAttunement(doc, "quarterstaff", ids[3], &srdItems());
    CHECK_FALSE(refused.changed);
    CHECK(idsOf(refused.blockedBy) == std::set<std::string>({restriction::kAttunementFull}));
    CHECK(countAttuned(doc.entity()) == 3);

    const SheetResult anyway = toggleAttunement(doc, "quarterstaff", ids[3], &srdItems(), OverruleSet::of({restriction::kAttunementFull}));
    CHECK(anyway.changed);
    CHECK(idsOf(anyway.overruled) == std::set<std::string>({restriction::kAttunementFull}));
    CHECK(countAttuned(doc.entity()) == 4);

    // ending an attunement was never restricted, and overruling nothing is not an overrule
    const SheetResult ended = toggleAttunement(doc, "quarterstaff", ids[3], &srdItems(), OverruleSet::of({restriction::kAttunementFull}));
    CHECK(ended.changed);
    CHECK(ended.overruled.empty());
}

// ── a new class ────────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a class whose abilities are short is refused naming the restriction, and taken anyway when overruled", "[overrule][dnd5e]") {
    CharacterSpec s;
    s.id = "mc";
    s.name = "Multi";
    s.rulesetId = "dnd5e-2014";
    s.classId = "fighter";
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 9}, {"dex", 12}, {"con", 14}, {"int", 9}, {"wis", 9}, {"cha", 9}};
    s.level = 3;
    CreationResult made = createCharacter(s, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    CharacterDocument doc = *made.character;

    const std::string before = doc.serialize();
    const LevelUpResult refused = levelUpClass(doc, testsupport::ids(), "wizard", srdItems(), LevelRules{}, std::nullopt);
    CHECK_FALSE(refused.done);
    CHECK(idsOf(refused.blockedBy) == std::set<std::string>({restriction::kMulticlassRequirements}));
    CHECK(refused.note.find("Intelligence 13") != std::string::npos);
    CHECK(doc.serialize() == before);

    const LevelUpResult anyway =
        levelUpClass(doc, testsupport::ids(), "wizard", srdItems(), LevelRules{}, std::nullopt, OverruleSet::of({restriction::kMulticlassRequirements}));
    CHECK(anyway.done);
    CHECK(idsOf(anyway.overruled) == std::set<std::string>({restriction::kMulticlassRequirements}));
}

TEST_CASE("a table that bans multiclassing is not a restriction to overrule", "[overrule][dnd5e]") {
    CharacterDocument doc = fighterWithActionSurge();
    LevelRules closed;
    closed.allowMulticlass = false;
    const LevelUpResult r =
        levelUpClass(doc, testsupport::ids(), "wizard", srdItems(), closed, std::nullopt, OverruleSet::of({restriction::kMulticlassRequirements}));
    CHECK_FALSE(r.done);
    CHECK(r.blockedBy.empty());   // the table decided, not a rule of the book
}

// ── a hit die when none is left ────────────────────────────────────────────────────────────────────────────────────────────

namespace {

int hitDiceLeft(const CharacterDocument& doc) { return doc.entity()["resources"]["hitDice"].value("remaining", -99); }

CharacterDocument fighterWithNoHitDiceLeft() {
    CharacterDocument doc = fighterWithActionSurge();
    for (int i = 0; i < 2; ++i) REQUIRE(spendHitDie(doc, 5, std::nullopt, &srdItems()).changed);
    REQUIRE(hitDiceLeft(doc) == 0);
    doc.entity()["resources"]["hp"]["current"] = 1;   // hurt, so a die has something to heal
    return doc;
}

}   // namespace

TEST_CASE("a hit die with none left is refused, naming the restriction, and changes nothing", "[overrule][dnd5e][hitdice]") {
    CharacterDocument doc = fighterWithNoHitDiceLeft();
    const std::string before = doc.serialize();
    const HpChange refused = spendHitDie(doc, 5, std::nullopt, &srdItems());
    CHECK_FALSE(refused.changed);
    CHECK(idsOf(refused.blockedBy) == std::set<std::string>({restriction::kNoHitDice}));
    CHECK(doc.serialize() == before);
}

TEST_CASE("a hit die spent anyway heals, and the count stays at none rather than going below", "[overrule][dnd5e][hitdice]") {
    CharacterDocument doc = fighterWithNoHitDiceLeft();
    const HpChange anyway = spendHitDie(doc, 5, std::nullopt, &srdItems(), OverruleSet::of({restriction::kNoHitDice}));
    REQUIRE(anyway.changed);
    CHECK(anyway.applied > 0);
    CHECK(doc.entity()["resources"]["hp"].value("current", 0) > 1);
    CHECK(idsOf(anyway.overruled) == std::set<std::string>({restriction::kNoHitDice}));
    CHECK(anyway.blockedBy.empty());
    CHECK(hitDiceLeft(doc) == 0);   // not minus one
}

TEST_CASE("a hit die that is there is spent as ever, and nothing is told as overruled", "[overrule][dnd5e][hitdice]") {
    CharacterDocument doc = fighterWithActionSurge();
    doc.entity()["resources"]["hp"]["current"] = 1;
    const HpChange r = spendHitDie(doc, 5, std::nullopt, &srdItems(), OverruleSet::of({restriction::kNoHitDice}));
    REQUIRE(r.changed);
    CHECK(r.overruled.empty());
    CHECK(hitDiceLeft(doc) == 1);
}

TEST_CASE("a die size with none left among several is refused, and spent anyway leaves the other dice alone", "[overrule][dnd5e][hitdice]") {
    CharacterDocument doc = fighterWithActionSurge();
    doc.entity()["resources"]["hitDice"] = OrderedJson::parse(R"({"die":10,"total":3,"remaining":2,"pools":[
        {"die":10,"total":1,"remaining":0},{"die":6,"total":2,"remaining":2}]})");
    doc.entity()["resources"]["hp"]["current"] = 1;

    const HpChange refused = spendHitDie(doc, 5, 10, &srdItems());
    CHECK_FALSE(refused.changed);
    CHECK(idsOf(refused.blockedBy) == std::set<std::string>({restriction::kNoHitDice}));

    const HpChange anyway = spendHitDie(doc, 5, 10, &srdItems(), OverruleSet::of({restriction::kNoHitDice}));
    REQUIRE(anyway.changed);
    const OrderedJson& pools = doc.entity()["resources"]["hitDice"]["pools"];
    CHECK(pools[0].value("remaining", -9) == 0);
    CHECK(pools[1].value("remaining", -9) == 2);
    CHECK(hitDiceLeft(doc) == 2);
}

TEST_CASE("overruling cannot choose a die for you: with several dice and none named it still asks which", "[overrule][dnd5e][hitdice]") {
    CharacterDocument doc = fighterWithActionSurge();
    doc.entity()["resources"]["hitDice"] = OrderedJson::parse(R"({"die":10,"total":2,"remaining":0,"pools":[
        {"die":10,"total":1,"remaining":0},{"die":6,"total":1,"remaining":0}]})");
    const HpChange r = spendHitDie(doc, 5, std::nullopt, &srdItems(), OverruleSet::of({restriction::kNoHitDice}));
    CHECK_FALSE(r.changed);
    CHECK(r.note.find("which hit die") != std::string::npos);
}

// ── a beast form while in one ──────────────────────────────────────────────────────────────────────────────────────────────

namespace {

struct ShapeUse {
    CardUse use;
    std::vector<std::string> options;   // "form:<id>" of the forms the card offers
};

ShapeUse wildShapeOf(const CharacterDocument& doc) {
    ShapeUse out;
    for (const auto& c : generateActionCards(doc, &srdItems()).cards) {
        if (c.value("featureId", std::string()) != "wild_shape") continue;
        out.use.featureId = "wild_shape";
        for (const auto& o : c["activation"]["options"]) out.options.push_back(o.value("id", std::string()));
    }
    REQUIRE(out.options.size() >= 2);
    return out;
}

std::string formOf(const CharacterDocument& doc) {
    const OrderedJson& ws = doc.entity()["wildShapeState"];
    return ws.is_object() ? ws.value("formId", std::string()) : std::string();
}

int shapesLeft(const CharacterDocument& doc) {
    for (const auto& r : doc.entity()["resources"]["custom"])
        if (r.value("id", std::string()) == "wild_shape_pool") return r.value("current", -1);
    return -99;
}

}   // namespace

TEST_CASE("another beast form while in one is refused, naming the restriction, and changes nothing", "[overrule][dnd5e][wildshape]") {
    CharacterDocument doc = load("characters/TEST-Druid-4.json");
    ShapeUse shape = wildShapeOf(doc);
    shape.use.optionId = shape.options[0];
    REQUIRE(useActionCard(doc, shape.use, &srdItems()).used);
    REQUIRE_FALSE(formOf(doc).empty());
    resetTurnEconomy(doc.entity());

    const std::string before = doc.serialize();
    shape.use.optionId = shape.options[1];
    const CardUseResult refused = useActionCard(doc, shape.use, &srdItems());
    CHECK_FALSE(refused.used);
    CHECK(idsOf(refused.blockedBy) == std::set<std::string>({restriction::kAlreadyInForm}));
    CHECK(doc.serialize() == before);
}

TEST_CASE("another beast form overruled replaces the form in place, and the use is spent as usual", "[overrule][dnd5e][wildshape]") {
    CharacterDocument doc = load("characters/TEST-Druid-4.json");
    ShapeUse shape = wildShapeOf(doc);
    shape.use.optionId = shape.options[0];
    REQUIRE(useActionCard(doc, shape.use, &srdItems()).used);
    const std::string first = formOf(doc);
    const int ownHp = doc.entity()["resources"]["hp"].value("current", 0);
    const int left = shapesLeft(doc);
    resetTurnEconomy(doc.entity());

    shape.use.optionId = shape.options[1];
    shape.use.overrule = OverruleSet::of({restriction::kAlreadyInForm});
    const CardUseResult anyway = useActionCard(doc, shape.use, &srdItems());
    REQUIRE(anyway.used);
    CHECK(idsOf(anyway.overruled) == std::set<std::string>({restriction::kAlreadyInForm}));
    CHECK(doc.entity()["wildShapeState"].value("active", false));
    CHECK(formOf(doc) != first);
    CHECK(formOf(doc) == shape.options[1].substr(5));
    CHECK(shapesLeft(doc) == left - 1);   // changing form is a use of Wild Shape like any other
    CHECK(doc.entity()["resources"]["hp"].value("current", -1) == ownHp);   // the druid's own hit points wait underneath, as ever
}

TEST_CASE("a form that does not suit the character is not a restriction to overrule", "[overrule][dnd5e][wildshape]") {
    CharacterDocument doc = load("characters/TEST-Druid-4.json");
    ShapeUse shape = wildShapeOf(doc);
    shape.use.optionId = shape.options[0];
    REQUIRE(useActionCard(doc, shape.use, &srdItems()).used);
    resetTurnEconomy(doc.entity());
    shape.use.optionId = "form:no_such_beast";
    shape.use.overrule = OverruleSet::of({restriction::kAlreadyInForm});
    const CardUseResult r = useActionCard(doc, shape.use, &srdItems());
    CHECK_FALSE(r.used);
}

// ── an option whose prerequisites are not met ──────────────────────────────────────────────────────────────────────────────

namespace {

OrderedJson requiresOption(const std::string& other, const std::string& label) {
    return OrderedJson::array({OrderedJson{{"kind", "has_option"}, {"optionId", other}, {"label", label}}});
}

OrderedJson poolEntry(const std::string& id, const OrderedJson& requires_, const std::string& featureId) {
    OrderedJson o = OrderedJson{{"id", id},
                                {"label", id},
                                {"value", OrderedJson{{"id", featureId},
                                                      {"name", featureId},
                                                      {"source", OrderedJson{{"kind", "class"}, {"refId", "fighter"}}},
                                                      {"level", 1},
                                                      {"isActive", true},
                                                      {"effects", OrderedJson::array()},
                                                      {"actions", OrderedJson::array()},
                                                      {"choices", OrderedJson::array()}}}};
    if (!requires_.empty()) o["requires"] = requires_;
    return o;
}

OrderedJson poolDefinition(const std::string& choiceId, const std::vector<OrderedJson>& pool, int count) {
    OrderedJson def = OrderedJson{{"id", choiceId},
                                  {"kind", "feature_pool"},
                                  {"count", count},
                                  {"pool", OrderedJson::array()},
                                  {"grants", OrderedJson::array()},
                                  {"required", true},
                                  {"replace", OrderedJson{{"timing", "level_up"}, {"rule", "test rule"}}}};
    for (const auto& o : pool) def["pool"].push_back(o);
    return def;
}

// a fighter with a pool choice still to make: opt_b needs opt_a, which the character does not hold
CharacterDocument fighterWithPoolToChoose() {
    CharacterDocument doc = load("synthetic/choices-5e-fighter-L1.json");
    doc.entity()["choices"].push_back(OrderedJson{
        {"id", "pool_pick"},
        {"definition",
         poolDefinition("pool_pick",
                        {poolEntry("opt_a", OrderedJson::array(), "feat_opt_a"), poolEntry("opt_b", requiresOption("opt_a", "Option A"), "feat_opt_b")}, 1)},
        {"grantedAt", 1},
        {"resolved", false},
        {"selections", OrderedJson::array()}});
    return doc;
}

bool holds(const CharacterDocument& doc, const std::string& featureId) {
    for (const auto& f : doc.entity()["features"])
        if (f.value("id", std::string()) == featureId) return true;
    return false;
}

}   // namespace

TEST_CASE("an option whose prerequisites are not met is refused, naming the restriction and what it needs, and changes nothing",
          "[overrule][dnd5e][prerequisites]") {
    CharacterDocument doc = fighterWithPoolToChoose();
    const std::string before = doc.serialize();
    const ChoiceResult refused = applyPoolChoice(doc, "pool_pick", {"opt_b"}, srdItems());
    CHECK_FALSE(refused.done);
    CHECK(idsOf(refused.blockedBy) == std::set<std::string>({restriction::kPrerequisites}));
    CHECK(refused.note.find("Option A") != std::string::npos);
    CHECK(doc.serialize() == before);
}

TEST_CASE("an option taken anyway is granted, and what was set aside is told", "[overrule][dnd5e][prerequisites]") {
    CharacterDocument doc = fighterWithPoolToChoose();
    const ChoiceResult anyway = applyPoolChoice(doc, "pool_pick", {"opt_b"}, srdItems(), OverruleSet::of({restriction::kPrerequisites}));
    REQUIRE(anyway.done);
    CHECK(idsOf(anyway.overruled) == std::set<std::string>({restriction::kPrerequisites}));
    CHECK(holds(doc, "feat_opt_b"));
}

TEST_CASE("overruling the prerequisites of an option whose are met tells nothing as overruled", "[overrule][dnd5e][prerequisites]") {
    CharacterDocument doc = fighterWithPoolToChoose();
    const ChoiceResult r = applyPoolChoice(doc, "pool_pick", {"opt_a"}, srdItems(), OverruleSet::of({restriction::kPrerequisites}));
    REQUIRE(r.done);
    CHECK(r.overruled.empty());
}

TEST_CASE("overruling something else does not overrule an option's prerequisites", "[overrule][dnd5e][prerequisites]") {
    CharacterDocument doc = fighterWithPoolToChoose();
    const ChoiceResult r = applyPoolChoice(doc, "pool_pick", {"opt_b"}, srdItems(), OverruleSet::of({restriction::kNoSpellSlot, restriction::kNoResource}));
    CHECK_FALSE(r.done);
    CHECK(idsOf(r.blockedBy) == std::set<std::string>({restriction::kPrerequisites}));
}

TEST_CASE("a pending option tells what stands in its way, as a restriction", "[overrule][dnd5e][prerequisites]") {
    CharacterDocument doc = fighterWithPoolToChoose();
    const OrderedJson rows = describePendingChoices(doc, srdItems());
    const OrderedJson* b = nullptr;
    const OrderedJson* a = nullptr;
    for (const auto& row : rows) {
        if (row.value("id", std::string()) != "pool_pick") continue;
        for (const auto& o : row["options"]) {
            if (o.value("id", std::string()) == "opt_b") b = &o;
            if (o.value("id", std::string()) == "opt_a") a = &o;
        }
    }
    REQUIRE(b != nullptr);
    REQUIRE(a != nullptr);
    REQUIRE(b->contains("blockedBy"));
    REQUIRE((*b)["blockedBy"].size() == 1);
    CHECK((*b)["blockedBy"][0].value("id", std::string()) == restriction::kPrerequisites);
    CHECK((*b)["blockedBy"][0].value("reason", std::string()).find("Option A") != std::string::npos);
    CHECK(a->value("blockedBy", OrderedJson::array()).empty());
}

TEST_CASE("a swap to an option whose prerequisites fall with the old one is refused, and goes ahead when overruled", "[overrule][dnd5e][prerequisites]") {
    CharacterDocument doc = load("synthetic/choices-5e-fighter-L1.json");
    const OrderedJson def = poolDefinition(
        "swap", {poolEntry("opt_a", OrderedJson::array(), "feat_opt_a"), poolEntry("opt_f", requiresOption("opt_a", "Option A"), "feat_opt_f")}, 1);
    doc.entity()["choices"].push_back(
        OrderedJson{{"id", "swap"}, {"definition", def}, {"grantedAt", 1}, {"resolved", true}, {"selections", OrderedJson::array({"opt_a"})}});
    doc.entity()["features"].push_back(def["pool"][0]["value"]);

    const std::string before = doc.serialize();
    const ChoiceResult refused = replacePoolOption(doc, "swap", "opt_a", "opt_f", srdItems());
    CHECK_FALSE(refused.done);
    CHECK(idsOf(refused.blockedBy) == std::set<std::string>({restriction::kPrerequisites}));
    CHECK(doc.serialize() == before);

    const ChoiceResult anyway = replacePoolOption(doc, "swap", "opt_a", "opt_f", srdItems(), OverruleSet::of({restriction::kPrerequisites}));
    REQUIRE(anyway.done);
    CHECK(idsOf(anyway.overruled) == std::set<std::string>({restriction::kPrerequisites}));
    CHECK(holds(doc, "feat_opt_f"));
    CHECK_FALSE(holds(doc, "feat_opt_a"));
}

TEST_CASE("a swap that would leave another option without its prerequisite is not one to overrule", "[overrule][dnd5e][prerequisites]") {
    CharacterDocument doc = load("synthetic/choices-5e-fighter-L1.json");
    const OrderedJson def =
        poolDefinition("dep",
                       {poolEntry("opt_a", OrderedJson::array(), "feat_opt_a"), poolEntry("opt_b", requiresOption("opt_a", "Option A"), "feat_opt_b"),
                        poolEntry("opt_c", OrderedJson::array(), "feat_opt_c")},
                       2);
    doc.entity()["choices"].push_back(
        OrderedJson{{"id", "dep"}, {"definition", def}, {"grantedAt", 1}, {"resolved", true}, {"selections", OrderedJson::array({"opt_a", "opt_b"})}});
    doc.entity()["features"].push_back(def["pool"][0]["value"]);
    doc.entity()["features"].push_back(def["pool"][1]["value"]);
    const ChoiceResult r = replacePoolOption(doc, "dep", "opt_a", "opt_c", srdItems(), OverruleSet::of({restriction::kPrerequisites}));
    CHECK_FALSE(r.done);
    CHECK(r.blockedBy.empty());   // something else holds on to it; nothing to go ahead with
    CHECK(holds(doc, "feat_opt_a"));
}

TEST_CASE("the swap candidates tell their unmet prerequisites as restrictions too", "[overrule][dnd5e][prerequisites]") {
    CharacterDocument doc = load("synthetic/choices-5e-fighter-L1.json");
    const OrderedJson def = poolDefinition(
        "swap", {poolEntry("opt_a", OrderedJson::array(), "feat_opt_a"), poolEntry("opt_f", requiresOption("opt_x", "Option X"), "feat_opt_f")}, 1);
    doc.entity()["choices"].push_back(
        OrderedJson{{"id", "swap"}, {"definition", def}, {"grantedAt", 1}, {"resolved", true}, {"selections", OrderedJson::array({"opt_a"})}});
    const OrderedJson candidates = poolOptionCandidates(doc, "swap", "opt_a", srdItems());
    REQUIRE(candidates.size() == 1);
    REQUIRE(candidates[0].contains("blockedBy"));
    CHECK(candidates[0]["blockedBy"][0].value("id", std::string()) == restriction::kPrerequisites);
}

// Decision 10 of 2026-11-25 (as the phone does it): the beast forms past a Druid's limits are offered after the ones it may take, each saying
// why, and one is taken only when the person overrules the limits. Overrule lifts the limits only: anything that is not a 2014 beast stays out.
namespace {
const OrderedJson* wildShapeCard(const CharacterDocument& doc) {
    static OrderedJson cards;
    cards = generateActionCards(doc, &srdItems()).cards;
    for (const auto& c : cards)
        if (c.value("featureId", std::string()) == "wild_shape") return &c;
    return nullptr;
}
}   // namespace

TEST_CASE("the forms past a Druid's limits follow the ones it may take, each with its reason", "[overrule][dnd5e][wildshape]") {
    const CharacterDocument doc = load("characters/TEST-Druid-4.json");   // level 4: up to CR 1/2, swimming, no flying
    const OrderedJson* card = wildShapeCard(doc);
    REQUIRE(card);
    bool pastStarted = false;
    std::map<std::string, std::string> reasons;
    for (const auto& o : (*card)["activation"]["options"]) {
        const bool past = o.contains("overruleReason");
        if (past) pastStarted = true;
        CHECK(past == pastStarted);   // every allowed form first, then every one past the limits
        if (past) reasons[o.value("id", std::string())] = o["overruleReason"].get<std::string>();
    }
    CHECK(reasons.at("form:giant_eagle") == "CR 1 is over your limit of CR 1/2. A flying speed needs Druid level 8.");
    CHECK(reasons.at("form:eagle") == "A flying speed needs Druid level 8.");
    CHECK(reasons.count("form:crocodile") == 0);   // within the limits
    CHECK(reasons.count("form:water_elemental") == 0);   // not a beast form a 2014 Druid takes at all
}

TEST_CASE("a form past the limits is refused naming them, and taken when overruled, spending a use", "[overrule][dnd5e][wildshape]") {
    CharacterDocument doc = load("characters/TEST-Druid-4.json");
    CardUse use;
    use.featureId = "wild_shape";
    use.optionId = std::string("form:giant_eagle");
    const std::string before = doc.serialize();
    const CardUseResult refused = useActionCard(doc, use, &srdItems());
    CHECK_FALSE(refused.used);
    CHECK(idsOf(refused.blockedBy) == std::set<std::string>({restriction::kBeastFormLimit}));
    CHECK(doc.serialize() == before);

    const int uses = shapesLeft(doc);
    use.overrule = OverruleSet::of({restriction::kBeastFormLimit});
    const CardUseResult taken = useActionCard(doc, use, &srdItems());
    CHECK(taken.used);
    CHECK(idsOf(taken.overruled) == std::set<std::string>({restriction::kBeastFormLimit}));
    CHECK(formOf(doc) == "giant_eagle");
    CHECK(shapesLeft(doc) == uses - 1);
}

TEST_CASE("overruling the limits does not let a Druid take what is not a 2014 beast form", "[overrule][dnd5e][wildshape]") {
    CharacterDocument doc = load("characters/TEST-Druid-4.json");
    CardUse use;
    use.featureId = "wild_shape";
    use.optionId = std::string("form:water_elemental");
    use.overrule = OverruleSet::of({restriction::kBeastFormLimit});
    CHECK_FALSE(useActionCard(doc, use, &srdItems()).used);
    CHECK(formOf(doc).empty());
}
