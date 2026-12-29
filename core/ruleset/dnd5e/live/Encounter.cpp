#include "core/ruleset/dnd5e/live/Encounter.h"
#include "core/io/JsonMembers.h"
#include "core/io/UnknownMembers.h"

#include "core/ruleset/dnd5e/rules/EffectPipeline.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace grimoire {

namespace {

int modifierOf(int score) { return static_cast<int>(std::floor((score - 10) / 2.0)); }

bool canAct(const Combatant& c) {
    // a monster at 0 hit points is out of the fight; a player at 0 still has a turn (death saves)
    return !(c.kind == "monster" && c.maxHp > 0 && c.hp <= 0);
}

std::string crText(double cr) {
    if (cr == 0.125) return "1/8";
    if (cr == 0.25) return "1/4";
    if (cr == 0.5) return "1/2";
    return std::to_string(static_cast<long long>(cr));
}

std::string capitalised(std::string s) {
    if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

OrderedJson combatantToJson(const Combatant& c) {
    OrderedJson j = OrderedJson::object();
    j["id"] = c.id;
    j["name"] = c.name;
    j["kind"] = c.kind;
    j["refId"] = c.refId;
    j["info"] = c.info;
    j["initiative"] = c.initiative;
    if (c.rolled != (c.initiative != 0)) j["initiativeRolled"] = c.rolled;
    j["initBonus"] = c.initBonus;
    j["hp"] = c.hp;
    j["maxHp"] = c.maxHp;
    j["tempHp"] = c.tempHp;
    j["ac"] = c.ac;
    j["hideHp"] = c.hideHp;
    if (c.acRevealed) j["acRevealed"] = true;   // written only when it is so: a fight saved before this existed is written back as it was
    j["conditions"] = c.conditions;
    j["passives"] = c.passives;
    restoreUnknownEntries(j, "conditions", c.conditionsExtra);
    restoreUnknownEntries(j, "passives", c.passivesExtra);
    if (!c.spent.empty()) j["spent"] = c.spent;   // written only when something is: a fight saved before recharge existed is written back as it was
    j["note"] = c.note;
    restoreUnknownMembers(j, c.extra);
    return j;
}

Combatant combatantFromJson(const OrderedJson& c) {
    Combatant x;
    x.id = textMember(c, "id");
    x.name = textMember(c, "name");
    x.kind = textMember(c, "kind", "monster");
    x.refId = textMember(c, "refId");
    x.info = textMember(c, "info");
    x.initiative = intMember(c, "initiative", 0);
    x.rolled = flagMember(c, "initiativeRolled", x.initiative != 0);
    x.initBonus = intMember(c, "initBonus", 0);
    x.hp = intMember(c, "hp", 0);
    x.maxHp = intMember(c, "maxHp", 0);
    x.tempHp = intMember(c, "tempHp", 0);
    x.ac = intMember(c, "ac", 10);
    x.hideHp = flagMember(c, "hideHp", false);
    x.acRevealed = flagMember(c, "acRevealed", false);
    x.note = textMember(c, "note");
    if (c.contains("spent") && c["spent"].is_array()) {
        for (const auto& n : c["spent"])
            if (n.is_string()) x.spent.push_back(n.get<std::string>());
    }
    x.extra = unknownMembersOf(c, {"id", "name", "kind", "refId", "info", "initiative", "initiativeRolled", "initBonus", "hp", "maxHp", "tempHp", "ac",
                                   "hideHp", "acRevealed", "conditions", "passives", "note", "spent"});
    if (c.contains("conditions") && c["conditions"].is_array()) {
        for (const auto& s : c["conditions"])
            if (s.is_string()) x.conditions.push_back(s.get<std::string>());
        x.conditionsExtra = unknownEntriesOf(c, "conditions", [](const OrderedJson& s) { return s.is_string(); });
    }
    if (c.contains("passives") && c["passives"].is_array()) {
        for (const auto& v : c["passives"])
            if (v.is_number()) x.passives.push_back(v.get<int>());
        x.passivesExtra = unknownEntriesOf(c, "passives", [](const OrderedJson& v) { return v.is_number(); });
    }
    return x;
}

} // namespace

// ── the order ────────────────────────────────────────────────────────────────────────────────────────────────────────────

std::string Encounter::add(Combatant c) {
    c.id = "c" + std::to_string(nextNumber_++);
    if (c.kind == "monster" && !c.refId.empty()) {
        // several of one kind are told apart by a letter
        const std::string base = c.name;
        int same = 0;
        std::string used;
        for (auto& other : combatants) {
            if (other.kind != "monster" || other.refId != c.refId) continue;
            ++same;
            if (other.name == base) {
                other.name = base + " A";
                used += 'A';
            } else if (other.name.size() == base.size() + 2 && other.name.compare(0, base.size(), base) == 0 && other.name[base.size()] == ' ') {
                used += other.name.back();
            }
        }
        if (same > 0) {
            char letter = 'A';
            while (used.find(letter) != std::string::npos && letter < 'Z') ++letter;
            c.name = base + " " + std::string(1, letter);
        }
    }
    combatants.push_back(c);
    return combatants.back().id;
}

bool Encounter::remove(const std::string& id) {
    auto it = std::find_if(combatants.begin(), combatants.end(), [&](const Combatant& c) { return c.id == id; });
    if (it == combatants.end()) return false;
    if (activeId == id) {
        // the turn passes on as the next turn would: past those who cannot act, and into a new round when the order wraps
        nextTurn();
        if (activeId == id) activeId.clear();   // nobody else can take it
    }
    combatants.erase(std::find_if(combatants.begin(), combatants.end(), [&](const Combatant& c) { return c.id == id; }));
    return true;
}

Combatant* Encounter::find(const std::string& id) {
    for (auto& c : combatants) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

const Combatant* Encounter::find(const std::string& id) const {
    for (const auto& c : combatants) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

void Encounter::sortByInitiative() {
    std::stable_sort(combatants.begin(), combatants.end(), [](const Combatant& a, const Combatant& b) {
        if (a.initiative != b.initiative) return a.initiative > b.initiative;
        return a.initBonus > b.initBonus;
    });
}

void Encounter::rollInitiative(Rng& rng, bool onlyUnrolled) {
    std::uniform_int_distribution<int> d20(1, 20);
    for (auto& c : combatants) {
        if (onlyUnrolled && c.rolled) continue;
        c.initiative = d20(rng) + c.initBonus;
        c.rolled = true;
    }
    sortByInitiative();
}

void Encounter::setInitiative(const std::string& id, int value) {
    if (Combatant* c = find(id)) {
        c->initiative = value;
        c->rolled = true;
        sortByInitiative();
    }
}

std::string Encounter::nextTurn() {
    if (combatants.empty()) return {};
    const size_t n = combatants.size();
    size_t index = n;   // n means "nobody has gone yet"
    for (size_t i = 0; i < n; ++i) {
        if (combatants[i].id == activeId) {
            index = i;
            break;
        }
    }
    if (index == n) {
        for (size_t i = 0; i < n; ++i) {
            if (!canAct(combatants[i])) continue;
            activeId = combatants[i].id;
            note("Round " + std::to_string(round) + " begins.");
            return activeId;
        }
        return activeId;
    }
    for (size_t step = 1; step <= n; ++step) {
        const size_t at = (index + step) % n;
        if (!canAct(combatants[at])) continue;
        if (index + step >= n) {
            ++round;
            note("Round " + std::to_string(round) + " begins.");
        }
        activeId = combatants[at].id;
        return activeId;
    }
    return activeId;   // nobody can act
}

// ── hit points ───────────────────────────────────────────────────────────────────────────────────────────────────────────

HpResult Encounter::damage(const std::string& id, int amount, const std::string& damageType) {
    HpResult r;
    Combatant* c = find(id);
    if (!c || amount <= 0) return r;
    int remaining = amount;
    const int absorbed = std::min(c->tempHp, remaining);
    c->tempHp -= absorbed;
    remaining -= absorbed;
    const int before = c->hp;
    c->hp = std::max(0, c->hp - remaining);
    r.changed = true;
    r.applied = absorbed + (before - c->hp);
    r.down = before > 0 && c->hp == 0;
    r.note = c->name + " took " + std::to_string(amount) + (damageType.empty() ? std::string() : " " + damageType) + " damage";
    if (absorbed > 0) r.note += " (" + std::to_string(absorbed) + " absorbed by temporary hit points)";
    if (r.down) r.note += " and is down";
    note(r.note);
    return r;
}

HpResult Encounter::heal(const std::string& id, int amount) {
    HpResult r;
    Combatant* c = find(id);
    if (!c || amount <= 0) return r;
    const int before = c->hp;
    c->hp = std::min(c->maxHp, c->hp + amount);
    r.changed = c->hp != before;
    r.applied = c->hp - before;
    r.note = c->name + " regained " + std::to_string(r.applied) + " hit points";
    if (r.changed) note(r.note);
    return r;
}

HpResult Encounter::setHp(const std::string& id, int hp) {
    HpResult r;
    Combatant* c = find(id);
    if (!c) return r;
    const int before = c->hp;
    c->hp = std::max(0, std::min(c->maxHp, hp));
    r.changed = c->hp != before;
    r.applied = std::abs(c->hp - before);
    r.down = before > 0 && c->hp == 0;
    r.note = c->name + " is at " + std::to_string(c->hp) + " hit points";
    if (r.changed) note(r.note);
    return r;
}

void Encounter::toggleCondition(const std::string& id, const std::string& condition) {
    Combatant* c = find(id);
    if (!c || condition.empty()) return;
    auto it = std::find(c->conditions.begin(), c->conditions.end(), condition);
    if (it != c->conditions.end()) {
        c->conditions.erase(it);
        note(c->name + " is no longer " + condition + ".");
    } else {
        c->conditions.push_back(condition);
        note(c->name + " is " + condition + ".");
    }
}

// ── an effect over an area ───────────────────────────────────────────────────────────────────────────────────────────────

std::vector<AreaPreviewRow> Encounter::previewArea(int amount, bool halfOnSave, const std::vector<AreaTarget>& targets) const {
    std::vector<AreaPreviewRow> rows;
    for (const auto& t : targets) {
        const Combatant* c = find(t.id);
        if (!c) continue;
        AreaPreviewRow row;
        row.id = c->id;
        row.name = c->name;
        row.takes = t.saved ? (halfOnSave ? amount / 2 : 0) : amount;
        const int afterTemp = std::max(0, row.takes - c->tempHp);
        row.hpAfter = std::max(0, c->hp - afterTemp);
        row.down = c->hp > 0 && row.hpAfter == 0;
        rows.push_back(row);
    }
    return rows;
}

void Encounter::applyArea(int amount, bool halfOnSave, const std::vector<AreaTarget>& targets, const std::string& damageType, const std::string& what,
                          const std::function<bool(const AreaPreviewRow&)>& elsewhere) {
    const auto rows = previewArea(amount, halfOnSave, targets);
    if (!what.empty()) note(what + ": " + std::to_string(rows.size()) + (rows.size() == 1 ? " target." : " targets."));
    for (const auto& row : rows) {
        if (row.takes > 0 && !(elsewhere && elsewhere(row))) damage(row.id, row.takes, damageType);
    }
}

void Encounter::note(const std::string& text, bool hidden) {
    LogLine line;
    line.round = round;
    line.text = text;
    line.hidden = hidden;
    log.push_back(line);
    if (log.size() > 500) log.erase(log.begin(), log.begin() + (log.size() - 500));
}

// ── saving ───────────────────────────────────────────────────────────────────────────────────────────────────────────────

OrderedJson Encounter::toJson() const {
    OrderedJson out = OrderedJson::object();
    out["name"] = name;
    out["round"] = round;
    out["activeId"] = activeId;
    out["nextNumber"] = nextNumber_;
    restoreUnknownMembers(out, extra);
    OrderedJson list = OrderedJson::array();
    for (const auto& c : combatants) list.push_back(combatantToJson(c));
    out["combatants"] = list;
    if (!waves.empty()) {   // written only when there are: a fight saved before waves existed is written back as it was
        OrderedJson ws = OrderedJson::array();
        for (const auto& w : waves) {
            OrderedJson j =
                OrderedJson{{"id", w.id}, {"name", w.name}, {"trigger", w.trigger}, {"triggerRound", w.triggerRound}, {"triggerNote", w.triggerNote}};
            OrderedJson waiting = OrderedJson::array();
            for (const auto& c : w.waiting) waiting.push_back(combatantToJson(c));
            j["waiting"] = waiting;
            restoreUnknownMembers(j, w.extra);
            ws.push_back(j);
        }
        out["waves"] = ws;
    }
    OrderedJson lines = OrderedJson::array();
    for (const auto& l : log) {
        OrderedJson line = OrderedJson{{"round", l.round}, {"text", l.text}, {"hidden", l.hidden}};
        restoreUnknownMembers(line, l.extra);
        lines.push_back(line);
    }
    out["log"] = lines;
    return out;
}

Encounter Encounter::fromJson(const OrderedJson& j) {
    Encounter e;
    if (!j.is_object()) return e;
    e.name = textMember(j, "name", "Encounter");
    e.round = intMember(j, "round", 1);
    e.activeId = textMember(j, "activeId");
    e.nextNumber_ = intMember(j, "nextNumber", 1);
    e.extra = unknownMembersOf(j, {"name", "round", "activeId", "nextNumber", "combatants", "log", "waves"});
    if (j.contains("combatants") && j["combatants"].is_array()) {
        for (const auto& c : j["combatants"]) e.combatants.push_back(combatantFromJson(c));
    }
    if (j.contains("waves") && j["waves"].is_array()) {
        for (const auto& w : j["waves"]) {
            if (!w.is_object()) continue;
            Wave x;
            x.id = textMember(w, "id");
            x.name = textMember(w, "name");
            x.trigger = textMember(w, "trigger", "manual");
            x.triggerRound = intMember(w, "triggerRound", 0);
            x.triggerNote = textMember(w, "triggerNote");
            x.extra = unknownMembersOf(w, {"id", "name", "trigger", "triggerRound", "triggerNote", "waiting"});
            if (w.contains("waiting") && w["waiting"].is_array())
                for (const auto& c : w["waiting"])
                    if (c.is_object()) x.waiting.push_back(combatantFromJson(c));
            e.waves.push_back(std::move(x));
        }
    }
    if (j.contains("log") && j["log"].is_array()) {
        for (const auto& l : j["log"]) {
            LogLine line;
            line.round = intMember(l, "round", 1);
            line.text = textMember(l, "text");
            line.hidden = flagMember(l, "hidden", false);
            line.extra = unknownMembersOf(l, {"round", "text", "hidden"});
            e.log.push_back(std::move(line));
        }
    }
    return e;
}

// ── reinforcements and recharge ──────────────────────────────────────────────────────────────────────────────────────────────

std::vector<std::string> Encounter::deployWave(const std::string& waveId, Rng& rng) {
    auto it = std::find_if(waves.begin(), waves.end(), [&](const Wave& w) { return w.id == waveId; });
    if (it == waves.end()) return {};
    Wave wave = std::move(*it);
    waves.erase(it);
    // before anyone has rolled, the order is the order they were added in: the newcomers go on the end and nothing is shuffled
    const bool rolled = std::any_of(combatants.begin(), combatants.end(), [](const Combatant& c) { return c.rolled; });
    std::uniform_int_distribution<int> d20(1, 20);
    std::vector<std::string> ids;
    for (auto& c : wave.waiting) {
        c.initiative = d20(rng) + c.initBonus;
        c.rolled = true;
        ids.push_back(add(std::move(c)));
    }
    // whose turn it is does not move (activeId is an id, not a place)
    if (rolled) sortByInitiative();
    std::string list;   // named after they are all in: the first of two is lettered only when the second arrives
    for (const auto& id : ids) list += (list.empty() ? "" : ", ") + find(id)->name;
    note(ids.empty() ? "Reinforcements: " + wave.name + " had no monsters." : "Reinforcements: " + wave.name + " (" + list + ") join the fight.");
    return ids;
}

bool Encounter::markSpent(const std::string& combatantId, const std::string& ability) {
    Combatant* c = find(combatantId);
    if (!c) return false;
    if (std::find(c->spent.begin(), c->spent.end(), ability) == c->spent.end()) c->spent.push_back(ability);
    return true;
}

bool Encounter::markRecharged(const std::string& combatantId, const std::string& ability) {
    Combatant* c = find(combatantId);
    if (!c) return false;
    auto it = std::find(c->spent.begin(), c->spent.end(), ability);
    if (it == c->spent.end()) return false;
    c->spent.erase(it);
    return true;
}

// ── who joins ────────────────────────────────────────────────────────────────────────────────────────────────────────────

Combatant monsterCombatant(const OrderedJson& monster) {
    Combatant c;
    c.name = textMember(monster, "name");
    c.kind = "monster";
    c.refId = textMember(monster, "id");
    const double cr = monster.contains("cr") && monster["cr"].is_number() ? monster["cr"].get<double>() : 0;
    c.info = capitalised(textMember(monster, "size")) + " " + textMember(monster, "type") + ", challenge " + crText(cr);
    if (monster.contains("hp") && monster["hp"].is_object()) c.maxHp = intMember(monster["hp"], "average", 1);
    c.hp = c.maxHp;
    if (monster.contains("ac") && monster["ac"].is_object()) c.ac = intMember(monster["ac"], "value", 10);
    if (monster.contains("stats") && monster["stats"].is_object()) c.initBonus = modifierOf(intMember(monster["stats"], "dex", 10));
    // what its features add to that: a 2024 stat block prints an initiative of its own
    for (const auto& f : arrayOrEmpty(monster, "features"))
        for (const auto& e : arrayOrEmpty(f, "effects"))
            if (textMember(e, "type") == "stat_modifier" && textMember(e, "target") == "initiative" && textMember(e, "operation") == "add")
                c.initBonus += intMember(e, "value");
    c.hideHp = true;
    return c;
}

Combatant characterCombatant(const CharacterDocument& character, const ItemCatalog* items) {
    Combatant c;
    const OrderedJson& entity = character.entity();
    c.name = character.name();
    c.kind = "player";
    c.refId = character.id();
    if (entity.contains("identity") && entity["identity"].contains("classes") && entity["identity"]["classes"].is_array()) {
        std::string line;
        for (const auto& cls : entity["identity"]["classes"]) {
            std::string label = textMember(cls, "classId");
            if (items) {
                if (const OrderedJson* def = items->findClass(label); def && def->contains("name") && (*def)["name"].is_string())
                    label = (*def)["name"].get<std::string>();
            }
            if (!line.empty()) line += " / ";
            line += label + " " + std::to_string(intMember(cls, "level", 0));
        }
        c.info = line;
    }
    if (entity.contains("resources") && entity["resources"].contains("hp")) {
        const auto& hp = entity["resources"]["hp"];
        c.hp = intMember(hp, "current", 0);
        c.maxHp = intMember(hp, "maximum", 0);
        c.tempHp = intMember(hp, "temp", 0);
    }
    const NativeDerived d = recomputeDerived(character, items);
    c.ac = intMember(d.derived, "ac", 10);
    c.initBonus = intMember(d.derived, "initiative", 0);
    c.passives = {intMember(d.derived, "passivePerception", 10), intMember(d.derived, "passiveInsight", 10)};
    return c;
}

} // namespace grimoire
