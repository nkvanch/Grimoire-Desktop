import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// The builder's steps on the left: where the character is, and Start over.
Rectangle {
    // what it uses from the page it sits in
    property var builder
    color: Theme.chrome
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.space7
        spacing: Theme.space1
        Text { textFormat: Text.PlainText; text: "Builder"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadline; font.weight: Font.DemiBold }
        Label { text: "Nothing is kept until you press Create."; color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone; Layout.fillWidth: true; Layout.bottomMargin: Theme.space4 }
        C.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true
            C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff
            ColumnLayout {
                width: parent.width
                spacing: Theme.space1
                Repeater {
                    model: builder.steps
                    delegate: Rectangle {
                        id: stepRow
                        required property var modelData
                        required property int index
                        readonly property bool on: builder.stepId === modelData.id
                        readonly property bool complete: builder.completeOf(modelData.id)
                        Layout.fillWidth: true
                        implicitHeight: Math.max(52, stepText.implicitHeight + 10)
                        radius: Theme.radiusXl
                        color: on ? Theme.surfaceHigh : (rowArea.containsMouse ? Theme.surface : "transparent")
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.space4
                            anchors.rightMargin: Theme.space3
                            spacing: Theme.space4
                            Rectangle {
                                width: 26; height: 26; radius: Theme.radiusFull
                                color: stepRow.on ? Theme.picked : (stepRow.complete ? Theme.green : Theme.surface)
                                Text {
                                    textFormat: Text.PlainText
                                    anchors.centerIn: parent
                                    text: stepRow.complete ? "✓" : String(stepRow.index + 1)
                                    color: stepRow.on ? Theme.pickedInk : (stepRow.complete ? Theme.greenInk : Theme.muted)
                                    font.family: Theme.fontUi; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold
                                }
                            }
                            ColumnLayout {
                                id: stepText
                                Layout.fillWidth: true
                                spacing: 0
                                Text { textFormat: Text.PlainText; Layout.fillWidth: true; wrapMode: Text.Wrap; maximumLineCount: 2; text: stepRow.modelData.label; color: stepRow.on ? Theme.text : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.Medium; elide: Text.ElideRight }
                                Label { Layout.fillWidth: true; text: builder.summaryOf(stepRow.modelData.id); color: Theme.dim; font.pixelSize: Theme.fontLabel; elide: Text.ElideRight }
                            }
                        }
                        Tappable { id: rowArea; objectName: "stepTap_" + stepRow.modelData.id; anchors.fill: parent; hoverEnabled: true; name: stepRow.modelData.label; role: Accessible.PageTab; checkable: true; checked: stepRow.on; onClicked: builder.goTo(stepRow.modelData.id) }
                    }
                }
            }
        }
        PushButton { Layout.fillWidth: true; text: "Start over"; visible: builder.touched; onClicked: builder.startOver() }
    }
}
