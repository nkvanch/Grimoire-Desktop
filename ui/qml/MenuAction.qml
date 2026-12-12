import QtQuick
import QtQuick.Controls.Basic as C

// One entry of a menu, in the window's colors (the stock menu text is dark on a dark surface). `danger` draws it in red, for what removes something.
C.MenuItem {
    id: root
    property bool danger: false
    implicitHeight: visible ? 34 : 0
    height: visible ? implicitHeight : 0
    contentItem: Text {
        textFormat: Text.PlainText
        text: root.text
        color: !root.enabled ? Theme.dim : (root.danger ? Theme.red : Theme.text)
        font.family: Theme.fontUi
        font.pixelSize: Theme.fontBodyLarge
        verticalAlignment: Text.AlignVCenter
        leftPadding: Theme.space4
    }
    background: Rectangle { radius: Theme.radiusMd; color: root.highlighted ? Theme.surface : "transparent" }
}
