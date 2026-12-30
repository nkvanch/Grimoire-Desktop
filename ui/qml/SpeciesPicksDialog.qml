import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// What the character's species lets them choose and never asked: the same picks as in the Builder. One step; Undo takes it back.
C.Popup {
    id: speciesDialog
    property var character
    property var asks: ({})
    property string ancestryId: ""
    property var raise: ({ way: 0, abilities: [] })
    readonly property bool answered: (!asks.ancestry || ancestryId.length > 0) && (!asks.raises || raise.abilities.length === asks.raises.ways[raise.way].length)
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 460
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside

    function openDialog() {
        asks = character.progression.speciesMisses
        ancestryId = ""
        raise = { way: 0, abilities: [] }
        open()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: DialogBody {
        spacing: Theme.space6
        Text { textFormat: Text.PlainText; text: "What your species lets you choose"; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitleSmall; font.weight: Font.DemiBold }
        AncestryPicks {
            asked: speciesDialog.asks.ancestry || null
            value: speciesDialog.ancestryId
            onPicked: id => { speciesDialog.ancestryId = id }
        }
        AbilityPicks {
            asked: speciesDialog.asks.raises || null
            answer: speciesDialog.raise
            onAnswered: answer => { speciesDialog.raise = answer }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { Layout.fillWidth: true; text: "Close"; onClicked: speciesDialog.close() }
            PushButton {
                objectName: "addSpeciesPicks"
                Layout.fillWidth: true
                primary: true
                text: "Add them"
                enabled: speciesDialog.answered
                onClicked: { speciesDialog.character.progression.takeSpeciesMisses(speciesDialog.ancestryId, speciesDialog.raise.abilities); speciesDialog.close() }
            }
        }
    }
}
