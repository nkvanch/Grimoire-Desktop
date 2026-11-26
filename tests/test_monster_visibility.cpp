// MIG-027 (ADR-006, VIS-001/VIS-002): how much of a monster the campaign lets the players see, as the room is told. A table with a policy shows less than one
// without, a DM can narrow it for one monster and cannot widen it, and a value the policy hides is not sent at all.
#include "core/ruleset/dnd5e/live/EncounterBridge.h"
#include "core/ruleset/dnd5e/live/SessionHost.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

Combatant monster(int hp, int maxHp, bool hideHp) {
    Combatant c;
    c.name = "Ogre";
    c.kind = "monster";
    c.hp = hp;
    c.maxHp = maxHp;
    c.ac = 11;
    c.hideHp = hideHp;
    return c;
}

// what the room is told about the first combatant when the fight opens
OrderedJson told(const Combatant& c, const MonsterVisibility& policy) {
    Encounter e;
    e.add(c);
    const auto ops = encounterOps(e, OrderedJson::object(), policy);
    REQUIRE_FALSE(ops.empty());
    REQUIRE(ops[0]["kind"] == "dm.activate_encounter");
    return ops[0]["encounter"]["combatants"][0];
}

MonsterVisibility policy(const char* hp, const char* ac, double threshold = 0.5) {
    MonsterVisibility p;
    p.hpDisplay = hp;
    p.acReveal = ac;
    p.bloodiedThreshold = threshold;
    return p;
}

} // namespace

TEST_CASE("with no campaign policy the room is told what it always was", "[live][visibility][mig027]") {
    const OrderedJson hidden = told(monster(30, 59, true), MonsterVisibility());
    CHECK(hidden["visibility"] == OrderedJson::parse(R"({"name":true,"hpState":true,"exactHp":false,"ac":true,"conditions":true})"));
    const OrderedJson shown = told(monster(30, 59, false), MonsterVisibility());
    CHECK(shown["visibility"]["exactHp"] == true);
    Combatant player;
    player.name = "Hero";
    player.kind = "player";
    player.hp = 5;
    player.maxHp = 10;
    // a player is never hidden from the table, whatever the policy for monsters
    CHECK(told(player, policy("off", "never"))["visibility"] ==
          OrderedJson::parse(R"({"name":true,"hpState":true,"exactHp":true,"ac":true,"conditions":true})"));
}

TEST_CASE("the policy is read from a campaign's rules, and a value that is not one of the options is left at its default", "[live][visibility][mig027]") {
    const MonsterVisibility read =
        monsterVisibilityFrom(OrderedJson::parse(R"({"monsterHpDisplay":"bloodied","bloodiedThreshold":"0.25","revealMonsterAc":"after_hit"})"));
    CHECK(read.hpDisplay == "bloodied");
    CHECK(read.bloodiedThreshold == 0.25);
    CHECK(read.acReveal == "after_hit");
    CHECK(monsterVisibilityFrom(OrderedJson::parse(R"({"bloodiedThreshold":0.33})")).bloodiedThreshold == 0.33);   // a number works too
    const MonsterVisibility odd =
        monsterVisibilityFrom(OrderedJson::parse(R"({"monsterHpDisplay":"everything","revealMonsterAc":7,"bloodiedThreshold":"lots"})"));
    CHECK(odd.hpDisplay == "exact");
    CHECK(odd.acReveal == "always");
    CHECK(odd.bloodiedThreshold == 0.5);
    CHECK(monsterVisibilityFrom(OrderedJson::parse(R"({"bloodiedThreshold":1.5})")).bloodiedThreshold == 0.5);
    CHECK(monsterVisibilityFrom(OrderedJson(nullptr)).hpDisplay == "exact");
}

TEST_CASE("each hit point setting shows the players that much of a monster and no more", "[live][visibility][mig027]") {
    auto vis = [&](const char* hp, bool hideHp = false) { return told(monster(20, 59, hideHp), policy(hp, "always"))["visibility"]; };
    CHECK(vis("off")["hpState"] == false);
    CHECK(vis("off")["exactHp"] == false);
    CHECK(vis("bloodied")["hpState"] == true);
    CHECK(vis("bloodied")["exactHp"] == false);
    CHECK(vis("percent")["exactHp"] == false);   // the room protocol has no percentage: the state alone, never more than was allowed
    CHECK(vis("exact")["exactHp"] == true);
    CHECK(vis("exact", true)["exactHp"] == false);   // the DM may narrow it for this one
    CHECK(vis("off", false)["exactHp"] == false);    // and cannot widen it: not showing a hidden monster's hit points is the campaign's decision
}

