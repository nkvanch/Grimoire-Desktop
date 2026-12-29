import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// The bag: what is worn and carried, attunement, coin. `character` is the CharacterViewModel.
Card {
    id: root
    property var character
    implicitHeight: column.implicitHeight + 32
    // G04: the sheet owns the shared PreviewDialog, so the row's preview just hands it the label/rows/confirm-action
    signal previewRequested(string label, var rows, var confirmFn)

    function openAdd() {
        searchField.text = ""
        results.model = root.character.bag.findItems("")
        addDialog.open()
        searchField.forceActiveFocus()
    }

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.space8
        spacing: Theme.space5

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space5
            SectionTitle { text: "Equipment"; Layout.fillWidth: true }
            Label {
                visible: root.character.bag.attunedCount > 0 || root.character.bag.attunementLimit !== 3
                text: "Attuned " + root.character.bag.attunedCount + " / " + root.character.bag.attunementLimit
                color: root.character.bag.attunedCount >= root.character.bag.attunementLimit ? Theme.gold : Theme.muted
                font.pixelSize: Theme.fontBody
            }
            PushButton { text: "Add item…"; implicitHeight: 26; onClicked: root.openAdd() }
        }

        // coin
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            Repeater {
                model: [
                    { k: "pp", label: "PP" }, { k: "gp", label: "GP" }, { k: "ep", label: "EP" }, { k: "sp", label: "SP" }, { k: "cp", label: "CP" }
                ]
                delegate: RowLayout {
                    id: coin
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: Theme.space2
                    Label { text: coin.modelData.label; color: Theme.dim; font.pixelSize: Theme.fontLabel }
                    FieldInput {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 28
                        text: String(root.character.bag.coins[coin.modelData.k])
                        color: Theme.text
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.fontBodyLarge
                        horizontalAlignment: Text.AlignRight
                        leftPadding: Theme.space3
                        rightPadding: Theme.space3
                        selectByMouse: true
                        inputMethodHints: Qt.ImhDigitsOnly
                        validator: IntValidator { bottom: 0; top: 99999999 }
                        background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: parent.activeFocus ? Theme.gold : Theme.border }
                        onEditingFinished: root.character.bag.setCoin(coin.modelData.k, parseInt(text) || 0)
                    }
                }
            }
        }

        Label {
            visible: root.character.bag.inventory.length === 0
            Layout.fillWidth: true
            text: "Nothing yet. Add an item, or equip one that came with the class."
            color: Theme.dim
            font.pixelSize: Theme.fontBodyLarge
            wrapMode: Text.Wrap
            elide: Text.ElideNone
        }

        Repeater {
            model: root.character.bag.inventory
            delegate: Rectangle {
                id: row
                required property var modelData
                Layout.fillWidth: true
                implicitHeight: Math.max(44, rowGrid.implicitHeight + 12)
                // the buttons go under the name when the column is too narrow for them beside it
                readonly property bool twoLines: width < 640
                color: "transparent"
                Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.border }
                GridLayout {
                    id: rowGrid
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    columnSpacing: Theme.space4
                    rowSpacing: Theme.space3
                    columns: row.twoLines ? 1 : 2
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.space4
                        Image {
                            visible: (row.modelData.imageUri || "").length > 0
                            Layout.preferredWidth: 32; Layout.preferredHeight: 32
                            source: row.modelData.imageUri || ""
                            sourceSize.width: 64; sourceSize.height: 64
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            RowLayout {
                                spacing: Theme.space4
                                Label { text: row.modelData.name; textFormat: Text.PlainText; font.weight: Font.Medium; elide: Text.ElideRight; Layout.maximumWidth: 250 }
                                Text {
                                    textFormat: Text.PlainText
                                    visible: row.modelData.quantity > 1
                                    text: "×" + row.modelData.quantity
                                    color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge
                                }
                            }
                            Label {
                                text: (row.modelData.worn ? "Worn" : "In the bag") + "  ·  " + row.modelData.kind
                                      + (row.modelData.needsAttunement ? (row.modelData.attuned ? "  ·  attuned" : "  ·  needs attunement") : "")
                                      + (row.modelData.infusion.length > 0 ? "  ·  infused: " + row.modelData.infusion : "")
                                      + (row.modelData.pinnedUnavailable ? "  ·  pinned version unavailable: the installed version is shown, and steps that need it are off" : "")
                                objectName: row.modelData.pinnedUnavailable ? "pinnedUnavailable" : ""
                                color: row.modelData.pinnedUnavailable ? Theme.gold : (row.modelData.worn ? Theme.gold : Theme.dim)
                                font.pixelSize: Theme.fontLabel
                            }
                            // an item that works in more than one way: its modes, the one in force lit (core FeatureModes)
                            Repeater {
                                model: row.modelData.modes || []
                                delegate: Chips {
                                    required property var modelData
                                    objectName: "modeSwitch_" + modelData.key
                                    Layout.topMargin: Theme.space2
                                    pills: true
                                    options: modelData.options
                                    value: modelData.active
                                    onPicked: (id) => { root.character.play.setMode(modelData.key, id) }
                                }
                            }
                        }
                    }
                    // the buttons: beside the name, or on a line of their own under it, wrapping when even that line is too short
                    Flow {
                        id: rowActions
                        readonly property real naturalWidth: {
                            let w = 0, n = 0
                            for (const c of children) if (c.visible) { w += c.width; ++n }
                            return w + Math.max(0, n - 1) * spacing
                        }
                        Layout.fillWidth: row.twoLines
                        Layout.preferredWidth: row.twoLines ? 0 : naturalWidth
                        Layout.minimumWidth: 0
                        spacing: Theme.space4
                        // fixed slots, so the buttons line up from row to row
                        Row {
                            visible: !row.twoLines || (row.modelData.stackable && !row.modelData.worn)   // on its own line, no empty slot to line up with
                            width: 64
                            height: 26
                            spacing: Theme.space4
                            PushButton {
                                visible: row.modelData.stackable && !row.modelData.worn
                                text: "−"; width: 28; implicitHeight: 26
                                onClicked: root.character.bag.changeQuantity(row.modelData.itemId, -1, row.modelData.instanceId)
                            }
                            PushButton {
                                visible: row.modelData.stackable && !row.modelData.worn
                                text: "+"; width: 28; implicitHeight: 26
                                onClicked: root.character.bag.changeQuantity(row.modelData.itemId, 1, row.modelData.instanceId)
                            }
                        }
                        Item {
                            visible: !row.twoLines || row.modelData.needsAttunement
                            width: 120
                            height: 26
                            PushButton {
                                visible: row.modelData.needsAttunement
                                anchors.fill: parent
                                text: row.modelData.attuned ? "End attunement" : "Attune"
                                implicitHeight: 26
                                onClicked: root.character.bag.toggleAttunement(row.modelData.itemId, row.modelData.instanceId)
                            }
                        }
                        PushButton {
                            objectName: "itemCustomize"
                            width: 78
                            text: "Customize"; implicitHeight: 26
                            onClicked: customizeDialog.openFor(row.modelData.instanceId, row.modelData.itemId)
                        }
                        PushButton {
                            width: 72
                            text: "Preview"; implicitHeight: 26
                            onClicked: {
                                if (row.modelData.worn) {
                                    root.previewRequested("Put away " + row.modelData.name,
                                                           root.character.bag.previewUnequip(row.modelData.itemId, row.modelData.instanceId),
                                                           () => { root.character.bag.unequip(row.modelData.itemId, row.modelData.instanceId) })
                                } else {
                                    root.previewRequested("Equip " + row.modelData.name,
                                                           root.character.bag.previewEquip(row.modelData.itemId, row.modelData.instanceId),
                                                           () => { root.character.bag.equip(row.modelData.itemId, row.modelData.instanceId) })
                                }
                            }
                        }
                        Row {   // together, so the last one never falls to a line of its own
                            spacing: Theme.space4
                            PushButton {
                                width: 84
                                text: row.modelData.worn ? "Put away" : "Equip"
                                implicitHeight: 26
                                primary: !row.modelData.worn && row.modelData.kind !== "Gear"
                                onClicked: row.modelData.worn ? root.character.bag.unequip(row.modelData.itemId, row.modelData.instanceId)
                                                              : root.character.bag.equip(row.modelData.itemId, row.modelData.instanceId)
                            }
                            PushButton {
                                width: 34
                                text: "✕"; implicitHeight: 26
                                onClicked: root.character.bag.removeItem(row.modelData.itemId, row.modelData.instanceId)
                            }
                        }
                    }
                }
            }
        }

        // loadouts (G07): a named snapshot of what's worn and prepared
        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            SectionTitle { text: "Loadouts"; Layout.fillWidth: true; Layout.minimumWidth: implicitWidth }
            FieldInput {
                id: loadoutNameField
                objectName: "loadoutName"
                Layout.fillWidth: true   // the field gives way before the heading is cut
                Layout.minimumWidth: 60
                Layout.maximumWidth: 160
                Layout.preferredHeight: 28
                placeholderText: "Name this loadout"
                placeholderTextColor: Theme.dim
                color: Theme.text
                font.pixelSize: Theme.fontBodyLarge
                background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: loadoutNameField.activeFocus ? Theme.gold : Theme.border }
            }
            PushButton {
                objectName: "loadoutSave"
                text: "Save current as…"; implicitHeight: 28
                enabled: loadoutNameField.text.trim().length > 0
                onClicked: { root.character.bag.saveLoadout(loadoutNameField.text.trim()); loadoutNameField.text = "" }
            }
        }
        Label {
            objectName: "noLoadouts"
            visible: root.character.bag.loadouts.length === 0
            text: "No loadouts saved yet."
            color: Theme.dim; font.pixelSize: Theme.fontBody
        }
        Repeater {
            model: root.character.bag.loadouts
            delegate: RowLayout {
                id: loadoutRow
                objectName: "loadoutRow"
                required property var modelData
                Layout.fillWidth: true
                spacing: Theme.space4
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Label { text: loadoutRow.modelData.name; font.weight: Font.Medium }
                    Label {
                        text: loadoutRow.modelData.itemCount + " item(s), " + loadoutRow.modelData.spellCount + " prepared spell(s)"
                        color: Theme.dim; font.pixelSize: Theme.fontLabel
                    }
                }
                PushButton { text: "Apply"; implicitHeight: 26; onClicked: root.character.bag.applyLoadout(loadoutRow.modelData.id) }
                PushButton { objectName: "loadoutDelete"; text: "✕"; implicitHeight: 26; onClicked: root.character.bag.deleteLoadout(loadoutRow.modelData.id) }
            }
        }
    }

    // an item made the person's own: its name, description, numbers and uses
    ItemCustomizeDialog { id: customizeDialog; objectName: "itemCustomizeDialog"; character: root.character }

    // choosing an item of the library to add
    C.Popup {
        id: addDialog
        modal: true
        focus: true
        parent: C.Overlay.overlay
        anchors.centerIn: parent
        width: 460
        height: 520
        padding: Theme.space10
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

        contentItem: ColumnLayout {
            spacing: Theme.space6
            Text { textFormat: Text.PlainText; text: "Add an item"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
            FieldInput {
                id: searchField
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                leftPadding: Theme.space6
                placeholderText: "Search by name"
                placeholderTextColor: Theme.dim
                color: Theme.text
                font.pixelSize: Theme.fontEmphasis
                font.family: Theme.fontUi
                background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: searchField.activeFocus ? Theme.gold : Theme.border }
                onTextEdited: results.model = root.character.bag.findItems(text)
            }
            ListView {
                id: results
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 0
                C.ScrollBar.vertical: C.ScrollBar {}
                delegate: Rectangle {
                    id: itemRow
                    required property var modelData
                    width: ListView.view.width
                    height: 40
                    color: hover.containsMouse ? Theme.surface : "transparent"
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.space4
                        anchors.rightMargin: Theme.space4
                        spacing: Theme.space5
                        Label { text: itemRow.modelData.name; Layout.fillWidth: true; elide: Text.ElideRight }
                        Label { text: itemRow.modelData.kind; color: Theme.dim; font.pixelSize: Theme.fontBody }
                        Label { text: itemRow.modelData.cost; color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.preferredWidth: 60; horizontalAlignment: Text.AlignRight }
                    }
                    Tappable {
                        id: hover
                        anchors.fill: parent
                        hoverEnabled: true
                        name: "Add " + itemRow.modelData.name
                        onClicked: { root.character.bag.addItem(itemRow.modelData.id); addDialog.close() }
                    }
                }
            }
            PushButton { Layout.alignment: Qt.AlignHCenter; text: "Close"; onClicked: addDialog.close() }
        }
    }
}
