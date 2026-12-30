#include "core/ruleset/dnd5e/live/SessionHost.h"
#include "core/ruleset/dnd5e/live/DmChallenge.h"
#include "core/ruleset/dnd5e/live/ProtocolWords.h"
#include "core/ruleset/dnd5e/live/RoomReducer.h"
#include "core/io/JsonMembers.h"
#include "core/io/Sha256.h"
#include "core/io/JsonParse.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>
#include <stdexcept>

namespace grimoire {

namespace {

OrderedJson object() { return OrderedJson::object(); }
OrderedJson array() { return OrderedJson::array(); }

bool isObj(const OrderedJson& j) { return j.is_object(); }

// What the room takes from a participant, at most: what a table writes stays well inside these, and they keep a room's state small. Named here
// so each limit is one number (backlog 3/10, 2026-11-16: 2000 was written four times).
constexpr size_t kMaxShortText = 200;     // a name, a label, a kind
constexpr size_t kMaxLongText = 2000;     // a note, a log line, a description
constexpr size_t kMaxListEntries = 64;    // resistances, immunities, effects of a reported character
constexpr size_t kMaxRowBytes = 240;      // one of them: 80 letters of up to three bytes (the phone counts letters, not bytes)
constexpr size_t kMaxIdText = 100;        // an id in a request's changes
constexpr size_t kMaxChanges = 20;        // the changes one request asks for
constexpr size_t kMaxCombatantList = 20;  // a combatant's conditions, its resources
constexpr double kMaxTickRounds = 1000;   // the rounds one tick moves effects on
constexpr int kTokenChars = 24;           // the random part of a token: 24 of 36 letters, 124 bits (a co-host checks proofs of tokens offline)

bool str(const OrderedJson& j) { return j.is_string() && !j.get<std::string>().empty() && j.get<std::string>().size() <= kMaxShortText; }

// a whole number an int can carry: every caller goes on to get<int>(), which is undefined for a double outside that range (a peer can send 1e300)
bool isInt(const OrderedJson& j) {
    if (!j.is_number()) return false;
    const double d = j.get<double>();
    return std::isfinite(d) && d == std::floor(d) && std::abs(d) <= 2147483647.0;
}

bool isNumber(const OrderedJson& j) { return j.is_number(); }

bool has(const OrderedJson& o, const char* key) { return o.is_object() && o.contains(key); }

std::string text(const OrderedJson& j) { return j.is_string() ? j.get<std::string>() : std::string(); }

OrderedJson standardVisibility() { return OrderedJson{{"name", true}, {"hpState", true}, {"exactHp", false}, {"ac", true}, {"conditions", true}}; }

OrderedJson presetVisibility(const std::string& preset) {
    if (preset == "hidden") return OrderedJson{{"name", false}, {"hpState", false}, {"exactHp", false}, {"ac", false}, {"conditions", false}};
    if (preset == "minimal") return OrderedJson{{"name", true}, {"hpState", false}, {"exactHp", false}, {"ac", false}, {"conditions", false}};
    if (preset == "full") return OrderedJson{{"name", true}, {"hpState", true}, {"exactHp", true}, {"ac", true}, {"conditions", true}};
    return standardVisibility();
}

bool validVisibility(const OrderedJson& v) {
    if (!isObj(v)) return false;
    for (const char* k : {"name", "hpState", "exactHp", "ac", "conditions"}) {
        if (!has(v, k) || !v[k].is_boolean()) return false;
    }
    return true;
}

bool validHpState(const OrderedJson& v) { return v.is_string() && (v == "healthy" || v == "bloodied" || v == "down"); }

bool validStrings(const OrderedJson& v, size_t maxCount) {
    if (!v.is_array() || v.size() > maxCount) return false;
    for (const auto& s : v) {
        if (!s.is_string() || s.get<std::string>().size() > kMaxRowBytes) return false;
    }
    return true;
}

// the same structural checks as host.ts's validVitals
bool validVitals(const OrderedJson& x) {
    if (!isObj(x)) return false;
    if (!isNumber(memberOrNull(x, "tempHp")) || !isNumber(memberOrNull(x, "speed"))) return false;
    const OrderedJson& ex = memberOrNull(x, "exhaustion");
    if (!isInt(ex) || ex.get<double>() < 0 || ex.get<double>() > 6) return false;
    const OrderedJson& cond = memberOrNull(x, "conditions");
    if (!cond.is_array()) return false;
    for (const auto& c : cond)
        if (!c.is_string()) return false;
    const OrderedJson& conc = memberOrNull(x, "concentration");
    if (!conc.is_null() && !conc.is_string()) return false;
    const OrderedJson& ds = memberOrNull(x, "deathSaves");
    if (!isObj(ds) || !isInt(memberOrNull(ds, "successes")) || !isInt(memberOrNull(ds, "failures")) || !memberOrNull(ds, "stable").is_boolean()) return false;
    const OrderedJson& res = memberOrNull(x, "resources");
    if (!res.is_array()) return false;
    for (const auto& r : res) {
        if (!isObj(r) || !str(memberOrNull(r, "id")) || !str(memberOrNull(r, "name")) || !isNumber(memberOrNull(r, "current")) ||
            !isNumber(memberOrNull(r, "maximum")))
            return false;
    }
    const OrderedJson& slots = memberOrNull(x, "spellSlots");
    if (!slots.is_null()) {
        if (!isObj(slots)) return false;
        for (auto it = slots.begin(); it != slots.end(); ++it) {
            if (!isObj(*it) || !isNumber(memberOrNull(*it, "total")) || !isNumber(memberOrNull(*it, "used"))) return false;
        }
    }
    if (has(x, "passives")) {
        const OrderedJson& p = x["passives"];
        if (!isObj(p) || !isNumber(memberOrNull(p, "perception")) || !isNumber(memberOrNull(p, "investigation")) || !isNumber(memberOrNull(p, "insight")))
            return false;
    }
    if (has(x, "defenses")) {
        const OrderedJson& d = x["defenses"];
        if (!isObj(d) || !validStrings(memberOrNull(d, "resistances"), kMaxListEntries) || !validStrings(memberOrNull(d, "immunities"), kMaxListEntries) ||
            !validStrings(memberOrNull(d, "vulnerabilities"), 64) || !validStrings(memberOrNull(d, "conditionImmunities"), kMaxListEntries) ||
            !memberOrNull(d, "critsNegated").is_boolean())
            return false;
    }
    if (has(x, "effects") && !validStrings(x["effects"], kMaxListEntries)) return false;
    return true;
}

std::vector<std::string> sanitizeRequested(const OrderedJson& requested) {
    std::vector<std::string> out;
    if (!requested.is_array()) return out;
    for (const auto& c : requested) {
        if (!c.is_string()) continue;
        const std::string s = c.get<std::string>();
        if ((s == protocol::role::kDm || s == protocol::role::kPlayer) && std::find(out.begin(), out.end(), s) == out.end()) out.push_back(s);
    }
    return out;
}

bool contains(const std::vector<std::string>& v, const std::string& s) { return std::find(v.begin(), v.end(), s) != v.end(); }

OrderedJson toJson(const std::vector<std::string>& v) {
    OrderedJson out = array();
    for (const auto& s : v) out.push_back(s);
    return out;
}

std::vector<std::string> stringsOf(const OrderedJson& j) {
    std::vector<std::string> out;
    if (!j.is_array()) return out;
    for (const auto& s : j)
        if (s.is_string()) out.push_back(s.get<std::string>());
    return out;
}

std::string requiredCapability(const std::string& kind) {
    if (kind.rfind(protocol::op::kDmPrefix, 0) == 0) return protocol::role::kDm;
    if (kind.rfind(protocol::op::kCohostPrefix, 0) == 0) return std::string();   // anyone
    if (kind.rfind(protocol::op::kPlayerPrefix, 0) == 0) return protocol::role::kPlayer;
    return protocol::role::kHost;
}

// how much of the room a participant is shown, by the most its roles allow: the DM sees everything, a player its own and what is public, a host
// that only relays the least
enum class ViewLevel {
    Host,
    Player,
    Dm,
};

ViewLevel viewLevelOf(const std::vector<std::string>& caps) {
    if (contains(caps, protocol::role::kDm)) return ViewLevel::Dm;
    if (contains(caps, protocol::role::kPlayer)) return ViewLevel::Player;
    return ViewLevel::Host;
}

bool auditVisible(const OrderedJson& a, const std::string& viewerId, ViewLevel level) {
    if (level == ViewLevel::Dm) return true;
    const std::string scope = text(memberOrNull(a, "scope"));
    if (level == ViewLevel::Host) {
        const std::string kind = text(memberOrNull(a, "kind"));
        return scope == "all" && (kind == "participant" || kind == "roles" || kind == "session" || kind == "campaign");
    }
    if (scope == "all") return true;
    if (scope == "participants") {
        for (const auto& p : memberOrNull(a, "participantIds"))
            if (p == viewerId) return true;
    }
    return false;
}

OrderedJson combatantForPlayer(const OrderedJson& c) {
    const OrderedJson& vis = memberOrNull(c, "visibility");
    OrderedJson out = object();
    out["id"] = memberOrNull(c, "id");
    out["name"] = flagMember(vis, "name", false) ? memberOrNull(c, "name") : OrderedJson("Unknown Creature");
    out["visibility"] = vis;
    if (flagMember(vis, "hpState", false) && has(c, "hpState")) out["hpState"] = c["hpState"];
    if (flagMember(vis, "ac", false) && has(c, "ac")) out["ac"] = c["ac"];
    if (flagMember(vis, "exactHp", false) && has(c, "exactHp")) out["exactHp"] = c["exactHp"];
    if (flagMember(vis, "conditions", false) && has(c, "conditions")) out["conditions"] = c["conditions"];
    return out;
}

OrderedJson encounterForPlayer(const OrderedJson& e) {
    OrderedJson out = e;
    OrderedJson list = array();
    for (const auto& c : memberOrNull(e, "combatants")) list.push_back(combatantForPlayer(c));
    out["combatants"] = list;
    return out;
}

OrderedJson publicSummaryOf(const OrderedJson& rc) {
    const OrderedJson& persona = memberOrNull(rc, "persona");
    if (!isObj(persona) || !flagMember(persona, "enabled", false)) return memberOrNull(rc, "summary");
    return OrderedJson{{"name", memberOrNull(persona, "name")},
                       {"hp", memberOrNull(persona, "hp")},
                       {"maxHp", memberOrNull(persona, "maxHp")},
                       {"ac", memberOrNull(persona, "ac")}};
}

OrderedJson publicStatusOf(const OrderedJson& rc) {
    const OrderedJson& persona = memberOrNull(rc, "persona");
    if ((isObj(persona) && flagMember(persona, "enabled", false)) || !has(rc, "vitals")) return nullptr;
    const OrderedJson& v = rc["vitals"];
    const bool down = memberOrNull(memberOrNull(rc, "summary"), "hp").get<double>() <= 0;
    OrderedJson dying = nullptr;
    if (down) {
        const OrderedJson& ds = memberOrNull(v, "deathSaves");
        dying = intMember(ds, "failures", 0) >= 3 ? "dead" : (flagMember(ds, "stable", false) ? "stable" : "dying");
    }
    OrderedJson conditions = memberOrNull(v, "conditions");
    if (memberOrNull(v, "exhaustion").is_number() && memberOrNull(v, "exhaustion").get<double>() > 0) {
        conditions.push_back("exhaustion " + std::to_string(static_cast<long long>(memberOrNull(v, "exhaustion").get<double>())));
    }
    return OrderedJson{{"conditions", conditions}, {"concentrating", !memberOrNull(v, "concentration").is_null()}, {"dying", dying}};
}

OrderedJson publicCharacterOf(const OrderedJson& rc) {
    OrderedJson out = object();
    out["participantId"] = memberOrNull(rc, "participantId");
    out["characterId"] = memberOrNull(rc, "characterId");
    out["revision"] = memberOrNull(rc, "revision");
    out["summary"] = publicSummaryOf(rc);
    const OrderedJson status = publicStatusOf(rc);
    if (!status.is_null()) out["status"] = status;
    return out;
}

// a report's notAllowed: at most 64 rows of {type, id, name}, each a short text
bool validNotAllowed(const OrderedJson& list) {
    if (!list.is_array() || list.size() > 64) return false;
    for (const auto& row : list)
        if (!isObj(row) || !str(memberOrNull(row, "type")) || !str(memberOrNull(row, "id")) || !str(memberOrNull(row, "name"))) return false;
    return true;
}

bool optStr(const OrderedJson& j) { return j.is_null() || (j.is_string() && j.get<std::string>().size() <= kMaxLongText); }

// roles.ts: the words audit entries use for a change
std::string signedText(double n) {
    const long long v = static_cast<long long>(n);
    return v >= 0 ? "+" + std::to_string(v) : std::to_string(v);
}

std::string formatContentId(const std::string& id) {
    std::string out;
    bool start = true;
    for (char c : id) {
        if (c == '-' || c == '_') {
            out += ' ';
            start = true;
            continue;
        }
        out += start ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c;
        start = false;
    }
    return out;
}

std::string describeChange(const OrderedJson& c) {
    const std::string kind = text(memberOrNull(c, "kind"));
    if (kind == "exhaustion") return "Exhaustion " + signedText(memberOrNull(c, "delta").get<double>());
    if (kind == "max_hp") return "Max HP " + signedText(memberOrNull(c, "delta").get<double>());
    if (kind == "ability") {
        std::string a = text(memberOrNull(c, "ability"));
        std::transform(a.begin(), a.end(), a.begin(), [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
        return a + " " + signedText(memberOrNull(c, "delta").get<double>());
    }
    if (kind == "hp") {
        const long long d = static_cast<long long>(memberOrNull(c, "delta").get<double>());
        return d < 0 ? std::to_string(-d) + " damage" : "Heal " + std::to_string(d);
    }
    if (kind == "temp_hp") return std::to_string(static_cast<long long>(memberOrNull(c, "amount").get<double>())) + " temp HP";
    if (kind == "condition_add") return "Add condition: " + formatContentId(text(memberOrNull(c, "conditionId")));
    if (kind == "condition_remove") return "Remove condition: " + formatContentId(text(memberOrNull(c, "conditionId")));
    if (kind == "concentration_break") return "Break concentration";
    if (kind == "stabilize") return "Stabilize";
    if (kind == "heroic_inspiration") return "Heroic Inspiration";
    return kind;
}

std::string describeChanges(const OrderedJson& changes) {
    std::string out;
    for (const auto& c : changes) out += (out.empty() ? "" : ", ") + describeChange(c);
    return out;
}

// roles.ts validChanges: structural checks on an untrusted list of changes
bool validChanges(const OrderedJson& changes) {
    if (!changes.is_array() || changes.empty() || changes.size() > kMaxChanges) return false;
    static const std::set<std::string> abilities = {"str", "dex", "con", "int", "wis", "cha"};
    for (const auto& c : changes) {
        if (!isObj(c)) return false;
        const std::string kind = text(memberOrNull(c, "kind"));
        if (kind == "temp_hp") {
            const OrderedJson& a = memberOrNull(c, "amount");
            if (!isInt(a) || a.get<double>() < 0) return false;
            continue;
        }
        if (kind == "condition_add" || kind == "condition_remove") {
            const OrderedJson& id = memberOrNull(c, "conditionId");
            if (!id.is_string() || id.get<std::string>().empty() || id.get<std::string>().size() > kMaxIdText) return false;
            continue;
        }
        if (kind == "concentration_break" || kind == "stabilize" || kind == "heroic_inspiration") continue;
        if (!isInt(memberOrNull(c, "delta"))) return false;
        if (kind == "exhaustion" || kind == "max_hp" || kind == "hp") continue;
        if (kind == "ability") {
            if (!memberOrNull(c, "ability").is_string() || !abilities.count(memberOrNull(c, "ability").get<std::string>())) return false;
            continue;
        }
        return false;
    }
    return true;
}

bool appVisibleToPlayer(const OrderedJson& effect, const OrderedJson& app, const std::string& viewerId) {
    if (text(memberOrNull(memberOrNull(effect, "definition"), "visibility")) == "public") return true;
    return text(memberOrNull(app, "targetId")) == viewerId;
}

OrderedJson effectForPlayer(const OrderedJson& effect, const std::string& viewerId) {
    OrderedJson applications = object();
    for (auto it = effect["applications"].begin(); it != effect["applications"].end(); ++it) {
        if (appVisibleToPlayer(effect, *it, viewerId)) applications[it.key()] = *it;
    }
    if (applications.empty()) return nullptr;
    OrderedJson def = effect["definition"];
    if (text(memberOrNull(def, "visibility")) == "secret") {
        def["name"] = nullptr;
        def["description"] = nullptr;
        def["source"] = nullptr;
    }
    return OrderedJson{{"definition", def}, {"applications", applications}};
}

OrderedJson emptyState(const std::string& sessionId, const std::optional<std::string>& roomName, const std::optional<int>& maxParticipants) {
    OrderedJson s = object();
    s["sessionId"] = sessionId;
    s["roomName"] = roomName ? OrderedJson(*roomName) : OrderedJson(nullptr);
    s["maxParticipants"] = maxParticipants ? OrderedJson(*maxParticipants) : OrderedJson(nullptr);
    s["revision"] = 0;
    s["ended"] = false;
    s["participants"] = object();
    s["campaign"] = nullptr;
    s["encounters"] = object();
    s["effects"] = object();
    s["requests"] = object();
    s["ruleSuggestions"] = object();
    s["characters"] = object();
    s["rewards"] = object();
    s["sessionLog"] = array();
    s["audit"] = array();
    return s;
}

const char* const kRoomAlphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";

} // namespace

std::optional<SessionHost::Sealing> SessionHost::sealingNamed(const std::string& word) {
    if (word == "off") return Sealing::Off;
    if (word == "optional") return Sealing::Optional;
    if (word == "required") return Sealing::Required;
    return std::nullopt;
}

std::optional<SessionHost::DmPolicy> SessionHost::dmPolicyNamed(const std::string& word) {
    if (word == "manual") return DmPolicy::Manual;
    if (word == "auto-first") return DmPolicy::AutoFirst;
    if (word == "never") return DmPolicy::Never;
    return std::nullopt;
}

const char* SessionHost::nameOf(Sealing sealing) { return sealing == Sealing::Off ? "off" : sealing == Sealing::Required ? "required" : "optional"; }

// ── construction ─────────────────────────────────────────────────────────────────────────────────────────────────────────

SessionHost::SessionHost(Options options) : options_(std::move(options)) {
    roomSeed_ = options_.roomSeed ? *options_.roomSeed : sealed::freshSeed();
    announced_ = OrderedJson{{"type", "cohost"}, {"format", 1}, {"participantId", nullptr}}.dump();   // nothing to tell yet
    if (options_.takeOverFrom) {
        const RoomReplica& r = *options_.takeOverFrom;
        options_.sealed = Sealing::Required;   // whether the old room took plain devices is not known here, and followers come sealed
        state_ = r.state;
        state_["revision"] = r.revision;
        for (auto it = state_["participants"].begin(); it != state_["participants"].end(); ++it) {
            std::vector<std::string> caps;   // what each held, less the host and co-host: this room has its own
            for (const auto& c : stringsOf((*it)["capabilities"]))
                if (c != protocol::role::kHost && c != protocol::role::kCohost) caps.push_back(c);
            (*it)["capabilities"] = toJson(caps);
            (*it)["connected"] = false;
            it->erase("requestedDm");
            if (contains(caps, protocol::role::kDm)) restorers_.insert(it.key());
            mayJump_.insert(it.key());
            Entry entry;
            if (const auto d = r.deviceIds.find(it.key()); d != r.deviceIds.end()) entry.deviceId = d->second;
            entries_[it.key()] = entry;
        }
        for (const auto& id : r.entryOrder)
            if (entries_.count(id) && std::find(entryOrder_.begin(), entryOrder_.end(), id) == entryOrder_.end()) entryOrder_.push_back(id);
        for (const auto& [id, entry] : entries_)
            if (std::find(entryOrder_.begin(), entryOrder_.end(), id) == entryOrder_.end()) entryOrder_.push_back(id);
        tokenProofs_ = r.tokenProofs;   // resume keys were made for the old room's key and cannot open this one
        nextSeq_ = r.nextSeq;
        for (const auto& [id, list] : r.answered)
            for (const auto& a : list) {
                OrderedJson kept = a;
                kept["revision"] = r.revision;
                ledger_[id].push_back(kept);
            }
        options_.takeOverFrom.reset();
        return;
    }
    const auto& restore = options_.restoreFrom;
    if (restore && restore->is_object() && restore->contains("roomKey") && (*restore)["roomKey"].is_string()) {
        if (const auto kept = sealed::key32FromBase64((*restore)["roomKey"].get<std::string>())) roomSeed_ = *kept;   // the same room keeps the same key
    }
    if (restore && restore->is_object() && restore->contains("state") && (*restore)["state"].is_object()) {
        state_ = (*restore)["state"];
        if (restore->contains("tokens") && (*restore)["tokens"].is_object()) {
            for (auto it = (*restore)["tokens"].begin(); it != (*restore)["tokens"].end(); ++it) {
                if (it->is_string()) tokens_[it.key()] = it->get<std::string>();
            }
        }
        if (restore->contains("resumeKeys") && (*restore)["resumeKeys"].is_object()) {
            for (auto it = (*restore)["resumeKeys"].begin(); it != (*restore)["resumeKeys"].end(); ++it) {
                if (it->is_string()) resumeKeys_[it.key()] = it->get<std::string>();
            }
        }
        if (restore->contains("ledger") && (*restore)["ledger"].is_object()) {
            for (auto it = (*restore)["ledger"].begin(); it != (*restore)["ledger"].end(); ++it) {
                if (!it->is_array()) continue;
                for (const auto& r : *it) ledger_[it.key()].push_back(r);
            }
        }
        if (restore->contains("nextSeq") && (*restore)["nextSeq"].is_object()) {
            for (auto it = (*restore)["nextSeq"].begin(); it != (*restore)["nextSeq"].end(); ++it) {
                if (it->is_number_integer()) nextSeq_[it.key()] = it->get<int>();
            }
        }
        // no connection survives a restart
        for (auto it = state_["participants"].begin(); it != state_["participants"].end(); ++it) {
            (*it)["connected"] = false;
            entries_[it.key()] = Entry{};
            entryOrder_.push_back(it.key());
        }
        options_.restoreFrom.reset();
        return;
    }
    state_ = emptyState(options_.sessionId, options_.roomName, options_.maxParticipants);
}

OrderedJson SessionHost::toPersisted() const {
    OrderedJson out = object();
    out["state"] = state_;
    OrderedJson tokens = object();
    for (const auto& [id, token] : tokens_) tokens[id] = token;
    out["tokens"] = tokens;
    OrderedJson resume = object();
    for (const auto& [id, key] : resumeKeys_) resume[id] = key;
    out["resumeKeys"] = resume;
    OrderedJson ledger = object();
    for (const auto& [id, list] : ledger_) {
        OrderedJson arr = array();
        for (const auto& r : list) arr.push_back(r);
        ledger[id] = arr;
    }
    out["ledger"] = ledger;
    OrderedJson seq = object();
    for (const auto& [id, n] : nextSeq_) seq[id] = n;
    out["nextSeq"] = seq;
    out["roomKey"] = sealed::base64Encode(roomSeed_.data(), roomSeed_.size());   // the seed of the room's key: players remember the public half
    return out;
}

int64_t SessionHost::now() {
    if (options_.now) return options_.now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::string SessionHost::newToken() {
    if (options_.newToken) return options_.newToken();
    // straight from the system's random source, a character at a time: a seeded generator has only as many tokens as it has seeds (32 bits here),
    // and one token a guest holds would then give away every other, the host's included
    std::random_device source;
    static const char* digits = "abcdefghijklmnopqrstuvwxyz0123456789";
    std::string s = "t" + std::to_string(++tokenCounter_) + "_";
    for (int i = 0; i < kTokenChars; ++i) s += digits[source() % 36];
    return s;
}

std::string SessionHost::registerLocalHost(const std::string& id, const std::string& nickname, const std::vector<std::string>& extra, bool present) {
    OrderedJson caps = array();
    caps.push_back(protocol::role::kHost);
    for (const auto& c : extra) {
        if ((c == protocol::role::kDm || c == protocol::role::kPlayer) && !contains(stringsOf(caps), c)) caps.push_back(c);
    }
    if (!tokens_.count(id)) tokens_[id] = newToken();
    if (!entries_.count(id)) {
        entries_[id] = Entry{};
        entryOrder_.push_back(id);
    }
    const OrderedJson* existing = state_["participants"].contains(id) ? &state_["participants"][id] : nullptr;
    OrderedJson participant = object();
    participant["id"] = id;
    participant["nickname"] = nickname;
    participant["capabilities"] = caps;
    participant["connected"] = present || (existing ? flagMember(*existing, "connected", false) : false);
    participant["characterId"] = existing && has(*existing, "characterId") ? (*existing)["characterId"] : OrderedJson(nullptr);
    const OrderedJson audit = OrderedJson{{"kind", "participant"}, {"text", nickname + " is hosting"}, {"scope", "all"}};
    commit(OrderedJson{{"t", protocol::event::kParticipantUpsert}, {"participant", participant}}, id, &audit);
    return tokens_[id];
}

// ── sending ──────────────────────────────────────────────────────────────────────────────────────────────────────────────

void SessionHost::send(const std::string& conn, const OrderedJson& message) {
    if (dead_.count(conn)) return;
    const auto sealedConn = sealedConns_.find(conn);
    out_.push_back(Outbound{conn, sealedConn == sealedConns_.end() ? message.dump() : sealedConn->second.seal(message.dump()), false});
}

void SessionHost::closeConnection(const std::string& conn) {
    if (dead_.count(conn)) return;
    dead_.insert(conn);
    out_.push_back(Outbound{conn, std::string(), true});
    onClose(conn);
}

std::vector<std::string> SessionHost::capabilitiesOf(const std::string& participantId) const {
    if (!state_["participants"].contains(participantId)) return {};
    return stringsOf(state_["participants"][participantId]["capabilities"]);
}

int SessionHost::connectedCount() const {
    int n = 0;
    for (const auto& p : state_["participants"])
        if (flagMember(p, "connected", false)) ++n;
    return n;
}

OrderedJson SessionHost::participants() const { return state_["participants"]; }

// ── projections ──────────────────────────────────────────────────────────────────────────────────────────────────────────

OrderedJson SessionHost::projectState(const std::string& viewerId) const {
    const ViewLevel level = viewLevelOf(capabilitiesOf(viewerId));
    OrderedJson out = object();
    out["sessionId"] = state_["sessionId"];
    out["roomName"] = state_["roomName"];
    out["maxParticipants"] = state_["maxParticipants"];
    out["revision"] = state_["revision"];
    out["ended"] = state_["ended"];
    out["participants"] = state_["participants"];
    out["campaign"] = state_["campaign"];
    out["encounters"] = object();
    out["effects"] = object();
    out["requests"] = object();
    out["ruleSuggestions"] = object();
    out["characters"] = object();
    out["rewards"] = object();
    out["sessionLog"] = level == ViewLevel::Host ? array() : state_["sessionLog"];
    OrderedJson audit = array();
    for (const auto& a : state_["audit"])
        if (auditVisible(a, viewerId, level)) audit.push_back(a);
    out["audit"] = audit;
    if (level == ViewLevel::Dm) {
        // each participant's device key, so the DM can seal a session prep to it (decision 3); no one else is told
        OrderedJson devices = object();
        for (const auto& [id, entry] : entries_)
            if (!entry.devicePublicKey.empty()) devices[id] = entry.devicePublicKey;
        if (!devices.empty()) out["devices"] = devices;   // only when there is one: a room with none answers exactly as it always did (parity)
        out["encounters"] = state_["encounters"];
        out["effects"] = state_["effects"];
        out["requests"] = state_["requests"];
        out["ruleSuggestions"] = state_["ruleSuggestions"];
        out["characters"] = state_["characters"];
        out["rewards"] = state_["rewards"];
    } else if (level == ViewLevel::Player) {
        for (auto it = state_["encounters"].begin(); it != state_["encounters"].end(); ++it) out["encounters"][it.key()] = encounterForPlayer(*it);
        for (auto it = state_["effects"].begin(); it != state_["effects"].end(); ++it) {
            const OrderedJson e = effectForPlayer(*it, viewerId);
            if (!e.is_null()) out["effects"][it.key()] = e;
        }
        for (auto it = state_["requests"].begin(); it != state_["requests"].end(); ++it) {
            if (text(memberOrNull(*it, "targetId")) == viewerId) out["requests"][it.key()] = *it;
        }
        for (auto it = state_["ruleSuggestions"].begin(); it != state_["ruleSuggestions"].end(); ++it) {
            if (text(memberOrNull(*it, "playerId")) == viewerId) out["ruleSuggestions"][it.key()] = *it;
        }
        for (auto it = state_["rewards"].begin(); it != state_["rewards"].end(); ++it) {
            if (text(memberOrNull(*it, "targetId")) == viewerId) out["rewards"][it.key()] = *it;
        }
        for (auto it = state_["characters"].begin(); it != state_["characters"].end(); ++it) {
            out["characters"][it.key()] = it.key() == viewerId ? *it : publicCharacterOf(*it);
        }
    }
    return out;
}

OrderedJson SessionHost::projectEvent(const OrderedJson& ev, const std::string& viewerId) const {
    const ViewLevel level = viewLevelOf(capabilitiesOf(viewerId));
    const OrderedJson& b = ev["body"];
    const std::string t = text(memberOrNull(b, "t"));
    auto keep = [&](const OrderedJson& body) {
        OrderedJson out = object();
        out["revision"] = ev["revision"];
        out["at"] = ev["at"];
        out["actorId"] = ev["actorId"];
        out["body"] = body;
        out["audit"] = !ev["audit"].is_null() && auditVisible(ev["audit"], viewerId, level) ? ev["audit"] : OrderedJson(nullptr);
        return out;
    };
    const OrderedJson none = nullptr;
    const std::string encId = text(memberOrNull(b, "encounterId"));
    auto liveCombatant = [&]() -> const OrderedJson* {
        if (!state_["encounters"].contains(encId)) return nullptr;
        return combatantIn(state_["encounters"][encId], text(memberOrNull(b, "combatantId")));
    };

    if (t == protocol::event::kParticipantUpsert || t == protocol::event::kCampaignLinked || t == protocol::event::kCampaignUnlinked ||
        t == protocol::event::kSessionEnded)
        return keep(b);

    if (t == protocol::event::kEncounterEnded || t == protocol::event::kTurnOrderSet || t == protocol::event::kTurnAdvanced ||
        t == protocol::event::kCombatantRemoved || t == protocol::event::kCombatantVisibilitySet) {
        return level == ViewLevel::Host ? none : keep(b);
    }
    if (t == protocol::event::kEncounterActivated) {
        if (level == ViewLevel::Host) return none;
        if (level == ViewLevel::Dm) return keep(b);
        return keep(OrderedJson{{"t", protocol::event::kEncounterActivated}, {"encounter", encounterForPlayer(b["encounter"])}});
    }
    if (t == protocol::event::kCombatantAdded) {
        if (level == ViewLevel::Host) return none;
        if (level == ViewLevel::Dm) return keep(b);
        return keep(OrderedJson{{"t", protocol::event::kCombatantAdded}, {"encounterId", b["encounterId"]}, {"combatant", combatantForPlayer(b["combatant"])}});
    }
    if (t == protocol::event::kCombatantHpStateSet || t == protocol::event::kCombatantExactHpSet || t == protocol::event::kCombatantConditionsSet) {
        if (level == ViewLevel::Host) return none;
        if (level == ViewLevel::Dm) return keep(b);
        const OrderedJson* c = liveCombatant();
        const char* flag = t == protocol::event::kCombatantHpStateSet ? "hpState" : (t == protocol::event::kCombatantExactHpSet ? "exactHp" : "conditions");
        return c && memberOrNull(memberOrNull(*c, "visibility"), flag).is_boolean() && memberOrNull(memberOrNull(*c, "visibility"), flag).get<bool>() ? keep(b)
                                                                                                                                                      : none;
    }
    if (t == protocol::event::kCombatantResourcesSet) return level == ViewLevel::Dm ? keep(b) : none;
    if (t == protocol::event::kCharacterReported) {
        if (level == ViewLevel::Host) return none;
        const std::string owner = text(memberOrNull(memberOrNull(b, "character"), "participantId"));
        if (level == ViewLevel::Dm || owner == viewerId) return keep(b);
        if (!state_["characters"].contains(owner)) return none;
        return keep(OrderedJson{{"t", protocol::event::kCharacterReported}, {"character", publicCharacterOf(state_["characters"][owner])}});
    }
    if (t == protocol::event::kPersonaSet) {
        if (level == ViewLevel::Host) return none;
        const std::string owner = text(memberOrNull(b, "participantId"));
        if (level == ViewLevel::Dm || owner == viewerId) return keep(b);
        if (!state_["characters"].contains(owner)) return none;
        return keep(OrderedJson{{"t", protocol::event::kCharacterReported}, {"character", publicCharacterOf(state_["characters"][owner])}});
    }
    if (t == protocol::event::kEffectApplied) {
        if (level == ViewLevel::Host) return none;
        if (level == ViewLevel::Dm) return keep(b);
        const OrderedJson& def = b["definition"];
        OrderedJson apps = OrderedJson::array();
        for (const auto& a : b["applications"]) {
            if (text(memberOrNull(def, "visibility")) == "public" || text(memberOrNull(a, "targetId")) == viewerId) apps.push_back(a);
        }
        if (apps.empty()) return none;
        OrderedJson shown = def;
        if (text(memberOrNull(def, "visibility")) == "secret") {
            shown["name"] = nullptr;
            shown["description"] = nullptr;
            shown["source"] = nullptr;
        }
        return keep(OrderedJson{{"t", protocol::event::kEffectApplied}, {"definition", shown}, {"applications", apps}});
    }
    if (t == protocol::event::kEffectTargetAdded) {
        if (level == ViewLevel::Host) return none;
        if (level == ViewLevel::Dm) return keep(b);
        const std::string id = text(memberOrNull(b, "effectId"));
        if (!state_["effects"].contains(id)) return none;
        const bool visible = text(memberOrNull(memberOrNull(state_["effects"][id], "definition"), "visibility")) == "public" ||
                             text(memberOrNull(b["application"], "targetId")) == viewerId;
        return visible ? keep(b) : none;
    }
    if (t == protocol::event::kApplicationsDue || t == protocol::event::kApplicationsEnded) {
        if (level == ViewLevel::Host) return none;
        if (level == ViewLevel::Dm) return keep(b);
        std::set<std::string> visible;
        for (const auto& eff : state_["effects"]) {
            for (auto it = eff["applications"].begin(); it != eff["applications"].end(); ++it) {
                if (appVisibleToPlayer(eff, *it, viewerId)) visible.insert(it.key());
            }
        }
        OrderedJson ids = OrderedJson::array();
        for (const auto& id : b["applicationIds"])
            if (visible.count(text(id))) ids.push_back(id);
        if (t == protocol::event::kApplicationsDue) {
            OrderedJson ticked = OrderedJson::array();
            if (b.contains("ticked")) {
                for (const auto& tick : b["ticked"])
                    if (visible.count(text(memberOrNull(tick, "applicationId")))) ticked.push_back(tick);
            }
            if (ids.empty() && ticked.empty()) return none;
            return keep(OrderedJson{{"t", protocol::event::kApplicationsDue}, {"applicationIds", ids}, {"ticked", ticked}});
        }
        if (ids.empty()) return none;
        return keep(OrderedJson{{"t", protocol::event::kApplicationsEnded}, {"applicationIds", ids}});
    }
    if (t == protocol::event::kRequestCreated) {
        if (level == ViewLevel::Host) return none;
        return level == ViewLevel::Dm || text(memberOrNull(b["request"], "targetId")) == viewerId ? keep(b) : none;
    }
    if (t == protocol::event::kRequestResolved || t == protocol::event::kRequestStaleFlag) {
        if (level == ViewLevel::Host) return none;
        if (level == ViewLevel::Dm) return keep(b);
        const std::string id = text(memberOrNull(b, "requestId"));
        return state_["requests"].contains(id) && text(memberOrNull(state_["requests"][id], "targetId")) == viewerId ? keep(b) : none;
    }
    if (t == protocol::event::kRuleSuggestionCreated) {
        if (level == ViewLevel::Host) return none;
        return level == ViewLevel::Dm || text(memberOrNull(b["suggestion"], "playerId")) == viewerId ? keep(b) : none;
    }
    if (t == protocol::event::kRuleSuggestionResolved) {
        if (level == ViewLevel::Host) return none;
        if (level == ViewLevel::Dm) return keep(b);
        const std::string id = text(memberOrNull(b, "suggestionId"));
        return state_["ruleSuggestions"].contains(id) && text(memberOrNull(state_["ruleSuggestions"][id], "playerId")) == viewerId ? keep(b) : none;
    }
    if (t == protocol::event::kRewardGranted) {
        if (level == ViewLevel::Host) return none;
        return level == ViewLevel::Dm || text(memberOrNull(b["reward"], "targetId")) == viewerId ? keep(b) : none;
    }
    if (t == protocol::event::kRewardResolved || t == protocol::event::kRewardSuperseded) {
        if (level == ViewLevel::Host) return none;
        if (level == ViewLevel::Dm) return keep(b);
        const std::string id = text(memberOrNull(b, "rewardId"));
        return state_["rewards"].contains(id) && text(memberOrNull(state_["rewards"][id], "targetId")) == viewerId ? keep(b) : none;
    }
    if (t == protocol::event::kSessionLogAdded) return level == ViewLevel::Host ? none : keep(b);
    if (t == protocol::event::kEffectVisibilityConverted) return level == ViewLevel::Dm ? keep(b) : none;
    return none;
}

// ── events ───────────────────────────────────────────────────────────────────────────────────────────────────────────────

void SessionHost::commit(const OrderedJson& body, const std::optional<std::string>& actorId, const OrderedJson* audit, const std::string& exceptConn) {
    const int revision = state_["revision"].get<int>() + 1;
    const int64_t at = now();
    OrderedJson auditEntry = nullptr;
    if (audit) {
        auditEntry = object();
        auditEntry["revision"] = revision;
        auditEntry["at"] = at;
        auditEntry["actorId"] = actorId ? OrderedJson(*actorId) : OrderedJson(nullptr);
        auditEntry["kind"] = (*audit)["kind"];
        auditEntry["text"] = (*audit)["text"];
        auditEntry["scope"] = (*audit)["scope"];
        if (has(*audit, "participantIds")) auditEntry["participantIds"] = (*audit)["participantIds"];
        if (has(*audit, "refId")) auditEntry["refId"] = (*audit)["refId"];
    }
    OrderedJson ev = object();
    ev["revision"] = revision;
    ev["at"] = at;
    ev["actorId"] = actorId ? OrderedJson(*actorId) : OrderedJson(nullptr);
    ev["body"] = body;
    ev["audit"] = auditEntry;
    applyRoomEvent(state_, ev);
    const std::vector<std::string> order = entryOrder_;
    for (const auto& pid : order) {
        const Entry& entry = entries_[pid];
        if (!entry.conn || *entry.conn == exceptConn) continue;
        send(*entry.conn, OrderedJson{{"type", "event"}, {"revision", revision}, {"event", projectEvent(ev, pid)}});
    }
    replicaDirty_ = true;
}

void SessionHost::sendSnapshot(const std::string& participantId) {
    auto it = entries_.find(participantId);
    if (it == entries_.end() || !it->second.conn) return;
    send(*it->second.conn, OrderedJson{{"type", "snapshot"}, {"revision", state_["revision"]}, {"view", projectState(participantId)}});
}

// ── connections ──────────────────────────────────────────────────────────────────────────────────────────────────────────

std::vector<Outbound> SessionHost::receive(const std::string& conn, const std::string& frame) {
    out_.clear();
    if (dead_.count(conn)) return {};
    OrderedJson msg;
    try {
        msg = parseJson(frame);
    } catch (const std::exception&) {
        msg = nullptr;
    }
    if (!isObj(msg) || !has(msg, "type") || !msg["type"].is_string()) {
        send(conn, OrderedJson{{"type", "error"}, {"message", "malformed message"}});
        return std::move(out_);
    }
    std::string type = msg["type"].get<std::string>();
    // a sealed connection speaks only sealed packets: a plain one, or one that does not open (changed, repeated, skipped, reordered), drops it and nothing is said in the clear
    if (const auto sealedConn = sealedConns_.find(conn); sealedConn != sealedConns_.end()) {
        std::optional<std::string> inner;
        if (type == "sealed") inner = sealedConn->second.open(msg);
        if (!inner) {
            closeConnection(conn);
            return std::move(out_);
        }
        try {
            msg = parseJson(*inner);
        } catch (const std::exception&) {
            msg = nullptr;
        }
        if (!isObj(msg) || !has(msg, "type") || !msg["type"].is_string()) {
            send(conn, OrderedJson{{"type", "error"}, {"message", "malformed message"}});
            return std::move(out_);
        }
        type = msg["type"].get<std::string>();
    } else if (type == "secure_hello" && options_.sealed != Sealing::Off) {
        onSecureHello(conn, msg);
        return std::move(out_);
    }
    if (type == "peek") {
        onPeek(conn, msg);
    } else if (type == "hello") {
        onHello(conn, msg);
    } else if (type == "dm_answer") {
        onDmAnswer(conn, msg);
    } else {
        auto bound = bound_.find(conn);
        const std::string pid = bound == bound_.end() ? std::string() : bound->second;
        auto entry = pid.empty() ? entries_.end() : entries_.find(pid);
        if (pid.empty() || entry == entries_.end() || !entry->second.conn || *entry->second.conn != conn) {
            send(conn, OrderedJson{{"type", "error"}, {"message", "hello required"}});
        } else if (type == "resync") {
            sendSnapshot(pid);
        } else if (type == "op") {
            onOp(pid, conn, memberOrNull(msg, "op"));
        } else {
            send(conn, OrderedJson{{"type", "error"}, {"message", "unknown message type"}});
        }
    }
    return std::move(out_);
}

std::vector<Outbound> SessionHost::closed(const std::string& conn) {
    out_.clear();
    dead_.insert(conn);
    onClose(conn);
    dead_.erase(conn);   // the connection is gone and its id is never used again: kept, the set would grow with every connection ever made
    return std::move(out_);
}

void SessionHost::onClose(const std::string& conn) {
    sealedConns_.erase(conn);
    dmChallenges_.erase(conn);
    auto bound = bound_.find(conn);
    if (bound == bound_.end()) return;
    const std::string pid = bound->second;
    bound_.erase(bound);
    auto entry = entries_.find(pid);
    if (entry == entries_.end() || !entry->second.conn || *entry->second.conn != conn) return;   // replaced by a newer connection
    entry->second.conn.reset();
    entry->second.readyAt = 0;
    if (!state_["participants"].contains(pid)) return;
    const OrderedJson p = state_["participants"][pid];
    if (flagMember(p, "connected", false)) {
        OrderedJson next = p;
        next["connected"] = false;
        const OrderedJson audit = OrderedJson{{"kind", "participant"}, {"text", text(memberOrNull(p, "nickname")) + " disconnected"}, {"scope", "all"}};
        commit(OrderedJson{{"t", protocol::event::kParticipantUpsert}, {"participant", next}}, pid, &audit);
    }
    repickCohost();
}

// ── the co-host (decision 2, CONTRACTS.md "The co-host") ──

constexpr int64_t kCohostReadyMs = 30000;   // a ready lasts this long without being said again

bool SessionHost::canCohost(const std::string& pid) {
    if (options_.hostIsNetwork || !state_["participants"].contains(pid)) return false;
    const auto caps = capabilitiesOf(pid);
    if (contains(caps, protocol::role::kHost)) return false;   // the host cannot take over from itself
    if (!contains(caps, protocol::role::kDm) && !contains(caps, protocol::role::kPlayer)) return false;   // one still waiting to be let in
    const auto it = entries_.find(pid);
    if (it == entries_.end() || !it->second.conn || !sealedConns_.count(*it->second.conn) || !it->second.readsCohost) return false;
    return it->second.readyAt > 0 && now() - it->second.readyAt < kCohostReadyMs;
}

std::optional<std::string> SessionHost::cohostId() const {
    for (const auto& [id, p] : state_["participants"].items())
        if (contains(stringsOf(p["capabilities"]), protocol::role::kCohost)) return id;
    return std::nullopt;
}

std::vector<Outbound> SessionHost::checkCohost() {
    out_.clear();
    repickCohost();
    if (replicaDirty_) sendReplica();
    return std::move(out_);
}

RoomReplica SessionHost::replica() const {
    RoomReplica r;
    const auto co = cohostId();
    r.state = projectState(co.value_or(std::string()));   // the co-host is sent only what it already sees
    for (const auto& [id, token] : tokens_) r.tokenProofs[id] = sha256Hex(token);
    for (const auto& [id, entry] : entries_)   // not the DM's: a co-host has no need of it (security review, 2026-11-26)
        if (!entry.deviceId.empty() && !contains(capabilitiesOf(id), protocol::role::kDm)) r.deviceIds[id] = entry.deviceId;
    r.entryOrder = entryOrder_;
    r.nextSeq = nextSeq_;
    for (const auto& [id, list] : ledger_) {
        auto& kept = r.answered[id];
        const size_t from = list.size() > kReplicaAnsweredKept ? list.size() - kReplicaAnsweredKept : 0;
        for (size_t i = from; i < list.size(); ++i) {
            OrderedJson a{{"opId", list[i]["opId"]}, {"status", list[i]["status"]}};   // the id and the outcome, never what came back with it
            if (list[i].contains("reason") && co && id == *co) a["reason"] = list[i]["reason"];   // why, only for its own
            kept.push_back(a);
        }
    }
    r.revision = state_["revision"].get<int64_t>();
    return r;
}

void SessionHost::sendReplica() {
    replicaDirty_ = false;
    const auto co = cohostId();
    if (!co) return;
    const auto it = entries_.find(*co);
    if (it == entries_.end() || !it->second.conn || !sealedConns_.count(*it->second.conn) || !it->second.readsCohost) return;
    send(*it->second.conn, OrderedJson{{"type", "replica"}, {"format", kReplicaFormat}, {"replica", replicaToJson(replica())}});
}

// the host's choice while it can take over; else the DM when the host is not the DM; else whoever has it now; else the earliest who can
void SessionHost::repickCohost() {
    const std::optional<std::string> current = cohostId();
    std::string pick;
    if (!cohostByHand_.empty()) {
        if (canCohost(cohostByHand_)) pick = cohostByHand_;
        else cohostByHand_.clear();
    }
    bool hostIsDm = false;
    for (const auto& p : state_["participants"]) {
        const auto caps = stringsOf(p["capabilities"]);
        if (contains(caps, protocol::role::kHost) && contains(caps, protocol::role::kDm)) hostIsDm = true;
    }
    if (pick.empty() && !hostIsDm)
        for (const auto& pid : entryOrder_)
            if (contains(capabilitiesOf(pid), protocol::role::kDm) && canCohost(pid)) {
                pick = pid;
                break;
            }
    if (pick.empty() && current && canCohost(*current)) pick = *current;
    if (pick.empty())
        for (const auto& pid : entryOrder_)
            if (canCohost(pid)) {
                pick = pid;
                break;
            }
    if (pick == current.value_or(std::string())) return;
    const auto setCohost = [&](const std::string& pid, bool on, const OrderedJson* audit) {
        OrderedJson next = state_["participants"][pid];
        std::vector<std::string> caps;
        for (const auto& c : stringsOf(next["capabilities"]))
            if (c != protocol::role::kCohost) caps.push_back(c);
        if (on) caps.push_back(protocol::role::kCohost);
        next["capabilities"] = toJson(caps);
        commit(OrderedJson{{"t", protocol::event::kParticipantUpsert}, {"participant", next}}, std::nullopt, audit);
    };
    const OrderedJson audit = OrderedJson{
        {"kind", "roles"}, {"text", pick.empty() ? std::string("No one can take over the room") : nicknameOf(pick) + " is the co-host"}, {"scope", "all"}};
    if (current) setCohost(*current, false, pick.empty() ? &audit : nullptr);
    if (!pick.empty()) setCohost(pick, true, &audit);
    sendReplica();   // a new co-host has one at once
    announceCohost();
}

OrderedJson SessionHost::cohostAnnouncement() const {
    const auto co = cohostId();
    const auto it = co ? entries_.find(*co) : entries_.end();
    if (it == entries_.end() || it->second.standbyAddress.empty())
        return OrderedJson{{"type", "cohost"}, {"format", 1}, {"participantId", nullptr}};   // no one to go to: forget the last
    const sealed::RoomKey key = sealed::roomKeyFromSeed(roomSeed_);
    OrderedJson a = signedCohostAnnouncement(key, text(state_["sessionId"]), *co, it->second.standbyAddress, it->second.standbyPort, it->second.standbyKey);
    a["graceSeconds"] = options_.graceSeconds;   // not signed: the sealed connection carries it
    return a;
}

std::optional<OrderedJson> SessionHost::lastAnnouncement() const {
    const OrderedJson a = parseJson(announced_);
    if (a["participantId"].is_null()) return std::nullopt;
    return a;
}

void SessionHost::announceCohost() {
    const std::string now = cohostAnnouncement().dump();
    if (now == announced_) return;
    announced_ = now;
    const OrderedJson message = parseJson(now);
    for (const auto& pid : entryOrder_) {
        const Entry& entry = entries_[pid];
        if (entry.conn && sealedConns_.count(*entry.conn) && entry.readsCohost) send(*entry.conn, message);
    }
}

std::optional<std::string> SessionHost::deviceKeyOf(const std::string& participantId) const {
    const auto it = entries_.find(participantId);
    if (it == entries_.end() || it->second.devicePublicKey.empty()) return std::nullopt;
    return it->second.devicePublicKey;
}

std::optional<std::string> SessionHost::deviceIdOf(const std::string& participantId) const {
    const auto it = entries_.find(participantId);
    if (it == entries_.end() || it->second.deviceId.empty()) return std::nullopt;
    return it->second.deviceId;
}

OrderedJson SessionHost::packetsAnnounced() const {
    OrderedJson table = announcedPackets();
    if (options_.sealed == Sealing::Off) {
        for (const char* type : {"secure_hello", "secure_welcome", "sealed"}) table.erase(type);
    }
    return table;
}

int SessionHost::unprotectedCount() const {
    int n = 0;
    for (const auto& [id, entry] : entries_) {
        if (entry.conn && !sealedConns_.count(*entry.conn)) ++n;
    }
    return n;
}

std::string SessionHost::roomPublicKey() const {
    const sealed::RoomKey key = sealed::roomKeyFromSeed(roomSeed_);
    return sealed::base64Encode(key.publicKey.data(), key.publicKey.size());
}

// A peer opens a sealed connection (LIVE-SEC-003): its public key in, the room's public key, the room's own key and a signature over both out, all in the clear;
// from the next packet on both ends speak only sealed packets. Nothing is typed by anyone.
void SessionHost::onSecureHello(const std::string& conn, const OrderedJson& msg) {
    const auto clientPublic = memberOrNull(msg, "publicKey").is_string() ? sealed::key32FromBase64(msg["publicKey"].get<std::string>()) : std::nullopt;
    if (!clientPublic || bound_.count(conn)) {
        send(conn, OrderedJson{{"type", "error"}, {"message", "malformed secure_hello"}});
        closeConnection(conn);
        return;
    }
    const sealed::KeyPair pair = sealed::freshKeyPair();
    const auto keys = sealed::deriveKeys(pair.secret, *clientPublic, *clientPublic, pair.publicKey);
    if (!keys) {
        send(conn, OrderedJson{{"type", "error"}, {"message", "malformed secure_hello"}});
        closeConnection(conn);
        return;
    }
    const sealed::RoomKey room = sealed::roomKeyFromSeed(roomSeed_);
    const sealed::Signature signature = sealed::signHandshake(room, *clientPublic, pair.publicKey);
    send(conn, OrderedJson{{"type", "secure_welcome"},
                           {"publicKey", sealed::base64Encode(pair.publicKey.data(), pair.publicKey.size())},
                           {"hostKey", sealed::base64Encode(room.publicKey.data(), room.publicKey.size())},
                           {"signature", sealed::base64Encode(signature.data(), signature.size())}});
    sealedConns_.emplace(conn, sealed::Channel(sealed::Channel::Side::Host, *keys));
}

void SessionHost::onPeek(const std::string& conn, const OrderedJson& request) {
    // a peek that says it reads the new peek answer (peek_result, format 2) is told which packets the room reads and only what is needed to choose a room: who the
    // host is and what the campaign holds are for those who join (LIVE-SEC-002). One that says nothing, or reads only the old answer, gets what the phone app's own
    // host has always sent.
    const auto reads = readPacketFormats(request);
    if (reads && reads->reads("peek_result", 2)) {
        OrderedJson reply = object();
        reply["type"] = "peek_result";
        reply["sessionId"] = state_["sessionId"];
        reply["roomName"] = state_["roomName"];
        reply["participantCount"] = connectedCount();
        reply["maxParticipants"] = state_["maxParticipants"];
        reply["dmApprovalRequired"] = options_.dmPolicy != DmPolicy::AutoFirst;
        reply["ended"] = state_["ended"];
        reply["packets"] = packetsAnnounced();
        reply["sealed"] = nameOf(options_.sealed);
        send(conn, reply);
        return;
    }
    OrderedJson host = nullptr;
    for (const auto& p : state_["participants"]) {
        if (contains(stringsOf(p["capabilities"]), protocol::role::kHost)) {
            host = p;
            break;
        }
    }
    OrderedJson msg = object();
    msg["type"] = "peek_result";
    msg["sessionId"] = state_["sessionId"];
    msg["hostNickname"] = host.is_null() ? OrderedJson(nullptr) : host["nickname"];
    msg["roomName"] = state_["roomName"];
    msg["campaign"] = state_["campaign"];
    msg["participantCount"] = connectedCount();
    msg["maxParticipants"] = state_["maxParticipants"];
    msg["dmApprovalRequired"] = options_.dmPolicy != DmPolicy::AutoFirst;
    msg["ended"] = state_["ended"];
    send(conn, msg);
}

// a connected participant other than `pid` holds that character, by its hello or its report
bool SessionHost::characterHeldByAnother(const std::string& pid, const std::string& characterId) const {
    const OrderedJson& participants = objectOrEmpty(state_, "participants");
    const OrderedJson& reported = objectOrEmpty(state_, "characters");
    for (auto it = participants.begin(); it != participants.end(); ++it) {
        if (it.key() == pid || !flagMember(*it, "connected", false)) continue;
        if (textMember(*it, "characterId") == characterId || textMember(memberOrNull(reported, it.key().c_str()), "characterId") == characterId) return true;
    }
    return false;
}

// The phone's idleParticipant: gone, no role but player, never asked for dm, not the host's co-host, no action answered, and named nowhere in
// the room (a character, a request, a line of the log written for it alone). Forgetting it loses nothing, so hellos alone cannot fill a room.
std::optional<std::string> SessionHost::idleParticipant() const {
    OrderedJson rest = state_;
    for (const char* kept : {"participants", "audit", "devices"}) rest.erase(kept);
    const std::string restText = rest.dump();
    const OrderedJson& audit = arrayOrEmpty(state_, "audit");
    const OrderedJson& participants = objectOrEmpty(state_, "participants");
    for (auto it = participants.begin(); it != participants.end(); ++it) {
        const std::string& pid = it.key();
        const std::vector<std::string> caps = stringsOf(memberOrNull(*it, "capabilities"));
        const bool noRole = !flagMember(*it, "requestedDm", false) &&
                            std::all_of(caps.begin(), caps.end(), [](const std::string& c) { return c == protocol::role::kPlayer; }) && cohostByHand_ != pid;
        const auto answered = ledger_.find(pid);
        const bool named = restText.find(OrderedJson(pid).dump()) != std::string::npos || std::any_of(audit.begin(), audit.end(), [&](const OrderedJson& a) {
                               return contains(stringsOf(memberOrNull(a, "participantIds")), pid);
                           });
        if (!flagMember(*it, "connected", false) && noRole && (answered == ledger_.end() || answered->second.empty()) && !named) return pid;
    }
    return std::nullopt;
}

// there is no event for "forgotten": the room moves one revision on and each device is sent its view again, as after a restore
bool SessionHost::forgetIdle() {
    const std::optional<std::string> idle = idleParticipant();
    if (!idle) return false;
    const std::string pid = *idle;
    state_["participants"].erase(pid);
    state_["revision"] = state_["revision"].get<int>() + 1;
    tokens_.erase(pid);
    resumeKeys_.erase(pid);
    ledger_.erase(pid);
    nextSeq_.erase(pid);
    held_.erase(pid);
    tokenProofs_.erase(pid);
    restorers_.erase(pid);
    mayJump_.erase(pid);
    entries_.erase(pid);
    entryOrder_.erase(std::remove(entryOrder_.begin(), entryOrder_.end(), pid), entryOrder_.end());
    replicaDirty_ = true;
    for (const auto& [other, entry] : entries_)
        if (entry.conn) sendSnapshot(other);
    return true;
}

// someone in the room holds dm
bool SessionHost::holdsDm() {
    for (const auto& p : state_["participants"])
        if (contains(stringsOf(p["capabilities"]), protocol::role::kDm)) return true;
    return false;
}

// a hello that claims the linked campaign's DM device, while no one holds dm and the policy allows a DM at all (decision 2). A device id is
// claimed, not proven (it travels in every session prep), so it only asks for dm; the host allows it (a seat on proof of the key: backlog)
bool SessionHost::claimsCampaignDm(const OrderedJson& msg) {
    return !campaignDmDevice_.empty() && textMember(msg, "deviceId") == campaignDmDevice_ && options_.dmPolicy != DmPolicy::Never && !holdsDm();
}

// a hello from a participant the room knows: it shows who it is, takes its seat on this connection and asks again for what it may be; false when
// it cannot show it (told, and the connection closed)
bool SessionHost::resumeParticipant(const std::string& conn, const OrderedJson& msg, const std::string& pid, const std::string& nickname,
                                    const std::string& resumeKey, std::string& token) {
    // who it says it is: the token the room gave it, or the resume key it chose itself in its first hello. The second is for the join whose welcome was lost: the room had
    // registered the participant and given it a token that never arrived (a connection cut between the two), and without it the app would be refused for good. The key was
    // sent in the hello (sealed, on a sealed connection) and is as secret as the token; it opens the same identity and nothing else.
    const OrderedJson& tokenField = memberOrNull(msg, "token");
    const bool tokenOk = tokenField.is_string() && !tokenField.get<std::string>().empty() && sealed::sameSecret(tokenField.get<std::string>(), tokens_[pid]);
    const auto kept = resumeKeys_.find(pid);
    const bool resumeOk = !resumeKey.empty() && kept != resumeKeys_.end() && sealed::sameSecret(kept->second, resumeKey);
    // a room taken over knows each token by its proof: the right one is kept from now on, as if this room had given it
    bool proofOk = false;
    if (const auto proof = tokenProofs_.find(pid);
        !tokenOk && proof != tokenProofs_.end() && tokenField.is_string() && sealed::sameSecret(sha256Hex(tokenField.get<std::string>()), proof->second)) {
        tokens_[pid] = tokenField.get<std::string>();
        tokenProofs_.erase(proof);
        proofOk = true;
    }
    if (!tokenOk && !resumeOk && !proofOk) {
        send(conn, OrderedJson{{"type", "error"}, {"message", "authentication failed"}});
        closeConnection(conn);
        return false;
    }
    // once the app has used its token the key has done its work (it is for the app that never received the token): the room forgets it, so it cannot be used afterwards
    if (tokenOk) resumeKeys_.erase(pid);
    token = tokens_[pid];
    auto& entry = entries_[pid];
    if (entry.conn && *entry.conn != conn) {
        const std::string old = *entry.conn;
        bound_.erase(old);
        closeConnection(old);
    }
    if (!entries_.count(pid) || std::find(entryOrder_.begin(), entryOrder_.end(), pid) == entryOrder_.end()) entryOrder_.push_back(pid);
    entries_[pid].conn = conn;
    bound_[conn] = pid;

    const OrderedJson knownParticipant = state_["participants"][pid];
    const std::vector<std::string> requested = sanitizeRequested(memberOrNull(msg, "requestedCapabilities"));
    std::vector<std::string> caps = stringsOf(knownParticipant["capabilities"]);
    if (contains(requested, protocol::role::kPlayer) && !contains(caps, protocol::role::kPlayer)) caps.push_back(protocol::role::kPlayer);
    bool requestedDm = false;
    if (claimsCampaignDm(msg) && !contains(caps, protocol::role::kDm)) requestedDm = true;   // asks, for the host to allow: a claim seats no one
    else if (contains(requested, protocol::role::kDm) && !contains(caps, protocol::role::kDm)) {
        if (options_.dmPolicy == DmPolicy::AutoFirst && !holdsDm()) caps.push_back(protocol::role::kDm);
        else if (options_.dmPolicy != DmPolicy::Never) requestedDm = true;
    }
    OrderedJson upserted = knownParticipant;
    upserted["nickname"] = nickname;
    upserted["connected"] = true;
    upserted["capabilities"] = toJson(caps);
    if (memberOrNull(msg, "characterId").is_string()) upserted["characterId"] = msg["characterId"];
    upserted.erase("requestedDm");
    if (requestedDm) upserted["requestedDm"] = true;
    const OrderedJson audit = OrderedJson{{"kind", "participant"}, {"text", nickname + " reconnected"}, {"scope", "all"}};
    commit(OrderedJson{{"t", protocol::event::kParticipantUpsert}, {"participant", upserted}}, pid, &audit, conn);
    return true;
}

// a hello from someone new: a seat, a token and what it asked to be; false when the room is full (told, and the connection closed)
bool SessionHost::admitParticipant(const std::string& conn, const OrderedJson& msg, const std::string& pid, const std::string& nickname,
                                   const std::string& resumeKey, std::string& token) {
    if (!state_["maxParticipants"].is_null() && connectedCount() >= state_["maxParticipants"].get<int>()) {
        send(conn, OrderedJson{{"type", "error"}, {"message", "This room is full."}});
        closeConnection(conn);
        return false;
    }
    if (static_cast<int>(objectOrEmpty(state_, "participants").size()) >= kMaxKnownParticipants && !forgetIdle()) {
        send(conn, OrderedJson{{"type", "error"}, {"message", "This room has let in as many devices as it can hold. Ask the host to open a new room."}});
        closeConnection(conn);
        return false;
    }
    token = newToken();
    tokens_[pid] = token;
    if (!resumeKey.empty()) resumeKeys_[pid] = resumeKey;
    const std::vector<std::string> requested = sanitizeRequested(memberOrNull(msg, "requestedCapabilities"));
    std::vector<std::string> caps;
    bool requestedDm = false;
    if (contains(requested, protocol::role::kPlayer)) caps.push_back(protocol::role::kPlayer);
    if (claimsCampaignDm(msg)) requestedDm = true;   // asks, for the host to allow: a claim seats no one
    else if (contains(requested, protocol::role::kDm)) {
        if (options_.dmPolicy == DmPolicy::AutoFirst && !holdsDm()) caps.push_back(protocol::role::kDm);
        else if (options_.dmPolicy != DmPolicy::Never) requestedDm = true;
    }
    OrderedJson participant = object();
    participant["id"] = pid;
    participant["nickname"] = nickname;
    participant["capabilities"] = toJson(caps);
    participant["connected"] = true;
    participant["characterId"] = memberOrNull(msg, "characterId").is_string() ? msg["characterId"] : OrderedJson(nullptr);
    if (requestedDm) participant["requestedDm"] = true;
    entries_[pid] = Entry{conn};
    if (std::find(entryOrder_.begin(), entryOrder_.end(), pid) == entryOrder_.end()) entryOrder_.push_back(pid);
    bound_[conn] = pid;
    const OrderedJson audit = OrderedJson{{"kind", "participant"}, {"text", nickname + " joined"}, {"scope", "all"}};
    commit(OrderedJson{{"t", protocol::event::kParticipantUpsert}, {"participant", participant}}, pid, &audit, conn);
    return true;
}

void SessionHost::onHello(const std::string& conn, const OrderedJson& msg) {
    if (!str(memberOrNull(msg, "participantId")) || !str(memberOrNull(msg, "nickname"))) {
        send(conn, OrderedJson{{"type", "error"}, {"message", "malformed hello"}});
        return;
    }
    // which packet formats this peer reads (LIVE-SEC-001): a hello that says nothing reads format 1 of every packet, as the phone app does; a table that is not packet
    // types with whole-number formats is not a hello. The peer is turned away, naming the packet and not an app version, only when the room needs a packet in a
    // format it cannot read.
    // an app may send a `resumeKey` (a secret it chose, 16 to 128 characters): see below. Anything else in its place is not a hello.
    if (has(msg, "resumeKey") &&
        (!msg["resumeKey"].is_string() || msg["resumeKey"].get<std::string>().size() < 16 || msg["resumeKey"].get<std::string>().size() > 128)) {
        send(conn, OrderedJson{{"type", "error"}, {"message", "malformed hello"}});
        return;
    }
    const std::string resumeKey = has(msg, "resumeKey") ? msg["resumeKey"].get<std::string>() : std::string();
    // the device it is and its long-lived public key (decision 3, CONTRACTS.md): optional; anything else in their place is not a hello
    const bool deviceIdOk = !has(msg, "deviceId") ||
                            (msg["deviceId"].is_string() && !msg["deviceId"].get<std::string>().empty() && msg["deviceId"].get<std::string>().size() <= 200);
    const bool deviceKeyOk =
        !has(msg, "devicePublicKey") || (msg["devicePublicKey"].is_string() && sealed::key32FromBase64(msg["devicePublicKey"].get<std::string>()).has_value());
    if (!deviceIdOk || !deviceKeyOk) {
        send(conn, OrderedJson{{"type", "error"}, {"message", "malformed hello"}});
        return;
    }
    const bool saidPackets = has(msg, "packets");
    const auto peerReads = readPacketFormats(msg);
    if (!peerReads) {
        send(conn, OrderedJson{{"type", "error"}, {"message", "malformed hello"}});
        return;
    }
    // a room that requires the sealed transport turns away a connection that is not sealed, naming the packet it would need to read and not an app version
    if (options_.sealed == Sealing::Required && !sealedConns_.count(conn)) {
        const int has_ = peerReads->highestOf("sealed");
        send(conn,
             OrderedJson{
                 {"type", "error"},
                 {"code", "unsupported-packet"},
                 {"packet", "sealed"},
                 {"needs", 1},
                 {"has", has_},
                 {"message", has_ >= 1
                                 ? std::string("This room only accepts protected connections, and this one is not protected. Update the app to join this room.")
                                 : std::string("This app cannot read the room's \"sealed\" packets: the room needs format 1 and this app reads up to 0. Update "
                                               "the app to join this room.")}});
        closeConnection(conn);
        return;
    }
    for (const auto& [type, needs] : options_.minPacketFormats) {
        const int has_ = peerReads->highestOf(type);
        if (has_ >= needs) continue;
        send(conn, OrderedJson{{"type", "error"},
                               {"code", "unsupported-packet"},
                               {"packet", type},
                               {"needs", needs},
                               {"has", has_},
                               {"message", "This app cannot read the room's \"" + type + "\" packets: the room needs format " + std::to_string(needs) +
                                               " and this app reads up to " + std::to_string(has_) + ". Update the app to join this room."}});
        closeConnection(conn);
        return;
    }
    const std::string pid = msg["participantId"].get<std::string>();
    const std::string nickname = msg["nickname"].get<std::string>();
    // nobody has a 100-character name; an id, a nickname and a character's id are held and sent to everyone
    if (pid.size() > kMaxIdentityChars || nickname.size() > kMaxIdentityChars || textMember(msg, "characterId").size() > kMaxIdentityChars) {
        send(conn, OrderedJson{{"type", "error"}, {"message", "malformed hello"}});
        return;
    }
    // one connection is one participant: a second hello under another name would leave the first counted as here for good, and one socket could fill the room
    if (const auto already = bound_.find(conn); already != bound_.end() && already->second != pid) {
        send(conn, OrderedJson{{"type", "error"}, {"message", "This connection has already joined as someone else."}});
        closeConnection(conn);
        return;
    }
    // the DM's tracker and its sealed sends follow a character by its id: two players here may not hold the same one
    if (const std::string characterId = textMember(msg, "characterId"); !characterId.empty() && characterHeldByAnother(pid, characterId)) {
        send(conn, OrderedJson{{"type", "error"}, {"message", "That character is already in this room on another device."}});
        closeConnection(conn);
        return;
    }
    const bool known = state_["participants"].contains(pid);
    std::string token;

    if (known) {
        if (!resumeParticipant(conn, msg, pid, nickname, resumeKey, token)) return;
    } else {
        if (!admitParticipant(conn, msg, pid, nickname, resumeKey, token)) return;
    }

    // the device, kept with the room's own record of the participant; each DM is sent a fresh view, so it can seal a prep to a key just given
    Entry& device = entries_[pid];
    device.deviceId = textMember(msg, "deviceId");
    const std::string keyBefore = device.devicePublicKey;
    device.devicePublicKey = textMember(msg, "devicePublicKey");
    device.readsPrep = peerReads->highestOf("prep") >= 1;
    device.readsCohost = peerReads->highestOf("replica") >= 1 && peerReads->highestOf("cohost") >= 1;
    device.readyAt = 0;   // a new connection is not ready until it says so
    if (!device.devicePublicKey.empty() && device.devicePublicKey != keyBefore) {
        for (const auto& [other, entry] : entries_)
            if (other != pid && entry.conn && contains(capabilitiesOf(other), protocol::role::kDm)) sendSnapshot(other);
    }

    const OrderedJson& me = state_["participants"][pid];
    OrderedJson welcome = OrderedJson{{"type", "welcome"},
                                      {"participantId", pid},
                                      {"token", token},
                                      {"capabilities", me["capabilities"]},
                                      {"sessionId", state_["sessionId"]},
                                      {"revision", state_["revision"]},
                                      {"view", projectState(pid)}};
    held_.erase(pid);   // operations that arrived ahead of a missing one on an earlier connection: the app sends again whatever was never answered
    if (saidPackets) {   // a peer that said nothing is answered exactly as it always was
        welcome["packets"] = packetsAnnounced();
        welcome["nextSeq"] =
            nextSeq_.count(pid) ? nextSeq_[pid] : 1;   // the operation number the room takes next from it, so a new copy of the app goes on from there
    }
    send(conn, welcome);
    if (sealedConns_.count(conn) && device.readsCohost && cohostId())   // where to go if the host goes, as everyone else was told
        send(conn, parseJson(announced_));
    // the campaign's DM device on a sealed connection: a challenge only that device opens, naming this room (CONTRACTS.md "The campaign's DM device")
    const auto dmKey = campaignDmKey_.empty() ? std::nullopt : sealed::key32FromBase64(campaignDmKey_);
    if (dmKey && claimsCampaignDm(msg) && sealedConns_.count(conn) && peerReads->highestOf("dm_challenge") >= 1) {
        const sealed::Key32 drawn = sealed::freshSeed();
        const std::string nonce = sealed::base64Encode(drawn.data(), drawn.size());
        const sealed::RoomKey room = sealed::roomKeyFromSeed(roomSeed_);
        dmChallenges_[conn] = nonce;
        send(conn, OrderedJson{{"type", "dm_challenge"},
                               {"format", 1},
                               {"box", sealDmChallenge(nonce, sealed::base64Encode(room.publicKey.data(), room.publicKey.size()), *dmKey)}});
    }
    repickCohost();   // a dm that came back, or one that was co-host on a connection now replaced
}

// the answer to a DM challenge: once per challenge, on the connection that was asked, compared in constant time; right, it seats the device as the DM
void SessionHost::onDmAnswer(const std::string& conn, const OrderedJson& msg) {
    const auto asked = dmChallenges_.find(conn);
    if (asked == dmChallenges_.end()) return;   // nothing was asked here: said nothing back
    const std::string nonce = asked->second;
    dmChallenges_.erase(asked);   // one answer, right or wrong
    const auto bound = bound_.find(conn);
    if (bound == bound_.end() || !sealedConns_.count(conn) || !sealed::sameSecret(textMember(msg, "nonce"), nonce)) return;
    if (options_.dmPolicy == DmPolicy::Never) return;
    for (const auto& p : state_["participants"])
        if (contains(stringsOf(p["capabilities"]), protocol::role::kDm)) return;   // the seat was taken meanwhile
    const std::string pid = bound->second;
    OrderedJson next = state_["participants"][pid];
    std::vector<std::string> caps = stringsOf(next["capabilities"]);
    if (!contains(caps, protocol::role::kDm)) caps.push_back(protocol::role::kDm);
    next["capabilities"] = toJson(caps);
    next.erase("requestedDm");
    const OrderedJson audit = OrderedJson{{"kind", "roles"}, {"text", text(next["nickname"]) + " joined as the campaign's DM"}, {"scope", "all"}};
    commit(OrderedJson{{"t", protocol::event::kParticipantUpsert}, {"participant", next}}, pid, &audit);
    sendSnapshot(pid);
    repickCohost();
}

// ── ops ──────────────────────────────────────────────────────────────────────────────────────────────────────────────────

void SessionHost::onOp(const std::string& pid, const std::string& conn, const OrderedJson& op) {
    const auto reject = [&](const std::string& reason) {
        const std::string opId = isObj(op) && memberOrNull(op, "opId").is_string() ? op["opId"].get<std::string>() : std::string();
        send(conn, OrderedJson{
                       {"type", "result"},
                       {"result", OrderedJson{{"opId", opId}, {"status", protocol::answer::kRejected}, {"reason", reason}, {"revision", state_["revision"]}}}});
    };
    if (!isObj(op) || !str(memberOrNull(op, "opId")) || !isInt(memberOrNull(op, "seq")) || op["seq"].get<double>() < 1 || op["seq"].get<double>() > 2e9 ||
        !isObj(memberOrNull(op, "body")) || !memberOrNull(memberOrNull(op, "body"), "kind").is_string()) {
        reject("malformed-op");
        return;
    }
    auto& ledger = ledger_[pid];
    for (const auto& r : ledger) {
        if (r["opId"] == op["opId"]) {
            OrderedJson dup = r;
            dup["duplicate"] = true;
            send(conn, OrderedJson{{"type", "result"}, {"result", dup}});
            return;
        }
    }
    const int seq = op["seq"].get<int>();
    // a room taken over: the first op a participant sends here may be ahead of the replica's number, the ones between being answered by the old
    // room (the device has those answers and will not send them again); waiting for them would wait for good
    if (mayJump_.erase(pid)) {
        const int had = nextSeq_.count(pid) ? nextSeq_[pid] : 1;
        if (seq > had && seq - had <= kMaxOpsHeldAhead) nextSeq_[pid] = seq;
    }
    const int expected = nextSeq_.count(pid) ? nextSeq_[pid] : 1;
    if (seq < expected) {
        send(conn, OrderedJson{{"type", "result"},
                               {"result", OrderedJson{{"opId", op["opId"]},
                                                      {"status", protocol::answer::kRejected},
                                                      {"reason", protocol::reason::kSequenceConsumed},
                                                      {"revision", state_["revision"]}}}});
        return;
    }
    if (seq > expected) {
        // held until the ones before it arrive, but only a few: on a connection frames come in order, so a number far ahead is not a late neighbour, and holding
        // everything a participant sends would be memory without end
        if (seq - expected > kMaxOpsHeldAhead) {
            reject("sequence-gap");
            return;
        }
        held_[pid][seq] = op;
        return;
    }
    processInOrder(pid, conn, op);
    while (true) {
        auto held = held_.find(pid);
        if (held == held_.end()) break;
        const int want = nextSeq_.count(pid) ? nextSeq_[pid] : 1;
        auto next = held->second.find(want);
        if (next == held->second.end()) break;
        const OrderedJson nextOp = next->second;
        held->second.erase(next);
        processInOrder(pid, conn, nextOp);
    }
}

void SessionHost::processInOrder(const std::string& pid, const std::string& conn, const OrderedJson& op) {
    nextSeq_[pid] = op["seq"].get<int>() + 1;
    OrderedJson result;
    try {
        result = execute(pid, op);
    } catch (const std::exception& e) {
        result = OrderedJson{
            {"opId", op["opId"]}, {"status", protocol::answer::kRejected}, {"reason", std::string("internal: ") + e.what()}, {"revision", state_["revision"]}};
    }
    auto& ledger = ledger_[pid];
    ledger.push_back(result);
    if (ledger.size() > options_.ledgerLimit) ledger.erase(ledger.begin());
    replicaDirty_ = true;   // the co-host keeps the answers too, a refusal that changed nothing included
    auto entry = entries_.find(pid);
    const std::string target = entry != entries_.end() && entry->second.conn ? *entry->second.conn : conn;
    send(target, OrderedJson{{"type", "result"}, {"result", result}});
}

namespace {

OrderedJson encounterAudit(const std::string& message, const char* scope, const std::string& refId) {
    return OrderedJson{{"kind", "encounter"}, {"text", message}, {"scope", scope}, {"refId", refId}};
}

// a line the table reads names a monster the way the table sees it: its real name only once the DM has shown it (SESSION-002, LIVE-067)
std::string nameForTable(const OrderedJson& combatant) {
    const OrderedJson& shown = memberOrNull(memberOrNull(combatant, "visibility"), "name");
    return shown.is_boolean() && shown.get<bool>() ? text(memberOrNull(combatant, "name")) : std::string("Unknown Creature");
}

}   // namespace

SessionHost::Reply::Reply(const OrderedJson& op, const OrderedJson& state) : op_(op), room_(state) {}

OrderedJson SessionHost::Reply::operator()(const std::string& status, const std::string& reason) const {
    OrderedJson r = object();
    r["opId"] = op_["opId"];
    r["status"] = status;
    if (!reason.empty()) r["reason"] = reason;
    r["revision"] = room_["revision"];
    return r;
}

// the encounter an operation names, if it is the active one
OrderedJson* SessionHost::activeEncounter(const OrderedJson& body) {
    const std::string id = text(memberOrNull(body, "encounterId"));
    if (id.empty() || !state_["encounters"].contains(id)) return nullptr;
    OrderedJson& e = state_["encounters"][id];
    return flagMember(e, "active", false) ? &e : nullptr;
}

std::string SessionHost::nicknameOf(const std::string& id) { return state_["participants"].contains(id) ? text(state_["participants"][id]["nickname"]) : id; }

// the audit line of an effect: a secret one only the DM reads, a targeted one only its targets
OrderedJson SessionHost::effectAudit(const OrderedJson& def, const std::vector<std::string>& targets, const std::string& verb, const std::string& auditKind) {
    std::string names;
    for (const auto& t : targets) names += (names.empty() ? "" : ", ") + nicknameOf(t);
    const std::string id = text(def["id"]);
    const std::string vis = text(def["visibility"]);
    if (vis == "secret")
        return OrderedJson{
            {"kind", auditKind}, {"text", "Secret effect " + id + " " + verb + " (" + names + ")"}, {"scope", protocol::role::kDm}, {"refId", id}};
    const std::string label = def["name"].is_string() ? def["name"].get<std::string>() : id;
    if (vis == "target") {
        return OrderedJson{{"kind", auditKind},
                           {"text", label + " " + verb + " (" + names + ")"},
                           {"scope", "participants"},
                           {"participantIds", toJson(targets)},
                           {"refId", id}};
    }
    return OrderedJson{{"kind", auditKind}, {"text", label + " " + verb + " (" + names + ")"}, {"scope", "all"}, {"refId", id}};
}

bool SessionHost::isPlayer(const std::string& id) {
    return state_["participants"].contains(id) && contains(stringsOf(state_["participants"][id]["capabilities"]), protocol::role::kPlayer);
}

// every connected viewer gets the view again (what newly shows, or stops showing, is not in an event)
void SessionHost::resyncEveryone() {
    const std::vector<std::string> order = entryOrder_;
    for (const auto& other : order) {
        if (entries_[other].conn) sendSnapshot(other);
    }
}

// a reward that is a tier of a track takes the place of the tier the target accepted before
void SessionHost::supersedePriorTier(const std::string& pid, const OrderedJson& reward, const OrderedJson& audienceScope) {
    if (text(reward["kind"]) != "reward_tier" || !reward["tierTrack"].is_string() || reward["tierTrack"].get<std::string>().empty()) return;
    for (const auto& r : state_["rewards"]) {
        if (r["id"] == reward["id"] || r["targetId"] != reward["targetId"] || text(r["kind"]) != "reward_tier" || r["tierTrack"] != reward["tierTrack"])
            continue;
        const std::string st = text(r["status"]);
        if (st != "ACCEPTED" && st != "MODIFIED") continue;
        OrderedJson audit = audienceScope;
        audit["kind"] = "reward";
        audit["text"] = "\"" + text(reward["label"]) + "\" supersedes the previous " + text(reward["tierTrack"]) + " tier";
        commit(OrderedJson{{"t", protocol::event::kRewardSuperseded}, {"rewardId", r["id"]}, {"supersededBy", reward["id"]}}, pid, &audit);
        return;
    }
}

OrderedJson SessionHost::execute(const std::string& pid, const OrderedJson& op) {
    const OrderedJson& body = op["body"];
    const std::string kind = body["kind"].get<std::string>();
    const Reply done{op, state_};

    if (!state_["participants"].contains(pid)) return done(protocol::answer::kForbidden, protocol::reason::kUnknownParticipant);
    const std::vector<std::string> caps = capabilitiesOf(pid);
    const std::string required = requiredCapability(kind);
    if (!required.empty() && !contains(caps, required))
        return done(protocol::answer::kForbidden, protocol::reason::kRequiresCapability + kind.substr(0, kind.find('.')));
    if (state_["ended"].get<bool>()) return done(protocol::answer::kRejected, protocol::reason::kSessionEnded);
    if (kind == protocol::op::kCohostReady || kind == protocol::op::kCohostUnready) {
        Entry& entry = entries_[pid];
        if (kind == protocol::op::kCohostReady) {
            const bool any = has(body, "address") || has(body, "port") || has(body, "roomPublicKey");
            const std::string address = textMember(body, "address");
            const OrderedJson& port = memberOrNull(body, "port");
            const std::string key = textMember(body, "roomPublicKey");
            const bool ok = !any || (!address.empty() && address.size() <= 64 && address.find('\n') == std::string::npos && port.is_number_integer() &&
                                     port.get<int64_t>() >= 1 && port.get<int64_t>() <= 65535 && sealed::key32FromBase64(key).has_value());
            if (!ok) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
            entry.standbyAddress = any ? address : std::string();
            entry.standbyPort = any ? port.get<int>() : 0;
            entry.standbyKey = any ? key : std::string();
        }
        entry.readyAt = kind == protocol::op::kCohostReady ? now() : 0;
        repickCohost();
        announceCohost();   // where it can be reached may have changed without the co-host changing
        return done(protocol::answer::kApplied);
    }
    if (kind == protocol::op::kDmRestore) {
        // the room as the DM's device had it, for a room taken over that was never shown the hidden parts. Who is here stays the room's own.
        // only the fights and the effects (the DM's own, and what a player's device that took over never had whole), only from a DM of the room
        // the replica came from, once; each record checked, and refused whole if any view cannot be made from it (phone's review, 2026-11-26)
        if (!restorers_.count(pid)) return done(protocol::answer::kRejected, protocol::reason::kNotRestorable);
        const OrderedJson& kept = memberOrNull(body, "state");
        if (!isObj(kept) || memberOrNull(kept, "sessionId") != state_["sessionId"]) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        const auto isText = [](const OrderedJson& j) { return j.is_string() && !j.get<std::string>().empty(); };
        const auto encounterOk = [&](const std::string& key, const OrderedJson& e) {
            if (!isObj(e) || memberOrNull(e, "id") != key || !isText(memberOrNull(e, "name")) || !memberOrNull(e, "active").is_boolean() ||
                !memberOrNull(e, "combatants").is_array() || !memberOrNull(e, "turnOrder").is_array() || !memberOrNull(e, "round").is_number_integer() ||
                !has(e, "currentTurnIndex") || !(e["currentTurnIndex"].is_null() || e["currentTurnIndex"].is_number_integer()))
                return false;
            for (const auto& c : e["combatants"])
                if (!isObj(c) || !isText(memberOrNull(c, "id")) || !isText(memberOrNull(c, "name"))) return false;
            return true;
        };
        const auto effectOk = [&](const std::string& key, const OrderedJson& f) {
            if (!isObj(f) || memberOrNull(memberOrNull(f, "definition"), "id") != key || !isObj(memberOrNull(f, "applications"))) return false;
            for (const auto& a : f["applications"]) {
                const std::string st = text(memberOrNull(a, "state"));
                if (!isObj(a) || !isText(memberOrNull(a, "id")) || !isText(memberOrNull(a, "effectId")) || !isText(memberOrNull(a, "targetId")) ||
                    (st != "ACTIVE" && st != "DUE_TO_END" && st != "ENDED"))
                    return false;
            }
            return true;
        };
        OrderedJson next = state_;
        for (const auto& [member, ok] :
             {std::pair<const char*, std::function<bool(const std::string&, const OrderedJson&)>>{"encounters", encounterOk}, {"effects", effectOk}}) {
            if (!has(kept, member)) continue;
            if (!isObj(kept[member])) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
            for (auto it = kept[member].begin(); it != kept[member].end(); ++it)
                if (!ok(it.key(), it.value())) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
            next[member] = kept[member];
        }
        std::swap(state_, next);   // every view must still be made from it, or nothing changes
        try {
            for (const auto& [id, p] : state_["participants"].items()) projectState(id);
        } catch (const std::exception&) {
            std::swap(state_, next);
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        }
        restorers_.erase(pid);
        state_["revision"] = state_["revision"].get<int>() + 1;
        resyncEveryone();
        replicaDirty_ = true;
        return done(protocol::answer::kApplied);
    }

    // each job answers for its own kinds and leaves the rest to the next
    for (const auto handler :
         {&SessionHost::executeEncounterTurns, &SessionHost::executeCombatants, &SessionHost::executeSession, &SessionHost::executeEffectsAdded,
          &SessionHost::executeEffectsChanged, &SessionHost::executeRequests, &SessionHost::executePersonaAndSuggestions, &SessionHost::executeRewards}) {
        if (Handled answer = (this->*handler)(pid, kind, body, done)) return *answer;
    }
    return done(protocol::answer::kRejected, protocol::reason::kUnknownOp);
}

// starting and ending a fight, the order of turns and moving through it
SessionHost::Handled SessionHost::executeEncounterTurns(const std::string& pid, const std::string& kind, const OrderedJson& body, const Reply& done) {
    if (kind == protocol::op::kDmActivateEncounter) {
        const OrderedJson& e = memberOrNull(body, "encounter");
        if (!isObj(e) || !str(memberOrNull(e, "id")) || !str(memberOrNull(e, "name")) || !memberOrNull(e, "combatants").is_array())
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        const std::string id = e["id"].get<std::string>();
        if (state_["encounters"].contains(id)) return done(protocol::answer::kRejected, protocol::reason::kEncounterExists);
        OrderedJson combatants = array();
        for (const auto& c : e["combatants"]) {
            OrderedJson x = object();
            x["id"] = c.contains("id") ? OrderedJson(c["id"].is_string() ? c["id"].get<std::string>() : c["id"].dump()) : OrderedJson("undefined");
            x["name"] = c.contains("name") ? OrderedJson(c["name"].is_string() ? c["name"].get<std::string>() : c["name"].dump()) : OrderedJson("undefined");
            const OrderedJson& hp = memberOrNull(c, "hpState");
            x["hpState"] = hp == "down" || hp == "bloodied" ? hp : OrderedJson("healthy");
            x["visibility"] = validVisibility(memberOrNull(c, "visibility")) ? c["visibility"] : standardVisibility();
            if (memberOrNull(c, "ac").is_number()) x["ac"] = c["ac"];
            combatants.push_back(x);
        }
        OrderedJson enc = object();
        enc["id"] = id;
        enc["name"] = e["name"];
        enc["active"] = true;
        enc["combatants"] = combatants;
        enc["turnOrder"] = array();
        enc["currentTurnIndex"] = nullptr;
        enc["round"] = 1;
        const OrderedJson audit = encounterAudit("Encounter \"" + text(e["name"]) + "\" started", "all", id);
        commit(OrderedJson{{"t", protocol::event::kEncounterActivated}, {"encounter", enc}}, pid, &audit);
        return done(protocol::answer::kApplied);
    }
    if (kind == protocol::op::kDmEndEncounter) {
        OrderedJson* enc = activeEncounter(body);
        if (!enc) return done(protocol::answer::kRejected, protocol::reason::kNoActiveEncounter);
        const std::string id = text((*enc)["id"]);
        const OrderedJson audit = encounterAudit("Encounter \"" + text((*enc)["name"]) + "\" ended", "all", id);
        commit(OrderedJson{{"t", protocol::event::kEncounterEnded}, {"encounterId", id}}, pid, &audit);
        return done(protocol::answer::kApplied);
    }
    if (kind == protocol::op::kDmSetTurnOrder) {
        OrderedJson* enc = activeEncounter(body);
        if (!enc) return done(protocol::answer::kRejected, protocol::reason::kNoActiveEncounter);
        const OrderedJson& order = memberOrNull(body, "order");
        if (!order.is_array() || order.empty()) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        for (const auto& o : order)
            if (!o.is_string()) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        std::set<std::string> seen;
        for (const auto& o : order) {
            if (!seen.insert(o.get<std::string>()).second) return done(protocol::answer::kRejected, protocol::reason::kDuplicateEntry);
        }
        for (const auto& o : order) {
            const std::string id = o.get<std::string>();
            if (!combatantIn(*enc, id) && !state_["participants"].contains(id)) return done(protocol::answer::kRejected, protocol::reason::kUnknownEntry);
        }
        const std::string id = text((*enc)["id"]);
        const OrderedJson audit = encounterAudit("Turn order set for \"" + text((*enc)["name"]) + "\"", "all", id);
        commit(OrderedJson{{"t", protocol::event::kTurnOrderSet}, {"encounterId", id}, {"order", order}}, pid, &audit);
        return done(protocol::answer::kApplied);
    }
    if (kind == protocol::op::kDmNextTurn || kind == protocol::op::kDmPreviousTurn) {
        OrderedJson* enc = activeEncounter(body);
        if (!enc) return done(protocol::answer::kRejected, protocol::reason::kNoActiveEncounter);
        const int count = static_cast<int>((*enc)["turnOrder"].size());
        if (count == 0) return done(protocol::answer::kRejected, protocol::reason::kNoTurnOrder);
        const bool forward = kind == protocol::op::kDmNextTurn;
        int round = (*enc)["round"].get<int>();
        int idx;
        if ((*enc)["currentTurnIndex"].is_null()) {
            idx = forward ? 0 : count - 1;
        } else {
            idx = (*enc)["currentTurnIndex"].get<int>();
            if (forward) {
                idx += 1;
                if (idx >= count) {
                    idx = 0;
                    round += 1;
                }
            } else {
                idx -= 1;
                if (idx < 0) {
                    idx = count - 1;
                    round = std::max(1, round - 1);
                }
            }
        }
        const std::string id = text((*enc)["id"]);
        const OrderedJson audit = encounterAudit("Round " + std::to_string(round) + ", turn " + std::to_string(idx + 1) + "/" + std::to_string(count) +
                                                     " in \"" + text((*enc)["name"]) + "\"",
                                                 "all", id);
        commit(OrderedJson{{"t", protocol::event::kTurnAdvanced}, {"encounterId", id}, {"currentTurnIndex", idx}, {"round", round}}, pid, &audit);
        return done(protocol::answer::kApplied);
    }
    return std::nullopt;
}

// who is in the fight and what the DM changes about them
SessionHost::Handled SessionHost::executeCombatants(const std::string& pid, const std::string& kind, const OrderedJson& body, const Reply& done) {
    if (kind == protocol::op::kDmAddCombatant) {
        OrderedJson* enc = activeEncounter(body);
        if (!enc) return done(protocol::answer::kRejected, protocol::reason::kNoActiveEncounter);
        const OrderedJson& c = memberOrNull(body, "combatant");
        if (!isObj(c) || !str(memberOrNull(c, "id")) || !str(memberOrNull(c, "name"))) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        if (combatantIn(*enc, c["id"].get<std::string>())) return done(protocol::answer::kRejected, protocol::reason::kCombatantExists);
        const std::string preset = state_["campaign"].is_object() && memberOrNull(state_["campaign"], "monsterHpVisibilityDefault").is_string()
                                       ? state_["campaign"]["monsterHpVisibilityDefault"].get<std::string>()
                                       : std::string("standard");
        OrderedJson combatant = object();
        combatant["id"] = c["id"];
        combatant["name"] = c["name"];
        const OrderedJson& hp = memberOrNull(c, "hpState");
        combatant["hpState"] = hp == "down" || hp == "bloodied" ? hp : OrderedJson("healthy");
        // it may arrive with the visibility the DM chose for it, so that the first thing the room records and tells the players is already filtered;
        // without one it starts with the campaign's default, as before
        if (validVisibility(memberOrNull(c, "visibility"))) {
            OrderedJson chosen = object();
            for (const char* k : {"name", "hpState", "exactHp", "ac", "conditions"}) chosen[k] = c["visibility"][k];
            combatant["visibility"] = chosen;
        } else {
            combatant["visibility"] = presetVisibility(preset);
        }
        if (memberOrNull(c, "ac").is_number()) combatant["ac"] = c["ac"];
        const std::string id = text((*enc)["id"]);
        const OrderedJson audit = encounterAudit(nameForTable(combatant) + " joined \"" + text((*enc)["name"]) + "\"", "all", id);
        commit(OrderedJson{{"t", protocol::event::kCombatantAdded}, {"encounterId", id}, {"combatant", combatant}}, pid, &audit);
        return done(protocol::answer::kApplied);
    }
    if (kind == protocol::op::kDmRemoveCombatant || kind == protocol::op::kDmSetCombatantHp || kind == protocol::op::kDmSetCombatantExactHp ||
        kind == protocol::op::kDmSetCombatantConditions || kind == protocol::op::kDmSetCombatantResources || kind == protocol::op::kDmSetCombatantVisibility) {
        OrderedJson* enc = activeEncounter(body);
        if (!enc) return done(protocol::answer::kRejected, protocol::reason::kNoActiveEncounter);
        const OrderedJson* target = combatantIn(*enc, text(memberOrNull(body, "combatantId")));
        if (!target) return done(protocol::answer::kRejected, protocol::reason::kUnknownCombatant);
        const std::string encId = text((*enc)["id"]);
        const std::string encName = text((*enc)["name"]);
        const std::string name = text((*target)["name"]);   // for the lines only the DM reads
        const std::string tableName = nameForTable(*target);   // for the ones the table reads
        const std::string targetId = text((*target)["id"]);
        if (kind == protocol::op::kDmRemoveCombatant) {
            const OrderedJson audit = encounterAudit(tableName + " left \"" + encName + "\"", "all", encId);
            commit(OrderedJson{{"t", protocol::event::kCombatantRemoved}, {"encounterId", encId}, {"combatantId", targetId}}, pid, &audit);
            return done(protocol::answer::kApplied);
        }
        if (kind == protocol::op::kDmSetCombatantHp) {
            if (!validHpState(memberOrNull(body, "hpState"))) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
            // the log line is for the table only while the table may be told how hurt it is; otherwise it is the DM's
            const OrderedJson& shown = memberOrNull(memberOrNull(*target, "visibility"), "hpState");
            const OrderedJson audit =
                encounterAudit(tableName + " is now " + text(body["hpState"]), shown.is_boolean() && shown.get<bool>() ? "all" : protocol::role::kDm, encId);
            commit(OrderedJson{{"t", protocol::event::kCombatantHpStateSet}, {"encounterId", encId}, {"combatantId", targetId}, {"hpState", body["hpState"]}},
                   pid, &audit);
            return done(protocol::answer::kApplied);
        }
        if (kind == protocol::op::kDmSetCombatantExactHp) {
            const OrderedJson& current = memberOrNull(body, "current");
            const OrderedJson& max = memberOrNull(body, "max");
            if (!isInt(current) || !isInt(max) || current.get<double>() < 0 || max.get<double>() < 1 || current.get<double>() > max.get<double>()) {
                return done(protocol::answer::kRejected, protocol::reason::kMalformed);
            }
            const OrderedJson audit = encounterAudit(name + "'s exact HP set to " + std::to_string(current.get<int>()) + "/" + std::to_string(max.get<int>()),
                                                     protocol::role::kDm, encId);
            commit(
                OrderedJson{
                    {"t", protocol::event::kCombatantExactHpSet}, {"encounterId", encId}, {"combatantId", targetId}, {"current", current}, {"max", max}},
                pid, &audit);
            return done(protocol::answer::kApplied);
        }
        if (kind == protocol::op::kDmSetCombatantConditions) {
            const OrderedJson& conditions = memberOrNull(body, "conditions");
            if (!conditions.is_array() || conditions.size() > kMaxCombatantList) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
            for (const auto& c : conditions)
                if (!str(c)) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
            const OrderedJson audit = encounterAudit(name + "'s conditions updated", protocol::role::kDm, encId);
            commit(OrderedJson{{"t", protocol::event::kCombatantConditionsSet}, {"encounterId", encId}, {"combatantId", targetId}, {"conditions", conditions}},
                   pid, &audit);
            return done(protocol::answer::kApplied);
        }
        if (kind == protocol::op::kDmSetCombatantResources) {
            const OrderedJson& resources = memberOrNull(body, "resources");
            if (!resources.is_array() || resources.size() > kMaxCombatantList) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
            for (const auto& r : resources) {
                if (!isObj(r) || !str(memberOrNull(r, "id")) || !str(memberOrNull(r, "name")) || !isInt(memberOrNull(r, "current")) ||
                    !isInt(memberOrNull(r, "maximum")) || r["current"].get<double>() < 0 || r["maximum"].get<double>() < 1 ||
                    r["current"].get<double>() > r["maximum"].get<double>()) {
                    return done(protocol::answer::kRejected, protocol::reason::kMalformed);
                }
            }
            const OrderedJson audit = encounterAudit(name + "'s resources updated", protocol::role::kDm, encId);
            commit(OrderedJson{{"t", protocol::event::kCombatantResourcesSet}, {"encounterId", encId}, {"combatantId", targetId}, {"resources", resources}},
                   pid, &audit);
            return done(protocol::answer::kApplied);
        }
        // visibility
        if (!validVisibility(memberOrNull(body, "visibility"))) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        OrderedJson visibility = object();
        for (const char* k : {"name", "hpState", "exactHp", "ac", "conditions"}) visibility[k] = body["visibility"][k];
        const OrderedJson audit = encounterAudit(name + "'s visibility changed", protocol::role::kDm, encId);
        commit(OrderedJson{{"t", protocol::event::kCombatantVisibilitySet}, {"encounterId", encId}, {"combatantId", targetId}, {"visibility", visibility}}, pid,
               &audit);
        // what newly shows, or stops showing, is not in the event: every connected viewer gets the view again
        const std::vector<std::string> order = entryOrder_;
        for (const auto& other : order) {
            if (entries_[other].conn) sendSnapshot(other);
        }
        return done(protocol::answer::kApplied);
    }
    return std::nullopt;
}

// the room itself: a player's character, roles, the end of the session, the campaign
SessionHost::Handled SessionHost::executeSession(const std::string& pid, const std::string& kind, const OrderedJson& body, const Reply& done) {
    if (kind == protocol::op::kPlayerReportCharacter) {
        const OrderedJson& summary = memberOrNull(body, "summary");
        if (!str(memberOrNull(body, "characterId")) || !isInt(memberOrNull(body, "revision")) || body["revision"].get<double>() < 0 || !isObj(summary))
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        if (!str(memberOrNull(summary, "name")) || !isInt(memberOrNull(summary, "hp")) || !isInt(memberOrNull(summary, "maxHp")) ||
            !isInt(memberOrNull(summary, "ac")))
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        if (characterHeldByAnother(pid, body["characterId"].get<std::string>())) return done(protocol::answer::kRejected, protocol::reason::kCharacterTaken);
        if (has(body, "vitals") && !validVitals(body["vitals"])) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        // the character's rules version, optional (CONTRACTS.md): the DM's only, like the vitals, so the DM is told of one the campaign does not play
        const bool hasRuleset = has(body, "rulesetId");
        if (hasRuleset && (!str(body["rulesetId"]) || body["rulesetId"].get<std::string>().size() > 64))
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        // what the character holds that the linked campaign does not allow, optional (CONTRACTS.md, decision 8): the DM's only, like the vitals
        const bool hasNotAllowed = has(body, "notAllowed");
        if (hasNotAllowed && !validNotAllowed(body["notAllowed"])) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        const OrderedJson* prev = state_["characters"].contains(pid) ? &state_["characters"][pid] : nullptr;
        const int revision = body["revision"].get<int>();
        if (prev && revision < (*prev)["revision"].get<int>()) return done(protocol::answer::kRejected, protocol::reason::kStaleReport);
        OrderedJson cleanSummary = OrderedJson{{"name", summary["name"]}, {"hp", summary["hp"]}, {"maxHp", summary["maxHp"]}, {"ac", summary["ac"]}};
        if (prev && (*prev)["revision"].get<int>() == revision && (*prev)["characterId"] == body["characterId"] && (*prev)["summary"] == cleanSummary) {
            const bool sameVitals = has(*prev, "vitals") == has(body, "vitals") && (!has(body, "vitals") || (*prev)["vitals"] == body["vitals"]);
            const bool sameRuleset = has(*prev, "rulesetId") == hasRuleset && (!hasRuleset || (*prev)["rulesetId"] == body["rulesetId"]);
            const bool sameNotAllowed = has(*prev, "notAllowed") == hasNotAllowed && (!hasNotAllowed || (*prev)["notAllowed"] == body["notAllowed"]);
            if (sameVitals && sameRuleset && sameNotAllowed) return done(protocol::answer::kApplied, protocol::reason::kNoOp);
        }
        OrderedJson character = object();
        character["participantId"] = pid;
        character["characterId"] = body["characterId"];
        character["revision"] = revision;
        character["summary"] = cleanSummary;
        if (prev && has(*prev, "persona")) character["persona"] = (*prev)["persona"];
        if (has(body, "vitals")) character["vitals"] = body["vitals"];
        if (hasRuleset) character["rulesetId"] = body["rulesetId"];
        if (hasNotAllowed) character["notAllowed"] = body["notAllowed"];
        commit(OrderedJson{{"t", protocol::event::kCharacterReported}, {"character", character}}, pid, nullptr);
        return done(protocol::answer::kApplied);
    }
    if (kind == protocol::op::kHostAssignCapabilities) {
        const std::string target = text(memberOrNull(body, "participantId"));
        if (!state_["participants"].contains(target)) return done(protocol::answer::kRejected, protocol::reason::kUnknownParticipant);
        const std::vector<std::string> wanted = sanitizeRequested(memberOrNull(body, "capabilities"));
        const bool wantsCohost = contains(stringsOf(memberOrNull(body, "capabilities")), protocol::role::kCohost);
        if (wantsCohost) cohostByHand_ = target;   // without it the host's choice stands: the host changes it by choosing another
        const OrderedJson targetParticipant = state_["participants"][target];
        std::vector<std::string> granted;
        if (contains(stringsOf(targetParticipant["capabilities"]), protocol::role::kHost)) granted.push_back(protocol::role::kHost);
        for (const auto& w : wanted) granted.push_back(w);
        if (contains(stringsOf(targetParticipant["capabilities"]), protocol::role::kCohost))
            granted.push_back(protocol::role::kCohost);   // stays until the rule moves it
        OrderedJson next = targetParticipant;
        next["capabilities"] = toJson(granted);
        next.erase("requestedDm");
        std::string joined;
        for (const auto& c : granted) joined += (joined.empty() ? "" : " + ") + c;
        if (joined.empty()) joined = protocol::role::kObserver;
        const OrderedJson audit = OrderedJson{{"kind", "roles"}, {"text", text(targetParticipant["nickname"]) + " is now " + joined}, {"scope", "all"}};
        commit(OrderedJson{{"t", protocol::event::kParticipantUpsert}, {"participant", next}}, pid, &audit);
        sendSnapshot(target);
        repickCohost();
        return done(protocol::answer::kApplied);
    }
    if (kind == protocol::op::kHostEndSession) {
        const OrderedJson audit = OrderedJson{{"kind", "session"}, {"text", "Session ended"}, {"scope", "all"}};
        commit(OrderedJson{{"t", protocol::event::kSessionEnded}}, pid, &audit);
        return done(protocol::answer::kApplied);
    }
    // ── campaign ──
    if (kind == protocol::op::kDmSelectCampaign) {
        const OrderedJson& pol = memberOrNull(body, "policy");
        if (!isObj(pol) || !str(memberOrNull(pol, "campaignId")) || !str(memberOrNull(pol, "name")) || !memberOrNull(pol, "bannedPackIds").is_array() ||
            !memberOrNull(pol, "bannedSubclassIds").is_array() || !memberOrNull(pol, "requiredPacks").is_array())
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        const OrderedJson audit = OrderedJson{{"kind", "campaign"}, {"text", "Campaign \"" + text(pol["name"]) + "\" linked"}, {"scope", "all"}};
        commit(OrderedJson{{"t", protocol::event::kCampaignLinked}, {"policy", pol}}, pid, &audit);
        return done(protocol::answer::kApplied);
    }
    // a session prep sealed to one device (decision 3): relayed to that device's connection and kept nowhere, not in the state, an event or the log
    if (kind == protocol::op::kDmSendPrep) {
        const OrderedJson& box = memberOrNull(body, "sealed");
        if (!str(memberOrNull(body, "to")) || !box.is_string() || box.get<std::string>().empty() ||
            box.get<std::string>().size() > 3000000)   // sealed in transit it grows by a third and must stay under the 4 MB frame
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        const std::string to = body["to"].get<std::string>();
        const auto target = entries_.find(to);
        if (!state_["participants"].contains(to) || target == entries_.end()) return done(protocol::answer::kRejected, protocol::reason::kUnknownParticipant);
        if (!target->second.conn) return done(protocol::answer::kRejected, protocol::reason::kNotConnected);
        if (!target->second.readsPrep) return done(protocol::answer::kRejected, protocol::reason::kPrepNotRead);
        send(*target->second.conn, OrderedJson{{"type", "prep"}, {"format", 1}, {"from", pid}, {"sealed", box}});
        return done(protocol::answer::kApplied);
    }
    if (kind == protocol::op::kDmUnlinkCampaign) {
        if (state_["campaign"].is_null()) return done(protocol::answer::kRejected, protocol::reason::kNoCampaignLinked);
        const OrderedJson audit = OrderedJson{
            {"kind", "campaign"}, {"text", "Campaign \"" + text(memberOrNull(state_["campaign"], "name")) + "\" unlinked from this room"}, {"scope", "all"}};
        commit(OrderedJson{{"t", protocol::event::kCampaignUnlinked}}, pid, &audit);
        return done(protocol::answer::kApplied);
    }
    return std::nullopt;
}

// effects put on, marked due and counted down
SessionHost::Handled SessionHost::executeEffectsAdded(const std::string& pid, const std::string& kind, const OrderedJson& body, const Reply& done) {
    if (kind == protocol::op::kDmApplyEffect) {
        const OrderedJson& e = memberOrNull(body, "effect");
        const OrderedJson& targetsField = memberOrNull(body, "targets");
        if (!isObj(e) || !str(memberOrNull(e, "id")) || !targetsField.is_array() || targetsField.empty())
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        const std::string id = e["id"].get<std::string>();
        if (state_["effects"].contains(id)) return done(protocol::answer::kRejected, protocol::reason::kEffectExists);
        const std::string vis = text(memberOrNull(e, "visibility"));
        if (vis != "public" && vis != "target" && vis != "secret") return done(protocol::answer::kRejected, protocol::reason::kBadVisibility);
        if (!optStr(memberOrNull(e, "name")) || !optStr(memberOrNull(e, "description")) || !optStr(memberOrNull(e, "source")))
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        if (vis == "secret" && (!memberOrNull(e, "name").is_null() || !memberOrNull(e, "description").is_null() || !memberOrNull(e, "source").is_null())) {
            return done(protocol::answer::kRejected, protocol::reason::kSecretMetadataNotAllowed);
        }
        static const std::set<std::string> stats = {"ac", "speed", "initiative", "save", "spell_attack", "spell_dc"};
        if (!memberOrNull(e, "components").is_array()) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        for (const auto& c : e["components"]) {
            if (!isObj(c) || !stats.count(text(memberOrNull(c, "stat"))) || text(memberOrNull(c, "operation")) != "add" || !isNumber(memberOrNull(c, "value")))
                return done(protocol::answer::kRejected, protocol::reason::kBadComponent);
        }
        const OrderedJson& d = memberOrNull(e, "duration");
        const std::string unit = text(memberOrNull(d, "unit"));
        if (!isObj(d) || (unit != "manual" && unit != "rounds")) return done(protocol::answer::kRejected, protocol::reason::kBadDuration);
        if (unit == "rounds") {
            if (!isInt(memberOrNull(d, "total")) || !isInt(memberOrNull(d, "remaining")) || d["total"].get<double>() < 1 || d["remaining"].get<double>() < 0 ||
                d["remaining"].get<double>() > d["total"].get<double>())
                return done(protocol::answer::kRejected, protocol::reason::kBadDuration);
        }
        std::vector<std::string> targets;
        for (const auto& t : targetsField) {
            const std::string tid = t.is_string() ? t.get<std::string>() : t.dump();
            if (!contains(targets, tid)) targets.push_back(tid);
        }
        for (const auto& t : targets)
            if (!isPlayer(t)) return done(protocol::answer::kRejected, protocol::reason::kUnknownTarget);
        const int revision = state_["revision"].get<int>() + 1;
        OrderedJson definition = object();
        definition["id"] = id;
        definition["name"] = memberOrNull(e, "name");
        definition["description"] = memberOrNull(e, "description");
        definition["source"] = memberOrNull(e, "source");
        definition["visibility"] = vis;
        OrderedJson components = array();
        for (const auto& c : e["components"]) components.push_back(OrderedJson{{"stat", c["stat"]}, {"operation", c["operation"]}, {"value", c["value"]}});
        definition["components"] = components;
        definition["duration"] =
            unit == "manual" ? OrderedJson{{"unit", "manual"}} : OrderedJson{{"unit", "rounds"}, {"total", d["total"]}, {"remaining", d["remaining"]}};
        OrderedJson applications = array();
        for (const auto& t : targets) {
            applications.push_back(OrderedJson{{"id", id + ":" + t},
                                               {"effectId", id},
                                               {"targetId", t},
                                               {"state", "ACTIVE"},
                                               {"remaining", unit == "rounds" ? d["remaining"] : OrderedJson(nullptr)},
                                               {"appliedAtRevision", revision},
                                               {"endedAtRevision", nullptr}});
        }
        const OrderedJson audit = effectAudit(definition, targets, "applied", "effect_apply");
        commit(OrderedJson{{"t", protocol::event::kEffectApplied}, {"definition", definition}, {"applications", applications}}, pid, &audit);
        return done(protocol::answer::kApplied);
    }
    if (kind == protocol::op::kDmMarkDue) {
        OrderedJson* app = findApplication(state_, text(memberOrNull(body, "applicationId")));
        if (!app || text((*app)["state"]) != "ACTIVE") return done(protocol::answer::kRejected, protocol::reason::kNotActive);
        const OrderedJson def = state_["effects"][text((*app)["effectId"])]["definition"];
        const OrderedJson audit = effectAudit(def, {text((*app)["targetId"])}, "is due to end", "effect_due");
        commit(OrderedJson{{"t", protocol::event::kApplicationsDue}, {"applicationIds", OrderedJson::array({(*app)["id"]})}}, pid, &audit);
        return done(protocol::answer::kApplied);
    }
    if (kind == protocol::op::kDmTickRounds) {
        const OrderedJson& rounds = memberOrNull(body, "rounds");
        if (!isInt(rounds) || rounds.get<double>() < 1 || rounds.get<double>() > kMaxTickRounds)
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        const int n = rounds.get<int>();
        OrderedJson ticked = array();
        OrderedJson due = array();
        for (const auto& eff : state_["effects"]) {
            for (const auto& app : eff["applications"]) {
                if (text(app["state"]) != "ACTIVE" || app["remaining"].is_null()) continue;
                const int remaining = std::max(0, app["remaining"].get<int>() - n);
                ticked.push_back(OrderedJson{{"applicationId", app["id"]}, {"remaining", remaining}});
                if (remaining == 0) due.push_back(app["id"]);
            }
        }
        if (ticked.empty()) return done(protocol::answer::kRejected, protocol::reason::kNothingToTick);
        const OrderedJson audit = OrderedJson{{"kind", "effect_tick"},
                                              {"text", std::to_string(n) + " round(s) passed; " + std::to_string(due.size()) + " effect(s) due to end"},
                                              {"scope", protocol::role::kDm}};
        commit(OrderedJson{{"t", protocol::event::kApplicationsDue}, {"applicationIds", due}, {"ticked", ticked}}, pid, &audit);
        return done(protocol::answer::kApplied);
    }
    return std::nullopt;
}

// effects ended, shown differently or given another target
SessionHost::Handled SessionHost::executeEffectsChanged(const std::string& pid, const std::string& kind, const OrderedJson& body, const Reply& done) {
    if (kind == protocol::op::kDmEndEffect) {
        const std::string effectId = text(memberOrNull(body, "effectId"));
        if (!state_["effects"].contains(effectId)) return done(protocol::answer::kRejected, protocol::reason::kUnknownEffect);
        const OrderedJson eff = state_["effects"][effectId];
        std::vector<std::string> ids;
        if (has(body, "applicationId")) {
            const std::string appId = text(body["applicationId"]);
            if (!eff["applications"].contains(appId)) return done(protocol::answer::kRejected, protocol::reason::kUnknownApplication);
            if (text(eff["applications"][appId]["state"]) == "ENDED") return done(protocol::answer::kRejected, protocol::reason::kAlreadyEnded);
            ids.push_back(appId);
        } else {
            for (auto it = eff["applications"].begin(); it != eff["applications"].end(); ++it) {
                if (text((*it)["state"]) != "ENDED") ids.push_back(text((*it)["id"]));
            }
            if (ids.empty()) return done(protocol::answer::kRejected, protocol::reason::kAlreadyEnded);
        }
        std::vector<std::string> targets;
        for (const auto& id : ids) targets.push_back(text(eff["applications"][id]["targetId"]));
        const OrderedJson audit =
            effectAudit(eff["definition"], targets, ids.size() == eff["applications"].size() ? "ended for everyone" : "ended", "effect_end");
        commit(OrderedJson{{"t", protocol::event::kApplicationsEnded}, {"applicationIds", toJson(ids)}}, pid, &audit);
        return done(protocol::answer::kApplied);
    }
    if (kind == protocol::op::kDmConvertEffectVisibility) {
        const std::string effectId = text(memberOrNull(body, "effectId"));
        if (!state_["effects"].contains(effectId)) return done(protocol::answer::kRejected, protocol::reason::kUnknownEffect);
        const std::string vis = text(memberOrNull(body, "visibility"));
        if (vis != "public" && vis != "target" && vis != "secret") return done(protocol::answer::kRejected, protocol::reason::kBadVisibility);
        const OrderedJson& ident = memberOrNull(body, "identity");
        if (!isObj(ident) || !optStr(memberOrNull(ident, "name")) || !optStr(memberOrNull(ident, "description")) || !optStr(memberOrNull(ident, "source")))
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        if (vis == "secret" && (!ident["name"].is_null() || !ident["description"].is_null() || !ident["source"].is_null()))
            return done(protocol::answer::kRejected, protocol::reason::kSecretMetadataNotAllowed);
        if (vis != "secret" && ident["name"].is_null()) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        const std::string id = text(state_["effects"][effectId]["definition"]["id"]);
        const std::string label = ident["name"].is_string() ? ident["name"].get<std::string>() : id;
        const OrderedJson audit = OrderedJson{{"kind", "effect_convert"}, {"text", label + " is now " + vis}, {"scope", protocol::role::kDm}, {"refId", id}};
        commit(OrderedJson{{"t", protocol::event::kEffectVisibilityConverted},
                           {"effectId", id},
                           {"visibility", vis},
                           {"name", ident["name"]},
                           {"description", ident["description"]},
                           {"source", ident["source"]}},
               pid, &audit);
        resyncEveryone();
        return done(protocol::answer::kApplied);
    }
    if (kind == protocol::op::kDmAddEffectTarget) {
        const std::string effectId = text(memberOrNull(body, "effectId"));
        if (!state_["effects"].contains(effectId)) return done(protocol::answer::kRejected, protocol::reason::kUnknownEffect);
        const std::string target = text(memberOrNull(body, "targetId"));
        if (!isPlayer(target)) return done(protocol::answer::kRejected, protocol::reason::kUnknownTarget);
        const OrderedJson eff = state_["effects"][effectId];
        for (const auto& app : eff["applications"]) {
            if (text(app["targetId"]) == target && text(app["state"]) != "ENDED") return done(protocol::answer::kRejected, protocol::reason::kAlreadyTargeted);
        }
        const OrderedJson def = eff["definition"];
        const std::string defId = text(def["id"]);
        const bool rounds = text(memberOrNull(def["duration"], "unit")) == "rounds";
        OrderedJson application = OrderedJson{{"id", defId + ":" + target},
                                              {"effectId", defId},
                                              {"targetId", target},
                                              {"state", "ACTIVE"},
                                              {"remaining", rounds ? def["duration"]["remaining"] : OrderedJson(nullptr)},
                                              {"appliedAtRevision", state_["revision"].get<int>() + 1},
                                              {"endedAtRevision", nullptr}};
        const OrderedJson audit = effectAudit(def, {target}, "added as a target of", "effect_apply");
        commit(OrderedJson{{"t", protocol::event::kEffectTargetAdded}, {"effectId", defId}, {"application", application}}, pid, &audit);
        sendSnapshot(target);
        return done(protocol::answer::kApplied);
    }
    return std::nullopt;
}

// change requests: the DM makes or cancels one, the player accepts, modifies or rejects it
SessionHost::Handled SessionHost::executeRequests(const std::string& pid, const std::string& kind, const OrderedJson& body, const Reply& done) {
    // ── change requests ──
    if (kind == protocol::op::kDmRequestChange) {
        const OrderedJson& bodyBase = memberOrNull(body, "baseRevision");
        if (!str(memberOrNull(body, "requestId")) || !str(memberOrNull(body, "targetId")) || !isInt(bodyBase) || bodyBase.get<double>() < 0 ||
            !str(memberOrNull(body, "label")) || !validChanges(memberOrNull(body, "changes")))
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        const std::string requestId = body["requestId"].get<std::string>();
        if (state_["requests"].contains(requestId)) return done(protocol::answer::kRejected, protocol::reason::kRequestExists);
        const std::string target = body["targetId"].get<std::string>();
        if (!isPlayer(target)) return done(protocol::answer::kRejected, protocol::reason::kUnknownTarget);
        OrderedJson characterId = state_["participants"][target].contains("characterId") ? state_["participants"][target]["characterId"] : OrderedJson(nullptr);
        if (state_["characters"].contains(target)) characterId = state_["characters"][target]["characterId"];
        OrderedJson request = OrderedJson{{"id", requestId},
                                          {"requesterId", pid},
                                          {"targetId", target},
                                          {"characterId", characterId},
                                          {"label", body["label"]},
                                          {"baseRevision", bodyBase},
                                          {"original", body["changes"]},
                                          {"status", "PENDING"},
                                          {"createdAtRevision", state_["revision"].get<int>() + 1},
                                          {"resolvedAtRevision", nullptr},
                                          {"finalApplied", nullptr},
                                          {"playerModified", nullptr},
                                          {"acknowledgedStale", false},
                                          {"staleAgainst", nullptr}};
        const OrderedJson audit = OrderedJson{{"kind", "request"},
                                              {"text", "DM requested \"" + text(request["label"]) + "\": " + describeChanges(request["original"])},
                                              {"scope", "participants"},
                                              {"participantIds", OrderedJson::array({target})},
                                              {"refId", requestId}};
        commit(OrderedJson{{"t", protocol::event::kRequestCreated}, {"request", request}}, pid, &audit);
        return done(protocol::answer::kApplied);
    }
    if (kind == protocol::op::kDmCancelRequest) {
        const std::string id = text(memberOrNull(body, "requestId"));
        if (!state_["requests"].contains(id)) return done(protocol::answer::kRejected, protocol::reason::kUnknownRequest);
        const OrderedJson r = state_["requests"][id];
        if (text(r["status"]) != "PENDING") return done(protocol::answer::kRejected, protocol::reason::kAlreadyResolved);
        const OrderedJson audit = OrderedJson{{"kind", "request"},
                                              {"text", "DM cancelled request \"" + text(r["label"]) + "\""},
                                              {"scope", "participants"},
                                              {"participantIds", OrderedJson::array({r["targetId"]})},
                                              {"refId", id}};
        commit(OrderedJson{{"t", protocol::event::kRequestResolved},
                           {"requestId", id},
                           {"status", "CANCELLED"},
                           {"finalApplied", nullptr},
                           {"playerModified", nullptr},
                           {"acknowledgedStale", false}},
               pid, &audit);
        return done(protocol::answer::kApplied);
    }
    if (kind == protocol::op::kPlayerRespond) {
        const std::string id = text(memberOrNull(body, "requestId"));
        if (!state_["requests"].contains(id)) return done(protocol::answer::kRejected, protocol::reason::kUnknownRequest);
        const OrderedJson req = state_["requests"][id];
        if (text(req["targetId"]) != pid) return done(protocol::answer::kForbidden, protocol::reason::kNotYourRequest);
        if (text(req["status"]) != "PENDING") return done(protocol::answer::kRejected, protocol::reason::kAlreadyResolved);
        const std::string decision = text(memberOrNull(body, "decision"));
        if (decision != "accept" && decision != "reject" && decision != "modify") return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        const std::string nickname = nicknameOf(pid);
        const auto audience = [&](const std::string& message) {
            return OrderedJson{
                {"kind", "request"}, {"text", message}, {"scope", "participants"}, {"participantIds", OrderedJson::array({req["targetId"]})}, {"refId", id}};
        };
        if (decision == "reject") {
            const OrderedJson audit = audience(nickname + " rejected \"" + text(req["label"]) + "\"");
            commit(OrderedJson{{"t", protocol::event::kRequestResolved},
                               {"requestId", id},
                               {"status", "REJECTED"},
                               {"finalApplied", nullptr},
                               {"playerModified", nullptr},
                               {"acknowledgedStale", false}},
                   pid, &audit);
            return done(protocol::answer::kApplied);
        }
        const OrderedJson& current = memberOrNull(body, "currentRevision");
        if (!isInt(current)) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        const bool stale = current != req["baseRevision"];
        if (stale && !(has(body, "acknowledgeStale") && body["acknowledgeStale"] == true)) {
            if (req["staleAgainst"] != current) {
                const OrderedJson audit = audience("\"" + text(req["label"]) + "\" is stale: character changed since it was requested");
                commit(OrderedJson{{"t", protocol::event::kRequestStaleFlag}, {"requestId", id}, {"staleAgainst", current}}, pid, &audit);
            }
            return done(protocol::answer::kStale, protocol::reason::kCharacterChanged);
        }
        if (decision == "modify") {
            if (!validChanges(memberOrNull(body, "modified"))) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
            const OrderedJson modified = body["modified"];
            const OrderedJson audit = audience("DM requested " + describeChanges(req["original"]) + "; " + nickname + " modified it to " +
                                               describeChanges(modified) + " and accepted" + (stale ? " (acknowledged the character had changed)" : ""));
            commit(OrderedJson{{"t", protocol::event::kRequestResolved},
                               {"requestId", id},
                               {"status", "MODIFIED"},
                               {"finalApplied", modified},
                               {"playerModified", modified},
                               {"acknowledgedStale", stale}},
                   pid, &audit);
            return done(protocol::answer::kApplied);
        }
        const OrderedJson finalApplied = req["original"];
        const OrderedJson audit = audience(nickname + " accepted \"" + text(req["label"]) + "\": " + describeChanges(finalApplied) +
                                           (stale ? " (acknowledged the character had changed)" : ""));
        commit(OrderedJson{{"t", protocol::event::kRequestResolved},
                           {"requestId", id},
                           {"status", "ACCEPTED"},
                           {"finalApplied", finalApplied},
                           {"playerModified", nullptr},
                           {"acknowledgedStale", stale}},
               pid, &audit);
        return done(protocol::answer::kApplied);
    }

    return std::nullopt;
}

// a player's persona and rule suggestions
SessionHost::Handled SessionHost::executePersonaAndSuggestions(const std::string& pid, const std::string& kind, const OrderedJson& body, const Reply& done) {
    // ── persona ──
    if (kind == protocol::op::kPlayerSetPersona) {
        if (!state_["characters"].contains(pid)) return done(protocol::answer::kRejected, protocol::reason::kNoCharacterReported);
        const OrderedJson& pe = memberOrNull(body, "persona");
        if (!isObj(pe) || !memberOrNull(pe, "enabled").is_boolean() || !str(memberOrNull(pe, "name")) || !isInt(memberOrNull(pe, "hp")) ||
            !isInt(memberOrNull(pe, "maxHp")) || !isInt(memberOrNull(pe, "ac"))) {
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        }
        const OrderedJson persona = OrderedJson{{"enabled", pe["enabled"]}, {"name", pe["name"]}, {"hp", pe["hp"]}, {"maxHp", pe["maxHp"]}, {"ac", pe["ac"]}};
        commit(OrderedJson{{"t", protocol::event::kPersonaSet}, {"participantId", pid}, {"persona", persona}}, pid, nullptr);
        return done(protocol::answer::kApplied);
    }

    // ── rule suggestions ──
    if (kind == protocol::op::kPlayerSuggestRule) {
        if (state_["campaign"].is_object() && memberOrNull(state_["campaign"], "ruleSuggestionsEnabled") == false)
            return done(protocol::answer::kRejected, protocol::reason::kRuleSuggestionsDisabled);
        if (!str(memberOrNull(body, "suggestionId")) || !str(memberOrNull(body, "rule")) || !str(memberOrNull(body, "proposedValue")))
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        if (body["suggestionId"].get<std::string>().size() > kMaxIdentityChars || body["rule"].get<std::string>().size() > kMaxLongText ||
            body["proposedValue"].get<std::string>().size() > kMaxLongText)
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        const OrderedJson& suggestions = objectOrEmpty(state_, "ruleSuggestions");
        const auto waiting = std::count_if(suggestions.begin(), suggestions.end(),
                                           [&](const OrderedJson& sg) { return textMember(sg, "playerId") == pid && textMember(sg, "status") == "PENDING"; });
        if (waiting >= kMaxWaitingSuggestions) return done(protocol::answer::kRejected, protocol::reason::kTooManySuggestions);
        if (!memberOrNull(body, "note").is_string() || body["note"].get<std::string>().size() > kMaxLongText)
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        const std::string id = body["suggestionId"].get<std::string>();
        if (state_["ruleSuggestions"].contains(id)) return done(protocol::answer::kRejected, protocol::reason::kSuggestionExists);
        const OrderedJson suggestion = OrderedJson{{"id", id},
                                                   {"playerId", pid},
                                                   {"rule", body["rule"]},
                                                   {"proposedValue", body["proposedValue"]},
                                                   {"note", body["note"]},
                                                   {"status", "PENDING"},
                                                   {"dmResponse", nullptr},
                                                   {"createdAtRevision", state_["revision"].get<int>() + 1},
                                                   {"resolvedAtRevision", nullptr}};
        const OrderedJson audit = OrderedJson{{"kind", "rule_suggestion"},
                                              {"text", nicknameOf(pid) + " suggested a rule change: \"" + text(suggestion["rule"]) + "\""},
                                              {"scope", "participants"},
                                              {"participantIds", OrderedJson::array({pid})}};
        commit(OrderedJson{{"t", protocol::event::kRuleSuggestionCreated}, {"suggestion", suggestion}}, pid, &audit);
        return done(protocol::answer::kApplied);
    }
    if (kind == protocol::op::kDmResolveRuleSuggestion) {
        const std::string id = text(memberOrNull(body, "suggestionId"));
        if (!state_["ruleSuggestions"].contains(id)) return done(protocol::answer::kRejected, protocol::reason::kUnknownSuggestion);
        const OrderedJson sug = state_["ruleSuggestions"][id];
        if (text(sug["status"]) != "PENDING") return done(protocol::answer::kRejected, protocol::reason::kAlreadyResolved);
        const std::string decision = text(memberOrNull(body, "decision"));
        if (decision != "accept" && decision != "modify" && decision != "reject") return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        if (decision == "modify" && !str(memberOrNull(body, "dmResponse"))) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        const std::string status = decision == "accept" ? "ACCEPTED" : (decision == "modify" ? "MODIFIED" : "REJECTED");
        const OrderedJson dmResponse = decision == "modify" ? body["dmResponse"] : OrderedJson(nullptr);
        const std::string verb = decision == "accept" ? "accepted" : (decision == "modify" ? "modified" : "rejected");
        const OrderedJson audit = OrderedJson{{"kind", "rule_suggestion"},
                                              {"text", "DM " + verb + " \"" + text(sug["rule"]) + "\""},
                                              {"scope", "participants"},
                                              {"participantIds", OrderedJson::array({sug["playerId"]})}};
        commit(OrderedJson{{"t", protocol::event::kRuleSuggestionResolved}, {"suggestionId", id}, {"status", status}, {"dmResponse", dmResponse}}, pid, &audit);
        return done(protocol::answer::kApplied);
    }
    return std::nullopt;
}

// rewards and the session log
SessionHost::Handled SessionHost::executeRewards(const std::string& pid, const std::string& kind, const OrderedJson& body, const Reply& done) {
    // ── rewards ──
    if (kind == protocol::op::kDmGrantReward) {
        static const std::set<std::string> kinds = {"homebrew_feature", "resource", "proficiency", "reward_tier", "permanent_modifier", "campaign_boon"};
        if (!str(memberOrNull(body, "rewardId")) || !str(memberOrNull(body, "targetId")) || !kinds.count(text(memberOrNull(body, "rewardKind"))) ||
            !str(memberOrNull(body, "label")))
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        if (has(body, "description") && !optStr(body["description"])) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        if (has(body, "tierTrack") && !body["tierTrack"].is_null() && !str(body["tierTrack"]))
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        const std::string id = body["rewardId"].get<std::string>();
        if (state_["rewards"].contains(id)) return done(protocol::answer::kRejected, protocol::reason::kRewardExists);
        const std::string target = body["targetId"].get<std::string>();
        if (!isPlayer(target)) return done(protocol::answer::kRejected, protocol::reason::kUnknownTarget);
        const OrderedJson reward = OrderedJson{{"id", id},
                                               {"requesterId", pid},
                                               {"targetId", target},
                                               {"kind", body["rewardKind"]},
                                               {"label", body["label"]},
                                               {"description", has(body, "description") ? body["description"] : OrderedJson(nullptr)},
                                               {"tierTrack", has(body, "tierTrack") ? body["tierTrack"] : OrderedJson(nullptr)},
                                               {"status", "PENDING"},
                                               {"playerNote", nullptr},
                                               {"supersededBy", nullptr},
                                               {"createdAtRevision", state_["revision"].get<int>() + 1},
                                               {"resolvedAtRevision", nullptr}};
        const OrderedJson grantAudit = OrderedJson{{"kind", "reward"},
                                                   {"text", "DM granted " + nicknameOf(target) + " a reward: \"" + text(reward["label"]) + "\""},
                                                   {"scope", "participants"},
                                                   {"participantIds", OrderedJson::array({target})},
                                                   {"refId", id}};
        commit(OrderedJson{{"t", protocol::event::kRewardGranted}, {"reward", reward}}, pid, &grantAudit);
        if (state_["campaign"].is_object() && memberOrNull(state_["campaign"], "permanentRewardsAutomatic") == true) {
            const OrderedJson audience = OrderedJson{{"scope", "participants"}, {"participantIds", OrderedJson::array({target})}, {"refId", id}};
            OrderedJson audit = audience;
            audit["kind"] = "reward";
            audit["text"] = "\"" + text(reward["label"]) + "\" applied automatically (campaign policy)";
            commit(OrderedJson{{"t", protocol::event::kRewardResolved}, {"rewardId", id}, {"status", "ACCEPTED"}, {"playerNote", nullptr}}, pid, &audit);
            supersedePriorTier(pid, reward, audience);
        }
        return done(protocol::answer::kApplied);
    }
    if (kind == protocol::op::kDmCancelReward) {
        const std::string id = text(memberOrNull(body, "rewardId"));
        if (!state_["rewards"].contains(id)) return done(protocol::answer::kRejected, protocol::reason::kUnknownReward);
        const OrderedJson r = state_["rewards"][id];
        if (text(r["status"]) != "PENDING") return done(protocol::answer::kRejected, protocol::reason::kAlreadyResolved);
        const OrderedJson audit = OrderedJson{{"kind", "reward"},
                                              {"text", "DM withdrew the reward \"" + text(r["label"]) + "\""},
                                              {"scope", "participants"},
                                              {"participantIds", OrderedJson::array({r["targetId"]})},
                                              {"refId", id}};
        commit(OrderedJson{{"t", protocol::event::kRewardResolved}, {"rewardId", id}, {"status", "CANCELLED"}, {"playerNote", nullptr}}, pid, &audit);
        return done(protocol::answer::kApplied);
    }
    if (kind == protocol::op::kPlayerRespondReward) {
        const std::string id = text(memberOrNull(body, "rewardId"));
        if (!state_["rewards"].contains(id)) return done(protocol::answer::kRejected, protocol::reason::kUnknownReward);
        const OrderedJson reward = state_["rewards"][id];
        if (text(reward["targetId"]) != pid) return done(protocol::answer::kForbidden, protocol::reason::kNotYourReward);
        if (text(reward["status"]) != "PENDING") return done(protocol::answer::kRejected, protocol::reason::kAlreadyResolved);
        const std::string decision = text(memberOrNull(body, "decision"));
        if (decision != "accept" && decision != "reject" && decision != "modify") return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        if (has(body, "note") && (!body["note"].is_string() || body["note"].get<std::string>().size() > kMaxLongText))
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        const OrderedJson audience = OrderedJson{{"scope", "participants"}, {"participantIds", OrderedJson::array({reward["targetId"]})}, {"refId", id}};
        const std::string nickname = nicknameOf(pid);
        if (decision == "reject") {
            OrderedJson audit = audience;
            audit["kind"] = "reward";
            audit["text"] = nickname + " declined the reward \"" + text(reward["label"]) + "\"";
            commit(OrderedJson{{"t", protocol::event::kRewardResolved},
                               {"rewardId", id},
                               {"status", "REJECTED"},
                               {"playerNote", has(body, "note") ? body["note"] : OrderedJson(nullptr)}},
                   pid, &audit);
            return done(protocol::answer::kApplied);
        }
        if (decision == "modify" && !str(memberOrNull(body, "note"))) return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        const std::string status = decision == "modify" ? "MODIFIED" : "ACCEPTED";
        const OrderedJson playerNote = decision == "modify" ? body["note"] : (has(body, "note") ? body["note"] : OrderedJson(nullptr));
        OrderedJson audit = audience;
        audit["kind"] = "reward";
        audit["text"] = nickname + " accepted the reward \"" + text(reward["label"]) + "\"" + (status == "MODIFIED" ? " (with their own note)" : "");
        commit(OrderedJson{{"t", protocol::event::kRewardResolved}, {"rewardId", id}, {"status", status}, {"playerNote", playerNote}}, pid, &audit);
        supersedePriorTier(pid, reward, audience);
        return done(protocol::answer::kApplied);
    }

    // ── the session log ──
    if (kind == protocol::op::kDmAddSessionLog) {
        static const std::set<std::string> logKinds = {"major_event", "encounter_outcome", "npc_death",   "quest_outcome",
                                                       "reward",      "milestone",         "rule_change", "custom_note"};
        const OrderedJson& logText = memberOrNull(body, "text");
        if (!str(memberOrNull(body, "entryId")) || !logKinds.count(text(memberOrNull(body, "logKind"))) || !logText.is_string() ||
            logText.get<std::string>().empty() || logText.get<std::string>().size() > kMaxLongText)
            return done(protocol::answer::kRejected, protocol::reason::kMalformed);
        const std::string id = body["entryId"].get<std::string>();
        for (const auto& e : state_["sessionLog"])
            if (text(e["id"]) == id) return done(protocol::answer::kRejected, protocol::reason::kEntryExists);
        const OrderedJson entry = OrderedJson{{"id", id},        {"kind", body["logKind"]},
                                              {"text", logText}, {"actorId", pid},
                                              {"at", now()},     {"createdAtRevision", state_["revision"].get<int>() + 1}};
        const OrderedJson audit = OrderedJson{{"kind", "session_log"}, {"text", "Session log: " + text(entry["text"])}, {"scope", "all"}};
        commit(OrderedJson{{"t", protocol::event::kSessionLogAdded}, {"entry", entry}}, pid, &audit);
        return done(protocol::answer::kApplied);
    }
    return std::nullopt;
}

std::vector<Outbound> SessionHost::localOp(const std::string& participantId, const OrderedJson& body) {
    out_.clear();
    const std::string connection = "local:" + participantId;
    auto entry = entries_.find(participantId);
    // the local participant has no socket; its result frame is addressed to "local:<id>" and the events it causes go to everyone else
    OrderedJson op =
        OrderedJson{{"opId", "local-" + std::to_string(++tokenCounter_)}, {"seq", nextSeq_.count(participantId) ? nextSeq_[participantId] : 1}, {"body", body}};
    if (entry == entries_.end()) return {};
    processInOrder(participantId, connection, op);
    return std::move(out_);
}

// ── room codes ───────────────────────────────────────────────────────────────────────────────────────────────────────────

std::string encodeRoomCode(const std::string& ipv4) {
    unsigned parts[4];
    int n = 0;
    size_t i = 0;
    while (i <= ipv4.size() && n < 4) {
        size_t j = ipv4.find('.', i);
        if (j == std::string::npos) j = ipv4.size();
        const std::string piece = ipv4.substr(i, j - i);
        if (piece.empty() || piece.size() > 3 || !std::all_of(piece.begin(), piece.end(), [](unsigned char c) { return std::isdigit(c); })) {
            throw std::invalid_argument("Invalid IP address: \"" + ipv4 + "\"");
        }
        const unsigned v = static_cast<unsigned>(std::stoi(piece));
        if (v > 255) throw std::invalid_argument("Invalid IP address: \"" + ipv4 + "\"");
        parts[n++] = v;
        i = j + 1;
        if (j == ipv4.size()) break;
    }
    if (n != 4) throw std::invalid_argument("Invalid IP address: \"" + ipv4 + "\"");
    uint32_t value = (parts[0] << 24) | (parts[1] << 16) | (parts[2] << 8) | parts[3];
    std::string out(7, 'A');
    for (int k = 6; k >= 0; --k) {
        out[static_cast<size_t>(k)] = kRoomAlphabet[value % 32];
        value /= 32;
    }
    return out;
}

std::optional<std::string> decodeRoomCode(const std::string& code) {
    std::string clean;
    for (char c : code) {
        if (std::isspace(static_cast<unsigned char>(c))) continue;
        clean += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    if (clean.size() != 7) return std::nullopt;
    uint64_t n = 0;
    for (char c : clean) {
        const char* p = std::char_traits<char>::find(kRoomAlphabet, 32, c);
        if (!p) return std::nullopt;
        n = n * 32 + static_cast<uint64_t>(p - kRoomAlphabet);
    }
    const uint32_t v = static_cast<uint32_t>(n);
    return std::to_string((v >> 24) & 0xff) + "." + std::to_string((v >> 16) & 0xff) + "." + std::to_string((v >> 8) & 0xff) + "." + std::to_string(v & 0xff);
}

}   // namespace grimoire
