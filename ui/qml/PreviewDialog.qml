import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// "What would happen if" (G04): shows a before/after for an action without touching the live character. Confirming just calls
// the real method that was always there (shortRest(), equip(), ...) — there is no second commit path to keep in sync with
// this preview; the preview and the real action share the exact same core function, just one copies the document first.
C.Popup {
    id: previewDialog
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 380
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property string title: ""
    property var rows: []
    property var onConfirmed: null   // a no-arg function to call when the player confirms
    property var notes: []           // lines said above the rows (what differs); optional
    property string refusal: ""      // why it cannot be confirmed; non-empty turns Confirm off

    function openFor(label, previewRows, confirmFn, noteLines, whyNot) {
        title = label
        rows = previewRows
        onConfirmed = confirmFn
        notes = noteLines || []
        refusal = whyNot || ""
        open()
    }
    function confirm() {
        if (onConfirmed) onConfirmed()
        close()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        spacing: Theme.space5
        Text { objectName: "previewTitle"; text: previewDialog.title; textFormat: Text.PlainText; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitleSmall; font.weight: Font.DemiBold }
        Repeater {
            model: previewDialog.notes
            delegate: Label {
                required property string modelData
                objectName: "previewNote"
                text: modelData
                textFormat: Text.PlainText
                color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
        }
        Label {
            objectName: "previewRefusal"
            visible: previewDialog.refusal.length > 0
            text: previewDialog.refusal
            textFormat: Text.PlainText
            color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        Label {
            visible: previewDialog.rows.length === 0
            text: previewDialog.notes.length > 0 ? "No number on the sheet would change." : "Nothing would change."
            color: Theme.dim; font.pixelSize: Theme.fontBodyLarge
        }
        ColumnLayout {
            objectName: "previewRows"
            readonly property string summary: previewDialog.rows.map(r => r.label + ":" + r.before + ">" + r.after).join("|")   // the rows as one line, for tests
            Layout.fillWidth: true
            spacing: Theme.space3
            Repeater {
                model: previewDialog.rows
                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    Label { objectName: "previewRowLabel"; text: modelData.label; textFormat: Text.PlainText; Layout.fillWidth: true; color: Theme.muted; font.pixelSize: Theme.fontBodyLarge }
                    Text { objectName: "previewRowBefore"; text: modelData.before; textFormat: Text.PlainText; color: Theme.dim; font.family: Theme.fontMono; font.pixelSize: Theme.fontBodyLarge }
                    Text { textFormat: Text.PlainText; text: "→"; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge }
                    Text { objectName: "previewRowAfter"; text: modelData.after; textFormat: Text.PlainText; color: Theme.gold; font.family: Theme.fontMono; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.DemiBold }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: previewDialog.close() }
            PushButton { objectName: "previewConfirm"; Layout.fillWidth: true; text: "Confirm"; primary: true; enabled: previewDialog.refusal.length === 0; onClicked: previewDialog.confirm() }
        }
    }
}
