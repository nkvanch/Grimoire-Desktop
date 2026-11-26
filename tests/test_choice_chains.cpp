// Dependent choice chains (engine gaps, Task 2): a choice that waits for an answer to an earlier one, opens when it is given, and goes back
// to waiting when the answer is changed, taking back what it gave.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/ChoiceChains.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <catch2/catch_test_macros.hpp>

using testsupport::hasFeature;

using testsupport::featureValue;

using namespace grimoire;

namespace {

using testsupport::srdItems;

// a feature pool of one-feature options; `unlock` lists the (choice, option) answers that open it
OrderedJson pool(const std::string& id, const std::vector<std::string>& options, const std::vector<std::pair<std::string, std::string>>& unlock = {}) {
    OrderedJson def = OrderedJson::object();
    def["id"] = id;
    def["kind"] = "feature_pool";
    def["prompt"] = "Pick for " + id;
    def["count"] = 1;
    def["pool"] = OrderedJson::array();
    for (const auto& o : options) def["pool"].push_back(OrderedJson{{"id", o}, {"label", o}, {"value", featureValue("feat_" + o)}});
    def["grants"] = OrderedJson::array();
    def["required"] = true;
    def["resolved"] = false;
    def["replace"] = OrderedJson{{"timing", "level_up"}, {"rule", "test"}};
    if (!unlock.empty()) {
        def["unlockedBy"] = OrderedJson::array();
        for (const auto& [choice, option] : unlock) def["unlockedBy"].push_back(OrderedJson{{"choiceId", choice}, {"optionId", option}});
    }
    return def;
}

void queue(CharacterDocument& doc, const OrderedJson& def) { queueChoice(doc.entity(), def, 1, "", nullptr); }

bool waiting(const CharacterDocument& doc, const std::string& definitionId) {
    for (const auto& c : doc.entity()["choices"]) {
        if (c["definition"].value("id", std::string()) == definitionId) return !c.value("resolved", false);
    }
    return false;
}
bool offered(const CharacterDocument& doc, const std::string& definitionId) {
    for (const auto& c : doc.entity()["choices"]) {
        if (c["definition"].value("id", std::string()) == definitionId) return true;
    }
    return false;
}
bool locked(const CharacterDocument& doc, const std::string& definitionId) {
    const auto it = doc.entity().find("lockedChoices");
    if (it == doc.entity().end() || !it->is_array()) return false;
    for (const auto& c : *it) {
        if (c["definition"].value("id", std::string()) == definitionId) return true;
    }
    return false;
}
bool take(CharacterDocument& doc, const std::string& definitionId, const std::string& option) {
    return applyPoolChoice(doc, definitionId + "_1", {option}, srdItems()).done;
}

} // namespace

TEST_CASE("a choice that waits is not offered until its unlocking option is taken", "[chains]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, pool("path", {"fire", "ice"}));
    queue(doc, pool("boon", {"b1", "b2"}, {{"path", "fire"}}));
    CHECK(offered(doc, "path"));
    CHECK_FALSE(offered(doc, "boon"));
    CHECK(locked(doc, "boon"));

    REQUIRE(take(doc, "path", "fire"));
    CHECK(waiting(doc, "boon"));
    CHECK_FALSE(locked(doc, "boon"));
}

TEST_CASE("another option leaves the choice waiting", "[chains]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, pool("path", {"fire", "ice"}));
    queue(doc, pool("boon", {"b1", "b2"}, {{"path", "fire"}}));
    REQUIRE(take(doc, "path", "ice"));
    CHECK_FALSE(offered(doc, "boon"));
    CHECK(locked(doc, "boon"));
}

TEST_CASE("a choice queued after its unlocking answer was given opens at once", "[chains]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, pool("path", {"fire", "ice"}));
    REQUIRE(take(doc, "path", "fire"));
    queue(doc, pool("boon", {"b1", "b2"}, {{"path", "fire"}}));
    CHECK(waiting(doc, "boon"));
    CHECK_FALSE(locked(doc, "boon"));
}

