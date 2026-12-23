import QtQuick
import QtQuick.Controls.Basic

Button {
    id: root
    property bool primary: false
    property bool tinted: false         // what can be done now, in a list where a solid button on every line would shout
    implicitHeight: 34
    implicitWidth: contentItem.implicitWidth + 28
    // a Qt button answers Space only; Enter and Return press it too, as a person expects of a focused button
    Keys.onReturnPressed: event => { if (!event.isAutoRepeat) root.click(); event.accepted = true }
    Keys.onEnterPressed: event => { if (!event.isAutoRepeat) root.click(); event.accepted = true }
    contentItem: Text {
        textFormat: Text.PlainText
        text: root.text
        color: !root.enabled ? Theme.dim : (root.primary ? Theme.goldInk : root.tinted ? Theme.pickedInk : root.flat ? Theme.muted : Theme.text)
        font.family: Theme.fontUi
        font.pixelSize: Theme.fontBodyLarge
        font.weight: root.primary ? Font.DemiBold : Font.Medium
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    scale: root.down ? 0.97 : 1
    Behavior on scale { NumberAnimation { duration: Theme.durationPress } }
    background: Rectangle {
        radius: Theme.radiusMd
        color: !root.enabled ? Theme.surface : root.primary ? (root.hovered ? Qt.lighter(Theme.gold, 1.12) : Theme.gold) : root.tinted ? (root.hovered ? Qt.tint(Theme.picked, Qt.alpha(Theme.gold, 0.2)) : Theme.picked) : root.hovered ? Theme.borderStrong : root.flat ? "transparent" : Theme.surfaceHigh
        Rectangle {
            objectName: "focusRing"
            visible: root.visualFocus   // keyboard focus only, never after a click
            anchors.fill: parent
            anchors.margins: -Theme.space1
            radius: Theme.radiusMd
            color: "transparent"
            border.color: Theme.focus
            border.width: 2
        }
    }
    Accessible.name: text
}
