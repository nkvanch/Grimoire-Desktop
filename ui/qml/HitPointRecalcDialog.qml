import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Asked for (CRE-01): what the character's levels give in hit points, against the maximum the sheet has. The notice on the sheet claims only the ten a placeholder
// added; this is for the rest (a level 20 barbarian, a homebrew class, a maximum set by hand), and it changes nothing until the person says so. One step; Undo takes it back.
C.Popup {
    id: recalcDialog
    property var character
    property var check: ({})
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 420
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside

    function openDialog() {
        check = character.edits.hitPointCheck()
        open()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        objectName: "hitPointRecalcBody"
        spacing: Theme.space6
        Text { textFormat: Text.PlainText; text: "Hit points from the levels"; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitleSmall; font.weight: Font.DemiBold }
        Label {
            objectName: "hitPointRecalcText"
            Layout.fillWidth: true
            text: recalcDialog.check.text || ""
            color: Theme.muted
            font.pixelSize: Theme.fontBodyLarge
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { Layout.fillWidth: true; text: "Close"; onClicked: recalcDialog.close() }
            PushButton {
                objectName: "hitPointRecalculate"
                Layout.fillWidth: true
                primary: true
                text: "Set the maximum"
                enabled: recalcDialog.check.canRecalculate === true
                onClicked: { recalcDialog.character.edits.recalculateHitPoints(); recalcDialog.close() }
            }
        }
    }
}
