import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// The three notes of the character: saved when the cursor leaves the box.
Card {
    id: root
    property var character
    implicitHeight: column.implicitHeight + 32

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.space8
        spacing: Theme.space6

        Label { text: "NOTES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }

        Repeater {
            model: [
                { field: "backstory", label: "Backstory", placeholder: "Write your character's backstory..." },
                { field: "sessionNotes", label: "Session notes", placeholder: "Notes from your current session..." },
                { field: "personalNotes", label: "Personal notes", placeholder: "Anything else..." }
            ]
            delegate: ColumnLayout {
                id: block
                required property var modelData
                Layout.fillWidth: true
                spacing: Theme.space2
                Label { text: block.modelData.label; color: Theme.muted; font.pixelSize: Theme.fontBody }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 96
                    color: Theme.field
                    radius: Theme.radiusLg
                    border.color: area.activeFocus ? Theme.gold : Theme.border
                    C.ScrollView {
                        anchors.fill: parent
                        anchors.margins: Theme.space1
                        FieldArea {
                            id: area
                            text: root.character.notes[block.modelData.field]
                            placeholderText: block.modelData.placeholder
                            placeholderTextColor: Theme.dim
                            color: Theme.text
                            font.pixelSize: Theme.fontBodyLarge
                            font.family: Theme.fontUi
                            wrapMode: TextEdit.Wrap
                            selectByMouse: true
                            background: null
                            onActiveFocusChanged: {
                                if (!activeFocus && text !== root.character.notes[block.modelData.field])
                                    root.character.setNote(block.modelData.field, text)
                            }
                        }
                    }
                }
            }
        }
    }
}
