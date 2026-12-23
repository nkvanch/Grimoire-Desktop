import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Deleting a homebrew record: asked first, with who could no longer find it (CONTENT-REMOVE-001).
C.Popup {
    id: deletePopup
    // what it uses from the page it sits in
    property var homebrew
    property var page
    modal: true
    focus: true
    parent: C.Overlay.overlay
    anchors.centerIn: parent
    width: 440
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape
    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
    contentItem: ColumnLayout {
        spacing: Theme.space6
        Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: "Delete " + page.deleteName + "?"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold; wrapMode: Text.Wrap }
        Label {
            Layout.fillWidth: true
            text: "It is removed from your homebrew. A character that already uses it keeps what it took, but it will not be offered again. Export a pack first if you want to keep a copy."
            color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        Label {
            objectName: "deleteAffected"
            Layout.fillWidth: true
            visible: page.deleteAffected.length > 0
            text: {
                const lines = []
                for (let i = 0; i < page.deleteAffected.length; i++)
                    lines.push(page.deleteAffected[i].name + " (" + page.deleteAffected[i].kind + ") can no longer find: " + page.deleteAffected[i].items.join(", "))
                return lines.join("\n")
            }
            color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            Item { Layout.fillWidth: true }
            PushButton { text: "Cancel"; onClicked: deletePopup.close() }
            PushButton {
                text: "Delete"
                background: Rectangle { radius: Theme.radiusLg; color: Theme.red }
                contentItem: Text { textFormat: Text.PlainText; text: parent.text; color: Theme.redInk; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.Medium; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                onClicked: { homebrew.remove(page.deleteType, page.deleteId); deletePopup.close() }
            }
        }
    }
}
