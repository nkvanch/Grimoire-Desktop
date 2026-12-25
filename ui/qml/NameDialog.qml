import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Asks for one name: openFor(title, name, saveLabel, save) opens with that name in the box. `save` takes what was typed and returns "" or why
// it was refused, which is shown.
C.Popup {
    id: root
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 420
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property string title: ""
    property string saveLabel: ""
    property var save: null
    property string error: ""

    function openFor(titleText, name, label, action) {
        title = titleText
        saveLabel = label
        save = action
        error = ""
        field.text = name
        open()
        field.forceActiveFocus()
        field.selectAll()
    }
    function submit() {
        if (field.text.trim().length === 0) return
        error = save(field.text)
        if (error.length === 0) close()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: DialogBody {
        spacing: Theme.space6
        Text { textFormat: Text.PlainText; text: root.title; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
        FieldInput {
            id: field
            objectName: "nameField"
            Layout.fillWidth: true
            Layout.preferredHeight: 38
            leftPadding: Theme.space6
            rightPadding: Theme.space6
            Accessible.name: root.title + ", the name"
            onTextEdited: root.error = ""
            onAccepted: root.submit()
        }
        Label { visible: root.error.length > 0; objectName: "nameError"; Layout.fillWidth: true; text: root.error; color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; textFormat: Text.PlainText }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space5
            PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: root.close() }
            PushButton { objectName: "nameSave"; Layout.fillWidth: true; text: root.saveLabel; primary: true; enabled: field.text.trim().length > 0; onClicked: root.submit() }
        }
    }
}
