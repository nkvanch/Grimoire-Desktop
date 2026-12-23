import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// A long rest that needs a choice: which hit dice come back.
C.Popup {
    id: allocDialog
    // what it uses from the page it sits in
    property var character
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 420
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property var chosen: ({})
    readonly property int used: {
        let n = 0
        for (let k in chosen) n += chosen[k]
        return n
    }
    function openDialog() { chosen = ({}); open() }
    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
    contentItem: ColumnLayout {
        spacing: Theme.space6
        Text { textFormat: Text.PlainText; text: "Choose the hit dice to recover"; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold }
        Label { text: "You can recover " + character.play.hitDiceBudget + " hit dice. Chosen: " + allocDialog.used; color: Theme.muted; font.pixelSize: Theme.fontBodyLarge }
        Repeater {
            model: character.play.hitDicePools
            delegate: RowLayout {
                id: allocRow
                required property var modelData
                readonly property int expended: modelData.total - modelData.remaining
                readonly property int value: allocDialog.chosen[modelData.die] || 0
                Layout.fillWidth: true
                spacing: Theme.space5
                Label { text: "d" + allocRow.modelData.die + "   " + allocRow.expended + " spent of " + allocRow.modelData.total; Layout.fillWidth: true }
                PushButton { text: "\u2212"; implicitWidth: 34; enabled: allocRow.value > 0
                    onClicked: { const c = allocDialog.chosen; c[allocRow.modelData.die] = allocRow.value - 1; allocDialog.chosen = Object.assign({}, c) } }
                Text { textFormat: Text.PlainText; text: String(allocRow.value); color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleSmall; Layout.preferredWidth: 24; horizontalAlignment: Text.AlignHCenter }
                PushButton { text: "+"; implicitWidth: 34; enabled: allocRow.value < allocRow.expended && allocDialog.used < character.play.hitDiceBudget
                    onClicked: { const c = allocDialog.chosen; c[allocRow.modelData.die] = allocRow.value + 1; allocDialog.chosen = Object.assign({}, c) } }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { text: "Cancel"; Layout.fillWidth: true; onClicked: allocDialog.close() }
            PushButton {
                text: "Take the long rest"; primary: true; Layout.fillWidth: true
                onClicked: {
                    const list = []
                    for (let k in allocDialog.chosen) list.push({ dieSize: parseInt(k), recover: allocDialog.chosen[k] })
                    character.play.longRest(list)
                    allocDialog.close()
                }
            }
        }
    }
}
