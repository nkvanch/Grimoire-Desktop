import QtQuick
import QtQuick.Layouts
import Grimoire

// The skills list: each skill's bonus as the engine states it, with training and any advantage. Click a skill to roll it,
// right-click to see why its bonus is what it is (G05).
Card {
    id: root
    property var character
    signal explainRequested(string stat, string label)
    implicitHeight: column.implicitHeight + 32

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.space8
        spacing: Theme.space4

        RowLayout {
            Layout.fillWidth: true
            Label { text: "SKILLS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.fillWidth: true }
            Label { text: "Click to roll, right-click to explain"; color: Theme.dim; font.pixelSize: Theme.fontLabel }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: width >= 400 ? 2 : 1   // one list when two would cut the names short
            columnSpacing: Theme.space10
            rowSpacing: 0
            Repeater {
                model: root.character.skills
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredWidth: 100
                    implicitHeight: 30
                    color: hover.containsMouse ? Theme.surfaceHigh : "transparent"
                    radius: Theme.radiusMd
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.space3
                        anchors.rightMargin: Theme.space3
                        spacing: Theme.space4
                        // trained: filled; expertise: a star; neither: an empty ring
                        Rectangle {
                            Layout.preferredWidth: 10
                            Layout.preferredHeight: 10
                            radius: Theme.radiusFull
                            color: row.modelData.trained || row.modelData.expertise ? Theme.gold : "transparent"
                            border.width: 1
                            border.color: row.modelData.trained || row.modelData.expertise ? Theme.gold : Theme.dim
                        }
                        Label {
                            Layout.fillWidth: true
                            text: row.modelData.name + (row.modelData.expertise ? "  ★" : "")
                            color: row.modelData.trained || row.modelData.expertise ? Theme.text : Theme.muted
                            elide: Text.ElideRight
                        }
                        Label {
                            visible: row.modelData.state !== "straight"
                            text: row.modelData.state === "advantage" ? "ADV" : "DIS"
                            color: row.modelData.state === "advantage" ? Theme.green : Theme.red
                            font.pixelSize: Theme.fontFine
                            font.letterSpacing: 1
                        }
                        Label { text: row.modelData.ability; color: Theme.dim; font.pixelSize: Theme.fontFine; font.letterSpacing: 1 }
                        Text {
                            textFormat: Text.PlainText
                            text: row.modelData.bonus
                            color: Theme.text
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.fontEmphasis
                            Layout.preferredWidth: 30
                            horizontalAlignment: Text.AlignRight
                        }
                    }
                    Tappable {
                        id: hover
                        anchors.fill: parent
                        hoverEnabled: true
                        name: "Roll " + row.modelData.name + ", " + row.modelData.bonus
                        description: "The menu key or a right click explains the number"
                        secondaryEnabled: true
                        onClicked: root.character.play.rollSkill(row.modelData.id)
                        onSecondaryClicked: root.explainRequested(row.modelData.id, row.modelData.name)
                    }
                }
            }
        }
    }
}
