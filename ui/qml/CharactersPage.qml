import QtQuick
import QtQuick.Layouts
import QtQuick.Dialogs
import QtQuick.Controls.Basic as C
import Grimoire

// The characters kept on this computer, as a list to pick from. Opening one shows its sheet; making a new one is the Builder.
Item {
    id: page
    readonly property int emptyStateTop: 80   // how far the "no characters yet" line sits below the header
    property var character                  // CharacterViewModel
    property var deleter                    // DeleteCharacterDialog
    signal openRequested(string id)
    signal builderRequested()
    signal importRequested()

    property var rows: []
    property string hiddenUndoFor: ""

    // narrowing the list: a name to search for, an order, and a class and a species to keep (empty: any). Listing only, no rules.
    property string search: ""
    property string sortBy: "updated"          // updated (the order they are kept in: last played first) | name | level
    property string classFilter: ""
    property string speciesFilter: ""
    function distinct(key) {
        const seen = []
        for (const r of rows) if (r[key] && seen.indexOf(r[key]) < 0) seen.push(r[key])
        return seen.sort((a, b) => a.localeCompare(b))
    }
    readonly property var classOptions: distinct("className")
    readonly property var speciesOptions: distinct("speciesName")
    readonly property var shownRows: {
        const needle = search.trim().toLowerCase()
        const list = rows.filter(r => (needle.length === 0 || (r.name || "").toLowerCase().indexOf(needle) >= 0)
                                      && (classFilter.length === 0 || r.className === classFilter)
                                      && (speciesFilter.length === 0 || r.speciesName === speciesFilter))
        if (sortBy === "name") list.sort((a, b) => (a.name || "").localeCompare(b.name || ""))
        else if (sortBy === "level") list.sort((a, b) => (b.level || 0) - (a.level || 0) || (a.name || "").localeCompare(b.name || ""))
        return list
    }
    function reload() { rows = character.kept.storedCharacters() }
    onVisibleChanged: if (visible) reload()
    Component.onCompleted: reload()
    Connections {
        target: page.character.kept
        function onStoredChanged() { if (page.visible) page.reload() }
    }
    Connections {
        target: page.deleter
        function onDeleted() { page.hiddenUndoFor = "" }
    }

    property string exportId: ""
    property string exportError: ""
    FileDialog {
        id: exportDialog
        title: "Save the character for the phone app"
        fileMode: FileDialog.SaveFile
        nameFilters: ["Grimoire character (*.json)"]
        defaultSuffix: "json"
        onAccepted: page.exportError = page.character.kept.exportStored(page.exportId, selectedFile)
    }

    ColumnLayout {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(parent.width - 56, 1100)
        spacing: Theme.space9

        // title
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: Theme.space11
            spacing: Theme.space6
            ColumnLayout {
                spacing: Theme.space2
                Text { textFormat: Text.PlainText; text: "Characters"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontDisplayLarge; font.weight: Font.DemiBold }
                Label {
                    text: page.rows.length === 0 ? "None kept on this computer yet."
                          : page.rows.length + (page.rows.length === 1 ? " character" : " characters") + " kept on this computer. Pick one to open its sheet."
                    color: Theme.muted; font.pixelSize: Theme.fontBodyLarge
                }
            }
            Item { Layout.fillWidth: true }
            PushButton { text: "Import a file…"; onClicked: page.importRequested() }
            PushButton { text: "New character"; primary: true; onClicked: page.builderRequested() }
        }

        // a character was just deleted: it can be put back
        Rectangle {
            visible: page.character.kept.lastDeleted.length > 0 && page.hiddenUndoFor !== page.character.kept.lastDeleted
            Layout.fillWidth: true
            implicitHeight: 48
            radius: Theme.radiusXl
            color: Theme.surface
            border.color: Theme.goldDim
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.space7
                anchors.rightMargin: Theme.space5
                spacing: Theme.space5
                Label {
                    Layout.fillWidth: true
                    text: "Deleted " + page.character.kept.lastDeleted + ". A copy is in " + page.character.kept.deletedFolder() + "."
                    elide: Text.ElideMiddle
                }
                PushButton { text: "Undo"; primary: true; onClicked: page.deleter.undo() }
                PushButton { text: "Dismiss"; onClicked: page.hiddenUndoFor = page.character.kept.lastDeleted }
            }
        }
        Label { visible: page.exportError.length > 0; text: page.exportError; color: Theme.red; font.pixelSize: Theme.fontBodyLarge }

        Flow {
            visible: page.rows.length > 0
            Layout.fillWidth: true
            spacing: Theme.space5
            FieldInput {
                id: searchField
                objectName: "characterSearch"
                width: 220; height: 34
                leftPadding: Theme.space5
                placeholderText: "Search by name"
                placeholderTextColor: Theme.dim
                color: Theme.text
                font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontUi
                background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: searchField.activeFocus ? Theme.gold : Theme.border }
                onTextChanged: page.search = text
            }
            Chips {
                objectName: "characterSort"
                options: [{ id: "updated", label: "Last played" }, { id: "name", label: "Name" }, { id: "level", label: "Level" }]
                value: page.sortBy
                onPicked: id => page.sortBy = id
            }
            Chips {
                objectName: "characterClassFilter"
                visible: page.classOptions.length > 1
                pills: true
                options: [{ id: "", label: "Any class" }].concat(page.classOptions.map(c => ({ id: c, label: c })))
                value: page.classFilter
                onPicked: id => page.classFilter = id
            }
            Chips {
                objectName: "characterSpeciesFilter"
                visible: page.speciesOptions.length > 1
                pills: true
                options: [{ id: "", label: "Any species" }].concat(page.speciesOptions.map(s => ({ id: s, label: s })))
                value: page.speciesFilter
                onPicked: id => page.speciesFilter = id
            }
        }
        Label {
            objectName: "noCharacterMatch"
            visible: page.rows.length > 0 && page.shownRows.length === 0
            text: "No character matches. Clear the search or pick \"Any\" to see them all."
            color: Theme.muted; font.pixelSize: Theme.fontBodyLarge
        }

        // nothing kept
        Column {
            objectName: "noCharacters"
            visible: page.rows.length === 0
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: page.emptyStateTop
            spacing: Theme.space6
            Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter; text: "No characters yet"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadline }
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "Build one from scratch, or import a character file exported from the Grimoire phone app."
                color: Theme.muted
            }
            PushButton { anchors.horizontalCenter: parent.horizontalCenter; text: "Open the Builder"; primary: true; onClicked: page.builderRequested() }
        }

        // the list
        C.ScrollView {
            visible: page.rows.length > 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true
            C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

            Flow {
                id: flow
                width: parent.width
                spacing: Theme.space8
                // as many columns as fit, each at least 300 wide
                readonly property int columns: Math.max(1, Math.floor((width + spacing) / (300 + spacing)))
                readonly property real cardWidth: (width - (columns - 1) * spacing) / columns
                Repeater {
                    model: page.shownRows
                    delegate: Rectangle {
                        id: card
                        objectName: "characterCard"
                        required property var modelData
                        readonly property string cardName: modelData.name
                        readonly property color tint: Theme.classColor(modelData.classId)
                        width: flow.cardWidth
                        height: 150
                        radius: Theme.radius2xl
                        color: Qt.rgba(tint.r, tint.g, tint.b, area.containsMouse ? 0.16 : 0.08)
                        border.color: Qt.rgba(tint.r, tint.g, tint.b, modelData.current ? 0.95 : 0.5)

                        Tappable { id: area; anchors.fill: parent; hoverEnabled: true; name: "Open " + card.modelData.name; ringRadius: 12; onClicked: page.openRequested(card.modelData.id) }

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: Theme.space8
                            spacing: Theme.space2
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.space6
                                Avatar { size: 42; label: card.modelData.name; tint: card.tint; imageUri: card.modelData.portraitUri || "" }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.hairline
                                    Text {
                                        textFormat: Text.PlainText
                                        Layout.fillWidth: true
                                        text: card.modelData.name
                                        color: Theme.text
                                        font.family: Theme.fontSerif
                                        font.pixelSize: Theme.fontTitleLarge
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                    }
                                    Label { Layout.fillWidth: true; text: card.modelData.subtitle; color: card.tint; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight }
                                }
                            }
                            Item { Layout.fillHeight: true }
                            RowLayout {
                                Layout.fillWidth: true
                                visible: card.modelData.maxHp > 0
                                spacing: Theme.space5
                                Label { text: "HP"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                                Rectangle {
                                    Layout.fillWidth: true; Layout.preferredHeight: 6; radius: Theme.radiusFull; color: Theme.surfaceHigh
                                    Rectangle {
                                        height: parent.height; radius: Theme.radiusSm
                                        width: card.modelData.maxHp > 0 ? parent.width * Math.max(0, card.modelData.hp) / card.modelData.maxHp : 0
                                        color: card.modelData.hp * 4 > card.modelData.maxHp ? Theme.green : Theme.red
                                    }
                                }
                                Text { textFormat: Text.PlainText; text: card.modelData.hp + " / " + card.modelData.maxHp; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontBodyLarge }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.space2
                                Label { Layout.fillWidth: true; text: "Played " + card.modelData.updatedText; color: Theme.dim; font.pixelSize: Theme.fontBody }
                                // quiet until the card is pointed at, so a list of them is not a wall of buttons
                                PushButton {
                                    text: "Export…"; implicitHeight: 26
                                    opacity: area.containsMouse || hovered ? 1 : 0.0
                                    onClicked: { page.exportId = card.modelData.id; exportDialog.open() }
                                }
                                PushButton {
                                    text: "Delete…"; implicitHeight: 26
                                    opacity: area.containsMouse || hovered ? 1 : 0.0
                                    onClicked: page.deleter.openFor(card.modelData.id, card.modelData.name, card.modelData.subtitle)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
