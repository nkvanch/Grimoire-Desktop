import QtQuick
import Grimoire

// Whose monsters a list shows: those of the rules it is opened for (the default edition's when no edition here has them), until the person picks another.
Chips {
    property string rulesetId: ""
    property string chosen: ""
    objectName: "monsterEdition"
    label: "Edition"
    options: Rulesets.playable().map(r => ({ id: r.id, label: r.label }))
    value: chosen || (options.some(o => o.id === rulesetId) ? rulesetId : Rulesets.defaultId())
    onRulesetIdChanged: chosen = ""
    onPicked: id => chosen = id
}
