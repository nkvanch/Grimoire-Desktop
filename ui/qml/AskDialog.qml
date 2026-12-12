import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Asks before a step that replaces or removes work with no way back (audit of 2026-12-07, finding 15): openFor(question, goLabel, go) shows the
// question; the safe button is the primary one, and `go` runs only on the other.
C.Popup {
    id: ask
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: Math.min(460, (parent ? parent.width : 460) - 48)
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property string question: ""
    property string goLabel: ""
    property var go: null

    function openFor(text, label, action) {
        question = text
        goLabel = label
        go = action
        open()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        spacing: Theme.space6
        Label {
            objectName: "askQuestion"
            Layout.fillWidth: true
            text: ask.question
            textFormat: Text.PlainText
            color: Theme.text; wrapMode: Text.Wrap
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space5
            PushButton { objectName: "askKeep"; Layout.fillWidth: true; text: "Cancel"; primary: true; onClicked: ask.close() }
            PushButton {
                objectName: "askGo"
                Layout.fillWidth: true
                text: ask.goLabel
                onClicked: {
                    const action = ask.go
                    ask.close()
                    if (action) action()
                }
            }
        }
    }
}
