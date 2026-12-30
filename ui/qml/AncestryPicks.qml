import QtQuick
import QtQuick.Layouts
import Grimoire

// The ancestry a species lets the player choose (a dragonborn's dragon, an elf's lineage), with what the picked one brings.
ColumnLayout {
    id: root
    property var asked: null                                // {prompt, options} from core; null when nothing is asked
    property string value: ""
    signal picked(string id)
    readonly property var chosen: asked ? asked.options.find(o => o.id === value) : undefined
    visible: !!asked
    Layout.fillWidth: true
    spacing: Theme.space3
    Label {
        Layout.fillWidth: true
        text: root.asked ? root.asked.prompt : ""
        color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
    }
    Chips {
        objectName: "ancestryChips"
        Layout.fillWidth: true; pills: true
        label: "Ancestry"
        options: root.asked ? root.asked.options.map(o => ({ id: o.id, label: o.name })) : []
        value: root.value
        onPicked: id => root.picked(id)
    }
    Label {
        visible: text.length > 0
        Layout.fillWidth: true
        text: root.chosen ? root.chosen.text : ""
        color: Theme.muted; wrapMode: Text.Wrap; elide: Text.ElideNone
    }
}
