import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import QtQuick.Dialogs
import Grimoire

// Markdown or text files taken in as pages: pick them, say where a page starts, see the pages, leave out what is not wanted.
Item {
    id: root
    required property CampaignPagesModel pages
    property string into: ""                   // the open folder, for the pages that name none themselves
    signal done(string message)
    property int level: 0
    property var leftOut: ({})                 // name -> true
    property string error: ""
    readonly property var rows: dialog.opened ? pages.importPreview(level) : []
    readonly property var coming: rows.filter(r => !r.here && !leftOut[r.name])

    function choose() { picker.open() }
    function read(files) {
        const found = pages.readDocuments(files)
        error = found.error
        leftOut = {}
        // several files are already in pieces; one long one starts at the heading it uses most
        const h = found.headings
        level = found.files > 1 || h.length === 0 || Math.max(...h) === 0 ? 0 : h.indexOf(Math.max(...h)) + 1
        dialog.open()
    }

    FileDialog {
        id: picker
        title: "Markdown or text files"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["Markdown or text (*.md *.markdown *.txt)"]
        onAccepted: root.read(selectedFiles)
    }

    C.Popup {
        id: dialog
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: Math.min(620, (C.Overlay.overlay ? C.Overlay.overlay.width : 620) - 48)
        height: Math.min(640, (C.Overlay.overlay ? C.Overlay.overlay.height : 640) - 48)
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            objectName: "importPages"
            spacing: Theme.space6
            SectionTitle { text: "Bring in pages"; font.pixelSize: Theme.fontHeadlineSmall }
            Label { visible: root.error.length > 0; objectName: "importError"; Layout.fillWidth: true; text: root.error; color: Theme.red; wrapMode: Text.Wrap; elide: Text.ElideNone }
            Label { visible: root.error.length === 0; text: "A page starts at"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
            Chips {
                objectName: "importLevel"
                visible: root.error.length === 0
                Layout.fillWidth: true
                label: "A page starts at"
                value: String(root.level)
                options: [{ id: "0", label: "Each file" }, { id: "1", label: "Heading 1" }, { id: "2", label: "Heading 2" }, { id: "3", label: "Heading 3" }]
                onPicked: id => { root.level = parseInt(id); root.leftOut = {} }
            }
            ListView {
                objectName: "importList"
                visible: root.error.length === 0
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: root.rows
                C.ScrollBar.vertical: C.ScrollBar { policy: C.ScrollBar.AsNeeded }
                delegate: Item {
                    id: row
                    required property var modelData
                    width: ListView.view.width
                    height: 34
                    Toggle {
                        anchors.left: parent.left
                        anchors.right: about.left
                        anchors.rightMargin: Theme.space5
                        anchors.verticalCenter: parent.verticalCenter
                        clip: true
                        enabled: !row.modelData.here
                        text: row.modelData.name
                        checked: !row.modelData.here && !root.leftOut[row.modelData.name]
                        onToggled: {
                            const next = Object.assign({}, root.leftOut)
                            if (next[row.modelData.name]) delete next[row.modelData.name]; else next[row.modelData.name] = true
                            root.leftOut = next
                        }
                    }
                    Label {
                        id: about
                        anchors.right: parent.right
                        anchors.rightMargin: Theme.space6
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.modelData.here ? "Here already, left as it is" : row.modelData.words + " words"
                        color: Theme.dim; font.pixelSize: Theme.fontBody
                    }
                }
            }
            Item { visible: root.error.length > 0; Layout.fillHeight: true }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space5
                PushButton { Layout.fillWidth: true; text: root.error.length > 0 ? "Close" : "Cancel"; onClicked: dialog.close() }
                PushButton {
                    objectName: "importGo"
                    visible: root.error.length === 0
                    Layout.fillWidth: true
                    primary: true
                    enabled: root.coming.length > 0
                    text: root.coming.length === 1 ? "Bring in 1 page" : "Bring in " + root.coming.length + " pages"
                    onClicked: {
                        const n = root.pages.importPages(root.level, Object.keys(root.leftOut), root.into)
                        dialog.close()
                        root.done(n === 1 ? "1 page came in." : n + " pages came in.")
                    }
                }
            }
        }
    }
}
