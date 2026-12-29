import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Adding to the fight: the characters kept on this computer and monsters from the library.
C.Popup {
    id: addDialog
    // what it uses from the page it sits in
    property var enc
    property string rulesetId: ""         // whose monsters it starts on
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 760
    height: Math.min(560, (C.Overlay.overlay ? C.Overlay.overlay.height : 560) - 40)
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property var kept: []
    readonly property var monsters: visible ? enc.findMonsters(searchField.text, editions.value) : []
    function openDialog() {
        searchField.text = ""
        kept = enc.keptCharacters()
        open()
    }
    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
    contentItem: RowLayout {
        spacing: Theme.space10
        ColumnLayout {
            Layout.fillWidth: false   // a layout fills by itself, and an empty list of characters then pushed the monsters off the dialog
            Layout.preferredWidth: 340
            Layout.fillHeight: true
            spacing: Theme.space5
            Text { textFormat: Text.PlainText; text: "Characters"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
            Label { visible: addDialog.kept.length === 0; text: "No characters are kept on this computer yet."; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: Theme.space3
                model: addDialog.kept
                delegate: Rectangle {
                    id: keptRow
                    required property var modelData
                    width: ListView.view.width
                    height: 48
                    radius: Theme.radiusLg
                    color: Theme.surface
                    border.color: Theme.surface
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.space6
                        anchors.rightMargin: Theme.space4
                        Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: keptRow.modelData.name + "  ·  level " + keptRow.modelData.level; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; elide: Text.ElideRight }
                        PushButton {
                            text: keptRow.modelData.inFight ? "In the fight" : "Add"
                            enabled: !keptRow.modelData.inFight
                            implicitHeight: 30
                            onClicked: { enc.addCharacter(keptRow.modelData.id); addDialog.kept = enc.keptCharacters() }
                        }
                    }
                }
            }
        }
        Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.border }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.space5
            Text { textFormat: Text.PlainText; text: "Monsters"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
            MonsterEditions { id: editions; rulesetId: addDialog.rulesetId }
            FieldInput {
                id: searchField
                objectName: "monsterSearch"
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                placeholderText: "Search the library"; placeholderTextColor: Theme.dim
                color: Theme.text; font.pixelSize: Theme.fontEmphasis; font.family: Theme.fontUi
                leftPadding: Theme.space6
                background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: searchField.activeFocus ? Theme.gold : Theme.border }
            }
            Label { objectName: "noMonsters"; visible: addDialog.monsters.length === 0; text: "No monsters found: search for another name, or pick the other edition."; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: Theme.space3
                model: addDialog.monsters
                delegate: Rectangle {
                    id: monsterRow
                    required property var modelData
                    width: ListView.view.width
                    height: 50
                    radius: Theme.radiusLg
                    color: Theme.surface
                    border.color: Theme.surface
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.space6
                        anchors.rightMargin: Theme.space4
                        spacing: Theme.space5
                        Text { textFormat: Text.PlainText; Layout.preferredWidth: 60; text: monsterRow.modelData.cr; color: Theme.gold; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: monsterRow.modelData.name; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium; elide: Text.ElideRight }
                            Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: monsterRow.modelData.stats; color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel; elide: Text.ElideRight }
                        }
                        PushButton { objectName: "addMonster"; text: "Add"; implicitHeight: 30; onClicked: enc.addMonster(monsterRow.modelData.id, 1) }
                        PushButton { text: "×4"; implicitHeight: 30; onClicked: enc.addMonster(monsterRow.modelData.id, 4) }
                    }
                }
            }
            PushButton { Layout.alignment: Qt.AlignRight; text: "Done"; primary: true; onClicked: addDialog.close() }
        }
    }
}
