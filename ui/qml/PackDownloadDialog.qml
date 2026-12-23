import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Get a pack from a link or a catalog (phone features, Task 7). Nothing is installed here: a downloaded pack opens in the same review as a pack picked from the
// computer, where it is read, checked and confirmed. Only https addresses (or this computer's own) are used, and a catalog pack must match the checksum it lists.
C.Popup {
    id: dialog
    property var homebrew
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 600
    height: Math.min(640, (parent ? parent.height : 640) - 40)
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside

    function openDialog() {
        linkField.text = ""
        catalogField.text = homebrew.catalogUrl
        open()
    }
    // a download that worked has opened the review: this dialog is done
    Connections {
        target: dialog.homebrew
        function onImportReviewChanged() { if (dialog.homebrew.importReview.open) dialog.close() }
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    component Field: FieldInput {
        implicitHeight: 34
        leftPadding: Theme.space5
        color: Theme.text
        placeholderTextColor: Theme.dim
        font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontUi
        selectByMouse: true
        background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: parent.activeFocus ? Theme.gold : Theme.border }
    }

    contentItem: ColumnLayout {
        objectName: "packDownloadForm"
        spacing: Theme.space5
        Text { textFormat: Text.PlainText; text: "Get a pack"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
        Label {
            Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.dim; font.pixelSize: Theme.fontBody
            text: "A pack is downloaded over https only, then opened for review like any pack file: nothing is installed until you confirm."
        }

        Label { text: "A link to a pack file"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.topMargin: Theme.space2 }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            Field { id: linkField; objectName: "packLink"; Layout.fillWidth: true; placeholderText: "https://…"; onAccepted: downloadButton.clicked() }
            PushButton {
                id: downloadButton
                objectName: "packDownload"
                text: "Download"
                primary: true
                enabled: dialog.homebrew.downloadState !== "working" && linkField.text.trim().length > 0
                onClicked: dialog.homebrew.downloadPack(linkField.text)
            }
        }

        Label { text: "Or a catalog"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.topMargin: Theme.space4 }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            Field { id: catalogField; objectName: "catalogLink"; Layout.fillWidth: true; placeholderText: "https://…/catalog.json"; onAccepted: loadButton.clicked() }
            PushButton {
                id: loadButton
                objectName: "catalogLoad"
                text: "Load"
                enabled: dialog.homebrew.downloadState !== "working" && catalogField.text.trim().length > 0
                onClicked: dialog.homebrew.loadCatalog(catalogField.text)
            }
        }

        Label {
            objectName: "downloadMessage"
            visible: dialog.homebrew.downloadMessage.length > 0
            Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; font.pixelSize: Theme.fontBodyLarge
            color: dialog.homebrew.downloadState === "working" ? Theme.dim : Theme.red
            text: dialog.homebrew.downloadMessage
        }

        ListView {
            id: list
            objectName: "catalogList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 80
            clip: true
            spacing: Theme.space3
            model: dialog.homebrew.catalogEntries
            delegate: Rectangle {
                id: row
                required property var modelData
                width: ListView.view.width
                height: rowColumn.implicitHeight + 20
                radius: Theme.radiusLg
                color: Theme.surface
                border.color: Theme.surface
                RowLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.space5
                    spacing: Theme.space5
                    ColumnLayout {
                        id: rowColumn
                        Layout.fillWidth: true
                        spacing: Theme.space1
                        Text { text: row.modelData.name + "  " + row.modelData.version; textFormat: Text.PlainText; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium; Layout.fillWidth: true; elide: Text.ElideRight }
                        Text {
                            visible: row.modelData.description.length > 0
                            text: row.modelData.description; textFormat: Text.PlainText; color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap
                        }
                        Text {
                            text: (row.modelData.status === "update" ? "Newer than your " + row.modelData.installedVersion : row.modelData.status === "installed" ? "Installed, up to date" : "Not installed")
                                  + (row.modelData.size > 0 ? "  ·  " + Math.max(1, Math.round(row.modelData.size / 1024)) + " KB" : "")
                            textFormat: Text.PlainText; color: row.modelData.status === "update" ? Theme.gold : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody
                        }
                    }
                    PushButton {
                        objectName: "catalogDownload"
                        visible: row.modelData.status !== "installed"
                        text: row.modelData.status === "update" ? "Update" : "Download"
                        enabled: dialog.homebrew.downloadState !== "working"
                        onClicked: dialog.homebrew.downloadCatalogPack(row.modelData.id)
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { text: "Stop"; visible: dialog.homebrew.downloadState === "working"; onClicked: dialog.homebrew.cancelDownload() }
            Item { Layout.fillWidth: true }
            PushButton { text: "Close"; onClicked: dialog.close() }
        }
    }
}
