// MIG-022 (ADR-001): a character whose rule profile is gone or for another game is told so instead of silently playing under the book's
// rules, and every edit of a profile leaves a record of who changed what, and when.
#include "core/ruleset/dnd5e/rules/RuleProfiles.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

RuleProfile profile(const std::string& id, const std::string& name, const std::string& ruleset, const OrderedJson& rules) {
    RuleProfile p;
    p.id = id;
    p.name = name;
    p.baseRulesetId = ruleset;
    p.rules = rules;
    return p;
}

OrderedJson character(const std::string& ruleset, const std::string& profileId = std::string()) {
    OrderedJson e = OrderedJson{{"rulesetId", ruleset}};
    if (!profileId.empty()) e["customRuleProfileId"] = profileId;
    return e;
}

bool mentions(const std::string& text, const std::string& needle) { return text.find(needle) != std::string::npos; }

} // namespace

TEST_CASE("a character with no profile, or a usable one, has nothing to be told", "[ruleprofiles][mig022]") {
    const std::vector<RuleProfile> profiles = {profile("mine", "Our table", "dnd5e-2014", OrderedJson::object())};
    CHECK(ruleProfileStatus(character("dnd5e-2014"), profiles).kind == RuleProfileStatus::Kind::None);
    const RuleProfileStatus ok = ruleProfileStatus(character("dnd5e-2014", "mine"), profiles);
    CHECK(ok.kind == RuleProfileStatus::Kind::InUse);
    CHECK(ok.profileName == "Our table");
    CHECK(ok.message.empty());
}

TEST_CASE("a profile that is no longer saved is said to be missing, and what the character plays under instead", "[ruleprofiles][mig022]") {
    const RuleProfileStatus gone = ruleProfileStatus(character("dnd5e-2014", "deleted"), {});
    CHECK(gone.kind == RuleProfileStatus::Kind::Missing);
    CHECK(gone.profileId == "deleted");
    CHECK(mentions(gone.message, "no longer saved"));
    CHECK(mentions(gone.message, "book's rules"));
    // and the rules really are the book's: the warning describes the fallback, it does not change it
    CHECK(resolveEffectiveRules(character("dnd5e-2014", "deleted"), {}, "fixed").hpMode == "fixed");
}

TEST_CASE("a profile for another game is said to be incompatible, by name", "[ruleprofiles][mig022]") {
    const std::vector<RuleProfile> profiles = {profile("other", "Pathfinder table", "pf2e", OrderedJson{{"hpMode", "max"}})};
    const RuleProfileStatus status = ruleProfileStatus(character("dnd5e-2014", "other"), profiles);
    CHECK(status.kind == RuleProfileStatus::Kind::Incompatible);
    CHECK(status.profileName == "Pathfinder table");
    CHECK(mentions(status.message, "Pathfinder table"));
    CHECK(mentions(status.message, "different game"));
    CHECK(resolveEffectiveRules(character("dnd5e-2014", "other"), profiles, "fixed").hpMode == "fixed");   // not applied
}

TEST_CASE("creating a profile leaves one record, saying who and when", "[ruleprofiles][mig022]") {
    RuleProfile created = profile("p", "Heroic", "dnd5e-2014", OrderedJson{{"hpMode", "max"}});
    recordProfileEdit(nullptr, created, 1000, "this device");
    REQUIRE(created.changes.is_array());
    REQUIRE(created.changes.size() == 1);
    CHECK(created.changes[0]["at"] == 1000);
    CHECK(created.changes[0]["by"] == "this device");
    CHECK(created.changes[0]["summary"] == "Created");
}

