import QtQuick
import QtQuick.Layouts
import Grimoire

// The ability scores a species or a background lets the player raise: one of the ways it offers ("+2 and +1", "+1 to three"), then the abilities in order.
ColumnLayout {
    id: root
    property var asked: null                                // {prompt, abilities, ways} from core; null when nothing is asked
    property var answer: ({ way: 0, abilities: [] })
    signal answered(var answer)
    readonly property var amounts: asked ? asked.ways[answer.way] : []
    visible: !!asked
    Layout.fillWidth: true
    spacing: Theme.space3

    function wayLabel(way) { return way[0] === 2 ? "+2 and +1" : "+1 to " + (way.length === 3 ? "three" : "two") }
    // a pick more than there is room for takes the place of the last one
    function toggle(id) {
        const had = answer.abilities
        answered({ way: answer.way, abilities: had.indexOf(id) >= 0 ? had.filter(a => a !== id) : had.slice(0, amounts.length - 1).concat([id]) })
    }

    Label {
        Layout.fillWidth: true
        text: root.asked ? root.asked.prompt : ""
        color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
    }
    Chips {
        objectName: "abilityWays"
        visible: !!root.asked && root.asked.ways.length > 1
        label: "How"
        options: root.asked ? root.asked.ways.map((way, i) => ({ id: String(i), label: root.wayLabel(way) })) : []
        value: String(root.answer.way)
        onPicked: id => root.answered({ way: Number(id), abilities: [] })
    }
    Chips {
        objectName: "abilityPicks"
        Layout.fillWidth: true; pills: true; multi: true
        label: "Abilities to raise"
        options: root.asked ? root.asked.abilities.map(a => {
            const at = root.answer.abilities.indexOf(a)
            return { id: a, label: a.toUpperCase() + (at >= 0 ? " +" + root.amounts[at] : ""), color: Theme.abilityColor(a) }
        }) : []
        value: root.answer.abilities
        onPicked: id => root.toggle(id)
    }
}
