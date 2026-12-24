import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Choosing the spells a class prepares (CRE-05): a cleric or a druid from its whole list, a wizard from its spellbook. The count is told, and the person may not
// pick more than the class allows; what is chosen is taken as one undoable step (core/ruleset/dnd5e/rules/Choices.h's setPreparedFromClassList).
C.Popup {
    id: prepareDialog
    property var character
    property var classRows: []
    property string classId: ""
    property var rows: []
    property var chosen: ({})
    property string error: ""
    readonly property var classRow: {
        for (let i = 0; i < classRows.length; ++i) if (classRows[i].classId === classId) return classRows[i]
        return null
    }
    readonly property int chosenCount: Object.keys(chosen).length
    readonly property int limit: classRow ? classRow.limit : 0
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 440
    height: Math.min(700, (C.Overlay.overlay ? C.Overlay.overlay.height : 700) - 40)
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside

    function openDialog() {
        classRows = character.spells.preparedClasses()
        error = ""
        if (classRows.length === 0) return
        load(classRows[0].classId)
        open()
    }
    function load(id) {
        askingOver = false
        classId = id
        error = ""
        rows = character.spells.preparableSpells(id)
        const next = {}
        for (let i = 0; i < rows.length; ++i) if (rows[i].chosen) next[rows[i].id] = true
        chosen = next
    }
    function toggle(spellId) {
        const next = Object.assign({}, chosen)
        if (next[spellId]) delete next[spellId]
        else next[spellId] = true
        chosen = next
    }
    // past the allowance it asks first, then prepares them all if told to (the person's "Prepare anyway", 2026-11-15)
    property bool askingOver: false
    function save(anyway) {
        if (!anyway && chosenCount > limit) { askingOver = true; return }
        askingOver = false
        const why = character.spells.prepareClassSpells(classId, Object.keys(chosen), anyway === true)
        if (why.length > 0) { error = why; return }
        close()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        objectName: "prepareDialogBody"
        spacing: Theme.space5
        Text { textFormat: Text.PlainText; text: "Prepare spells"; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitleSmall; font.weight: Font.DemiBold }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Theme.dim
            font.pixelSize: Theme.fontBody
            text: prepareDialog.classRow && prepareDialog.classRow.fromList
                  ? "A " + prepareDialog.classRow.label + " keeps the whole class list and prepares some of it. Spells a subclass always prepares don't count against the number."
                  : "A " + (prepareDialog.classRow ? prepareDialog.classRow.label : "caster") + " prepares from the spells in its spellbook, not the whole list."
        }
        RowLayout {
            visible: prepareDialog.classRows.length > 1
            Layout.fillWidth: true
            spacing: Theme.space3
            Repeater {
                model: prepareDialog.classRows
                delegate: PushButton {
                    required property var modelData
                    objectName: "prepareClass_" + modelData.classId
                    text: modelData.label
                    implicitHeight: 28
                    onClicked: prepareDialog.load(modelData.classId)
                }
            }
        }
        Label {
            objectName: "prepareCount"
            text: prepareDialog.chosenCount + " of " + prepareDialog.limit + " chosen"
            color: prepareDialog.chosenCount > prepareDialog.limit ? Theme.red : Theme.gold
            font.pixelSize: Theme.fontBodyLarge
        }
        Label { visible: prepareDialog.error.length > 0; text: prepareDialog.error; color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; Layout.fillWidth: true }
        Label {
            visible: prepareDialog.rows.length === 0
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Theme.dim
            font.pixelSize: Theme.fontBody
            text: "Nothing to prepare yet: a spellbook is filled by learning spells first."
        }
        SpellFilterBar {
            id: filterBar
            objectName: "prepareFilters"
            Layout.fillWidth: true
            visible: prepareDialog.rows.length > 0
            character: prepareDialog.character
            spellIds: prepareDialog.rows.map(r => r.id)
        }
        SpellDetailDrawer { id: spellDrawer; character: prepareDialog.character }
        ListView {
            objectName: "prepareList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: Theme.space3
            model: prepareDialog.rows.filter(r => filterBar.allows(r.id))
            delegate: Rectangle {
                id: spellRow
                required property var modelData
                readonly property bool on: prepareDialog.chosen[modelData.id] === true
                objectName: "prepareRow_" + modelData.id
                width: ListView.view.width
                height: 36
                radius: Theme.radiusLg
                color: on ? Theme.surfaceHigh : Theme.surface
                border.color: on ? Theme.gold : Theme.border
                Tappable { anchors.fill: parent; name: spellRow.modelData.label; checkable: true; checked: spellRow.on; onClicked: prepareDialog.toggle(spellRow.modelData.id) }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.space5
                    anchors.rightMargin: Theme.space3
                    Label { text: spellRow.on ? "✓" : ""; color: Theme.gold; Layout.preferredWidth: 14 }
                    Label { text: spellRow.modelData.label; Layout.fillWidth: true; elide: Text.ElideRight }
                    Label { text: spellRow.modelData.detail; color: Theme.dim; font.pixelSize: Theme.fontLabel }
                    PushButton {
                        objectName: "prepareDetails_" + spellRow.modelData.id
                        implicitHeight: 24
                        text: "Details"
                        onClicked: spellDrawer.openFor(spellRow.modelData.id)
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: prepareDialog.close() }
            PushButton {
                objectName: "prepareSave"
                visible: !prepareDialog.askingOver
                Layout.fillWidth: true
                text: "Save"
                onClicked: prepareDialog.save(false)
            }
        }
        RowLayout {
            objectName: "prepareOverAsk"
            visible: prepareDialog.askingOver
            Layout.fillWidth: true
            spacing: Theme.space4
            Label {
                Layout.fillWidth: true
                text: "That is " + prepareDialog.chosenCount + ", more than the " + prepareDialog.limit + " this class prepares. Prepare anyway?"
                color: Theme.gold; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
            PushButton { objectName: "prepareOverBack"; text: "Back"; onClicked: prepareDialog.askingOver = false }
            PushButton { objectName: "prepareAnyway"; text: "Prepare anyway"; primary: true; onClicked: prepareDialog.save(true) }
        }
    }
}
