import QtQuick
import QtQuick.Layouts
import QtQuick.Dialogs
import QtQuick.Controls.Basic

// The picture a record may carry (photos plan): a preview of the icon, Choose and Remove, and why a file was refused. A picked file becomes
// the two sizes the record keeps (see PreparedPicture.h), handed out together through `picked`.
ColumnLayout {
    id: root
    property var source: null            // the HomebrewViewModel (pictureFrom)
    property string iconUri: ""
    property string recordName: ""       // what a screen reader calls the preview
    property string problem: ""
    signal picked(string iconUri, string detailUri)
    signal removed()
    signal failed(string error)         // the page keeps the message, so it goes with the record it was about
    readonly property bool has: iconUri.indexOf("data:image/") === 0
    spacing: Theme.space4

    Label { text: "Picture (optional)"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        Rectangle {
            Layout.preferredWidth: 96; Layout.preferredHeight: 96
            radius: Theme.radiusLg; color: Theme.surface; border.color: Theme.border; clip: true
            Image {
                objectName: "picturePreview"
                anchors.fill: parent
                source: root.has ? root.iconUri : ""
                sourceSize.width: 192; sourceSize.height: 192
                fillMode: Image.PreserveAspectCrop
                visible: root.has
                Accessible.role: Accessible.Graphic
                Accessible.name: "Picture of " + (root.recordName || "this record")
            }
            Label {
                anchors.centerIn: parent
                visible: !root.has
                text: "No picture"; color: Theme.dim; font.pixelSize: Theme.fontBody
            }
        }
        ColumnLayout {
            spacing: Theme.space4
            PushButton { objectName: "pictureChoose"; text: root.has ? "Choose another" : "Choose a picture"; onClicked: dialog.open() }
            PushButton {
                objectName: "pictureRemove"
                visible: root.iconUri.length > 0   // also what is not a picture (from a pack or the phone): it can be taken off
                text: "Remove picture"
                onClicked: root.removed()
            }
        }
        Item { Layout.fillWidth: true }
    }
    Label {
        visible: root.problem.length > 0
        Layout.fillWidth: true; text: root.problem
        color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
    }

    FileDialog {
        id: dialog
        title: "Choose a picture"
        nameFilters: ["Pictures (*.png *.jpg *.jpeg *.gif *.bmp *.webp)", "All files (*)"]
        onAccepted: {
            const p = root.source.pictureFrom(selectedFile)
            if (p.ok) root.picked(p.iconUri, p.detailUri)
            else root.failed(p.error)
        }
    }
}
