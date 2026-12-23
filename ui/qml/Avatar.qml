import QtQuick

// A seal with an initial, in the colour of what it stands for (a class, a campaign); a portrait, when there is one, in a rounded square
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
    readonly property real rimShare: 0.09      // how far in a seal's rim stands: this share of its size
    radius: hasImage ? Math.round(size * cornerShare) : Theme.radiusFull
    readonly property color stone: Qt.hsla(tint.hslHue, tint.hslSaturation * 0.7, 0.30, 1)   // dark enough for the white letter on any colour
    color: stone
    Rectangle {   // the rim the stamp leaves
        visible: !root.hasImage
        anchors.fill: parent
        anchors.margins: Math.max(Theme.space1, root.size * root.rimShare)
        radius: Theme.radiusFull
        color: Qt.darker(root.stone, 1.18)
        border.color: Qt.lighter(root.stone, 1.45)
        border.width: Math.max(1, root.size / 40)
    }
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
        color: Theme.dieInk
        font.family: Theme.fontSerif
        font.pixelSize: Math.round(root.size * 0.46)
    }
}
