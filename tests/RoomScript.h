// The room as the DM runs it, shared by the tests that read what a session sends (test_session_secrets.cpp: nothing hidden leaks) and what a joining
// app makes of it (test_session_client_view.cpp: its copy is the host's projection). Moved here from test_session_secrets.cpp on 2026-11-20,
// unchanged but for the hooks on Table.
#pragma once
#include "core/ruleset/dnd5e/live/SessionHost.h"

#include <catch2/catch_test_macros.hpp>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace grimoire::roomscript {

// markers: long and unlike anything a room writes by itself
const std::string kHiddenName = "Vexmoor-the-Pale-0xA1";
const std::string kHiddenHp = "47213";
const std::string kHiddenAc = "29041";
const std::string kHiddenCondition = "Charmed-by-the-lich-0xB2";
const std::string kResource = "Legendary-resistance-0xC3";
const std::string kSecretEffectId = "fx-secret-0xD4";
const std::string kRequestLabel = "Request-label-for-p1-0xE5";
const std::string kRewardLabel = "Reward-label-for-p1-0xF6";
const std::string kSuggestionNote = "Suggestion-note-from-p1-0x17";
const std::string kPrivateEffectName = "Private-effect-name-0x28";

struct Table {
    SessionHost host;
    std::map<std::string, int> seq;
    std::map<std::string, std::string> seen;   // everything the room sent to a connection, in one string
    std::map<std::string, std::string> tokens; // what the room gave each participant

    static SessionHost::Options options() {
        SessionHost::Options o;
        o.sessionId = "s";
        o.dmPolicy = SessionHost::DmPolicy::AutoFirst;
        o.newToken = [n = 0]() mutable { return "tok" + std::to_string(++n); };
        // a fixed clock: on the real one a 13-digit timestamp now and then contains a 5-digit marker (kHiddenHp) and a test reads it as a leak
        o.now = [] { return int64_t{1000}; };
        return o;
    }
    Table() : host(options()) { host.registerLocalHost("host", "Table"); }

    std::function<void(const Outbound&)> onSent;      // every frame the room sends, as it is sent
    std::function<void(const std::string&)> afterOp;  // after each action, with its kind
    std::map<std::string, std::string> who;           // the participant each connection said hello as

    void take(const std::vector<Outbound>& out) {
        for (const auto& o : out) {
            if (onSent) onSent(o);
            seen[o.conn] += o.frame + "\n";
            const auto j = nlohmann::json::parse(o.frame, nullptr, false);
            if (j.is_object() && j.value("type", "") == "welcome") tokens[j["participantId"].get<std::string>()] = j["token"].get<std::string>();
        }
    }
    void hello(const std::string& conn, const std::string& id, const std::vector<std::string>& caps, int lastRevision = 0) {
        who[conn] = id;
        nlohmann::json requested = nlohmann::json::array();
        for (const auto& c : caps) requested.push_back(c);
        const nlohmann::json token = tokens.count(id) ? nlohmann::json(tokens[id]) : nlohmann::json(nullptr);
        take(host.receive(conn, nlohmann::json{{"type", "hello"},
                                               {"participantId", id},
                                               {"token", token},
                                               {"nickname", id},
                                               {"requestedCapabilities", requested},
                                               {"characterId", nullptr},
                                               {"lastRevision", lastRevision}}
                                    .dump()));
    }
    // an action by a participant; the answer is returned and also kept in what that connection has seen
    nlohmann::json op(const std::string& conn, const std::string& id, const nlohmann::json& body) {
        const int n = ++seq[id];
        const auto out =
            host.receive(conn, nlohmann::json{{"type", "op"}, {"op", {{"opId", id + ":" + std::to_string(n)}, {"seq", n}, {"body", body}}}}.dump());
        take(out);
        nlohmann::json answer;
        for (const auto& o : out) {
            if (o.conn != conn) continue;
            const auto j = nlohmann::json::parse(o.frame, nullptr, false);
            if (j.is_object() && j.value("type", "") == "result") answer = j["result"];
        }
        if (afterOp) afterOp(body.value("kind", std::string()));
        return answer;
    }
    nlohmann::json dm(const nlohmann::json& body) { return op("dmc", "dm", body); }
    void resync(const std::string& conn) { take(host.receive(conn, R"({"type":"resync"})")); }
    bool leaks(const std::string& conn, const std::string& marker) const {
        const auto it = seen.find(conn);
        return it != seen.end() && it->second.find(marker) != std::string::npos;
    }
};

