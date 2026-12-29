import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// "+ Make a simple custom item" (CRE-10): a name, properties and a description; made once in the person's library and taken as extra gear.
WorkPopup {
    id: customItemDialog
    typed: JSON.stringify([itemName, itemProperties, itemDescription])
    // what it uses from the page it sits in
    property var builder
    property string itemName: ""
    property string itemProperties: ""
    property string itemDescription: ""
    // opens with nothing in it: the fields and what Create reads from them (the fields say only what is typed)
    function openEmpty() {
        customItemNameField.text = ""
        customItemPropertiesField.text = ""
        customItemDescriptionField.text = ""
        itemName = ""
        itemProperties = ""
        itemDescription = ""
        workStarts()
        open()
    }
    modal: true
    focus: true
    parent: C.Overlay.overlay
    anchors.centerIn: parent
    width: 460
    padding: Theme.space10
    closePolicy: C.Popup.CloseOnEscape
    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
    contentItem: DialogBody {
        spacing: Theme.space6
        Text { textFormat: Text.PlainText; text: "Make a simple custom item"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
        FieldText { id: customItemNameField; objectName: "customItemName"; Layout.fillWidth: true; label: "Name"; placeholder: "What is it called?"; onEdited: v => customItemDialog.itemName = v }
        FieldText { id: customItemPropertiesField; objectName: "customItemProperties"; Layout.fillWidth: true; label: "Properties (optional, comma-separated)"; placeholder: "e.g. fragile, magical"; onEdited: v => customItemDialog.itemProperties = v }
        FieldText { id: customItemDescriptionField; objectName: "customItemDescription"; Layout.fillWidth: true; label: "Description (optional)"; multiline: true; onEdited: v => customItemDialog.itemDescription = v }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { text: "Cancel"; Layout.fillWidth: true; onClicked: customItemDialog.close() }
            PushButton {
                objectName: "customItemCreate"
                text: "Create and add"
                primary: true
                Layout.fillWidth: true
                enabled: customItemDialog.itemName.trim().length > 0
                onClicked: {
                    const id = builder.character.bag.createSimpleItem(customItemDialog.itemName, customItemDialog.itemProperties, customItemDialog.itemDescription)
                    if (id.length > 0) {
                        builder.character.bag.addAdditionalEquipment(id)
                        customItemDialog.closeSaved()
                    }
                }
            }
        }
    }
}
