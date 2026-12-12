import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// The builder's steps on the left: where the character is, and Start over.
Rectangle {
    // what it uses from the page it sits in
    property var builder
    color: Theme.chrome
    Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.border }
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
                        readonly property bool isChoice: !!modelData.group
                        readonly property color tint: isChoice ? modelData.tint : builder.classTint
                        Layout.fillWidth: true
                        implicitHeight: 52
                        radius: Theme.radiusXl
                        color: on ? Qt.rgba(tint.r, tint.g, tint.b, 0.14) : (rowArea.containsMouse ? Qt.rgba(1, 1, 1, 0.03) : "transparent")
                        border.color: on ? tint : "transparent"
                        // a group of choices is set apart from the steps that say who the character is
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.space4
                            anchors.rightMargin: Theme.space3
                            spacing: Theme.space4
                            Rectangle {
                                width: 26; height: 26; radius: Theme.radiusFull
                                color: stepRow.complete ? Theme.green : "transparent"
                                border.color: stepRow.complete ? Theme.green : (stepRow.on ? stepRow.tint : Theme.borderStrong)
                                Text {
                                    textFormat: Text.PlainText
                                    anchors.centerIn: parent
                                    text: stepRow.complete ? "✓" : String(stepRow.index + 1)
                                    color: stepRow.complete ? Theme.greenInk : (stepRow.on ? stepRow.tint : Theme.muted)
                                    font.family: Theme.fontUi; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: stepRow.modelData.label; color: stepRow.on ? Theme.text : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.Medium; elide: Text.ElideRight }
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