TEST_CASE("the bloodied threshold is the campaign's, not always half", "[live][visibility][mig027]") {
    CHECK(hpStateOf(30, 59) == "healthy");
    CHECK(hpStateOf(29, 59) == "bloodied");   // half, as before
    CHECK(hpStateOf(7, 7) == "healthy");
    CHECK(hpStateOf(3, 7) == "bloodied");     // 3.5 rounds down: three of seven is at or below half
    CHECK(hpStateOf(4, 7) == "healthy");
    CHECK(hpStateOf(0, 7) == "down");
    CHECK(hpStateOf(14, 59, 0.25) == "bloodied");   // a quarter of 59 is 14.75
    CHECK(hpStateOf(15, 59, 0.25) == "healthy");
    CHECK(told(monster(20, 59, true), policy("bloodied", "always", 0.5))["hpState"] == "bloodied");
    CHECK(told(monster(20, 59, true), policy("bloodied", "always", 0.25))["hpState"] == "healthy");
}

TEST_CASE("a monster's armor class is shown always, never, or once the DM has shown it", "[live][visibility][mig027]") {
    Combatant plain = monster(30, 59, true);
    CHECK(told(plain, policy("exact", "always"))["visibility"]["ac"] == true);
    CHECK(told(plain, policy("exact", "never"))["visibility"]["ac"] == false);
    CHECK(told(plain, policy("exact", "after_hit"))["visibility"]["ac"] == false);   // nothing has revealed it yet
    plain.acRevealed = true;
    CHECK(told(plain, policy("exact", "after_hit"))["visibility"]["ac"] == true);
    CHECK(told(plain, policy("exact", "never"))["visibility"]["ac"] == false);        // a reveal does not beat "never"
}

TEST_CASE("a revealed armor class is kept when the fight is saved, and not written until it is so", "[live][visibility][mig027]") {
    Encounter e;
    e.add(monster(30, 59, true));
    e.combatants[0].acRevealed = true;
    const Encounter again = Encounter::fromJson(OrderedJson::parse(e.toJson().dump()));
    CHECK(again.combatants[0].acRevealed);
    Encounter old;
    old.add(monster(1, 2, false));
    CHECK(old.toJson().dump().find("acRevealed") == std::string::npos);
}

// ── from the campaign to what a player is actually sent ──────────────────────────────────────────────────────────────────

namespace {

nlohmann::json playerView(SessionHost& host) {
    return nlohmann::json::parse(host.receive("pc", R"({"type":"resync"})").front().frame)["view"]["encounters"]["live"];
}

nlohmann::json combatantOf(const nlohmann::json& live, const std::string& id) {
    for (const auto& c : live["combatants"])
        if (c["id"] == id) return c;
    return nullptr;
}

void runOps(SessionHost& host, const std::vector<OrderedJson>& ops) {
    for (const auto& body : ops) {
        for (const auto& out : host.localOp("grimoire", body)) {
            if (out.close || out.frame.empty()) continue;
            const auto j = nlohmann::json::parse(out.frame);
            if (j.value("type", "") == "result") CHECK(j["result"].value("status", "") == "applied");
        }
    }
}

OrderedJson campaignPolicy(const char* hp, const char* ac, const char* threshold) {
    return OrderedJson{{"campaignId", "c1"},
                       {"name", "Ash Road"},
                       {"bannedPackIds", OrderedJson::array()},
                       {"bannedSubclassIds", OrderedJson::array()},
                       {"requiredPacks", OrderedJson::array()},
                       {"monsterHpDisplay", hp},
                       {"revealMonsterAc", ac},
                       {"bloodiedThreshold", threshold}};
}

} // namespace