TEST_CASE("any of several unlocking answers opens the choice", "[chains]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, pool("path", {"fire", "ice", "storm"}));
    queue(doc, pool("boon", {"b1"}, {{"path", "fire"}, {"path", "ice"}}));
    REQUIRE(take(doc, "path", "ice"));
    CHECK(waiting(doc, "boon"));
}

TEST_CASE("a chain three links deep opens one link at a time", "[chains]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, pool("a", {"a1", "a2"}));
    queue(doc, pool("b", {"b1", "b2"}, {{"a", "a1"}}));
    queue(doc, pool("c", {"c1", "c2"}, {{"b", "b2"}}));
    CHECK_FALSE(offered(doc, "b"));
    CHECK_FALSE(offered(doc, "c"));
    REQUIRE(take(doc, "a", "a1"));
    CHECK(waiting(doc, "b"));
    CHECK_FALSE(offered(doc, "c"));
    REQUIRE(take(doc, "b", "b2"));
    CHECK(waiting(doc, "c"));
}

TEST_CASE("changing the first answer takes back only what depended on it", "[chains]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, pool("a", {"a1", "a2"}));
    queue(doc, pool("b", {"b1", "b2"}, {{"a", "a1"}}));
    queue(doc, pool("c", {"c1", "c2"}, {{"b", "b1"}}));
    queue(doc, pool("other", {"o1", "o2"}));
    REQUIRE(take(doc, "a", "a1"));
    REQUIRE(take(doc, "b", "b1"));
    REQUIRE(take(doc, "c", "c1"));
    REQUIRE(take(doc, "other", "o1"));
    REQUIRE(hasFeature(doc, "feat_b1"));
    REQUIRE(hasFeature(doc, "feat_c1"));

    const ChoiceResult swapped = replacePoolOption(doc, "a_1", "a1", "a2", srdItems());
    REQUIRE(swapped.done);
    CHECK(hasFeature(doc, "feat_a2"));
    CHECK_FALSE(hasFeature(doc, "feat_a1"));
    CHECK_FALSE(hasFeature(doc, "feat_b1"));   // what the second answer gave is gone
    CHECK_FALSE(hasFeature(doc, "feat_c1"));   // and so is what hung from that
    CHECK(hasFeature(doc, "feat_o1"));          // an unrelated answer is untouched
    CHECK(locked(doc, "b"));
    CHECK(locked(doc, "c"));
    CHECK_FALSE(offered(doc, "b"));
    CHECK(offered(doc, "other"));

    // taking the first answer back opens the second again, unanswered
    REQUIRE(replacePoolOption(doc, "a_1", "a2", "a1", srdItems()).done);
    CHECK(waiting(doc, "b"));
    CHECK_FALSE(hasFeature(doc, "feat_b1"));
}

TEST_CASE("an answer that cannot be taken back keeps the first answer from changing", "[chains]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, pool("a", {"a1", "a2"}));
    REQUIRE(take(doc, "a", "a1"));
    // a resolved language choice that hangs from a1 (not a feature pool: nothing here can take its picks back)
    OrderedJson lang = OrderedJson::object();
    lang["id"] = "tongue";
    lang["kind"] = "language";
    lang["prompt"] = "Pick a tongue";
    lang["count"] = 1;
    lang["pool"] = "all";
    lang["unlockedBy"] = OrderedJson::array({OrderedJson{{"choiceId", "a"}, {"optionId", "a1"}}});
    queue(doc, lang);
    REQUIRE(offered(doc, "tongue"));
    OrderedJson& record = doc.entity()["choices"].back();
    record["resolved"] = true;
    record["selections"] = OrderedJson::array({"elvish"});

    const ChoiceResult swapped = replacePoolOption(doc, "a_1", "a1", "a2", srdItems());
    CHECK_FALSE(swapped.done);
    CHECK(swapped.note.find("Pick a tongue") != std::string::npos);
    CHECK(hasFeature(doc, "feat_a1"));   // nothing changed
}

