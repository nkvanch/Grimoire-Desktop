import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// A new name for the character, after it is made. The view model refuses a blank one and says why.
C.Popup {
    id: renameDialog
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 420
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property var character: null
    property string typed: ""
    property string error: ""

    function openDialog() {
        typed = character.name
        error = ""
        open()
    }
    function save() {
        error = character.renameCharacter(typed)
        if (error.length === 0) close()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        spacing: Theme.space6
        Text { textFormat: Text.PlainText; text: "Rename"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
        FieldText {
            objectName: "renameField"
            Layout.fillWidth: true
            label: "Name"
            text: renameDialog.typed
            onEdited: v => { renameDialog.typed = v; renameDialog.error = "" }
        }
        Label { visible: renameDialog.error.length > 0; Layout.fillWidth: true; text: renameDialog.error; color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; textFormat: Text.PlainText }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space5
            PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: renameDialog.close() }
            PushButton { objectName: "renameSave"; Layout.fillWidth: true; text: "Save"; primary: true; enabled: renameDialog.typed.trim().length > 0; onClicked: renameDialog.save() }
        }
    }
}
