import QtQuick
import QtQuick.Layouts
import Grimoire

// The panel under a ListBar: a row of choices for each thing a list can be narrowed by.
Rectangle {
    id: panel
    // what it uses from the page it sits in
    property var builder
    default property alias rows: column.data
    visible: builder.filtersOpen
    Layout.fillWidth: true
    implicitHeight: column.implicitHeight + 28
    radius: Theme.radius2xl
    color: Theme.surface
    border.color: Theme.border
    ColumnLayout {
        id: column
        anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
        anchors.margins: Theme.space7
        spacing: Theme.space6
    }
}
