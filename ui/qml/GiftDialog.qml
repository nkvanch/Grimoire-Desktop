import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Giving uses of a pool to another kept character (core/ruleset/dnd5e/rules/ResourceGift).
C.Popup {
    id: giftDialog
    objectName: "giftDialog"
    // what it uses from the page it sits in
    property var character
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 440
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property var pool: ({ id: "", name: "", current: 0 })
    property var receivers: []
    property string receiverId: ""
    property string problem: ""
    function openFor(p) {
        pool = p
        receivers = character.play.giftReceivers()
        receiverId = receivers.length > 0 ? receivers[0].id : ""
        giftAmount.text = "1"
        problem = ""
        open()
    }
    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
    contentItem: ColumnLayout {
        spacing: Theme.space6
        Text { text: "Give " + giftDialog.pool.name; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold; textFormat: Text.PlainText }
        Label { text: giftDialog.pool.current + " left"; color: Theme.dim; font.pixelSize: Theme.fontBody }
        Label { visible: giftDialog.receivers.length === 0; text: "There is no other kept character to give to."; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge; Layout.fillWidth: true; wrapMode: Text.Wrap }
        Label { visible: giftDialog.receivers.length > 0; text: "TO"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            objectName: "giftReceiver"
            label: "Give to"
            visible: giftDialog.receivers.length > 0
            Layout.fillWidth: true
            options: giftDialog.receivers.map(r => ({ id: r.id, label: r.name }))
            value: giftDialog.receiverId
            onPicked: id => giftDialog.receiverId = id
        }
        RowLayout {
            spacing: Theme.space5
            Label { text: "How many" }
            FieldInput {
                id: giftAmount
                objectName: "giftAmount"
                Layout.preferredWidth: 70
                color: Theme.text
                validator: IntValidator { bottom: 1; top: 999 }
                background: Rectangle { color: Theme.surface; radius: Theme.radiusLg; border.color: giftAmount.activeFocus ? Theme.gold : Theme.border }
                Accessible.name: "How many to give"
            }
        }
        Label { visible: giftDialog.problem.length > 0; text: giftDialog.problem; color: Theme.red; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText }
        Label { text: "A gift is not undone with Undo; the one who gets it can give it back."; color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { text: "Cancel"; Layout.fillWidth: true; onClicked: giftDialog.close() }
            PushButton {
                objectName: "giftConfirm"
                text: "Give"; primary: true; Layout.fillWidth: true
                enabled: giftDialog.receiverId.length > 0 && parseInt(giftAmount.text) > 0
                onClicked: {
                    const why = character.play.giveResource(giftDialog.receiverId, giftDialog.pool.id, parseInt(giftAmount.text))
                    if (why.length > 0) giftDialog.problem = why
                    else giftDialog.close()
                }
            }
        }
    }
}
