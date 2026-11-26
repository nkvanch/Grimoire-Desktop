#include "core/ruleset/dnd5e/live/PreparedFight.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

#include <algorithm>

namespace grimoire {

Encounter prepareFight(const std::string& name, const std::vector<FightMonster>& monsters, const ItemCatalog& catalog, const std::vector<FightWave>& waves) {
    Encounter fight;
    if (!name.empty()) fight.name = name;
    for (const auto& w : waves) {
        Wave wave;
        wave.id = w.id;
        wave.name = w.name;
        wave.trigger = w.trigger;
        wave.triggerRound = w.triggerRound;
        wave.triggerNote = w.triggerNote;
        fight.waves.push_back(std::move(wave));
    }
    const auto library =
        catalog.monstersFor(dnd5e::editionRuleText(dnd5e::defaultRulesetId(), "fightMonstersRuleset"));   // the list the tracker's own Add uses
    for (const auto& m : monsters) {
        const OrderedJson* record = nullptr;
        for (const OrderedJson* r : library) {
            if (r->value("id", std::string()) == m.monsterId) {
                record = r;
                break;
            }
        }
        Wave* wave = nullptr;
        for (auto& w : fight.waves)
            if (!m.wave.empty() && w.id == m.wave) wave = &w;
        const int count = std::clamp(m.count, 1, 20);
        for (int i = 0; i < count; ++i) {
            Combatant c;
            if (record) {
                c = monsterCombatant(*record);
            } else {
                c.name = m.monsterId;   // kept by its id: the fight still lists it, and an export still names it
                c.kind = "monster";
                c.refId = m.monsterId;
                c.hp = c.maxHp = 1;
                c.hideHp = true;
                c.note = "Not installed";
            }
            if (wave) wave->waiting.push_back(std::move(c));
            else fight.add(std::move(c));
        }
    }
    return fight;
}

namespace {
void countMonsters(const OrderedJson& list, const std::string& wave, std::vector<FightMonster>& out) {
    if (!list.is_array()) return;
    for (const auto& c : list) {
        if (!c.is_object() || textMember(c, "kind", "monster") != "monster") continue;   // no kind is a monster, as the tracker reads it (Encounter.cpp)
        const std::string id = textMember(c, "refId");
        if (id.empty()) continue;
        auto it = std::find_if(out.begin(), out.end(), [&](const FightMonster& m) { return m.monsterId == id && m.wave == wave; });
        if (it == out.end()) out.push_back({id, 1, wave});
        else ++it->count;
    }
}
} // namespace

std::vector<FightMonster> fightMonsters(const OrderedJson& encounter) {
    std::vector<FightMonster> out;
    if (!encounter.is_object()) return out;
    if (encounter.contains("combatants")) countMonsters(encounter["combatants"], std::string(), out);
    if (encounter.contains("waves") && encounter["waves"].is_array()) {
        for (const auto& w : encounter["waves"]) {
            if (w.is_object() && w.contains("waiting")) countMonsters(w["waiting"], textMember(w, "id"), out);
        }
    }
    return out;
}

std::vector<FightWave> fightWaves(const OrderedJson& encounter) {
    std::vector<FightWave> out;
    if (!encounter.is_object() || !encounter.contains("waves") || !encounter["waves"].is_array()) return out;
    for (const auto& w : encounter["waves"]) {
        if (!w.is_object()) continue;
        out.push_back(
            {textMember(w, "id"), textMember(w, "name"), textMember(w, "trigger", "manual"), intMember(w, "triggerRound", 0), textMember(w, "triggerNote")});
    }
    return out;
}

OrderedJson toPreparedEncounter(const SavedEncounter& fight, const std::string& campaignId) {
    OrderedJson combatants = OrderedJson::array();
    int n = 0;
    for (const auto& m : fightMonsters(fight.data)) {
        OrderedJson row = {{"id", "pc_" + std::to_string(++n)}, {"monsterId", m.monsterId}, {"quantity", m.count}, {"hpMode", "average"}};
        if (!m.wave.empty()) row["waveId"] = m.wave;
        combatants.push_back(row);
    }
    OrderedJson waves = OrderedJson::array();
    for (const auto& w : fightWaves(fight.data)) {
        OrderedJson row = {{"id", w.id}, {"name", w.name}, {"triggerKind", w.trigger}};
        if (w.trigger == "round" && w.triggerRound > 0) row["triggerRound"] = w.triggerRound;
        if (!w.triggerNote.empty()) row["triggerNote"] = w.triggerNote;
        waves.push_back(row);
    }
    OrderedJson e = OrderedJson::object();
    e["id"] = "enc_" + fight.id;
    e["campaignId"] = campaignId;
    e["name"] = fight.name;
    if (!fight.notes.empty()) e["dmNotes"] = fight.notes;
    e["tags"] = OrderedJson::array();
    e["status"] = "ready";
    e["combatants"] = combatants;
    e["groups"] = OrderedJson::array();
    e["waves"] = waves;
    e["environment"] = OrderedJson::array();
    e["rewards"] = OrderedJson::array();
    e["createdAt"] = fight.savedAt * 1000;
    e["updatedAt"] = fight.savedAt * 1000;
    return e;
}

std::string exportPreparedEncounter(const SavedEncounter& fight, const std::string& campaignId, int64_t nowMs) {
    OrderedJson file = OrderedJson::object();
    file["format"] = "grimoire-prepared-encounter";
    file["version"] = 1;
    file["exportedAt"] = nowMs;
    file["encounter"] = toPreparedEncounter(fight, campaignId);
    return file.dump(2);
}

} // namespace grimoire
