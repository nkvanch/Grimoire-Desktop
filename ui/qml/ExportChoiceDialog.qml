import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// What to save the character as: the file the phone app opens, a printable sheet (three looks), or the text of it.
C.Popup {
    id: exportChoice
    objectName: "exportChoice"
    // what it uses from the page it sits in
    property var character
    property var exportDialog
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 460
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property string format: "pdf"
    property string theme: "illuminated"
    readonly property var formats: [
        { id: "character", label: "Character file", hint: "The file the Grimoire phone app opens, with everything on the sheet.", suffix: "json", filter: "Grimoire character (*.json)" },
        { id: "pdf", label: "PDF sheet", hint: "Two pages to print, with hit points and death saves left blank to write on.", suffix: "pdf", filter: "PDF (*.pdf)" },
        { id: "markdown", label: "Markdown", hint: "The sheet as text with headings and tables.", suffix: "md", filter: "Markdown (*.md)" },
        { id: "text", label: "Plain text", hint: "The same without the marks, to paste anywhere.", suffix: "txt", filter: "Text (*.txt)" }
    ]
    readonly property var current: formats.find(f => f.id === format) || formats[0]
    function openChoice() { theme = character.sheetTheme(); open() }
    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
    contentItem: ColumnLayout {
        spacing: Theme.space6
        Text { textFormat: Text.PlainText; text: "Export"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
        Chips {
            objectName: "exportFormat"
            label: "Export as"
            pills: true
            Layout.fillWidth: true
            options: exportChoice.formats.map(f => ({ id: f.id, label: f.label }))
            value: exportChoice.format
            onPicked: id => exportChoice.format = id
        }
        Label { text: exportChoice.current.hint; color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap }
        Label { visible: exportChoice.format === "pdf"; text: "Look"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            objectName: "exportTheme"
            label: "Look"
            visible: exportChoice.format === "pdf"
            Layout.fillWidth: true
            options: character.sheetThemes().map(t => ({ id: t.id, label: t.label }))
            value: exportChoice.theme
            onPicked: id => exportChoice.theme = id
        }
        Label {
            visible: exportChoice.format === "pdf"
            text: (character.sheetThemes().find(t => t.id === exportChoice.theme) || { hint: "" }).hint
            color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { text: "Cancel"; Layout.fillWidth: true; onClicked: exportChoice.close() }
            PushButton {
                objectName: "exportChoose"
                text: "Choose where…"; primary: true; Layout.fillWidth: true
                onClicked: { exportChoice.close(); exportDialog.open() }
            }
        }
    }
}
