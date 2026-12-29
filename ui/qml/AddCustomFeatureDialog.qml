import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// A feature added by hand (D9): a name, a description and what it does (the homebrew trait editor). It is kept on the sheet as added by hand:
// removable, undoable, and refused while the table locks free editing (the view model says so).
WorkPopup {
    id: addFeature
    typed: JSON.stringify([draft, unit, roundsText]) + modesEditor.snapshot()
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 560
    height: Math.min(680, (parent ? parent.height : 680) - 40)
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property var character: null
    // who takes the feature or the ruling: a character's by-hand edits (character.edits), or the encounter itself, which has the same four calls
    readonly property var editor: character && character.edits ? character.edits : character
    property var draft: ({})
    // a DM's ruling (phone features, Task 4): the same form, with how long it lasts and what it would change. `targetChoices` ([{id, name}]) names who it
    // can go to when it is given from the encounter; empty for one character's own sheet.
    property bool ruling: false
    property var targetChoices: []
    property var targetIds: []
    property string unit: "permanent"
    property string roundsText: "3"
    property var previewRows: []
    property bool previewed: false
    HomebrewViewModel { id: lookup }   // only to search the spells a spell-granting feature names (stateless, as the Library's)
    property string error: ""

    function openDialog() {
        draft = editor.newCustomTrait()
        modesEditor.load([])
        error = ""
        unit = "permanent"
        roundsText = "3"
        previewRows = []
        previewed = false
        targetIds = targetChoices.map(t => t.id)
        workStarts()
        open()
    }
    function toggleTarget(id) {
        targetIds = targetIds.indexOf(id) >= 0 ? targetIds.filter(t => t !== id) : targetIds.concat([id])
        previewed = false
    }
    function rounds() { return parseInt(roundsText) || 0 }
    function showPreview() {
        previewRows = editor.previewRuling(draft, unit, rounds(), targetIds)
        previewed = true
    }
    function setField(key, value) {
        const next = Object.assign({}, draft)
        next[key] = value
        draft = next
    }
    onDraftChanged: previewed = false   // the rows shown are for what was typed before
    function save() {
        if (ruling && targetChoices.length > 0 && targetIds.length === 0) { error = "Choose who the ruling is for."; return }
        error = ruling ? editor.addRuling(draft, unit, rounds(), targetIds) : editor.addCustomFeature(Object.assign({}, draft, { modes: modesEditor.modes }))
        if (error.length === 0) { closeSaved(); return }
        // given to some and not others: a second try goes only to those it did not reach, so nobody gets it twice
        if (ruling && targetChoices.length > 0 && character.rulingFailedIds) targetIds = character.rulingFailedIds()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        id: addForm
        objectName: "addFeatureForm"
        function spellsFor(query, wanted) { return lookup.findSpells(query, addFeature.character ? addFeature.character.rulesetId : "", wanted) }
        spacing: Theme.space5
        Text { textFormat: Text.PlainText; text: addFeature.ruling ? "DM ruling" : "Add a feature by hand"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentHeight: form.implicitHeight
            ColumnLayout {
                id: form
                width: parent.width
                spacing: Theme.space5
                FieldText { objectName: "customFeatureName"; Layout.fillWidth: true; label: "Name"; text: addFeature.draft.name || ""; onEdited: v => addFeature.setField("name", v) }
                FieldText { Layout.fillWidth: true; label: "Description"; multiline: true; text: addFeature.draft.description || ""; onEdited: v => addFeature.setField("description", v) }
                TraitEditor { Layout.fillWidth: true; trait: addFeature.draft; excludeKinds: []; allowOwnPool: true; searchSpells: (q, wanted) => addForm.spellsFor(q, wanted); onEdited: next => addFeature.draft = next }
                // the ways it can work, switched on the sheet (a ruling is one thing for a time: it has none)
                AbilityModesEditor {
                    id: modesEditor
                    visible: !addFeature.ruling
                    Layout.fillWidth: true
                    prefix: "addFeature"
                    emptyHint: "A feature can work in more than one way, each with its own ability changes, switched on the sheet."
                    onEdited: addFeature.error = ""
                }
                Label { visible: addFeature.ruling; text: "How long"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                Chips {
                    objectName: "rulingDuration"
                    label: "How long"
                    visible: addFeature.ruling
                    Layout.fillWidth: true
                    options: [{ id: "permanent", label: "Permanent" }, { id: "until_rest", label: "Until next rest" }, { id: "rounds", label: "Rounds" }]
                    value: addFeature.unit
                    onPicked: id => { addFeature.unit = id; addFeature.previewed = false }
                }
                RowLayout {
                    visible: addFeature.ruling && addFeature.unit === "rounds"
                    spacing: Theme.space5
                    Label { text: "How many rounds" }
                    FieldInput {
                        id: roundsField
                        objectName: "rulingRounds"
                        Layout.preferredWidth: 70
                        color: Theme.text
                        text: addFeature.roundsText
                        validator: IntValidator { bottom: 1; top: 999 }
                        onTextEdited: { addFeature.roundsText = text; addFeature.previewed = false }
                        background: Rectangle { color: Theme.surface; radius: Theme.radiusLg; border.color: roundsField.activeFocus ? Theme.gold : Theme.border }
                        Accessible.name: "How many rounds"
                    }
                }
                Label { visible: addFeature.ruling && addFeature.targetChoices.length > 0; text: "For"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                Flow {
                    visible: addFeature.ruling && addFeature.targetChoices.length > 0
                    Layout.fillWidth: true
                    spacing: Theme.space3
                    Repeater {
                        model: addFeature.targetChoices
                        delegate: C.CheckBox {
                            required property var modelData
                            objectName: "rulingTarget_" + modelData.id
                            text: modelData.name
                            checked: addFeature.targetIds.indexOf(modelData.id) >= 0
                            onToggled: addFeature.toggleTarget(modelData.id)
                        }
                    }
                }
                PushButton {
                    objectName: "rulingPreview"
                    visible: addFeature.ruling
                    Layout.fillWidth: true
                    text: "Preview what it changes"
                    onClicked: addFeature.showPreview()
                }
                ColumnLayout {
                    objectName: "rulingPreviewRows"
                    visible: addFeature.ruling && addFeature.previewed
                    Layout.fillWidth: true
                    spacing: Theme.space1
                    Label {
                        visible: addFeature.previewRows.length === 0
                        Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.dim; font.pixelSize: Theme.fontBody
                        text: "No effect is tracked automatically: it is a reminder, so say what it does in the name and description. It shows on the sheet as the DM's."
                    }
                    Repeater {
                        model: addFeature.previewRows
                        delegate: Label {
                            required property var modelData
                            Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; color: Theme.text; font.pixelSize: Theme.fontBodyLarge
                            text: modelData.label + ": " + modelData.before + " → " + modelData.after
                        }
                    }
                    Label {
                        visible: addFeature.targetChoices.length > 1
                        Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.dim; font.pixelSize: Theme.fontBody
                        text: "Shown for the first one; it works the same way for each of the others."
                    }
                }
            }
        }
        Label {
            visible: addFeature.error.length > 0
            text: addFeature.error
            textFormat: Text.PlainText
            color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; Layout.fillWidth: true
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: addFeature.close() }
            PushButton { objectName: "customFeatureSave"; Layout.fillWidth: true; primary: true; text: addFeature.ruling ? "Apply ruling" : "Add"; onClicked: addFeature.save() }
        }
    }
}
