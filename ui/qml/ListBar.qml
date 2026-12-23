import QtQuick
import QtQuick.Layouts
import Grimoire

// Search and order, above a list of species, classes or backgrounds.
RowLayout {
    // what it uses from the page it sits in
    property var builder
    property string what: ""
    property var sorts: [{ id: "name", label: "A\u2013Z" }]
    spacing: Theme.space5
    FieldInput {
        id: searchField
        Layout.fillWidth: true
        Layout.maximumWidth: 360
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
    Label { text: "Sort"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips {
        options: parent.sorts
        value: builder.sortBy
        onPicked: (id) => { builder.sortBy = id }
    }
    Item { Layout.fillWidth: true }
    PushButton {
        text: "Filters" + (builder.activeFilterCount > 0 ? " (" + builder.activeFilterCount + ")" : "")
        primary: builder.activeFilterCount > 0
        onClicked: builder.filtersOpen = !builder.filtersOpen
    }
}
