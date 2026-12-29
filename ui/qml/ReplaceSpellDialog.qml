import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Swapping one spell a resolved spell choice granted for another (G06): pick which granted spell to replace, then search and
// pick its replacement. Not a re-resolution — see core/ruleset/dnd5e/rules/Choices.h's replaceSpellChoiceSelection.
C.Popup {
    id: replaceDialog
    property var character
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 420
    height: Math.min(620, (C.Overlay.overlay ? C.Overlay.overlay.height : 620) - 40)
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property var picking: null   // {choiceId, spellId, label} once a row is chosen to replace
    property string error: ""
    property var rows: []   // what the search found

    function openDialog() {
        picking = null
        error = ""
        search.text = ""
        // read when it opens: the spells chosen since the window loaded are there to replace
        choiceList.model = replaceDialog.character ? replaceDialog.character.spells.replaceableSpellChoices() : []
        open()
    }
    function pick(row) {
        picking = row
        search.text = ""
        replaceDialog.rows = replaceDialog.character.spells.findSpells("")
    }
    function confirm(newSpellId) {
        const why = replaceDialog.character.spells.replaceSpellChoice(picking.choiceId, picking.spellId, newSpellId)
        if (why.length > 0) { error = why; return }
        close()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        spacing: Theme.space5
        Text {
            textFormat: Text.PlainText
            text: replaceDialog.picking ? "Replace " + replaceDialog.picking.label + " with…" : "Replace a spell"
            color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitleSmall; font.weight: Font.DemiBold
        }
        Label { visible: replaceDialog.error.length > 0; text: replaceDialog.error; color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; Layout.fillWidth: true }

        Label {
            visible: !replaceDialog.picking && choiceList.count === 0
            text: "Nothing to replace yet. Only a spell taken for a choice (\u201cChoose two cantrips\u201d) can be exchanged here."
            color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; Layout.fillWidth: true
        }
        // step 1: which granted spell to replace
        ListView {
            id: choiceList
            objectName: "replaceChoices"
            visible: !replaceDialog.picking
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: Theme.space3
            delegate: Rectangle {
                id: choiceRow
                required property var modelData
                objectName: "replaceChoice_" + modelData.spellId
                width: ListView.view.width
                height: 40
                radius: Theme.radiusLg
                color: Theme.surface
                border.color: Theme.surface
                Label { anchors.centerIn: parent; text: choiceRow.modelData.label; color: Theme.text }
                Tappable { anchors.fill: parent; name: choiceRow.modelData.label; onClicked: replaceDialog.pick(choiceRow.modelData) }
            }
        }

        // step 2: search and pick the replacement
        FieldInput {
            id: search
            objectName: "replaceSearch"
            visible: !!replaceDialog.picking
            Layout.fillWidth: true
            placeholderText: "Search spells"
            placeholderTextColor: Theme.dim
            color: Theme.text
            font.pixelSize: Theme.fontEmphasis
            background: Rectangle { color: Theme.surface; radius: Theme.radiusLg; border.color: search.activeFocus ? Theme.gold : Theme.border }
            onTextEdited: replaceDialog.rows = replaceDialog.character.spells.findSpells(text)
        }
        SpellFilterBar {
            id: replaceBar
            objectName: "replaceFilters"
            visible: !!replaceDialog.picking
            Layout.fillWidth: true
            showSearch: false
            character: replaceDialog.character
            spellIds: replaceDialog.rows.map(r => r.id)
        }
        SpellDetailDrawer { id: replaceDrawer; character: replaceDialog.character }
        ListView {
            id: results
            objectName: "replaceResults"
            model: replaceDialog.rows.filter(r => replaceBar.allows(r.id))
            visible: !!replaceDialog.picking
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: Theme.space3
            delegate: Rectangle {
                id: spellRow
                required property var modelData
                width: ListView.view.width
                height: 36
                radius: Theme.radiusLg
                color: Theme.surface
                border.color: Theme.surface
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.space5
                    anchors.rightMargin: Theme.space5
                    Label { text: spellRow.modelData.name; Layout.fillWidth: true; elide: Text.ElideRight }
                    Label { text: spellRow.modelData.level === 0 ? "Cantrip" : "Level " + spellRow.modelData.level; color: Theme.dim; font.pixelSize: Theme.fontLabel }
                    PushButton {
                        objectName: "replaceDetails_" + spellRow.modelData.id
                        implicitHeight: 24
                        text: "Details"
                        onClicked: replaceDrawer.openFor(spellRow.modelData.id)
                    }
                }
                Tappable { anchors.fill: parent; z: -1; name: spellRow.modelData.name; onClicked: replaceDialog.confirm(spellRow.modelData.id) }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { Layout.fillWidth: true; text: replaceDialog.picking ? "Back" : "Close"
                onClicked: { if (replaceDialog.picking) { replaceDialog.picking = null } else { replaceDialog.close() } } }
        }
    }
}
