import QtQuick
import QtQuick.Layouts
import Grimoire

// The spells the character has, on the builder's spells step, with their own small filter.
ColumnLayout {
    objectName: "chosenSpells"
    // what it uses from the page it sits in
    property var builder
    visible: builder.currentStep.id === "spells" && builder.character.spells.canCast
    spacing: Theme.space3
    Label { text: "Spells chosen (" + builder.chosenSpells.length + ")"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Label {
        visible: builder.chosenSpells.length === 0
        text: "None yet: the picks above, or + Add an extra spell, put them here."
        color: Theme.dim; font.pixelSize: Theme.fontBody
    }
    // its own small filter (a name and a level), apart from the remembered filters of the lists spells are picked from
    RowLayout {
        visible: builder.chosenSpells.length > 0
        Layout.fillWidth: true
        spacing: Theme.space5
        FieldInput {
            id: chosenSpellSearch
            objectName: "chosenSpellSearch"
            Layout.preferredWidth: 220
            Layout.preferredHeight: 32
            leftPadding: Theme.space5
            placeholderText: "Search the chosen spells"
            placeholderTextColor: Theme.dim
            color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontUi
            background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: chosenSpellSearch.activeFocus ? Theme.gold : Theme.border }
        }
        Chips {
            id: chosenSpellLevel
            objectName: "chosenSpellLevel"
            Layout.fillWidth: true
            pills: true
            value: "all"
            options: [{ id: "all", label: "All" }].concat([...new Set(builder.chosenSpells.map(s => s.level))].sort((a, b) => a - b)
                                                          .map(l => ({ id: String(l), label: l === 0 ? "Cantrips" : "Level " + l })))
            onPicked: id => value = id
        }
    }
    SpellDetailDrawer { id: chosenSpellDrawer; character: builder.character }
    Flow {
        Layout.fillWidth: true
        spacing: Theme.space3
        Repeater {
            model: builder.chosenSpells.filter(s => (chosenSpellLevel.value === "all" || String(s.level) === chosenSpellLevel.value)
                                                 && s.name.toLowerCase().indexOf(chosenSpellSearch.text.trim().toLowerCase()) >= 0)
            delegate: Rectangle {
                id: chosenChip
                required property var modelData
                objectName: "chosenSpell_" + modelData.id
                width: chosenText.implicitWidth + 20
                height: 28
                radius: Theme.radiusMd
                color: Theme.surface
                border.color: Theme.border
                Text {
                    textFormat: Text.PlainText
                    id: chosenText
                    anchors.centerIn: parent
                    text: (chosenChip.modelData.level === 0 ? "C" : String(chosenChip.modelData.level)) + "  " + chosenChip.modelData.name
                    color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge
                }
                Tappable { anchors.fill: parent; name: "Read " + chosenChip.modelData.name; ringRadius: 14; onClicked: chosenSpellDrawer.openFor(chosenChip.modelData.id) }
            }
        }
    }
}
