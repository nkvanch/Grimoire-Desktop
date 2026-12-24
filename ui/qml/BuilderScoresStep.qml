import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder's ability scores step: the ways of making them, and six tiles.
ColumnLayout {
    // what it uses from the page it sits in
    property var builder
    visible: builder.stepId === "scores"
    spacing: Theme.space6
    RowLayout {
        Layout.fillWidth: true
        Chips {
            objectName: "scoreMethodChips"
            Layout.fillWidth: true
            Layout.maximumWidth: segmentWidth * options.length
            options: [{ id: "standard", label: "Standard array" }, { id: "pointbuy", label: "Point buy" }, { id: "manual", label: "Manual" }, { id: "roll", label: "Roll (4d6)" }]
            value: builder.method
            onPicked: (id) => { builder.setMethod(id) }
        }
        Item { Layout.fillWidth: true }
        Label {
            visible: builder.pointsUnspent
            objectName: "pointBuyLeft"
            text: builder.pointBuyState.remaining + " points left to spend"
            color: Theme.gold
            font.pixelSize: Theme.fontBodyLarge
        }
        Label {
            visible: builder.method === "pointbuy"
            objectName: "pointBuyBudget"
            text: builder.pointsSpent + " / " + builder.pointBuy.budget + " points"
            color: builder.pointBuyState.remaining < 0 ? Theme.red : Theme.muted
            font.pixelSize: Theme.fontBodyLarge
        }
    }
    // rolling: four six-sided dice, the lowest dropped, six times; a result is picked and then the ability that gets it
    ColumnLayout {
        visible: builder.method === "roll"
        Layout.fillWidth: true
        spacing: Theme.space4
        RowLayout {
            spacing: Theme.space6
            PushButton { objectName: "rollScores"; text: builder.rolled.length === 6 ? "Roll again" : "Roll scores"; primary: builder.rolled.length !== 6; onClicked: builder.rollScores() }
            Label {
                Layout.fillWidth: true
                text: builder.rolled.length === 6 ? "Pick a result, then the ability that gets it. Rolling again throws these away." : "Four dice, the lowest dropped, six times."
                color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
        }
        Flow {
            visible: builder.rolled.length === 6
            Layout.fillWidth: true
            spacing: Theme.space4
            Repeater {
                model: builder.rolled
                delegate: Rectangle {
                    id: result
                    required property int modelData
                    required property int index
                    objectName: "rolledResult_" + index
                    readonly property bool picked: builder.rollPick === index
                    width: 56; height: 50; radius: Theme.radiusLg
                    color: picked ? Qt.alpha(Theme.gold, 0.25) : Theme.surface
                    border.color: picked ? Theme.gold : Theme.border
                    border.width: picked ? 2 : 1
                    Column {
                        anchors.centerIn: parent
                        spacing: Theme.hairline
                        Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter; text: result.modelData; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge }
                        // which ability holds it now
                        Text {
                            textFormat: Text.PlainText
                            anchors.horizontalCenter: parent.horizontalCenter
                            color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold
                            text: { for (const a of builder.abilities) if (builder.rollOrder[a] === result.index) return a.toUpperCase(); return "" }
                        }
                    }
                    Tappable { anchors.fill: parent; name: "Roll " + (result.index + 1) + ": " + result.modelData; onClicked: builder.pickRolled(result.index) }
                }
            }
        }
    }
    GridLayout {
        Layout.fillWidth: true
        columns: width > 640 ? 3 : 2
        columnSpacing: Theme.space6
        rowSpacing: Theme.space6
        Repeater {
            model: builder.abilities
            delegate: Rectangle {
                id: tile
                required property string modelData
                objectName: "scoreTile_" + modelData
                readonly property color tint: Theme.abilityColor(modelData)
                Layout.fillWidth: true
                Layout.preferredHeight: builder.method === "standard" ? 150 : 132
                radius: Theme.radius2xl
                color: Qt.rgba(tint.r, tint.g, tint.b, 0.10)
                border.color: builder.method === "roll" && builder.rollPick >= 0 ? tint : Qt.rgba(tint.r, tint.g, tint.b, 0.5)
                // rolling: with a result picked, this ability takes it
                Tappable { anchors.fill: parent; enabled: builder.method === "roll"; name: "Give the picked roll to " + builder.abilityNames[tile.modelData]; ringRadius: 12; cursorShape: builder.rollPick >= 0 ? Qt.PointingHandCursor : Qt.ArrowCursor; onClicked: builder.giveRoll(tile.modelData) }
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.space6
                    spacing: Theme.space2
                    Label { Layout.alignment: Qt.AlignHCenter; text: builder.abilityNames[tile.modelData]; color: tile.tint; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: Theme.space5
                        Text { textFormat: Text.PlainText; visible: builder.method !== "manual"; text: builder.scores[tile.modelData]; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHero }
                        // Manual: the score can be typed as well as stepped (asked 2026-11-19); kept to 3 and the table's cap when the typing ends
                        FieldInput {
                            id: scoreField
                            objectName: "scoreField_" + tile.modelData
                            visible: builder.method === "manual"
                            Layout.preferredWidth: 64
                            Layout.preferredHeight: 48
                            text: String(builder.scores[tile.modelData])
                            color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontDisplay
                            horizontalAlignment: Text.AlignHCenter
                            selectByMouse: true
                            validator: IntValidator { bottom: 0; top: 99 }
                            background: Rectangle { color: Theme.surface; radius: Theme.radiusLg; border.color: scoreField.activeFocus ? tile.tint : Theme.border }
                            Accessible.name: builder.abilityNames[tile.modelData] + " score"
                            onEditingFinished: builder.setScore(tile.modelData, parseInt(text))
                        }
                        Text { textFormat: Text.PlainText; text: builder.modText(builder.scores[tile.modelData]); color: tile.tint; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitle; Layout.alignment: Qt.AlignVCenter }
                    }
                    Flow {
                        visible: builder.method === "standard"
                        Layout.alignment: Qt.AlignHCenter
                        Layout.fillWidth: true
                        spacing: Theme.space2
                        Repeater {
                            model: builder.standardArray
                            delegate: Rectangle {
                                required property int modelData
                                readonly property bool on: builder.scores[tile.modelData] === modelData
                                width: 34; height: 26; radius: Theme.radiusMd
                                color: on ? Qt.rgba(tile.tint.r, tile.tint.g, tile.tint.b, 0.3) : Theme.surface
                                border.color: on ? tile.tint : Theme.border
                                Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: parent.modelData; color: parent.on ? Theme.text : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                                Tappable { anchors.fill: parent; name: "Give " + parent.modelData + " to " + builder.abilityNames[tile.modelData]; checkable: true; checked: parent.on; ringRadius: 6; onClicked: builder.giveValue(tile.modelData, parent.modelData) }
                            }
                        }
                    }
                    RowLayout {
                        visible: builder.method !== "standard" && builder.method !== "roll"
                        Layout.alignment: Qt.AlignHCenter
                        spacing: Theme.space5
                        PushButton { text: "−"; implicitWidth: 36; implicitHeight: 30; onClicked: builder.bump(tile.modelData, -1) }
                        PushButton { text: "+"; implicitWidth: 36; implicitHeight: 30; onClicked: builder.bump(tile.modelData, 1) }
                    }
                }
            }
        }
    }
}
