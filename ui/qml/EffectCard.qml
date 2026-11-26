import QtQuick
import QtQuick.Layouts

// What a thing does, as a card: a heading, what it comes to in words, and an Edit button that opens the editor beneath it. The editor is
// the content of the card. A person reads the sentence and opens the editor only to change it.
Rectangle {
    id: root
    property string title: "WHAT IT DOES"
    property string summary: ""
    property string hint: ""            // a plain line under the summary about when the effect applies
    property bool open: false
    property color tint: Theme.gold
    default property alias content: body.data

    Layout.fillWidth: true
    implicitHeight: column.implicitHeight + 24
    radius: Theme.radius2xl
    color: Qt.rgba(tint.r, tint.g, tint.b, 0.07)
    border.color: Qt.rgba(tint.r, tint.g, tint.b, open ? 0.7 : 0.4)

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.space7
        spacing: Theme.space6

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space6
            Rectangle { Layout.preferredWidth: 4; Layout.preferredHeight: 34; radius: Theme.radiusFull; color: root.tint }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.space1
                Label { text: root.title; color: root.tint; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1.3; font.weight: Font.DemiBold }
                Label {
                    Layout.fillWidth: true
                    text: root.summary.length > 0 ? root.summary : "Only text. It changes no numbers."
                    color: Theme.text
                    font.pixelSize: Theme.fontEmphasis
                    wrapMode: Text.Wrap
                    elide: Text.ElideNone
                }
                Label {
                    visible: root.hint.length > 0
                    Layout.fillWidth: true
                    text: root.hint
                    color: Theme.dim
                    font.pixelSize: Theme.fontBody
                    wrapMode: Text.Wrap
                    elide: Text.ElideNone
                }
            }
            PushButton { text: root.open ? "Done" : "Edit effect"; primary: !root.open; onClicked: root.open = !root.open }
        }
        ColumnLayout {
            id: body
            visible: root.open
            Layout.fillWidth: true
            spacing: Theme.space5
        }
    }
}
