import QtQuick
import QtQuick.Shapes

Rectangle {
    id: root
    property int current: 0
    signal picked(int index)
    width: 84
    color: Theme.rail

    Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.border }

    // the stroke icons of the desktop design (24 x 24 outlines)
    readonly property var sections: [
        { label: "Home", d: "M3 11l9-8 9 8M5 9.5V20h5v-6h4v6h5V9.5" },
        { label: "Characters", d: "M16 20v-1.5a4 4 0 0 0-4-4H7a4 4 0 0 0-4 4V20M9.5 11a3.5 3.5 0 1 0 0-7 3.5 3.5 0 0 0 0 7M21 20v-1.5a4 4 0 0 0-3-3.9M16 4.2a3.5 3.5 0 0 1 0 6.6" },
        { label: "Builder", d: "M16 20v-1.5a4 4 0 0 0-4-4H7a4 4 0 0 0-4 4V20M9.5 11a3.5 3.5 0 1 0 0-7 3.5 3.5 0 0 0 0 7M19 8v6M22 11h-6" },
        { label: "Campaigns", d: "M3 6l6-2 6 2 6-2v14l-6 2-6-2-6 2V6zM9 4v14M15 6v14" },
        { label: "Homebrew", d: "M9 3h6M10 3v6l-5.5 9.5A2 2 0 0 0 6.2 21h11.6a2 2 0 0 0 1.7-2.5L14 9V3" },
        { label: "Library", d: "M4 5a2 2 0 0 1 2-2h13v16H6a2 2 0 0 0-2 2V5zM19 19v2H6" },
        { label: "Live play", d: "M14.5 17.5L3 6V3h3l11.5 11.5M13 19l6-6M16 16l4 4M19 21l2-2" },
        { label: "About", d: "M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18M12 16v-5M12 8h.01" },
        { label: "Settings", d: "M12 15a3 3 0 1 0 0-6 3 3 0 0 0 0 6M19.4 15a1.7 1.7 0 0 0 .3 1.8l.1.1a2 2 0 1 1-2.8 2.8l-.1-.1a1.7 1.7 0 0 0-1.8-.3 1.7 1.7 0 0 0-1 1.5V21a2 2 0 1 1-4 0v-.1a1.7 1.7 0 0 0-1.1-1.5 1.7 1.7 0 0 0-1.8.3l-.1.1a2 2 0 1 1-2.8-2.8l.1-.1a1.7 1.7 0 0 0 .3-1.8 1.7 1.7 0 0 0-1.5-1H3a2 2 0 1 1 0-4h.1a1.7 1.7 0 0 0 1.5-1.1 1.7 1.7 0 0 0-.3-1.8l-.1-.1a2 2 0 1 1 2.8-2.8l.1.1a1.7 1.7 0 0 0 1.8.3H9a1.7 1.7 0 0 0 1-1.5V3a2 2 0 1 1 4 0v.1a1.7 1.7 0 0 0 1 1.5 1.7 1.7 0 0 0 1.8-.3l.1-.1a2 2 0 1 1 2.8 2.8l-.1.1a1.7 1.7 0 0 0-.3 1.8V9a1.7 1.7 0 0 0 1.5 1H21a2 2 0 1 1 0 4h-.1a1.7 1.7 0 0 0-1.5 1z" }
    ]

    Column {
        anchors.top: parent.top
        anchors.topMargin: Theme.space7
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: Theme.space3

        Repeater {
            model: root.sections
            delegate: Rectangle {
                id: item
                objectName: "nav" + modelData.label.replace(/ /g, "")
                required property var modelData
                required property int index
                readonly property bool on: index === root.current
                // as tall as the rail allows: every section stays reachable at the window's smallest height
                width: 64; height: Math.max(44, Math.min(60, Math.floor((root.height - 20) / root.sections.length) - 6)); radius: Theme.radiusXl
                color: on ? Theme.surfaceHigh : (area.containsMouse ? Qt.rgba(1, 1, 1, 0.04) : "transparent")
                Column {
                    anchors.centerIn: parent
                    spacing: Theme.space2
                    Item {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 22; height: 22
                        Shape {
                            width: 24; height: 24
                            scale: 22 / 24
                            transformOrigin: Item.TopLeft
                            layer.enabled: true
                            layer.samples: 4
                            ShapePath {
                                strokeColor: item.on ? Theme.gold : Theme.dim
                                strokeWidth: 1.7
                                fillColor: "transparent"
                                capStyle: ShapePath.RoundCap
                                joinStyle: ShapePath.RoundJoin
                                PathSvg { path: item.modelData.d }
                            }
                        }
                    }
                    Text {
                        textFormat: Text.PlainText
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: item.modelData.label
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.fontLabel
                        color: item.on ? Theme.gold : Theme.dim
                    }
                }
                Tappable { id: area; anchors.fill: parent; hoverEnabled: true; name: item.modelData.label; role: Accessible.PageTab; checkable: true; checked: item.on; onClicked: root.picked(item.index) }
            }
        }
    }
}