TEST_CASE("an edit records each setting that changed, from and to", "[ruleprofiles][mig022]") {
    RuleProfile before =
        profile("p", "Heroic", "dnd5e-2014",
                OrderedJson{{"hpMode", "fixed"}, {"maxAbilityScore", 20}, {"customRules", OrderedJson{{"pointBuyPoints", 27}, {"featsEnabled", true}}}});
    recordProfileEdit(nullptr, before, 1000, "this device");

    RuleProfile after = before;
    after.name = "Heroic table";
    after.rules["hpMode"] = "max";
    after.rules["customRules"]["pointBuyPoints"] = 32;
    after.rules["customRules"]["bonusFeatEveryLevel"] = true;   // added
    after.rules["customRules"].erase("featsEnabled");           // removed
    recordProfileEdit(&before, after, 2000, "this device");

    REQUIRE(after.changes.size() == 2);   // creation, then this edit; the earlier history is kept
    const OrderedJson& edit = after.changes[1];
    CHECK(edit["at"] == 2000);
    const OrderedJson& what = edit["changes"];
    std::map<std::string, std::pair<std::string, std::string>> byKey;
    for (const auto& c : what) byKey[c["setting"]] = {c["from"].dump(), c["to"].dump()};
    CHECK(byKey.at("name") == std::make_pair(std::string("\"Heroic\""), std::string("\"Heroic table\"")));
    CHECK(byKey.at("hpMode") == std::make_pair(std::string("\"fixed\""), std::string("\"max\"")));
    CHECK(byKey.at("pointBuyPoints") == std::make_pair(std::string("27"), std::string("32")));
    CHECK(byKey.at("bonusFeatEveryLevel") == std::make_pair(std::string("null"), std::string("true")));
    CHECK(byKey.at("featsEnabled") == std::make_pair(std::string("true"), std::string("null")));
    CHECK(byKey.count("maxAbilityScore") == 0);   // unchanged settings are not listed
    CHECK(edit["summary"].get<std::string>().find("5 settings") != std::string::npos);
}

TEST_CASE("saving a profile without changing it leaves no record", "[ruleprofiles][mig022]") {
    RuleProfile before = profile("p", "Heroic", "dnd5e-2014", OrderedJson{{"hpMode", "fixed"}});
    recordProfileEdit(nullptr, before, 1000, "this device");
    RuleProfile same = before;
    recordProfileEdit(&before, same, 5000, "this device");
    CHECK(same.changes.size() == 1);
}

TEST_CASE("the history is kept to the most recent records", "[ruleprofiles][mig022]") {
    RuleProfile p = profile("p", "Heroic", "dnd5e-2014", OrderedJson{{"customRules", OrderedJson{{"pointBuyPoints", 0}}}});
    recordProfileEdit(nullptr, p, 0, "this device");
    for (int i = 1; i <= 150; ++i) {
        RuleProfile next = p;
        next.rules["customRules"]["pointBuyPoints"] = i;
        recordProfileEdit(&p, next, i, "this device");
        p = next;
    }
    CHECK(p.changes.size() == 100);
    CHECK(p.changes.back()["at"] == 150);        // the newest is kept
    CHECK(p.changes.front()["at"] == 51);        // the oldest were dropped
}

// ── MIG-023: the reminder-only rules are disclosed ────────────────────────────────────────────────────────────────────────────

TEST_CASE("a table's reminder rules are listed, in the catalog's order and without their lead", "[ruleprofiles][mig023]") {
    auto rulesWith = [](const OrderedJson& customRules) {
        RuleProfile p = profile("p", "Table", "dnd5e-2014", OrderedJson{{"customRules", customRules}});
        return resolveEffectiveRules(character("dnd5e-2014", "p"), {p}, "fixed");
    };
    CHECK(rulesWith(OrderedJson::object()).reminders.empty());   // none by default

    const EffectiveRules all = rulesWith(OrderedJson{{"critMaxPlusRoll", true},
                                                     {"reminderPotionsBonusAction", true},
                                                     {"reminderBonusActionSpellFree", true},
                                                     {"reminderUnlimitedRituals", true},
                                                     {"reminderOaForcedMovement", true}});
    REQUIRE(all.reminders.size() == 5);
    CHECK(all.reminders[0] == "Critical hits: max damage plus a roll");
    CHECK(all.reminders[1] == "potions cost a bonus action");
    CHECK(all.reminders[4] == "forced movement can provoke an opportunity attack");

    // one on, one off, and a setting that is not a reminder is not listed
    const EffectiveRules some = rulesWith(OrderedJson{{"reminderUnlimitedRituals", true}, {"reminderPotionsBonusAction", false}, {"featsEnabled", true}});
    REQUIRE(some.reminders.size() == 1);
    CHECK(some.reminders[0] == "rituals do not use a slot");
}

TEST_CASE("every reminder-only rule in the catalog is covered, so none can be added unseen", "[ruleprofiles][mig023]") {
    OrderedJson everyReminder = OrderedJson::object();
    size_t count = 0;
    for (const auto& def : houseRuleCatalog()) {
        if (!def.reminderOnly) continue;
        everyReminder[def.key] = true;
        ++count;
    }
    RuleProfile p = profile("p", "Table", "dnd5e-2014", OrderedJson{{"customRules", everyReminder}});
    CHECK(resolveEffectiveRules(character("dnd5e-2014", "p"), {p}, "fixed").reminders.size() == count);
    CHECK(count == 5);
}
