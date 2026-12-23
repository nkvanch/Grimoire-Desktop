import QtQuick
import QtQuick.Shapes

// The hit points as a d20 seen from the front: as full as the character is healthy, with the hit points left on its face.
Item {
    id: root
    property int value: 0
    property int maximum: 0
    property int size: 88
    implicitWidth: size
    implicitHeight: size
    property real level: maximum > 0 ? Math.max(0, Math.min(1, value / maximum)) : 0
    Behavior on level { NumberAnimation { duration: Theme.durationMove; easing.type: Easing.OutCubic } }

    // the die on a 24-unit grid: six corners, and the face that looks at us
    readonly property var corners: [0, 1, 2, 3, 4, 5].map(i => Qt.point(12 + 11 * Math.sin(i * Math.PI / 3), 12 - 11 * Math.cos(i * Math.PI / 3)))
    readonly property var face: [Qt.point(12, 5), Qt.point(18.4, 15.9), Qt.point(5.6, 15.9)]
    function at(p) { return (p.x * size / 24).toFixed(2) + " " + (p.y * size / 24).toFixed(2) }
    function between(a, b, t) { return Qt.point(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t) }
    // the outline with its corners rounded off
    readonly property string outline: {
        let d = ""
        for (let i = 0; i < 6; ++i) {
            const here = corners[i], before = corners[(i + 5) % 6], after = corners[(i + 1) % 6]
            d += (i === 0 ? "M " : "L ") + at(between(here, before, 0.16)) + " Q " + at(here) + " " + at(between(here, after, 0.16)) + " "
        }
        return d + "Z"
    }
    // the edges, from where the rounded corners are to the face
    readonly property string edges: "M " + face.map(at).join(" L ") + " Z "
        + [[0, 0], [1, 0], [1, 1], [2, 1], [3, 1], [3, 2], [4, 2], [5, 2], [5, 0]].map(e => "M " + at(between(corners[e[0]], Qt.point(12, 12), 0.04)) + " L " + at(face[e[1]])).join(" ")

    component Body: Shape {
        id: body
        property color fill
        width: root.size; height: root.size
        preferredRendererType: Shape.CurveRenderer
        ShapePath { strokeWidth: -1; fillColor: body.fill; PathSvg { path: root.outline } }
    }
    Body { fill: Theme.dieEmpty }
    Item {
        anchors.bottom: parent.bottom
        width: root.size
        height: root.size * root.level
        clip: true
        Body { fill: root.value * 4 > root.maximum ? Theme.die : Theme.dieLow; anchors.bottom: parent.bottom }
    }
    Shape {
        width: root.size; height: root.size
        preferredRendererType: Shape.CurveRenderer
        ShapePath { strokeWidth: 1; strokeColor: Qt.alpha(Theme.dieInk, 0.28); fillColor: "transparent"; joinStyle: ShapePath.RoundJoin; PathSvg { path: root.edges } }
    }
    Text {
        textFormat: Text.PlainText
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.size * 0.5 - height / 2
        text: root.value
        color: Theme.dieInk
        font.family: Theme.fontSerif
        font.pixelSize: Math.round(root.size * (text.length > 2 ? 0.31 : 0.38))
    }
}
