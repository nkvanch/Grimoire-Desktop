import QtQuick
import QtQuick.Layouts
import Grimoire

// The sheet's right column: spells, slots, status, equipment and what was added by hand.
ColumnLayout {
    id: sideColumn
    objectName: "sideColumn"
    // what it uses from the page it sits in
    property var character
    property var prepareSpellsDialog
    property var previewDialog
    property var replaceSpellDialog
    property var root
    property var hasPreparing
    // its parts the page reaches
    property alias bagCard: bagCard
    property alias sheetSpellDrawer: sheetSpellDrawer
    property alias statusCard: statusCard
    visible: root.mode === "combat"
    width: root.rightWidth
    spacing: Theme.space7

    Card {
        objectName: "spellsCard"
        // a class that prepares has nothing to show until it has prepared, and the card is where it prepares
        visible: character.play.spellCards.length > 0 || hasPreparing
        Layout.fillWidth: true
        Layout.preferredHeight: spellsColumn.implicitHeight + 32
        ColumnLayout {
            id: spellsColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Theme.space8
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                SectionTitle { text: "Spells"; Layout.fillWidth: true }
                Label {
                    objectName: "preparedLine"
                    readonly property var summary: character.play.spellCards.length >= 0 ? character.spells.preparedSummary() : ({})
                    visible: summary.applies === true
                    text: summary.line + (summary.over ? " (over the usual number)" : "")
                    color: summary.over ? Theme.red : Theme.gold
                    font.pixelSize: Theme.fontBody
                }
                PushButton {
                    objectName: "prepareButton"
                    visible: hasPreparing
                    text: "Prepare…"
                    implicitHeight: 24
                    onClicked: prepareSpellsDialog.openDialog()
                }
                PushButton { objectName: "replaceSpellButton"; text: "Replace…"; implicitHeight: 24; onClicked: replaceSpellDialog.openDialog() }
                Label { visible: character.play.concentrating.length > 0; text: "Concentrating on " + character.play.concentrating; color: Theme.gold; font.pixelSize: Theme.fontBody }
                PushButton { visible: character.play.concentrating.length > 0; text: "Stop"; implicitHeight: 24; onClicked: character.play.stopConcentrating() }
            }
            Repeater {
                model: character.play.spellCards
                delegate: CardRow {
                    required property var modelData
                    card: modelData
                    isSpell: true
                    onTogglePrepare: (c) => { character.spells.togglePrepared(c.featureId) }
                    onAct: (c) => { root.cast(c) }   // the same decision as casting from the quick search: one place
                    onDetails: (c) => { sheetSpellDrawer.openFor(c.featureId) }
                    onFavorite: (c) => { character.play.toggleFavorite(c.featureId, c.sourceId) }
                }
            }
            SpellDetailDrawer { id: sheetSpellDrawer; character: sideColumn.character; removable: true }
        }
    }

    Card {
        visible: character.spells.spellSlots.length > 0
        Layout.fillWidth: true
        Layout.preferredHeight: slotsColumn.implicitHeight + 32
        ColumnLayout {
            id: slotsColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Theme.space8
            spacing: Theme.space5
            SectionTitle { text: "Spell slots" }
            Repeater {
                model: character.spells.spellSlots
                delegate: RowLayout {
                    id: slotRow
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: Theme.space6
                    Text { textFormat: Text.PlainText; text: "Level " + slotRow.modelData.tier; color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; Layout.preferredWidth: 70 }
                    Row {
                        spacing: Theme.space3
                        Repeater {
                            model: slotRow.modelData.total
                            delegate: Rectangle {
                                required property int index
                                width: 16; height: 16; radius: Theme.radiusSm
                                color: "transparent"
                                border.width: 1.5
                                border.color: Theme.gold
                                Rectangle {
                                    anchors.fill: parent
                                    anchors.margins: Theme.space1
                                    radius: Theme.radiusXs
                                    color: Theme.gold
                                    visible: parent.index < slotRow.modelData.total - slotRow.modelData.used
                                }
                            }
                        }
                    }
                    Item { Layout.fillWidth: true }
                    PushButton { text: "Spend"; implicitHeight: 28; onClicked: character.spells.spendSlot(slotRow.modelData.tier) }
                    PushButton { text: "Restore"; implicitHeight: 28; onClicked: character.spells.restoreSlot(slotRow.modelData.tier) }
                }
            }
        }
    }

    SheetStatus {
        id: statusCard
        Layout.fillWidth: true
        Layout.preferredHeight: implicitHeight
        character: sideColumn.character
    }

    SheetBag {
        objectName: "sheetBag"
        id: bagCard
        Layout.fillWidth: true
        Layout.preferredHeight: implicitHeight
        character: sideColumn.character
        onPreviewRequested: (label, rows, confirmFn) => previewDialog.openFor(label, rows, confirmFn)
    }

    InfusionList {
        objectName: "infusionList"
        Layout.fillWidth: true
        Layout.preferredHeight: implicitHeight
        character: sideColumn.character
        onCreateRequested: sideColumn.root.requestHomebrewCreate("dnd5e.infusion", { rulesetId: sideColumn.character.rulesetId })
    }

    // the features added by hand (D9): marked as such, each removable on its own
    Card {
        objectName: "customFeaturesCard"
        readonly property string names: character.edits.customFeatures.map(f => f.name).join(", ")   // for tests
        visible: character.edits.customFeatures.length > 0
        Layout.fillWidth: true
        Layout.preferredHeight: customColumn.implicitHeight + 32
        ColumnLayout {
            id: customColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Theme.space8
            spacing: Theme.space4
            SectionTitle { text: "Added by hand" }
            Repeater {
                model: character.edits.customFeatures
                delegate: RowLayout {
                    id: customRow
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: Theme.space4
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Theme.space1
                        Text { text: customRow.modelData.name + (customRow.modelData.dm ? "  ·  DM ruling" : ""); textFormat: Text.PlainText; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; Layout.fillWidth: true; elide: Text.ElideRight }
                        Text {
                            visible: customRow.modelData.description.length > 0
                            text: customRow.modelData.description
                            textFormat: Text.PlainText
                            color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; Layout.fillWidth: true
                        }
                        // a feature that works in more than one way: its modes, the one in force lit (core FeatureModes)
                        Repeater {
                            model: customRow.modelData.modes || []
                            delegate: Chips {
                                required property var modelData
                                objectName: "modeSwitch_" + modelData.key
                                pills: true
                                options: modelData.options
                                value: modelData.active
                                onPicked: (id) => { character.play.setMode(modelData.key, id) }
                            }
                        }
                    }
                    PushButton {
                        objectName: "removeCustomFeature"
                        text: "Remove"
                        implicitHeight: 28
                        enabled: !character.rules.freeEditLocked || customRow.modelData.dm
                        onClicked: character.edits.removeCustomFeature(customRow.modelData.id)
                    }
                }
            }
        }
    }
}
