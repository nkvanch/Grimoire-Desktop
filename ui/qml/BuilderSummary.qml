import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// The builder's summary on the right: the character as it stands.
Rectangle {
    // what it uses from the page it sits in
    property var builder
    color: Theme.chrome

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.space9
        anchors.topMargin: Theme.space11
        spacing: Theme.space6

        // a low window scrolls the character; Create stays in view beneath it
        C.ScrollView {
            id: summaryScroll
            objectName: "summaryScroll"
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true
            C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

            ColumnLayout {
                width: summaryScroll.availableWidth
                spacing: Theme.space6

                SectionTitle { text: "Your character" }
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
                            wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight
                        }
                        Label {
                            Layout.fillWidth: true
                            text: (builder.raceId.length > 0 ? builder.nameIn(builder.options.species, builder.raceId) : "?") + " "
                                  + (builder.classId.length > 0 ? builder.nameIn(builder.options.classes, builder.classId) : "?") + " " + builder.level
                            color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight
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
                        delegate: Card {
                            id: mini
                            required property string modelData
                            Layout.fillWidth: true
                            Layout.preferredHeight: 66
                            border.color: Theme.surface
                            Column {
                                anchors.centerIn: parent
                                spacing: 0
                                Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter; text: mini.modelData.toUpperCase(); color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold }
                                Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter; text: builder.totalScores[mini.modelData]; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge }
                                Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter; text: builder.modText(builder.totalScores[mini.modelData]); color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel }
                            }
                        }
                    }
                }

                // what follows from it: the hit points and the die they come from
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space6
                    HitDie { size: 72; value: Math.max(0, builder.hpEstimate); maximum: value }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Theme.space1
                        Label { text: "hit points, about"; color: Theme.muted }
                        Label { visible: !!builder.chosenClass && builder.chosenClass.hitDie > 0; text: visible ? "d" + builder.chosenClass.hitDie + " hit die" : ""; color: Theme.muted }
                    }
                }

                // the decisions, by group
                ColumnLayout {
                    visible: builder.hasDraft
                    Layout.fillWidth: true
                    spacing: Theme.space2
                    SectionTitle { text: "Decisions" }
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
                            color: decArea.containsMouse ? Theme.surfaceHigh : Theme.surface
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Theme.space5
                                anchors.rightMargin: Theme.space5
                                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: dec.modelData.label; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                                Text { textFormat: Text.PlainText; text: dec.done === dec.total ? "✓" : dec.done + "/" + dec.total; color: dec.done === dec.total ? Theme.green : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                            }
                            Tappable { id: decArea; anchors.fill: parent; hoverEnabled: true; name: dec.modelData.label; onClicked: builder.goTo(dec.modelData.id) }
                        }
                    }
                }
            }
        }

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
            primary: true
            onClicked: builder.create()
        }
    }
}
