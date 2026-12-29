import QtQuick
import QtQuick.Layouts

// Where a homebrew record comes from and, when its creator gave one, the page with the whole of it, opened in the person's browser. Nothing for a record
// without a source. `origin` is what ContentService::originOf gives. The address is shown in full: a pack can come from anyone, so the person sees where
// the link leads.
ColumnLayout {
    id: root
    property var origin: null
    property bool failed: false
    onOriginChanged: failed = false
    visible: !!origin && !!origin.name
    spacing: Theme.space1

    Label { Layout.fillWidth: true; text: root.visible ? "Source: " + root.origin.name : ""; color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone }
    Text {
        id: link
        objectName: "sourceLink"
        visible: text.length > 0
        Layout.fillWidth: true
        textFormat: Text.PlainText
        text: root.visible ? root.origin.link : ""
        color: Theme.blue
        font.family: Theme.fontUi
        font.pixelSize: Theme.fontBody
        font.underline: linkArea.containsMouse
        wrapMode: Text.WrapAnywhere
        Tappable {
            id: linkArea
            anchors.fill: parent
            hoverEnabled: true
            name: root.visible ? "The page at " + root.origin.name + " (opens in your browser)" : ""
            role: Accessible.Link
            ringRadius: 4
            onClicked: root.failed = !Qt.openUrlExternally(link.text)
        }
    }
    Label { visible: root.failed; Layout.fillWidth: true; text: "Your browser could not be opened. You can type the address into it."; color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone }
}
