import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Puts a known infusion on an item the character owns.
C.Popup {
    id: dialog
    property var character
    property var infusion: ({ id: "", name: "", description: "", level: 0, itemType: "", applied: true, asksDamageType: false })
    property string target: ""          // the owned copy
    property string damageType: "fire"
    readonly property var all: character.bag.infusions
    readonly property bool full: all.infused >= all.capacity
    readonly property var items: character.bag.inventory.filter(i => i.infusion.length === 0)
    // what it goes on is said in free words, so an item of another kind is offered too, apart from the ones that fit
    readonly property var fits: character.bag.inventory.length > 0 ? character.bag.fittingItems(infusion.itemType) : []
    readonly property var fitting: items.filter(i => fits.includes(i.instanceId))
    readonly property var others: items.filter(i => !fits.includes(i.instanceId))
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 460
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside

    function openFor(what) {
        infusion = what
        target = ""
        damageType = "fire"
        open()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    component ItemRow: Rectangle {
        id: option
        required property var modelData
        readonly property bool on: dialog.target === modelData.instanceId
        Layout.fillWidth: true
        implicitHeight: 34
        radius: Theme.radiusLg
        color: on ? Qt.alpha(Theme.gold, 0.15) : Theme.surface
        border.color: on ? Theme.gold : Theme.border
        Label {
            anchors.fill: parent; anchors.leftMargin: Theme.space5; anchors.rightMargin: Theme.space5
            verticalAlignment: Text.AlignVCenter
            text: option.modelData.name + (option.modelData.worn ? " (worn)" : " (in the bag)")
            textFormat: Text.PlainText
        }
        Tappable {
            objectName: "infuseTarget_" + option.modelData.instanceId
            anchors.fill: parent
            name: option.modelData.name; checkable: true; checked: option.on
            onClicked: dialog.target = option.modelData.instanceId
        }
    }

    contentItem: DialogBody {
        spacing: Theme.space5
        Text { textFormat: Text.PlainText; text: "Infuse an item"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
        InfusionText { Layout.fillWidth: true; infusion: dialog.infusion }
        Label { text: dialog.all.infused + "/" + dialog.all.capacity + " items infused now"; color: Theme.dim; font.pixelSize: Theme.fontBody }
        Label {
            objectName: "infuseFull"
            visible: dialog.full
            Layout.fillWidth: true
            text: "That is all you can have at once. Take an infusion off another item first."
            color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        Label { visible: dialog.infusion.asksDamageType; text: "Damage type"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            objectName: "infuseDamageType"
            visible: dialog.infusion.asksDamageType
            Layout.fillWidth: true
            pills: true
            label: "Damage type"
            options: GameVocab.damageTypes
            value: dialog.damageType
            onPicked: id => dialog.damageType = id
        }
        Label { text: "Item"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Label {
            visible: dialog.items.length === 0
            Layout.fillWidth: true
            text: dialog.character.bag.inventory.length === 0 ? "The bag is empty." : "Every item you own carries an infusion already."
            color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        Repeater { model: dialog.fitting; delegate: ItemRow {} }
        Label {
            objectName: "infuseNoneFits"
            visible: dialog.fitting.length === 0 && dialog.others.length > 0
            Layout.fillWidth: true
            text: "Nothing you own is the kind it goes on: " + dialog.infusion.itemType + "."
            color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        Label {
            objectName: "infuseOthers"
            visible: dialog.others.length > 0
            text: "Other items"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold
        }
        Repeater { model: dialog.others; delegate: ItemRow {} }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: dialog.close() }
            PushButton {
                objectName: "infuseConfirm"
                Layout.fillWidth: true; primary: true; text: "Put it on"
                enabled: dialog.target.length > 0 && !dialog.full
                onClicked: {
                    const bag = dialog.character.bag, target = dialog.target, id = dialog.infusion.id
                    const type = dialog.infusion.asksDamageType ? dialog.damageType : ""
                    dialog.close()
                    bag.infuseItem(target, id, type)
                }
            }
        }
    }
}
