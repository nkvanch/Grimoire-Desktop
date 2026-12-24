import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// "+ Add an extra item" (C16): one browse list of items, from the packs and the person's own homebrew, taken as extra gear.
C.Popup {
    id: extraItemDialog
    // what it uses from the page it sits in
    property var builder
    // its parts the page reaches
    property alias extraItemResults: extraItemResults
    property alias extraItemSearch: extraItemSearch
    modal: true
    focus: true
    parent: C.Overlay.overlay
    anchors.centerIn: parent
    width: 460
    height: Math.min(520, (C.Overlay.overlay ? C.Overlay.overlay.height : 520) - 40)
    padding: Theme.space10
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
    contentItem: ColumnLayout {
        spacing: Theme.space6
        Text { textFormat: Text.PlainText; text: "Add an extra item"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
        FieldInput {
            id: extraItemSearch
            objectName: "extraItemSearch"
            Layout.fillWidth: true
            Layout.preferredHeight: 38
            leftPadding: Theme.space6
            placeholderText: "Search by name"
            placeholderTextColor: Theme.dim
            color: Theme.text
            font.pixelSize: Theme.fontEmphasis
            font.family: Theme.fontUi
            background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: extraItemSearch.activeFocus ? Theme.gold : Theme.border }
            onTextEdited: extraItemResults.model = builder.character.bag.findItems(text)
        }
        ListView {
            id: extraItemResults
            objectName: "extraItemResults"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 0
            C.ScrollBar.vertical: C.ScrollBar {}
            delegate: Rectangle {
                id: itemRow
                required property var modelData
                width: ListView.view.width
                height: 40
                color: hover.containsMouse ? Theme.surface : "transparent"
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.space4
                    anchors.rightMargin: Theme.space4
                    spacing: Theme.space5
                    Label { text: itemRow.modelData.name; Layout.fillWidth: true; elide: Text.ElideRight }
                    Label { text: itemRow.modelData.kind; color: Theme.dim; font.pixelSize: Theme.fontBody }
                    Label { text: itemRow.modelData.cost; color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.preferredWidth: 60; horizontalAlignment: Text.AlignRight }
                }
                Tappable {
                    id: hover
                    anchors.fill: parent
                    hoverEnabled: true
                    name: "Add " + itemRow.modelData.name
                    onClicked: { builder.character.bag.addAdditionalEquipment(itemRow.modelData.id); extraItemDialog.close() }
                }
            }
        }
        PushButton { Layout.alignment: Qt.AlignHCenter; text: "Close"; onClicked: extraItemDialog.close() }
    }
}
