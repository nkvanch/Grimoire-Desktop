import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C

// What a dialog sized by its contents holds: a column, as tall as it needs to be, that scrolls once the window is too low for all of it.
C.ScrollView {
    id: root
    default property alias rows: column.data
    readonly property real room: (C.Overlay.overlay ? C.Overlay.overlay.height : 800) - 88   // the window without the dialog's edges and a gap around it
    implicitWidth: column.implicitWidth
    implicitHeight: Math.min(column.implicitHeight, room)
    contentWidth: availableWidth
    contentHeight: column.implicitHeight
    clip: contentHeight > height
    C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff
    ColumnLayout { id: column; width: root.availableWidth; spacing: root.spacing }
}