// the room as the DM runs it: players p1 and p2 (p1 is the one things are done to), a host-only computer, and a fight with a monster the table is told nothing of
inline void runTheSession(Table& t) {
    t.hello("dmc", "dm", {"dm"});
    t.hello("c1", "p1", {"player"});
    t.hello("c2", "p2", {"player"});
    t.hello("cobs", "obs", {});   // a computer that only hosts

    const nlohmann::json nothing = {{"name", false}, {"hpState", false}, {"exactHp", false}, {"ac", false}, {"conditions", false}};
    REQUIRE(t.dm({{"kind", "dm.activate_encounter"},
                  {"encounter",
                   {{"id", "e"},
                    {"name", "The vault"},
                    {"combatants",
                     nlohmann::json::array(
                         {{{"id", "c1"},
                           {"name", "Goblin"},
                           {"hpState", "healthy"},
                           {"ac", 12},
                           {"visibility", {{"name", true}, {"hpState", true}, {"exactHp", false}, {"ac", false}, {"conditions", true}}}}})}}}})["status"] ==
            "applied");
    // a monster that arrives, changes and leaves while the table is told nothing about it
    REQUIRE(t.dm({{"kind", "dm.add_combatant"},
                  {"encounterId", "e"},
                  {"combatant",
                   {{"id", "boss"}, {"name", kHiddenName}, {"hpState", "healthy"}, {"ac", std::stoi(kHiddenAc)}, {"visibility", nothing}}}})["status"] ==
            "applied");
    REQUIRE(t.dm({{"kind", "dm.set_combatant_hp"}, {"encounterId", "e"}, {"combatantId", "boss"}, {"hpState", "bloodied"}})["status"] == "applied");
    REQUIRE(t.dm({{"kind", "dm.set_combatant_exact_hp"},
                  {"encounterId", "e"},
                  {"combatantId", "boss"},
                  {"current", std::stoi(kHiddenHp)},
                  {"max", 99999}})["status"] == "applied");
    REQUIRE(t.dm({{"kind", "dm.set_combatant_conditions"},
                  {"encounterId", "e"},
                  {"combatantId", "boss"},
                  {"conditions", nlohmann::json::array({kHiddenCondition})}})["status"] == "applied");
    REQUIRE(t.dm({{"kind", "dm.set_combatant_resources"},
                  {"encounterId", "e"},
                  {"combatantId", "boss"},
                  {"resources", nlohmann::json::array({{{"id", "r"}, {"name", kResource}, {"current", 3}, {"maximum", 3}}})}})["status"] == "applied");
    REQUIRE(t.dm({{"kind", "dm.set_turn_order"}, {"encounterId", "e"}, {"order", nlohmann::json::array({"c1", "boss", "p1", "p2"})}})["status"] == "applied");
    REQUIRE(t.dm({{"kind", "dm.next_turn"}, {"encounterId", "e"}})["status"] == "applied");
    REQUIRE(t.dm({{"kind", "dm.next_turn"}, {"encounterId", "e"}})["status"] == "applied");
    // one that the table may see how hurt it is while its name stays hidden, and one that comes and goes
    const nlohmann::json onlyHurt = {{"name", false}, {"hpState", true}, {"exactHp", false}, {"ac", false}, {"conditions", false}};
    REQUIRE(t.dm({{"kind", "dm.add_combatant"},
                  {"encounterId", "e"},
                  {"combatant", {{"id", "imp"}, {"name", kHiddenName}, {"hpState", "healthy"}, {"visibility", onlyHurt}}}})["status"] == "applied");
    REQUIRE(t.dm({{"kind", "dm.set_combatant_hp"}, {"encounterId", "e"}, {"combatantId", "imp"}, {"hpState", "bloodied"}})["status"] == "applied");
    REQUIRE(t.dm({{"kind", "dm.add_combatant"},
                  {"encounterId", "e"},
                  {"combatant", {{"id", "ghost"}, {"name", kHiddenName}, {"hpState", "healthy"}, {"visibility", nothing}}}})["status"] == "applied");
    REQUIRE(t.dm({{"kind", "dm.remove_combatant"}, {"encounterId", "e"}, {"combatantId", "ghost"}})["status"] == "applied");

    // things done to p1 alone
    REQUIRE(t.dm({{"kind", "dm.apply_effect"},
                  {"targets", nlohmann::json::array({"p1"})},
                  {"effect",
                   {{"id", kSecretEffectId},
                    {"name", nullptr},
                    {"description", nullptr},
                    {"source", nullptr},
                    {"visibility", "secret"},
                    {"components", nlohmann::json::array({{{"stat", "ac"}, {"operation", "add"}, {"value", -2}}})},
                    {"duration", {{"unit", "rounds"}, {"total", 5}, {"remaining", 5}}}}}})["status"] == "applied");
    REQUIRE(t.dm({{"kind", "dm.apply_effect"},
                  {"targets", nlohmann::json::array({"p1"})},
                  {"effect",
                   {{"id", "fx-private"},
                    {"name", kPrivateEffectName},
                    {"description", nullptr},
                    {"source", nullptr},
                    {"visibility", "target"},
                    {"components", nlohmann::json::array({{{"stat", "speed"}, {"operation", "add"}, {"value", 5}}})},
                    {"duration", {{"unit", "manual"}}}}}})["status"] == "applied");
    REQUIRE(t.dm({{"kind", "dm.tick_rounds"}, {"rounds", 1}})["status"] == "applied");
    REQUIRE(t.dm({{"kind", "dm.mark_due"}, {"applicationId", kSecretEffectId + ":p1"}})["status"] == "applied");
    REQUIRE(t.dm({{"kind", "dm.convert_effect_visibility"},
                  {"effectId", kSecretEffectId},
                  {"visibility", "secret"},
                  {"identity", {{"name", nullptr}, {"description", nullptr}, {"source", nullptr}}}})["status"] == "applied");
    REQUIRE(t.dm({{"kind", "dm.request_change"},
                  {"requestId", "rq"},
                  {"targetId", "p1"},
                  {"baseRevision", 0},
                  {"label", kRequestLabel},
                  {"changes", nlohmann::json::array({{{"kind", "hp"}, {"delta", -3}}})}})["status"] == "applied");
    REQUIRE(t.dm({{"kind", "dm.grant_reward"}, {"rewardId", "rw"}, {"targetId", "p1"}, {"rewardKind", "campaign_boon"}, {"label", kRewardLabel}})["status"] ==
            "applied");
    REQUIRE(
        t.op("c1", "p1",
             {{"kind", "player.suggest_rule"}, {"suggestionId", "sg"}, {"rule", "flanking"}, {"proposedValue", "on"}, {"note", kSuggestionNote}})["status"] ==
        "applied");
    REQUIRE(t.dm({{"kind", "dm.resolve_rule_suggestion"}, {"suggestionId", "sg"}, {"decision", "reject"}})["status"] == "applied");
    REQUIRE(t.dm({{"kind", "dm.end_effect"}, {"effectId", kSecretEffectId}})["status"] == "applied");

    // a fresh view, a new device, and a device that reconnects after missing everything
    t.resync("c2");
    t.resync("cobs");
    t.hello("c3", "p3", {"player"});
    t.take(t.host.closed("c2"));
    t.hello("c2b", "p2", {"player"}, 1);
}

}   // namespace grimoire::roomscript
