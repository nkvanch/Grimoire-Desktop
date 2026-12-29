import QtQuick
import Grimoire

// The search of a LongList: there once the list is longer than its first rows.
FieldInput {
    objectName: "longListSearch"
    property var list
    property string what: "of them"     // what is searched: "classes"
    visible: list.isLong
    implicitWidth: 240
    implicitHeight: 34
    font.pixelSize: Theme.fontBodyLarge
    placeholderText: "Search all " + list.all.length + " " + what
    text: list.search
    onTextEdited: list.search = text
}
