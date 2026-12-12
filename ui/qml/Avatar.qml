import QtQuick

// A round badge with an initial, in the colour of what it stands for (a class, a campaign); a portrait, when there is one, in a rounded square
// instead (Qt Quick has no round clip without a shader effect, and a square picture in a circle would show its corners).
Rectangle {
    id: root
    property string label: ""
    property color tint: Theme.muted
    property int size: 40
    property string imageUri: ""
    readonly property bool hasImage: imageUri.indexOf("data:image/") === 0
    width: size
    height: size
    readonly property real cornerShare: 0.18   // a picture's corners: this share of its size
    radius: hasImage ? Math.round(size * cornerShare) : Theme.radiusFull
    color: Qt.rgba(tint.r, tint.g, tint.b, 0.20)
    border.color: tint
    border.width: 1.5
    Image {
        objectName: "avatarPicture"
        anchors.fill: parent
        anchors.margins: Theme.space1
        visible: root.hasImage
        source: root.hasImage ? root.imageUri : ""
        sourceSize.width: root.size * 2; sourceSize.height: root.size * 2
        fillMode: Image.PreserveAspectCrop
        Accessible.role: Accessible.Graphic
        Accessible.name: "Portrait of " + root.label
    }
    Text {
        textFormat: Text.PlainText
        visible: !root.hasImage
        anchors.centerIn: parent
        text: root.label.length > 0 ? root.label.trim().charAt(0).toUpperCase() : "?"
        color: root.tint
        font.family: Theme.fontSerif
        font.pixelSize: Math.round(root.size * 0.46)
        font.weight: Font.DemiBold
    }
}
