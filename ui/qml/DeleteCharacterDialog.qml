import QtQuick
import QtQuick.Layouts
import QtQuick.Dialogs
import QtQuick.Controls.Basic as C
import Grimoire

// Deleting a kept character, on purpose: what it is, what else it touches (the parties of campaigns, saved fights), a copy offered first,
// and a copy kept in a folder whatever is chosen, so a mistake can be undone (here, straight after, or by opening that file later).
C.Popup {
    id: root
    property var character                  // CharacterViewModel
    property var campaigns                  // CampaignViewModel
    signal deleted(string id, string name)

    property string charId: ""
    property string charName: ""
    property string charSubtitle: ""
    property var impact: ({ parties: [], savedFights: 0 })
    property string error: ""
    property string exportedTo: ""
    // for an undo straight after: the campaigns the character was taken out of
    property var forgotten: []
    property string deletedId: ""

    modal: true
    focus: true
    parent: C.Overlay.overlay
    anchors.centerIn: parent
    width: 500
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape

    function openFor(id, name, subtitle) {
        charId = id
        charName = name
        charSubtitle = subtitle
        impact = campaigns.impactOfRemoving(id)
        error = ""
        exportedTo = ""
        open()
    }
    function confirm() {
        const why = character.kept.deleteStored(charId)
        if (why.length > 0) {
            error = why
            return
        }
        deletedId = charId
        forgotten = campaigns.forgetCharacter(charId)
        close()
        deleted(charId, charName)
    }
    // puts the last deleted character back, and back in the parties it was taken out of
    function undo() {
        if (character.kept.undoDelete()) {
            campaigns.restoreMembership(deletedId, forgotten)
            forgotten = []
        }
    }

    FileDialog {
        id: copyDialog
        title: "Save a copy of the character"
        fileMode: FileDialog.SaveFile
        nameFilters: ["Grimoire character (*.json)"]
        defaultSuffix: "json"
        onAccepted: {
            const why = root.character.kept.exportStored(root.charId, selectedFile)
            if (why.length > 0) root.error = why
            else root.exportedTo = selectedFile.toString().replace("file:///", "")
        }
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        objectName: "deleteCharacterDialog"
        spacing: Theme.space6

        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            text: "Delete " + root.charName + "?"
            color: Theme.text
            font.family: Theme.fontSerif
            font.pixelSize: Theme.fontHeadline
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
        }
        Label { visible: root.charSubtitle.length > 0; text: root.charSubtitle; color: Theme.muted; font.pixelSize: Theme.fontBodyLarge }

        Label {
            Layout.fillWidth: true
            text: "The character is removed from this computer. Anything you have not exported stays only in the copy described below."
            color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
        }

        // what it touches
        Rectangle {
            visible: root.impact.parties.length > 0 || root.impact.savedFights > 0
            Layout.fillWidth: true
            implicitHeight: touches.implicitHeight + 24
            radius: Theme.radiusXl
            color: Theme.surface
            border.color: Theme.goldDim
            ColumnLayout {
                id: touches
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Theme.space6
                spacing: Theme.space3
                Label { text: "This also changes"; color: Theme.gold; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                Label {
                    visible: root.impact.parties.length > 0
                    Layout.fillWidth: true
                    text: "It is taken out of the party of " + root.impact.parties.join(", ") + "."
                    wrapMode: Text.Wrap; elide: Text.ElideNone
                }
                Label {
                    visible: root.impact.savedFights > 0
                    Layout.fillWidth: true
                    text: root.impact.savedFights + (root.impact.savedFights === 1 ? " saved fight has" : " saved fights have") +
                          " this character in " + (root.impact.savedFights === 1 ? "it" : "them") + ". " +
                          (root.impact.savedFights === 1 ? "It keeps" : "They keep") + " the character as it was when saved and can still be run."
                    wrapMode: Text.Wrap; elide: Text.ElideNone
                }
            }
        }

        Label {
            Layout.fillWidth: true
            text: "A copy is saved to " + root.character.kept.deletedFolder() + " first. Open that file from Characters to get the character back, or choose Undo straight after."
            color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        Label { visible: root.exportedTo.length > 0; Layout.fillWidth: true; text: "Copy saved to " + root.exportedTo; color: Theme.green; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone }
        Label { visible: root.error.length > 0; Layout.fillWidth: true; text: root.error; color: Theme.red; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { text: "Save a copy elsewhere…"; onClicked: copyDialog.open() }
            Item { Layout.fillWidth: true }
            PushButton { text: "Cancel"; onClicked: root.close() }
            PushButton {
                text: "Delete character"
                background: Rectangle { radius: Theme.radiusLg; color: Theme.red }
                contentItem: Text { textFormat: Text.PlainText; text: parent.text; color: Theme.redInk; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.Medium; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                onClicked: root.confirm()
            }
        }
    }
}
