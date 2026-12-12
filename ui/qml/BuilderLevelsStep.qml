import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder's levels step: what each level gave, and the rolls for a table that rolls its hit points (CRE-01).
ColumnLayout {
    // what it uses from the page it sits in
    property var builder
    visible: builder.stepId === "levels"
    spacing: Theme.space5
    RowLayout {
        visible: builder.rollsHitPoints
        Layout.fillWidth: true
        spacing: Theme.space6
        PushButton { objectName: "rollAllHitPoints"; text: builder.rollsComplete ? "Roll again" : "Roll every level"; primary: !builder.rollsComplete; onClicked: builder.rollAllHitPoints() }
        Label {
            Layout.fillWidth: true
            text: builder.rollsComplete ? "Rolled. Change a number to use what you really rolled." : "Until every level has a roll, the character is made with the average."
            color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
    }
    Repeater {
        model: builder.levelNumbers
        delegate: Rectangle {
            id: levelRow
            required property int modelData
            readonly property var info: builder.levelPlan.length >= modelData ? builder.levelPlan[modelData - 1] : null
            objectName: "levelRow_" + modelData
            Layout.fillWidth: true
            implicitHeight: levelColumn.implicitHeight + 20
            radius: Theme.radiusXl
            color: Theme.surface
            border.color: Theme.border
            ColumnLayout {
                id: levelColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Theme.space6
                spacing: Theme.space2
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space5
                    Text { textFormat: Text.PlainText; text: "Level " + levelRow.modelData; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontEmphasis; font.weight: Font.DemiBold }
                    Label {
                        Layout.fillWidth: true
                        text: levelRow.info ? builder.nameIn(builder.options.classes, levelRow.info.classId) + " " + levelRow.info.classLevel : ""
                        color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight
                    }
                    Label {
                        text: levelRow.info ? "+" + levelRow.info.hitPoints + " hit points" + (levelRow.modelData === 1 ? " (the whole die)" : "") : ""
                        color: Theme.green; font.pixelSize: Theme.fontBodyLarge
                    }
                }
                Label {
                    visible: levelRow.info !== null && levelRow.info.features.length > 0
                    Layout.fillWidth: true
                    text: levelRow.info ? levelRow.info.features.join(", ") : ""
                    color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
                Label {
                    visible: levelRow.info !== null && levelRow.info.choices.length > 0
                    Layout.fillWidth: true
                    text: levelRow.info ? "To choose: " + levelRow.info.choices.join("   •   ") : ""
                    color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
                // a table that rolls: the die of this level, rolled for the person or typed in (a number on the die; the first level has none)
                RowLayout {
                    visible: builder.rollsHitPoints && levelRow.modelData > 1
                    spacing: Theme.space4
                    Label { text: "Rolled (d" + builder.dieOf(builder.classOfLevel(levelRow.modelData)) + ")"; color: Theme.dim; font.pixelSize: Theme.fontBody }
                    FieldInput {
                        objectName: "hpRoll_" + levelRow.modelData
                        Layout.preferredWidth: 64
                        implicitHeight: 30
                        horizontalAlignment: TextInput.AlignHCenter
                        color: Theme.text
                        font.pixelSize: Theme.fontEmphasis
                        inputMethodHints: Qt.ImhDigitsOnly
                        validator: IntValidator { bottom: 1; top: 99 }
                        text: builder.hpRollText(levelRow.modelData)
                        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radiusMd; border.color: parent.activeFocus ? Theme.gold : Theme.border }
                        onEditingFinished: { builder.setHpRoll(levelRow.modelData, text); text = builder.hpRollText(levelRow.modelData) }   // what was not taken is not left showing
                    }
                    PushButton { text: "Roll"; implicitHeight: 28; onClicked: builder.rollHitPointsFor(levelRow.modelData) }
                }
            }
        }
    }
}