TEST_CASE("a choice without unlockedBy is untouched by the sync", "[chains]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, pool("plain", {"p1", "p2"}));
    const OrderedJson before = doc.entity()["choices"];
    syncChoiceChains(doc.entity());
    CHECK(doc.entity()["choices"] == before);
    CHECK_FALSE(doc.entity().contains("lockedChoices"));
}

// ── authoring ────────────────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {

OrderedJson draftPool(const std::string& localId, const std::vector<std::string>& optionNames, const std::string& unlockChoice = "",
                      const std::string& unlockOption = "") {
    OrderedJson d = OrderedJson::object();
    d["localId"] = localId;
    d["kind"] = "feature_pool";
    d["count"] = "1";
    d["prompt"] = "";
    d["options"] = OrderedJson::array();
    for (const auto& name : optionNames) {
        OrderedJson trait = newDraftTrait(name, "t_" + localId + "_" + name);
        d["options"].push_back(OrderedJson{{"trait", trait}, {"minLevel", ""}});
    }
    d["replaceTiming"] = "";
    d["replaceRule"] = "";
    if (!unlockChoice.empty()) {
        d["unlockedByChoice"] = unlockChoice;
        d["unlockedByOption"] = unlockOption;
    }
    return d;
}

} // namespace

TEST_CASE("an authored chain compiles to ids the engine reads", "[chains]") {
    const OrderedJson drafts = OrderedJson::array({draftPool("path", {"Fire", "Ice"}), draftPool("boon", {"Burn", "Chill"}, "path", "fire")});
    const OrderedJson defs = compileChoiceDefinitions(drafts, "race_choice_");
    REQUIRE(defs.size() == 2);
    CHECK_FALSE(defs[0].contains("unlockedBy"));
    REQUIRE(defs[1].contains("unlockedBy"));
    CHECK(defs[1]["unlockedBy"][0].value("choiceId", std::string()) == "race_choice_path");
    const std::string fireId = defs[0]["pool"][0].value("id", std::string());
    CHECK(defs[1]["unlockedBy"][0].value("optionId", std::string()) == fireId);
}

TEST_CASE("an authored chain across class levels points at the earlier level's choice", "[chains]") {
    OrderedJson first = draftPool("path", {"Fire", "Ice"});
    first["level"] = 3;
    OrderedJson second = draftPool("boon", {"Burn", "Chill"}, "path", "Ice");
    second["level"] = 5;
    const OrderedJson groups = compileLeveledChoices(OrderedJson::array({first, second}), "mage");
    REQUIRE(groups.size() == 2);
    const OrderedJson& pathDef = groups[0]["choices"][0];
    const OrderedJson& boonDef = groups[1]["choices"][0];
    CHECK(boonDef["unlockedBy"][0].value("choiceId", std::string()) == pathDef.value("id", std::string()));
    CHECK(boonDef["unlockedBy"][0].value("optionId", std::string()) == pathDef["pool"][1].value("id", std::string()));
}

TEST_CASE("a draft chain with a mistake is refused with what is wrong", "[chains]") {
    auto errors = [](const std::vector<OrderedJson>& list) {
        OrderedJson drafts = OrderedJson::array();
        for (const auto& d : list) drafts.push_back(d);
        return validateChoiceChains(drafts);
    };
    CHECK(errors({draftPool("a", {"One"}), draftPool("b", {"Two"}, "a", "One")}).empty());
    CHECK_FALSE(errors({draftPool("b", {"Two"}, "missing", "One")}).empty());
    CHECK_FALSE(errors({draftPool("a", {"One"}), draftPool("b", {"Two"}, "a", "Nope")}).empty());
    CHECK_FALSE(errors({draftPool("a", {"One"}, "a", "One")}).empty());   // itself
    CHECK_FALSE(errors({draftPool("a", {"One"}, "b", "Two"), draftPool("b", {"Two"}, "a", "One")}).empty());   // a cycle
    OrderedJson plain = OrderedJson::object();
    plain["localId"] = "e";
    plain["kind"] = "expertise";
    plain["count"] = "1";
    CHECK_FALSE(errors({plain, draftPool("b", {"Two"}, "e", "x")}).empty());   // only a feature pool can unlock
}

