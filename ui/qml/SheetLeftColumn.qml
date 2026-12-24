import QtQuick
import QtQuick.Layouts
import Grimoire

// The sheet's left column: the scores, the skills, why the AC is what it is, and the passives.
ColumnLayout {
    id: leftColumn
    objectName: "leftColumn"
    // what it uses from the page it sits in
    property var auditDialog
    property var character
    property var root
    // its parts the page reaches
    property alias skillsCard: skillsCard
    width: root.leftWidth
    spacing: Theme.space7

    // the scores scroll with the rest of the column (asked 2026-11-19; they were pinned to its top before)
    GridLayout {
        id: abilitiesGrid
        objectName: "abilitiesColumn"
        Layout.fillWidth: true
        columns: 3
        columnSpacing: Theme.space5
        rowSpacing: Theme.space5
        Repeater {
            model: character.abilities
            delegate: Card {
                id: tile
                required property var modelData
                Layout.fillWidth: true
                Layout.preferredHeight: 100
                color: whyMod.pressed ? Theme.surfaceHigh : Theme.surface
                border.color: Theme.surface
                Column {
                    anchors.centerIn: parent
                    Label { anchors.horizontalCenter: parent.horizontalCenter; text: tile.modelData.abbr; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.Bold }
                    Text {
                        textFormat: Text.PlainText
                        anchors.horizontalCenter: parent.horizontalCenter; text: tile.modelData.mod; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontDisplayLarge
                        lineHeight: 0.95
                        Tappable { id: whyMod; anchors.fill: parent; anchors.margins: -Theme.space4; anchors.bottomMargin: 0; name: "Why " + tile.modelData.abbr + " is " + tile.modelData.mod; onClicked: auditDialog.openFor(tile.modelData.abbr.toLowerCase(), tile.modelData.abbr) }
                    }
                    Text {
                        textFormat: Text.PlainText
                        anchors.horizontalCenter: parent.horizontalCenter; text: tile.modelData.score + "  save " + tile.modelData.save; color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody
                        Tappable { anchors.fill: parent; anchors.margins: -Theme.space2; anchors.topMargin: 0; name: "Why the " + tile.modelData.abbr + " save is " + tile.modelData.save; onClicked: auditDialog.openFor("save_" + tile.modelData.abbr.toLowerCase(), tile.modelData.abbr + " save") }
                    }
                }
            }
        }
    }

    SheetSkills {
        id: skillsCard
        objectName: "sheetSkills"
        Layout.fillWidth: true
        Layout.preferredHeight: implicitHeight
        character: leftColumn.character
        onExplainRequested: (stat, label) => auditDialog.openFor(stat, label)
    }

    // explanation
    Card {
        Layout.fillWidth: true
        Layout.alignment: Qt.AlignTop
        Layout.preferredHeight: explain.implicitHeight + 32
        ColumnLayout {
            id: explain
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Theme.space8
            spacing: Theme.space5
            SectionTitle { text: "Why is my AC " + character.armorClass + "?" }
            Repeater {
                model: character.acBreakdown
                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    Label { text: modelData.label; color: Theme.muted; Layout.fillWidth: true }
                    Text { textFormat: Text.PlainText; text: modelData.value; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis }
                }
            }
        }
    }

    // passive scores and spellcasting numbers (not shown on the sheet at all before this, not just unexplained)
    Card {
        objectName: "passivesCard"
        visible: character.loaded
        Layout.fillWidth: true
        Layout.alignment: Qt.AlignTop
        Layout.preferredHeight: passivesColumn.implicitHeight + 32
        ColumnLayout {
            id: passivesColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Theme.space8
            spacing: Theme.space5
            SectionTitle { text: "Passives & spellcasting" }
            Repeater {
                model: [
                    { label: "Passive Perception", stat: "passivePerception", value: character.passives.perception },
                    { label: "Passive Investigation", stat: "passiveInvestigation", value: character.passives.investigation },
                    { label: "Passive Insight", stat: "passiveInsight", value: character.passives.insight },
                    { label: "Spell Save DC", stat: "spellSaveDC", value: character.spells.spellSaveDC },
                    { label: "Spell Attack Bonus", stat: "spellAttackBonus", value: character.spells.spellAttackBonus },
                    { label: "Ki Save DC", stat: "kiSaveDC", value: character.kiSaveDC },
                ].filter(row => row.value !== null && row.value !== undefined)
                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    Label { text: modelData.label; color: Theme.muted; Layout.fillWidth: true }
                    Text {
                        textFormat: Text.PlainText
                        text: String(modelData.value); color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis
                        Tappable { anchors.fill: parent; anchors.margins: -Theme.space3; name: "Why " + modelData.label + " is " + modelData.value; onClicked: auditDialog.openFor(modelData.stat, modelData.label) }
                    }
                }
            }
        }
    }
}
