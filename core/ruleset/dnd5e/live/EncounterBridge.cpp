#include "core/ruleset/dnd5e/live/EncounterBridge.h"
#include "core/ruleset/dnd5e/live/ProtocolWords.h"
#include "core/io/JsonMembers.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <set>

namespace grimoire {

const char* const kLiveEncounterId = "live";

namespace {

// A player's own character is shown fully. A monster is shown as far as the campaign's policy allows and no further, and the DM may narrow that for one monster
// (hideHp) but not widen it: the policy is the ceiling (ADR-006's precedence, in the part this build has).
OrderedJson visibilityFor(const Combatant& c, const MonsterVisibility& policy) {
    if (c.kind == "player") return OrderedJson{{"name", true}, {"hpState", true}, {"exactHp", true}, {"ac", true}, {"conditions", true}};
    const bool state = policy.hpDisplay != "off";
    // "percent" has no field in the room protocol, which carries a state and an exact value; it is shown as the state alone rather than as more than was allowed
    const bool exact = policy.hpDisplay == "exact" && !c.hideHp;
    const bool ac = policy.acReveal == "always" || (policy.acReveal == "after_hit" && c.acRevealed);
    return OrderedJson{{"name", true}, {"hpState", state}, {"exactHp", exact}, {"ac", ac}, {"conditions", true}};
}

const OrderedJson* roomCombatant(const OrderedJson& encounter, const std::string& id) {
    if (!encounter.is_object() || !encounter.contains("combatants")) return nullptr;
    for (const auto& c : encounter["combatants"]) {
        if (textMember(c, "id") == id) return &c;
    }
    return nullptr;
}

// the participant, if any, that a player combatant is: someone connected who plays that character
std::string participantFor(const Combatant& c, const OrderedJson& participants) {
    if (c.kind != "player" || c.refId.empty() || !participants.is_object()) return {};
    for (auto it = participants.begin(); it != participants.end(); ++it) {
        if (!flagMember(*it, "connected", false)) continue;
        if (it->contains("characterId") && (*it)["characterId"].is_string() && (*it)["characterId"].get<std::string>() == c.refId) return it.key();
    }
    return {};
}

OrderedJson combatantBody(const Combatant& c, const MonsterVisibility& policy) {
    OrderedJson out = OrderedJson::object();
    out["id"] = c.id;
    out["name"] = c.name;
    out["hpState"] = hpStateOf(c.hp, c.maxHp, policy.bloodiedThreshold);
    out["ac"] = c.ac;
    out["visibility"] = visibilityFor(c, policy);
    return out;
}

}   // namespace

std::string hpStateOf(int hp, int maxHp, double bloodiedThreshold) {
    if (maxHp > 0 && hp <= 0) return "down";
    if (maxHp > 0 && hp <= std::floor(maxHp * bloodiedThreshold + 1e-9)) return "bloodied";
    return "healthy";
}

MonsterVisibility monsterVisibilityFrom(const OrderedJson& rules) {
    MonsterVisibility out;
    if (!rules.is_object()) return out;
    auto text = [&](const char* key, std::initializer_list<const char*> allowed, std::string& into) {
        const auto it = rules.find(key);
        if (it == rules.end() || !it->is_string()) return;
        for (const char* a : allowed)
            if (it->get<std::string>() == a) into = a;
    };
    text("monsterHpDisplay", {"off", "bloodied", "percent", "exact"}, out.hpDisplay);
    text("revealMonsterAc", {"never", "after_hit", "always"}, out.acReveal);
    const auto threshold = rules.find("bloodiedThreshold");
    if (threshold != rules.end()) {
        double value = 0;
        if (threshold->is_number()) value = threshold->get<double>();
        else if (threshold->is_string()) value = std::strtod(threshold->get<std::string>().c_str(), nullptr);
        if (value > 0 && value < 1) out.bloodiedThreshold = value;   // a fraction of the maximum; anything else is not a threshold
    }
    return out;
}

namespace {

// the ops that open the fight in the room: the encounter and its combatants, what activation does not carry, the order and the turn
void addActivationOps(std::vector<OrderedJson>& ops, const Encounter& encounter, const std::vector<const Combatant*>& inRoom,
                      const std::vector<std::string>& order, const std::string& liveId, const MonsterVisibility& policy) {
    OrderedJson combatants = OrderedJson::array();
    for (const Combatant* c : inRoom) combatants.push_back(combatantBody(*c, policy));
    ops.push_back(OrderedJson{
        {"kind", protocol::op::kDmActivateEncounter},
        {"encounter", OrderedJson{{"id", liveId}, {"name", encounter.name.empty() ? std::string("Encounter") : encounter.name}, {"combatants", combatants}}}});
    // what activation does not carry: exact hit points of those shown in full, and conditions
    for (const Combatant* c : inRoom) {
        if (flagMember(visibilityFor(*c, policy), "exactHp", false) && c->maxHp > 0) {
            ops.push_back(OrderedJson{{"kind", protocol::op::kDmSetCombatantExactHp},
                                      {"encounterId", liveId},
                                      {"combatantId", c->id},
                                      {"current", std::max(0, std::min(c->hp, c->maxHp))},
                                      {"max", c->maxHp}});
        }
        if (!c->conditions.empty()) {
            ops.push_back(
                OrderedJson{{"kind", protocol::op::kDmSetCombatantConditions}, {"encounterId", liveId}, {"combatantId", c->id}, {"conditions", c->conditions}});
        }
    }
    if (!order.empty()) ops.push_back(OrderedJson{{"kind", protocol::op::kDmSetTurnOrder}, {"encounterId", liveId}, {"order", order}});
    // the turn: forward from "nobody yet" to where the tracker is, round by round
    if (!encounter.activeId.empty()) {
        const auto at = std::find_if(encounter.combatants.begin(), encounter.combatants.end(), [&](const Combatant& c) { return c.id == encounter.activeId; });
        if (at != encounter.combatants.end()) {
            const int idx = static_cast<int>(at - encounter.combatants.begin());
            const int steps = 1 + idx + static_cast<int>(order.size()) * std::max(0, encounter.round - 1);
            for (int i = 0; i < steps && i < 600; ++i) ops.push_back(OrderedJson{{"kind", protocol::op::kDmNextTurn}, {"encounterId", liveId}});
        }
    }
}

// the ops that bring each combatant the room has in line with the tracker: what players see of it, its hit points, its conditions
void addCombatantStateOps(std::vector<OrderedJson>& ops, const OrderedJson* live, const std::vector<const Combatant*>& inRoom, const std::string& liveId,
                          const MonsterVisibility& policy) {
    for (const Combatant* c : inRoom) {
        const OrderedJson* rc = roomCombatant(*live, c->id);
        const bool isNew = !rc;
        const OrderedJson visibility = visibilityFor(*c, policy);
        if (rc && (*rc)["visibility"] != visibility) {
            ops.push_back(
                OrderedJson{{"kind", protocol::op::kDmSetCombatantVisibility}, {"encounterId", liveId}, {"combatantId", c->id}, {"visibility", visibility}});
        }
        const std::string state = hpStateOf(c->hp, c->maxHp, policy.bloodiedThreshold);
        if (isNew ? state != "healthy" : textMember((*rc), "hpState", "healthy") != state) {
            ops.push_back(OrderedJson{{"kind", protocol::op::kDmSetCombatantHp}, {"encounterId", liveId}, {"combatantId", c->id}, {"hpState", state}});
        }
        if (flagMember(visibility, "exactHp", false) && c->maxHp > 0) {
            const int current = std::max(0, std::min(c->hp, c->maxHp));
            const bool same =
                rc && rc->contains("exactHp") && intMember((*rc)["exactHp"], "current", -1) == current && intMember((*rc)["exactHp"], "max", -1) == c->maxHp;
            if (!same) {
                ops.push_back(OrderedJson{
                    {"kind", protocol::op::kDmSetCombatantExactHp}, {"encounterId", liveId}, {"combatantId", c->id}, {"current", current}, {"max", c->maxHp}});
            }
        }
        OrderedJson have = OrderedJson::array();
        if (rc && rc->contains("conditions")) have = (*rc)["conditions"];
        OrderedJson want = OrderedJson::array();
        for (const auto& s : c->conditions) want.push_back(s);
        if (have != want && (!isNew || !want.empty())) {
            ops.push_back(
                OrderedJson{{"kind", protocol::op::kDmSetCombatantConditions}, {"encounterId", liveId}, {"combatantId", c->id}, {"conditions", want}});
        }
    }
}

// the ops that bring the room's turn order and turn in line with the tracker's, its pointer moved first for the combatants `leaving`
void addTurnOps(std::vector<OrderedJson>& ops, const Encounter& encounter, const OrderedJson* live, const std::vector<std::string>& order,
                const std::vector<std::string>& leaving, const std::string& liveId) {
    OrderedJson haveOrder = (*live).contains("turnOrder") ? (*live)["turnOrder"] : OrderedJson::array();
    OrderedJson wantOrder = OrderedJson::array();
    for (const auto& id : order) wantOrder.push_back(id);
    const bool orderChanged = haveOrder != wantOrder;
    if (orderChanged && !order.empty()) {
        ops.push_back(OrderedJson{{"kind", protocol::op::kDmSetTurnOrder}, {"encounterId", liveId}, {"order", wantOrder}});
    }

    // where the room's turn pointer is after the order is set, and where the tracker's is
    const OrderedJson& turn = memberOrNull(*live, "currentTurnIndex");
    int haveIdx = turn.is_number_integer() ? turn.get<int>() : -1;
    int haveRound = intMember((*live), "round", 1);
    if (haveIdx >= 0) {
        // each removal moves the room's pointer as its reducer does (SessionHost, "combatant_removed"): back one when the entry left from
        // before it, then kept inside the order; a new order that is not a removal leaves it where it is
        std::vector<std::string> roomOrder;
        for (const auto& o : haveOrder) roomOrder.push_back(o.is_string() ? o.get<std::string>() : std::string());
        for (const auto& id : leaving) {
            const auto at = std::find(roomOrder.begin(), roomOrder.end(), id);
            if (at == roomOrder.end()) continue;
            if (at - roomOrder.begin() < haveIdx) --haveIdx;
            roomOrder.erase(at);
        }
        haveIdx = roomOrder.empty() ? -1 : std::min(haveIdx, static_cast<int>(roomOrder.size()) - 1);
    }
    int wantIdx = -1;
    const int n = static_cast<int>(order.size());
    if (!encounter.activeId.empty()) {
        for (int i = 0; i < static_cast<int>(encounter.combatants.size()); ++i) {
            if (encounter.combatants[static_cast<size_t>(i)].id == encounter.activeId) {
                wantIdx = i;
                break;
            }
        }
    }
    if (wantIdx >= 0 && n > 0) {
        // forward steps from where the room is, or back when the tracker is behind
        const int have = haveIdx < 0 ? -1 : haveIdx + n * (haveRound - 1);
        const int want = wantIdx + n * (encounter.round - 1);
        if (want > have) {
            const int steps = want - have;
            for (int i = 0; i < steps && i < 600; ++i) ops.push_back(OrderedJson{{"kind", protocol::op::kDmNextTurn}, {"encounterId", liveId}});
        } else if (want < have) {
            const int steps = have - want;
            for (int i = 0; i < steps && i < 600; ++i) ops.push_back(OrderedJson{{"kind", protocol::op::kDmPreviousTurn}, {"encounterId", liveId}});
        }
    }
}

}   // namespace

std::vector<OrderedJson> encounterOps(const Encounter& encounter, const OrderedJson& hostState, const MonsterVisibility& policy) {
    std::vector<OrderedJson> ops;
    const OrderedJson& participants = hostState.contains("participants") ? hostState["participants"] : OrderedJson::object();
    // the room's encounter for this fight: the open one, else the next id no encounter has used
    std::string liveId = kLiveEncounterId;
    const OrderedJson* live = nullptr;
    if (hostState.contains("encounters") && hostState["encounters"].is_object()) {
        for (int k = 1; k < 1000; ++k) {
            const std::string id = k == 1 ? std::string(kLiveEncounterId) : std::string(kLiveEncounterId) + "-" + std::to_string(k);
            if (!hostState["encounters"].contains(id)) {
                liveId = id;
                break;
            }
            if (flagMember(hostState["encounters"][id], "active", false)) {
                liveId = id;
                live = &hostState["encounters"][id];
                break;
            }
        }
    }
    const bool open = live != nullptr;

    // who is a combatant in the room, and the order of everyone
    std::vector<const Combatant*> inRoom;
    std::vector<std::string> order;
    std::map<std::string, const Combatant*> byId;
    for (const auto& c : encounter.combatants) {
        const std::string participant = participantFor(c, participants);
        if (participant.empty()) {
            inRoom.push_back(&c);
            order.push_back(c.id);
        } else {
            order.push_back(participant);
        }
        byId[c.id] = &c;
    }

    if (encounter.combatants.empty()) {
        if (open) ops.push_back(OrderedJson{{"kind", protocol::op::kDmEndEncounter}, {"encounterId", liveId}});
        return ops;
    }

    if (!open) {
        addActivationOps(ops, encounter, inRoom, order, liveId, policy);
        return ops;
    }

    // the room already has it: bring it in line
    // 1. who is there
    std::set<std::string> wanted;
    for (const Combatant* c : inRoom) wanted.insert(c->id);
    std::vector<std::string> leaving;
    for (const auto& rc : arrayOrEmpty(*live, "combatants")) {
        const std::string id = textMember(rc, "id");
        if (!wanted.count(id)) leaving.push_back(id);
    }
    for (const auto& id : leaving) ops.push_back(OrderedJson{{"kind", protocol::op::kDmRemoveCombatant}, {"encounterId", liveId}, {"combatantId", id}});

    for (const Combatant* c : inRoom) {
        if (roomCombatant(*live, c->id)) continue;
        OrderedJson body =
            OrderedJson{{"id", c->id},
                        {"name", c->name},
                        {"hpState", hpStateOf(c->hp, c->maxHp, policy.bloodiedThreshold)},
                        {"ac", c->ac},
                        {"visibility", visibilityFor(*c, policy)}};   // with its visibility, so the first thing the room tells the players is already filtered
        ops.push_back(
            OrderedJson{{"kind", protocol::op::kDmAddCombatant}, {"encounterId", liveId}, {"combatant", body}});   // the room takes the visibility it carries
    }

    // 2. how each one is
    addCombatantStateOps(ops, live, inRoom, liveId, policy);

    // 3. the order, and whose turn
    addTurnOps(ops, encounter, live, order, leaving, liveId);
    return ops;
}

}   // namespace grimoire
