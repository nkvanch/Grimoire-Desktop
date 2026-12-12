import QtQuick
import QtQuick.Layouts
import Grimoire

// One titled row inside a FilterPanel.
ColumnLayout {
    property string title: ""
    default property alias content: holder.data
    Layout.fillWidth: true
    spacing: Theme.space3
    Label { text: parent.title.toUpperCase(); color: Theme.dim; font.pixelSize: Theme.fontFine; font.letterSpacing: 1.1 }
    ColumnLayout { id: holder; Layout.fillWidth: true; spacing: Theme.space3 }
}
