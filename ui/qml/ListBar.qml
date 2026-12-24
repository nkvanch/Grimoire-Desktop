import QtQuick
import QtQuick.Layouts
import Grimoire

// Search and order, above a list of species, classes or backgrounds. Where one line is too short for all of it, the order goes under the search.
GridLayout {
    id: bar
    readonly property bool narrow: width < 620
    // what it uses from the page it sits in
    property var builder
    property string what: ""
    property var sorts: [{ id: "name", label: "A\u2013Z" }]
    columnSpacing: Theme.space5
    rowSpacing: Theme.space4
    FieldInput {
        id: searchField
        Layout.row: 0; Layout.column: 0; Layout.columnSpan: bar.narrow ? 2 : 1
        Layout.fillWidth: true
        Layout.maximumWidth: bar.narrow ? Number.POSITIVE_INFINITY : 360
        Layout.preferredHeight: 34
        leftPadding: Theme.space6
        text: builder.search
        placeholderText: "Search " + parent.what
        placeholderTextColor: Theme.dim
        color: Theme.text
        font.pixelSize: Theme.fontBodyLarge
        font.family: Theme.fontUi
        selectByMouse: true
        background: Rectangle { color: Theme.surface; radius: Theme.radiusLg; border.color: searchField.activeFocus ? Theme.gold : Theme.border }
        onTextEdited: builder.search = text
    }
    Label { Layout.row: bar.narrow ? 1 : 0; Layout.column: bar.narrow ? 0 : 1; text: "Sort"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips {
        Layout.row: bar.narrow ? 1 : 0; Layout.column: bar.narrow ? 1 : 2; Layout.columnSpan: bar.narrow ? 2 : 1
        Layout.fillWidth: bar.narrow
        options: parent.sorts
        value: builder.sortBy
        onPicked: (id) => { builder.sortBy = id }
    }
    Item { visible: !bar.narrow; Layout.row: 0; Layout.column: 3; Layout.fillWidth: true }
    PushButton {
        Layout.row: 0; Layout.column: bar.narrow ? 2 : 4
        text: "Filters" + (builder.activeFilterCount > 0 ? " (" + builder.activeFilterCount + ")" : "")
        primary: builder.activeFilterCount > 0
        onClicked: builder.filtersOpen = !builder.filtersOpen
    }
}
