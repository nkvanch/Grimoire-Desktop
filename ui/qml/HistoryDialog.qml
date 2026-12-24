import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// The mechanical history (G01): a read-only record of what happened to this character, newest first. No restore action —
// Undo/Redo is the correction tool; this is just a log (src/components/sheet/CharacterHistoryModal.tsx, minus the
// session-grouping, which needs campaign session data native doesn't have a source for yet).
C.Popup {
    id: historyDialog
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 420
    height: Math.min(520, (C.Overlay.overlay ? C.Overlay.overlay.height : 520) - 40)
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property var entries: []

    function openFor(rows) {
        entries = rows
        open()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        spacing: Theme.space5
        Text { textFormat: Text.PlainText; text: "History"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
        Label {
            visible: historyDialog.entries.length === 0
            text: "Nothing has happened to this character yet."
            color: Theme.dim; font.pixelSize: Theme.fontBodyLarge; Layout.fillWidth: true; wrapMode: Text.Wrap
        }
        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: Theme.space3
            model: historyDialog.entries
            delegate: Rectangle {
                id: row
                required property var modelData
                width: ListView.view.width
                height: row.modelData.summary.length > 0 ? 64 : 48
                radius: Theme.radiusLg
                color: Theme.surface
                border.color: Theme.surface
                ColumnLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.space6
                    anchors.rightMargin: Theme.space6
                    spacing: 0
                    Text { textFormat: Text.PlainText; text: row.modelData.label; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; elide: Text.ElideRight; Layout.fillWidth: true }
                    Text { textFormat: Text.PlainText; visible: row.modelData.summary.length > 0; text: row.modelData.summary; color: Theme.muted; font.pixelSize: Theme.fontBody; elide: Text.ElideRight; Layout.fillWidth: true }
                    Text { textFormat: Text.PlainText; text: row.modelData.timestamp; color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel }
                }
            }
        }
        PushButton { Layout.alignment: Qt.AlignHCenter; text: "Close"; onClicked: historyDialog.close() }
    }
}
