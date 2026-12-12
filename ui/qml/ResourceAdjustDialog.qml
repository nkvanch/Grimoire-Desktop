import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Setting a custom resource's current value by hand (G11), for a use the rules engine could not predict.
C.Popup {
    id: resourceDialog
    // what it uses from the page it sits in
    property var character
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 360
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property var resource: null
    readonly property int parsed: parseInt(resourceAmountField.text)
    readonly property bool valid: resource !== null && !isNaN(parsed) && parsed >= 0 && parsed <= resource.maximum

    function openFor(r) {
        resource = r
        resourceAmountField.text = r.current.toString()
        open()
        resourceAmountField.forceActiveFocus()
        resourceAmountField.selectAll()
    }
    function submit() {
        if (!valid) return
        character.play.setCustomResource(resource.id, parsed)
        close()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        spacing: Theme.space7
        Text {
            textFormat: Text.PlainText
            Layout.alignment: Qt.AlignHCenter
            text: resourceDialog.resource ? resourceDialog.resource.name + " (max " + resourceDialog.resource.maximum + ")" : ""
            color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitleSmall; font.weight: Font.DemiBold
        }
        FieldInput {
            id: resourceAmountField
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            placeholderText: "Current value"
            placeholderTextColor: Theme.dim
            color: Theme.text
            font.pixelSize: Theme.fontHeadline
            font.family: Theme.fontMono
            validator: IntValidator { bottom: 0; top: 9999 }
            inputMethodHints: Qt.ImhDigitsOnly
            background: Rectangle { color: Theme.surface; radius: Theme.radiusXl; border.color: resourceAmountField.activeFocus ? Theme.gold : Theme.border }
            onAccepted: resourceDialog.submit()
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: resourceDialog.close() }
            PushButton { Layout.fillWidth: true; text: "Set"; primary: true; enabled: resourceDialog.valid; onClicked: resourceDialog.submit() }
        }
    }
}