TEST_CASE("what a player is sent about a monster follows the linked campaign, and changes when the campaign does", "[live][visibility][mig027]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    SessionHost host(std::move(o));
    host.registerLocalHost("grimoire", "DM", {"dm"});
    host.receive("pc", nlohmann::json({{"type", "hello"},
                                       {"participantId", "p1"},
                                       {"token", nullptr},
                                       {"nickname", "Aster"},
                                       {"requestedCapabilities", nlohmann::json::array({"player"})},
                                       {"lastRevision", 0}})
                           .dump());
    Encounter e;
    const std::string ogre = e.add(monster(20, 59, false));   // 20 of 59: bloodied at half, not at a quarter

    auto sync = [&] { runOps(host, encounterOps(e, host.state(), monsterVisibilityFrom(host.state()["campaign"]))); };
    auto link = [&](const OrderedJson& policy) {
        std::vector<OrderedJson> ops;
        ops.push_back(OrderedJson{{"kind", "dm.select_campaign"}, {"campaignRevision", 1}, {"policy", policy}});
        runOps(host, ops);
        sync();
    };

    // no campaign linked: what it always was
    sync();
    auto seen = combatantOf(playerView(host), ogre);
    CHECK(seen["hpState"] == "bloodied");
    CHECK(seen.contains("exactHp"));
    CHECK(seen["ac"] == 11);

    // a campaign that shows nothing of a monster's hit points and its armor class only once shown
    link(campaignPolicy("off", "after_hit", "0.5"));
    seen = combatantOf(playerView(host), ogre);
    CHECK_FALSE(seen.contains("hpState"));   // not sent: hidden is not blanked, it is absent
    CHECK_FALSE(seen.contains("exactHp"));
    CHECK_FALSE(seen.contains("ac"));

    // bloodied only, at a quarter: 20 of 59 is not bloodied there
    link(campaignPolicy("bloodied", "after_hit", "0.25"));
    seen = combatantOf(playerView(host), ogre);
    CHECK(seen["hpState"] == "healthy");
    CHECK_FALSE(seen.contains("exactHp"));

    // the DM shows the armor class
    e.combatants[0].acRevealed = true;
    sync();
    CHECK(combatantOf(playerView(host), ogre)["ac"] == 11);

    // the campaign is unlinked: the table is told what it always was
    std::vector<OrderedJson> unlink;
    unlink.push_back(OrderedJson{{"kind", "dm.unlink_campaign"}});
    runOps(host, unlink);
    sync();
    CHECK(combatantOf(playerView(host), ogre).contains("exactHp"));
}

TEST_CASE("a monster added mid-fight, or hurt, tells the players nothing the policy hides, in the event or in the log",
          "[live][visibility][mig027][security]") {
    SessionHost::Options o;
    o.sessionId = "s";
    o.dmPolicy = SessionHost::DmPolicy::Manual;
    SessionHost host(std::move(o));
    host.registerLocalHost("grimoire", "DM", {"dm"});
    host.receive("pc", nlohmann::json({{"type", "hello"},
                                       {"participantId", "p1"},
                                       {"token", nullptr},
                                       {"nickname", "Aster"},
                                       {"requestedCapabilities", nlohmann::json::array({"player"})},
                                       {"lastRevision", 0}})
                           .dump());
    Encounter e;
    e.add(monster(59, 59, true));
    std::vector<OrderedJson> link;
    link.push_back(OrderedJson{{"kind", "dm.select_campaign"}, {"campaignRevision", 1}, {"policy", campaignPolicy("off", "never", "0.5")}});
    runOps(host, link);
    const MonsterVisibility hidden = monsterVisibilityFrom(host.state()["campaign"]);
    runOps(host, encounterOps(e, host.state(), hidden));   // the fight opens

    // a second monster joins, already hurt, with an armor class nobody should learn; then it is hurt further
    Combatant brute = monster(10, 59, true);
    brute.name = "Brute";
    brute.ac = 17;
    e.add(brute);
    std::string sentToPlayer;
    auto toPlayer = [&](const std::vector<OrderedJson>& ops) {
        for (const auto& body : ops) {
            for (const auto& out : host.localOp("grimoire", body))
                if (out.conn == "pc") sentToPlayer += out.frame + "\n";
        }
    };
    toPlayer(encounterOps(e, host.state(), hidden));
    e.damage(e.combatants[1].id, 9);
    toPlayer(encounterOps(e, host.state(), hidden));

    CHECK(sentToPlayer.find("\"ac\":17") == std::string::npos);        // the armor class never went out
    CHECK(sentToPlayer.find("\"hpState\":\"bloodied\"") == std::string::npos);   // nor how hurt it is
    CHECK(sentToPlayer.find("\"hpState\":\"down\"") == std::string::npos);
    const std::string view = nlohmann::json::parse(host.receive("pc", R"({"type":"resync"})").front().frame).dump();
    CHECK(view.find("is now") == std::string::npos);                   // and the session log did not say it either
    CHECK(view.find("Brute joined") != std::string::npos);             // that it joined is not a secret
}
