import QtQuick
import QtQuick.Controls.Basic

Button {
    id: root
    property bool primary: false
    implicitHeight: 34
    implicitWidth: contentItem.implicitWidth + 28
    // a Qt button answers Space only; Enter and Return press it too, as a person expects of a focused button
    Keys.onReturnPressed: event => { if (!event.isAutoRepeat) root.click(); event.accepted = true }
    Keys.onEnterPressed: event => { if (!event.isAutoRepeat) root.click(); event.accepted = true }
    contentItem: Text {
        textFormat: Text.PlainText
        text: root.text
        color: root.primary ? Theme.goldInk : Theme.text
        font.family: Theme.fontUi
        font.pixelSize: Theme.fontBodyLarge
        font.weight: Font.Medium
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        radius: Theme.radiusLg
        color: root.primary ? Theme.gold : Theme.surfaceHigh
        border.color: root.primary ? Theme.gold : (root.hovered ? Theme.borderStrong : Theme.border)
        opacity: root.enabled ? 1.0 : 0.5
        Rectangle {
            objectName: "focusRing"
            visible: root.visualFocus   // keyboard focus only, never after a click
            anchors.fill: parent
            anchors.margins: -Theme.space1
            radius: Theme.radiusXl
            color: "transparent"
            border.color: Theme.focus
            border.width: 2
        }
    }
    Accessible.name: text
}
