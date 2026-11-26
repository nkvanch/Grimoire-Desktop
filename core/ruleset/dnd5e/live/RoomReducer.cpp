#include "core/ruleset/dnd5e/live/RoomReducer.h"
#include "core/ruleset/dnd5e/live/ProtocolWords.h"

#include <algorithm>
#include <stdexcept>

namespace grimoire {

namespace {

bool has(const OrderedJson& o, const char* key) { return o.is_object() && o.contains(key); }

const OrderedJson& at(const OrderedJson& o, const char* key) {
    static const OrderedJson null;
    return has(o, key) ? o[key] : null;
}

std::string text(const OrderedJson& j) { return j.is_string() ? j.get<std::string>() : std::string(); }

// a map of the state (encounters, effects, requests...), or nullptr when this copy has none: never made here. One that is there in another shape is a
// room that sends what it should not: refused, and a joining app ends that connection (its guard on every frame)
OrderedJson* mapOf(OrderedJson& state, const char* key) {
    if (!has(state, key) || state[key].is_null()) return nullptr;
    if (!state[key].is_object()) throw std::runtime_error(std::string("the room's \"") + key + "\" is not a map");
    return &state[key];
}

// one entry of such a map, or nullptr
OrderedJson* entryOf(OrderedJson& state, const char* key, const std::string& id) {
    OrderedJson* map = mapOf(state, key);
    return map && !id.empty() && map->contains(id) ? &(*map)[id] : nullptr;
}

// an entry put into such a map (an upsert), when the map is there
void put(OrderedJson& state, const char* key, const std::string& id, const OrderedJson& value) {
    if (OrderedJson* map = mapOf(state, key); map && !id.empty()) (*map)[id] = value;
}

} // namespace

OrderedJson* combatantIn(OrderedJson& encounter, const std::string& id) {
    if (!has(encounter, "combatants") || !encounter["combatants"].is_array()) return nullptr;
    for (auto& c : encounter["combatants"]) {
        if (c.is_object() && text(at(c, "id")) == id) return &c;
    }
    return nullptr;
}

const OrderedJson* combatantIn(const OrderedJson& encounter, const std::string& id) {
    return combatantIn(const_cast<OrderedJson&>(encounter), id);   // the lookup changes nothing
}

OrderedJson* findApplication(OrderedJson& state, const std::string& applicationId) {
    OrderedJson* effects = mapOf(state, "effects");
    if (!effects) return nullptr;
    for (auto& effect : *effects) {
        if (has(effect, "applications") && effect["applications"].contains(applicationId)) return &effect["applications"][applicationId];
    }
    return nullptr;
}

namespace {

// what one event's body does to the state; a branch that finds nothing to change returns, and the caller still records the revision and the audit
void applyBody(OrderedJson& s, const OrderedJson& b, const OrderedJson& revision) {
    const std::string t = text(at(b, "t"));
    OrderedJson* enc = entryOf(s, "encounters", text(at(b, "encounterId")));

    if (t == protocol::event::kParticipantUpsert) {
        put(s, "participants", text(at(at(b, "participant"), "id")), b["participant"]);
    } else if (t == protocol::event::kCampaignLinked) {
        s["campaign"] = at(b, "policy");
    } else if (t == protocol::event::kCampaignUnlinked) {
        s["campaign"] = nullptr;
    } else if (t == protocol::event::kEncounterActivated) {
        OrderedJson e = at(b, "encounter");
        if (e.is_object()) {
            e["active"] = true;
            put(s, "encounters", text(at(e, "id")), e);
        }
    } else if (t == protocol::event::kEncounterEnded) {
        if (enc) (*enc)["active"] = false;
    } else if (t == protocol::event::kTurnOrderSet) {
        if (enc) (*enc)["turnOrder"] = at(b, "order");
    } else if (t == protocol::event::kTurnAdvanced) {
        if (enc) {
            (*enc)["currentTurnIndex"] = at(b, "currentTurnIndex");
            (*enc)["round"] = at(b, "round");
        }
    } else if (t == protocol::event::kCombatantAdded) {
        if (enc && has(*enc, "combatants") && (*enc)["combatants"].is_array()) (*enc)["combatants"].push_back(at(b, "combatant"));
    } else if (t == protocol::event::kCombatantRemoved) {
        if (!enc) return;
        const std::string removed = text(at(b, "combatantId"));
        OrderedJson kept = OrderedJson::array();
        for (const auto& c : at(*enc, "combatants"))
            if (text(at(c, "id")) != removed) kept.push_back(c);
        (*enc)["combatants"] = kept;
        // the turn pointer steps back when the entry left from before it, and stays inside the order
        int removedIdx = -1;
        OrderedJson order = OrderedJson::array();
        int i = 0;
        for (const auto& o : at(*enc, "turnOrder")) {
            if (text(o) == removed) {
                if (removedIdx < 0) removedIdx = i;
            } else order.push_back(o);
            ++i;
        }
        (*enc)["turnOrder"] = order;
        OrderedJson& index = (*enc)["currentTurnIndex"];
        if (index.is_number_integer() && removedIdx != -1 && removedIdx < index.get<int>()) index = index.get<int>() - 1;
        if (order.empty()) index = nullptr;
        else if (index.is_number_integer()) index = std::min(index.get<int>(), static_cast<int>(order.size()) - 1);
    } else if (t == protocol::event::kCombatantHpStateSet || t == protocol::event::kCombatantExactHpSet || t == protocol::event::kCombatantConditionsSet ||
               t == protocol::event::kCombatantResourcesSet || t == protocol::event::kCombatantVisibilitySet) {
        OrderedJson* c = enc ? combatantIn(*enc, text(at(b, "combatantId"))) : nullptr;
        if (!c) return;
        if (t == protocol::event::kCombatantHpStateSet) (*c)["hpState"] = at(b, "hpState");
        else if (t == protocol::event::kCombatantExactHpSet) (*c)["exactHp"] = OrderedJson{{"current", at(b, "current")}, {"max", at(b, "max")}};
        else if (t == protocol::event::kCombatantConditionsSet) (*c)["conditions"] = at(b, "conditions");
        else if (t == protocol::event::kCombatantResourcesSet) (*c)["resources"] = at(b, "resources");
        else (*c)["visibility"] = at(b, "visibility");
    } else if (t == protocol::event::kEffectApplied) {
        const OrderedJson& def = at(b, "definition");
        const std::string id = text(at(def, "id"));
        OrderedJson* effects = mapOf(s, "effects");
        if (!effects || id.empty()) return;
        OrderedJson apps = effects->contains(id) ? (*effects)[id]["applications"] : OrderedJson::object();
        for (const auto& a : at(b, "applications")) apps[text(at(a, "id"))] = a;
        (*effects)[id] = OrderedJson{{"definition", def}, {"applications", apps}};
    } else if (t == protocol::event::kEffectTargetAdded) {
        if (OrderedJson* effect = entryOf(s, "effects", text(at(b, "effectId"))))
            (*effect)["applications"][text(at(at(b, "application"), "id"))] = at(b, "application");
    } else if (t == protocol::event::kEffectVisibilityConverted) {
        if (OrderedJson* effect = entryOf(s, "effects", text(at(b, "effectId")))) {
            OrderedJson& def = (*effect)["definition"];
            def["visibility"] = at(b, "visibility");
            def["name"] = at(b, "name");
            def["description"] = at(b, "description");
            def["source"] = at(b, "source");
        }
    } else if (t == protocol::event::kApplicationsDue) {
        for (const auto& id : at(b, "applicationIds")) {
            OrderedJson* app = findApplication(s, text(id));
            if (app && text(at(*app, "state")) == "ACTIVE") (*app)["state"] = "DUE_TO_END";
        }
        for (const auto& tick : at(b, "ticked")) {
            if (OrderedJson* app = findApplication(s, text(at(tick, "applicationId")))) (*app)["remaining"] = at(tick, "remaining");
        }
    } else if (t == protocol::event::kApplicationsEnded) {
        for (const auto& id : at(b, "applicationIds")) {
            OrderedJson* app = findApplication(s, text(id));
            if (app && text(at(*app, "state")) != "ENDED") {
                (*app)["state"] = "ENDED";
                (*app)["endedAtRevision"] = revision;
            }
        }
    } else if (t == protocol::event::kRequestCreated) {
        put(s, "requests", text(at(at(b, "request"), "id")), at(b, "request"));
    } else if (t == protocol::event::kRequestResolved) {
        if (OrderedJson* r = entryOf(s, "requests", text(at(b, "requestId")))) {
            (*r)["status"] = at(b, "status");
            (*r)["finalApplied"] = at(b, "finalApplied");
            (*r)["playerModified"] = at(b, "playerModified");
            (*r)["acknowledgedStale"] = at(b, "acknowledgedStale");
            (*r)["resolvedAtRevision"] = revision;
            (*r)["staleAgainst"] = nullptr;
        }
    } else if (t == protocol::event::kRequestStaleFlag) {
        if (OrderedJson* r = entryOf(s, "requests", text(at(b, "requestId")))) (*r)["staleAgainst"] = at(b, "staleAgainst");
    } else if (t == protocol::event::kRuleSuggestionCreated) {
        put(s, "ruleSuggestions", text(at(at(b, "suggestion"), "id")), at(b, "suggestion"));
    } else if (t == protocol::event::kRuleSuggestionResolved) {
        if (OrderedJson* sug = entryOf(s, "ruleSuggestions", text(at(b, "suggestionId")))) {
            (*sug)["status"] = at(b, "status");
            (*sug)["dmResponse"] = at(b, "dmResponse");
            (*sug)["resolvedAtRevision"] = revision;
        }
    } else if (t == protocol::event::kPersonaSet) {
        if (OrderedJson* c = entryOf(s, "characters", text(at(b, "participantId")))) (*c)["persona"] = at(b, "persona");
    } else if (t == protocol::event::kCharacterReported) {
        put(s, "characters", text(at(at(b, "character"), "participantId")), at(b, "character"));
    } else if (t == protocol::event::kRewardGranted) {
        put(s, "rewards", text(at(at(b, "reward"), "id")), at(b, "reward"));
    } else if (t == protocol::event::kRewardResolved) {
        if (OrderedJson* r = entryOf(s, "rewards", text(at(b, "rewardId")))) {
            (*r)["status"] = at(b, "status");
            (*r)["playerNote"] = at(b, "playerNote");
            (*r)["resolvedAtRevision"] = revision;
        }
    } else if (t == protocol::event::kRewardSuperseded) {
        if (OrderedJson* r = entryOf(s, "rewards", text(at(b, "rewardId")))) {
            (*r)["status"] = "SUPERSEDED";
            (*r)["supersededBy"] = at(b, "supersededBy");
        }
    } else if (t == protocol::event::kSessionLogAdded) {
        if (has(s, "sessionLog") && s["sessionLog"].is_array()) s["sessionLog"].push_back(at(b, "entry"));
    } else if (t == protocol::event::kSessionEnded) {
        s["ended"] = true;
    }
}

} // namespace

void applyRoomEvent(OrderedJson& s, const OrderedJson& ev) {
    if (!s.is_object()) return;
    applyBody(s, at(ev, "body"), at(ev, "revision"));
    s["revision"] = at(ev, "revision");
    if (!at(ev, "audit").is_null() && has(s, "audit") && s["audit"].is_array()) s["audit"].push_back(ev["audit"]);
}

} // namespace grimoire
