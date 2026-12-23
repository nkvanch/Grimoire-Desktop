import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// A check only the DM sees: a d20 roll the players are not shown.
C.Popup {
    id: hiddenDialog
    // what it uses from the page it sits in
    property var enc
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 400
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property string result: ""
    function openDialog() {
        whatField.text = ""
        modField.text = "0"
        result = ""
        open()
    }
    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
    contentItem: ColumnLayout {
        spacing: Theme.space6
        Text { textFormat: Text.PlainText; text: "Secret roll"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
        Label { Layout.fillWidth: true; text: "A d20 roll the players are not shown. It goes in the log as a line only you see."; color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone }
        FieldText { id: whatField; Layout.fillWidth: true; label: "What for"; placeholder: "Perception of the goblin scout"; onEdited: v => text = v }
        FieldText { id: modField; Layout.fillWidth: true; label: "Modifier"; text: "0"; onEdited: v => text = v }
        Text {
            textFormat: Text.PlainText
            visible: hiddenDialog.result.length > 0
            Layout.alignment: Qt.AlignHCenter
            text: hiddenDialog.result
            color: Theme.gold; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { Layout.fillWidth: true; text: "Close"; onClicked: hiddenDialog.close() }
            PushButton {
                Layout.fillWidth: true
                text: "Roll"
                primary: true
                onClicked: {
                    const r = enc.hiddenCheck(whatField.text, parseInt(modField.text) || 0)
                    hiddenDialog.result = String(r.total)
                }
            }
        }
    }
}
