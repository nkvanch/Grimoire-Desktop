import QtQuick
import QtQuick.Layouts
import Grimoire

// One titled row inside a FilterPanel.
ColumnLayout {
    property string title: ""
    default property alias content: holder.data
    Layout.fillWidth: true
    spacing: Theme.space3
    Label { text: parent.title; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    ColumnLayout { id: holder; Layout.fillWidth: true; spacing: Theme.space3 }
}
