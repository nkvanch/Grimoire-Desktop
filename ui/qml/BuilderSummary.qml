import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder's summary on the right: the character as it stands.
Rectangle {
    // what it uses from the page it sits in
    property var builder
    color: Qt.rgba(builder.classTint.r, builder.classTint.g, builder.classTint.b, 0.05)
    Rectangle { anchors.left: parent.left; width: 1; height: parent.height; color: Theme.border }
    Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 4; color: builder.classTint }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.space9
        anchors.topMargin: Theme.space11
        spacing: Theme.space6

        Label { text: "YOUR CHARACTER"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1.4; font.weight: Font.DemiBold }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space6
            Avatar { size: 54; label: builder.charName.trim().length > 0 ? builder.charName : "?"; tint: builder.classTint }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.space1
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    text: builder.charName.trim().length > 0 ? builder.charName.trim() : "Unnamed"
                    color: builder.charName.trim().length > 0 ? Theme.text : Theme.dim
                    font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                Label {
                    Layout.fillWidth: true
                    text: (builder.raceId.length > 0 ? builder.nameIn(builder.options.species, builder.raceId) : "?") + " "
                          + (builder.classId.length > 0 ? builder.nameIn(builder.options.classes, builder.classId) : "?") + " " + builder.level
                    color: builder.classTint; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight
                }
                Label {
                    Layout.fillWidth: true
                    text: builder.backgroundId.length > 0 ? builder.nameIn(builder.options.backgrounds, builder.backgroundId) + " background" : ""
                    color: Theme.muted; font.pixelSize: Theme.fontBody; elide: Text.ElideRight
                }
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 3
            columnSpacing: Theme.space4
            rowSpacing: Theme.space4
            Repeater {
                model: builder.abilities
                delegate: Rectangle {
                    id: mini
                    required property string modelData
                    readonly property color tint: Theme.abilityColor(modelData)
                    Layout.fillWidth: true
                    Layout.preferredHeight: 58
                    radius: Theme.radiusXl
                    color: Qt.rgba(tint.r, tint.g, tint.b, 0.12)
                    border.color: Qt.rgba(tint.r, tint.g, tint.b, 0.45)
                    Column {
                        anchors.centerIn: parent
                        spacing: 0
                        Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter; text: mini.modelData.toUpperCase(); color: mini.tint; font.family: Theme.fontUi; font.pixelSize: Theme.fontFine; font.letterSpacing: 1 }
                        Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter; text: builder.scores[mini.modelData]; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontTitle }
                        Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter; text: builder.modText(builder.scores[mini.modelData]); color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: Theme.fontLabel }
                    }
                }
            }
        }

        // what follows from it: hit points and the die, in the die's colour
        Rectangle {
            id: dieBox
            readonly property color dieTint: Theme.hitDieColor(builder.chosenClass ? builder.chosenClass.hitDie : 0)
            Layout.fillWidth: true
            Layout.preferredHeight: 64
            radius: Theme.radiusXl
            color: Qt.rgba(dieTint.r, dieTint.g, dieTint.b, 0.12)
            border.color: Qt.rgba(dieTint.r, dieTint.g, dieTint.b, 0.5)
            RowLayout {
                anchors.fill: parent
                anchors.margins: Theme.space6
                spacing: Theme.space8
                ColumnLayout {
                    spacing: 0
                    Label { text: "HIT POINTS (ABOUT)"; color: dieBox.dieTint; font.pixelSize: Theme.fontFine; font.letterSpacing: 1 }
                    Text { textFormat: Text.PlainText; text: builder.hpEstimate > 0 ? builder.hpEstimate : "—"; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontHeadline }
                }
                ColumnLayout {
                    spacing: 0
                    Label { text: "HIT DIE"; color: dieBox.dieTint; font.pixelSize: Theme.fontFine; font.letterSpacing: 1 }
                    Text { textFormat: Text.PlainText; text: builder.chosenClass && builder.chosenClass.hitDie > 0 ? "d" + builder.chosenClass.hitDie : "—"; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontHeadline }
                }
                Item { Layout.fillWidth: true }
            }
        }

        // the decisions, by group
        ColumnLayout {
            visible: builder.hasDraft
            Layout.fillWidth: true
            spacing: Theme.space2
            Label { text: "DECISIONS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1.2; font.weight: Font.DemiBold }
            Repeater {
                model: builder.choiceSteps
                delegate: Rectangle {
                    id: dec
                    required property var modelData
                    readonly property int total: builder.groupTotal(modelData.group)
                    readonly property int done: builder.groupDone(modelData.group)
                    visible: total > 0
                    Layout.fillWidth: true
                    implicitHeight: 30
                    radius: Theme.radiusLg
                    color: Qt.rgba(modelData.tint.r, modelData.tint.g, modelData.tint.b, decArea.containsMouse ? 0.2 : 0.1)
                    border.color: Qt.rgba(modelData.tint.r, modelData.tint.g, modelData.tint.b, 0.4)
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.space5
                        anchors.rightMargin: Theme.space5
                        Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: dec.modelData.label; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                        Text { textFormat: Text.PlainText; text: dec.done === dec.total ? "✓" : dec.done + "/" + dec.total; color: dec.done === dec.total ? Theme.green : dec.modelData.tint; font.family: Theme.fontMono; font.pixelSize: Theme.fontBody }
                    }
                    Tappable { id: decArea; anchors.fill: parent; hoverEnabled: true; name: dec.modelData.label; onClicked: builder.goTo(dec.modelData.id) }
                }
            }
        }

        Item { Layout.fillHeight: true }

        Label {
            visible: !builder.ready
            Layout.fillWidth: true
            text: builder.charName.trim().length === 0 ? "Give the character a name to create it." : "Finish species, class, background and scores to create it."
            color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        Label {
            visible: builder.ready && builder.hasDraft && builder.choicesLeft > 0
            Layout.fillWidth: true
            text: builder.choicesLeft + " choice" + (builder.choicesLeft === 1 ? "" : "s") + " left. You can create now and finish them on the sheet."
            color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        PushButton {
            Layout.fillWidth: true
            implicitHeight: 46
            text: "Create character"
            enabled: builder.ready
            background: Rectangle { radius: Theme.radiusXl; color: builder.classTint; opacity: parent.enabled ? 1 : 0.35 }
            contentItem: Text { textFormat: Text.PlainText; text: parent.text; color: Theme.inkOnAccent; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.DemiBold; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
            onClicked: builder.create()
        }
    }
}
