import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Homebrew version history and restore (G18) -- core/storage/HomebrewLibrary.h's HomebrewVersion. Every save
// archives what it overwrote, so this is just a flat, timestamped list with a Restore button per entry -- no diff
// view (mobile's own VersionHistoryModal.tsx doesn't show one either). Restoring re-saves that old content as a
// new current version, archiving what's current now in turn, the same way any other save does.
C.Popup {
    id: historyDialog
    property var homebrew
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 420
    height: Math.min(480, (C.Overlay.overlay ? C.Overlay.overlay.height : 480) - 40)
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside

    property string recordType: ""
    property string recordId: ""
    property string recordName: ""
    property var versions: []
    property string error: ""   // why the last restore did not happen (found 2026-11-19: it was dropped, and the button seemed to do nothing)

    function openFor(type, id, name) {
        recordType = type
        recordId = id
        recordName = name
        versions = historyDialog.homebrew ? historyDialog.homebrew.historyFor(type, id) : []
        error = ""
        open()
    }
    function restore(version) {
        if (!historyDialog.homebrew) return
        const result = historyDialog.homebrew.restoreHistoryVersion(historyDialog.recordType, historyDialog.recordId, version)
        error = result.ok ? "" : (result.error || "That version could not be restored.")
        versions = historyDialog.homebrew.historyFor(historyDialog.recordType, historyDialog.recordId)
    }
    function formatDate(seconds) {
        return new Date(seconds * 1000).toLocaleString()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        spacing: Theme.space5
        Text { textFormat: Text.PlainText; text: "History — " + historyDialog.recordName; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold; elide: Text.ElideRight; Layout.fillWidth: true }
        Label {
            visible: historyDialog.versions.length === 0
            text: "No earlier versions yet. Saving a change creates one."
            color: Theme.dim; font.pixelSize: Theme.fontBodyLarge; Layout.fillWidth: true; wrapMode: Text.Wrap
        }
        Label {
            objectName: "historyError"
            visible: historyDialog.error.length > 0
            text: historyDialog.error
            color: Theme.red; font.pixelSize: Theme.fontBodyLarge; Layout.fillWidth: true; wrapMode: Text.Wrap
        }
        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: Theme.space3
            model: historyDialog.versions
            delegate: Rectangle {
                id: row
                required property var modelData
                width: ListView.view.width
                height: 54
                radius: Theme.radiusLg
                color: Theme.surface
                border.color: Theme.surface
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.space6
                    anchors.rightMargin: Theme.space6
                    spacing: Theme.space5
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Text { textFormat: Text.PlainText; text: "Version " + row.modelData.version; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis }
                        Text { textFormat: Text.PlainText; text: historyDialog.formatDate(row.modelData.savedAt); color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel }
                    }
                    PushButton { text: "Restore"; implicitHeight: 30; onClicked: historyDialog.restore(row.modelData.version) }
                }
            }
        }
        PushButton { Layout.alignment: Qt.AlignHCenter; text: "Close"; onClicked: historyDialog.close() }
    }
}
