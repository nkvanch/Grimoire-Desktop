// An ability score improvement is +2 to one ability or +1 to two (SRD). Backlog 2/03, part 3 (found 2026-11-16): the engine, like the phone app,
// took more than +2 in total, and used up an improvement that raised nothing because every ability named was at the cap. Revision 2 of
// ability_score_improvement refuses both and leaves the choice open; a character pinned to revision 1 and the parity comparison keep the old rule.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/Dnd5eOperations.h"
#include "core/ruleset/dnd5e/Restrictions.h"
#include "core/ruleset/dnd5e/SpellProgression.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

const char* kChoice = "fighter:fighter_asi_4_4";

CharacterDocument fighter() { return testsupport::loadCharacter("synthetic/choices-5e-fighter-L8.json"); }

bool open(const CharacterDocument& doc) {
    for (const auto& c : doc.entity()["choices"])
        if (c.value("id", std::string()) == kChoice) return !c.value("resolved", false);
    return false;
}

int stat(const CharacterDocument& doc, const char* ability) { return doc.entity()["stats"].value(ability, 0); }

} // namespace

TEST_CASE("an improvement of more than +2 in all is refused and the choice stays open", "[asi][limits]") {
    CharacterDocument doc = fighter();
    REQUIRE(open(doc));
    const int str = stat(doc, "str");
    const ChoiceResult r = applyAsi(doc, kChoice, {{"str", 2}, {"dex", 1}}, 20, srdItems());
    CHECK_FALSE(r.done);
    CHECK_FALSE(r.note.empty());   // and says why
    CHECK(open(doc));
    CHECK(stat(doc, "str") == str);
    // +3 to one, and a negative amount, are refused too
    CHECK_FALSE(applyAsi(doc, kChoice, {{"str", 3}}, 20, srdItems()).done);
    CHECK_FALSE(applyAsi(doc, kChoice, {{"str", 3}, {"dex", -1}}, 20, srdItems()).done);
    // +2 to one, and +1 to two, are what it is
    CHECK(applyAsi(doc, kChoice, {{"str", 1}, {"dex", 1}}, 20, srdItems()).done);
    CHECK(stat(doc, "str") == str + 1);
}

TEST_CASE("an improvement that would raise nothing is refused and not used up", "[asi][limits]") {
    CharacterDocument doc = fighter();
    const int str = stat(doc, "str");
    const ChoiceResult r = applyAsi(doc, kChoice, {{"str", 2}}, str, srdItems());   // a cap at the score it has: nothing can go up
    CHECK_FALSE(r.done);
    CHECK(open(doc));
    CHECK(dnd5eOperations().find("dnd5e.ability_score_improvement")->current >= kAsiCheckedRevision);
}

TEST_CASE("before revision 2 (and in the phone app) an improvement took either", "[asi][limits]") {
    CharacterDocument doc = fighter();
    CHECK(applyAsi(doc, kChoice, {{"str", 2}, {"dex", 1}}, 20, srdItems(), false, false).done);
    CharacterDocument capped = fighter();
    CHECK(applyAsi(capped, kChoice, {{"str", 2}}, stat(capped, "str"), srdItems(), false, false).done);
    CHECK_FALSE(open(capped));
}

// Decision 10 of 2026-11-25 (as the phone does it): an improvement that would go past the ability cap is not trimmed to it; it is refused
// naming the cap, which a person may overrule for that improvement only. The +2 in all still holds when overruled.
TEST_CASE("an improvement past the ability cap is refused naming the cap, and taken in full when overruled", "[asi][limits][overrule]") {
    CharacterDocument doc = fighter();
    const int str = stat(doc, "str");
    const int effective = recomputeDerived(doc, &srdItems()).abilityScores["str"].get<int>();   // with what the species and the rest give
    const int cap = effective + 1;   // room for +1, asked for +2
    const ChoiceResult refused = applyAsi(doc, kChoice, {{"str", 2}}, cap, srdItems());
    CHECK_FALSE(refused.done);
    REQUIRE(refused.blockedBy.size() == 1);
    CHECK(refused.blockedBy.front().id == std::string(restriction::kAbilityCap));
    // the phone's words (its "Past the ability cap" dialog): each ability with the score it would reach, and the table's cap
    CHECK(refused.blockedBy.front().reason == "STR " + std::to_string(effective + 2) + ": the cap at this table is " + std::to_string(cap) + ".");
    CHECK(open(doc));
    CHECK(stat(doc, "str") == str);   // nothing trimmed and taken

    const ChoiceResult taken = applyAsi(doc, kChoice, {{"str", 2}}, cap, srdItems(), true, true, mechanics::OverruleSet::of({restriction::kAbilityCap}));
    CHECK(taken.done);
    CHECK(stat(doc, "str") == str + 2);   // past the cap, for this improvement only
    REQUIRE(taken.overruled.size() == 1);
    CHECK(taken.overruled.front().id == std::string(restriction::kAbilityCap));
}

TEST_CASE("overruling the cap does not lift the +2 in all", "[asi][limits][overrule]") {
    CharacterDocument doc = fighter();
    const ChoiceResult r = applyAsi(doc, kChoice, {{"str", 3}}, 10, srdItems(), true, true, mechanics::OverruleSet::of({restriction::kAbilityCap}));
    CHECK_FALSE(r.done);
    CHECK(r.blockedBy.empty());   // not something a person overrules
    CHECK(open(doc));
}

TEST_CASE("the cap an improvement needs is the highest score it would give", "[asi][limits][caps]") {
    const CharacterDocument doc = fighter();
    const OrderedJson scores = recomputeDerived(doc, &srdItems()).abilityScores;
    const int str = scores["str"].get<int>(), dex = scores["dex"].get<int>();
    CHECK(abilityCapNeeded(doc, {{"str", 1}, {"str", 1}}, srdItems()) == str + 2);   // named twice: both counted
    CHECK(abilityCapNeeded(doc, {{"str", 1}, {"dex", 1}}, srdItems()) == std::max(str, dex) + 1);
}
