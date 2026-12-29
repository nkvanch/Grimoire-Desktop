import QtQuick
import QtQuick.Layouts
import Grimoire

// The infusions the character knows, in one list: what each does, the item it is on, and everything that can be done with it.
Card {
    id: root
    objectName: "infusionList"
    property var character
    signal createRequested()
    readonly property var all: character.bag.infusions
    visible: all.shown === true
    implicitHeight: column.implicitHeight + 32

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.space8
        spacing: Theme.space5

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space5
            SectionTitle { objectName: "infusionsTitle"; text: "Infusions (" + root.all.infused + "/" + root.all.capacity + " on items)"; Layout.fillWidth: true }
            PushButton { objectName: "infusionLearn"; visible: !root.all.choosing; text: "+ Learn another"; implicitHeight: 26; onClicked: pick.openFor(null) }
        }
        Label {
            visible: root.all.choosing === true
            Layout.fillWidth: true
            text: "You have infusions to pick, among the choices waiting on this sheet."
            color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        Repeater {
            model: root.all.known
            delegate: ColumnLayout {
                id: row
                required property var modelData
                objectName: "infusion_" + modelData.id
                Layout.fillWidth: true
                spacing: Theme.space3
                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }
                InfusionText { Layout.fillWidth: true; infusion: row.modelData; place: row.modelData.place.length > 0 ? "on " + row.modelData.place : "on no item" }
                Flow {
                    Layout.fillWidth: true
                    spacing: Theme.space4
                    PushButton {
                        objectName: "infusionTakeOff_" + row.modelData.id
                        visible: row.modelData.place.length > 0
                        text: "Take off"; implicitHeight: 26
                        onClicked: root.character.bag.takeInfusionOff(row.modelData.instanceId)
                    }
                    PushButton {
                        objectName: "infusionPut_" + row.modelData.id
                        visible: row.modelData.place.length === 0 && row.modelData.ready
                        text: "Put on an item"; implicitHeight: 26
                        onClicked: put.openFor(row.modelData)
                    }
                    PushButton { objectName: "infusionSwap_" + row.modelData.id; text: "Swap"; implicitHeight: 26; onClicked: pick.openFor(row.modelData) }
                    PushButton {
                        objectName: "infusionForget_" + row.modelData.id
                        text: "Forget"; implicitHeight: 26
                        onClicked: ask.openFor("Forget " + row.modelData.name + "? " + (row.modelData.place.length > 0 ? "It is on your " + row.modelData.place + " now, and comes off it."
                                                                                                                  : "You can learn another in its place."),
                                               "Forget", () => root.character.bag.forgetInfusion(row.modelData.id))
                    }
                }
            }
        }
    }

    InfusionPickDialog { id: pick; character: root.character; ask: ask; onCreateRequested: root.createRequested() }
    InfuseItemDialog { id: put; character: root.character }
    AskDialog { id: ask }
}
