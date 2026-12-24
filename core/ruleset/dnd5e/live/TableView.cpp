#include "core/ruleset/dnd5e/live/TableView.h"
#include "core/ruleset/dnd5e/live/SessionHost.h"

namespace grimoire {

namespace {

std::string shownHitPoints(const OrderedJson& combatant) {
    if (const OrderedJson* exact = objectMember(combatant, "exactHp"))
        return std::to_string(intMember(*exact, "current")) + " / " + std::to_string(intMember(*exact, "max"));
    const std::string state = textMember(combatant, "hpState");
    return state == "down" ? "Down" : state == "bloodied" ? "Bloodied" : state == "healthy" ? "Healthy" : "";
}

}   // namespace

TableView tableViewOf(const Encounter& encounter, const MonsterVisibility& policy) {
    TableView out;
    out.round = encounter.round;
    if (encounter.combatants.empty()) return out;

    SessionHost::Options options;
    options.sessionId = "table";
    SessionHost room(std::move(options));
    room.registerLocalHost("dm", "DM", {"dm"});
    room.registerLocalHost("table", "Table", {"player"});
    Encounter fight = encounter;
    fight.round = 1;   // the round is said above; the room would take every turn of a long fight one by one to reach it
    for (const auto& op : encounterOps(fight, room.state(), policy)) room.localOp("dm", op);

    const OrderedJson view = room.projectState("table");
    for (const auto& live : objectOrEmpty(view, "encounters")) {
        for (const auto& c : arrayOrEmpty(live, "combatants")) {
            TableRow row;
            row.name = textMember(c, "name");
            row.hp = shownHitPoints(c);
            if (const int ac = intMember(c, "ac"); ac > 0) row.ac = std::to_string(ac);
            for (const auto& condition : arrayOrEmpty(c, "conditions")) {
                if (condition.is_string()) row.conditions += (row.conditions.empty() ? "" : ", ") + condition.get<std::string>();
            }
            row.active = textMember(c, "id") == encounter.activeId && !encounter.activeId.empty();
            out.rows.push_back(row);
        }
    }
    return out;
}

}   // namespace grimoire