TEST_CASE("an authored chain reopens as it was written", "[chains]") {
    const OrderedJson drafts = OrderedJson::array({draftPool("path", {"Fire", "Ice"}), draftPool("boon", {"Burn"}, "path", "Fire")});
    const OrderedJson defs = compileChoiceDefinitions(drafts, "race_choice_");
    const auto back = definitionToDraftChoice(defs[1], "race_choice_");
    REQUIRE(back.has_value());
    CHECK(back->value("unlockedByChoice", std::string()) == "path");
    CHECK(back->value("unlockedByOption", std::string()) == "Fire");
}

TEST_CASE("a pool without a chain compiles exactly as before", "[chains]") {
    const OrderedJson defs = compileChoiceDefinitions(OrderedJson::array({draftPool("path", {"Fire"})}), "race_choice_");
    CHECK_FALSE(defs[0].contains("unlockedBy"));
    CHECK_FALSE(defs[0].contains("authoredUnlock"));
}

// ── after the review ─────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("closing a pool takes back an option that was taken for a target, and its origin feat", "[chains][review]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, pool("a", {"a1", "a2"}));
    REQUIRE(take(doc, "a", "a1"));
    queue(doc, pool("b", {"inv"}, {{"a", "a1"}}));
    // what taking "inv" for the cantrip fire_bolt leaves: the feature per target, and an origin feat's own feature beside it
    doc.entity()["features"].push_back(featureValue("feat_inv::fire_bolt"));
    doc.entity()["features"].push_back(featureValue("feat_inv::fire_bolt::feat"));
    for (auto& c : doc.entity()["choices"]) {
        if (c["definition"].value("id", std::string()) == "b") {
            c["resolved"] = true;
            c["selections"] = OrderedJson::array({"inv::fire_bolt"});
        }
    }
    // the pool's feature value id is "feat_inv"
    REQUIRE(replacePoolOption(doc, "a_1", "a1", "a2", srdItems()).done);
    CHECK(locked(doc, "b"));
    CHECK_FALSE(hasFeature(doc, "feat_inv::fire_bolt"));
    CHECK_FALSE(hasFeature(doc, "feat_inv::fire_bolt::feat"));
}

TEST_CASE("a choice a feature opened goes with the feature even while it waits", "[chains][review]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    OrderedJson feature = featureValue("gift");
    OrderedJson waiting = pool("sub", {"s1"}, {{"never", "x"}});
    feature["grantsChoices"] = OrderedJson::array({waiting});
    applyGrant(doc.entity(), OrderedJson{{"kind", "feature"}, {"value", feature}}, 1, "", nullptr, &srdItems());
    REQUIRE(locked(doc, "sub"));
    // granting it again does not queue a second copy
    applyGrant(doc.entity(), OrderedJson{{"kind", "feature"}, {"value", feature}}, 1, "", nullptr, &srdItems());
    REQUIRE(doc.entity()["lockedChoices"].size() == 1);

    removeFeature(doc.entity(), "gift");
    CHECK_FALSE(locked(doc, "sub"));
    CHECK_FALSE(doc.entity().contains("lockedChoices"));
}

TEST_CASE("a choice keeps its id through closing and opening again", "[chains][review]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, pool("a", {"a1", "a2"}));
    queue(doc, pool("b", {"b1"}, {{"a", "a1"}}));
    auto idOf = [&](const char* list) {
        for (const auto& c : doc.entity()[list])
            if (c["definition"].value("id", std::string()) == "b") return c.value("id", std::string());
        return std::string();
    };
    const std::string before = idOf("lockedChoices");
    REQUIRE_FALSE(before.empty());
    REQUIRE(take(doc, "a", "a1"));
    CHECK(idOf("choices") == before);
    REQUIRE(replacePoolOption(doc, "a_1", "a1", "a2", srdItems()).done);
    CHECK(idOf("lockedChoices") == before);
}
