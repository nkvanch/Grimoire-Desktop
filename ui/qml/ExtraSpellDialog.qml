import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// "+ Add an extra spell" (C21): kept open after a pick so a refusal (e.g. "already known") is visible, not silent.
C.Popup {
    id: extraSpellDialog
    // what it uses from the page it sits in
    property var builder
    // its parts the page reaches
    property alias extraSpellSearch: extraSpellSearch
    property var rows: []   // what the search found
    modal: true
    focus: true
    parent: C.Overlay.overlay
    anchors.centerIn: parent
    width: 460
    height: Math.min(700, (C.Overlay.overlay ? C.Overlay.overlay.height : 700) - 40)
    padding: Theme.space10
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
    contentItem: ColumnLayout {
        spacing: Theme.space6
        Text { textFormat: Text.PlainText; text: "Add an extra spell"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
        FieldInput {
            id: extraSpellSearch
            objectName: "extraSpellSearch"
            Layout.fillWidth: true
            Layout.preferredHeight: 38
            leftPadding: Theme.space6
            placeholderText: "Search by name"
            placeholderTextColor: Theme.dim
            color: Theme.text
            font.pixelSize: Theme.fontEmphasis
            font.family: Theme.fontUi
            background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: extraSpellSearch.activeFocus ? Theme.gold : Theme.border }
            onTextEdited: extraSpellDialog.rows = builder.character.spells.findSpells(text)
        }
        SpellFilterBar {
            id: extraSpellBar
            objectName: "extraSpellFilters"
            Layout.fillWidth: true
            showSearch: false
            character: builder.character
            spellIds: extraSpellDialog.rows.map(r => r.id)
        }
        SpellDetailDrawer { id: extraSpellDrawer; character: builder.character }
        Label { visible: builder.extraSpellError.length > 0; text: builder.extraSpellError; color: Theme.red; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
        Label {
            objectName: "extraSpellAdded"
            visible: builder.extraSpellAdded.length > 0 && builder.extraSpellError.length === 0
            text: "\u2713 " + builder.extraSpellAdded + " added. " + builder.chosenSpells.length + " spell" + (builder.chosenSpells.length === 1 ? "" : "s") + " in all."
            color: Theme.green; font.pixelSize: Theme.fontBodyLarge; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        ListView {
            id: extraSpellResults
            objectName: "extraSpellResults"
            model: extraSpellDialog.rows.filter(r => extraSpellBar.allows(r.id) && builder.takenSpellIds.indexOf(r.id) < 0)
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 0
            C.ScrollBar.vertical: C.ScrollBar {}
            delegate: Rectangle {
                id: spellRow
                required property var modelData
                width: ListView.view.width
                height: 40
                color: hover.containsMouse ? Theme.surface : "transparent"
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.space4
                    anchors.rightMargin: Theme.space4
                    spacing: Theme.space5
                    Label { text: spellRow.modelData.name; Layout.fillWidth: true; elide: Text.ElideRight }
                    Label { text: spellRow.modelData.level === 0 ? "Cantrip" : "Level " + spellRow.modelData.level; color: Theme.dim; font.pixelSize: Theme.fontBody }
                    PushButton {
                        objectName: "extraSpellDetails_" + spellRow.modelData.id
                        implicitHeight: 24
                        text: "Details"
                        onClicked: extraSpellDrawer.openFor(spellRow.modelData.id)
                    }
                }
                Tappable {
                    id: hover
                    anchors.fill: parent
                    z: -1
                    hoverEnabled: true
                    name: "Add " + spellRow.modelData.name
                    onClicked: builder.addExtraSpell(spellRow.modelData.id, spellRow.modelData.name)
                }
            }
        }
        PushButton { Layout.alignment: Qt.AlignHCenter; text: "Close"; onClicked: extraSpellDialog.close() }
    }
}
