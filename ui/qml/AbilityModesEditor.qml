import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// The modes of an item or of a feature added by hand (core/ruleset/dnd5e/rules/FeatureModes): each a name and its own ability changes, as the form
// keeps them: [{id, name, changes: [{ability, operation, value, minimum}]}]. Typing edits a row in place (so a field keeps its focus); adding or
// removing a mode or a row replaces the list, which redraws it. One editor for every form that makes modes (item Customize, Add a feature).
ColumnLayout {
    id: editor
    spacing: Theme.space5
    property string prefix: "modes"   // starts the objectName of every control, so two forms in one window stay apart
    property string emptyHint: "It can work in more than one way, each with its own ability changes, switched on the sheet."
    property var modes: []
    property int revision: 0          // goes up with every keystroke: typing changes a row in place, which no binding sees
    signal edited()
    readonly property var abilityOptions: [{ id: "str", label: "STR" }, { id: "dex", label: "DEX" }, { id: "con", label: "CON" }, { id: "int", label: "INT" },
                                           { id: "wis", label: "WIS" }, { id: "cha", label: "CHA" }]
    // the list a view model gave (numbers) as the form keeps it (text, so a half-typed number stays as typed)
    function load(list) {
        modes = (list || []).map(m => ({ id: m.id, name: m.name, changes: m.changes.map(c => ({ ability: c.ability, operation: c.operation, value: String(c.value),
                                                                                              minimum: c.minimum === "" ? "" : String(c.minimum) })) }))
        revision = 0
    }
    function snapshot() { return revision >= 0 ? JSON.stringify(modes) : "" }   // reads the revision, so a binding on it follows typing too
    function modesCopy() { return JSON.parse(JSON.stringify(modes)) }
    function addMode() {
        const next = modesCopy()
        let n = next.length + 1
        while (next.some(m => m.id === "mode" + n)) ++n
        next.push({ id: "mode" + n, name: "", changes: [{ ability: "str", operation: "set", value: "", minimum: "" }] })
        modes = next
        edited()
    }
    function removeMode(i) { const next = modesCopy(); next.splice(i, 1); modes = next; edited() }
    function addChange(i) { const next = modesCopy(); next[i].changes.push({ ability: "str", operation: "add", value: "", minimum: "" }); modes = next; edited() }
    function removeChange(i, j) { const next = modesCopy(); next[i].changes.splice(j, 1); modes = next; edited() }
    function pickInChange(i, j, field, value) { const next = modesCopy(); next[i].changes[j][field] = value; modes = next; edited() }   // a choice: redrawn
    function typeInMode(i, j, field, value) {   // typing: in place
        if (j < 0) modes[i].name = value; else modes[i].changes[j][field] = value
        ++revision
        edited()
    }

    Label { text: "Modes"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Label {
        Layout.fillWidth: true
        text: editor.modes.length === 0 ? editor.emptyHint
                                          : "The first mode is in force until another is picked on the sheet."
        color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap
    }
    Repeater {
        model: editor.modes
        delegate: ColumnLayout {
            id: modeBlock
            required property var modelData
            required property int index
            Layout.fillWidth: true
            spacing: Theme.space3
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                FieldText {
                    objectName: editor.prefix + "ModeName_" + modeBlock.index
                    Layout.fillWidth: true
                    label: "Mode " + (modeBlock.index + 1)
                    text: modeBlock.modelData.name
                    onEdited: v => editor.typeInMode(modeBlock.index, -1, "name", v)
                }
                PushButton { objectName: editor.prefix + "RemoveMode_" + modeBlock.index; text: "Remove mode"; implicitHeight: 28; onClicked: editor.removeMode(modeBlock.index) }
            }
            Repeater {
                model: modeBlock.modelData.changes
                delegate: ColumnLayout {
                    id: changeRow
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space6
                    spacing: Theme.space2
                    Chips {
                        objectName: editor.prefix + "ModeAbility_" + modeBlock.index + "_" + changeRow.index
                        pills: true
                        options: editor.abilityOptions
                        value: changeRow.modelData.ability
                        onPicked: id => editor.pickInChange(modeBlock.index, changeRow.index, "ability", id)
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.space4
                        Chips {
                            objectName: editor.prefix + "ModeOp_" + modeBlock.index + "_" + changeRow.index
                            pills: true
                            options: [{ id: "set", label: "Set to" }, { id: "add", label: "Change by" }]
                            value: changeRow.modelData.operation
                            onPicked: id => editor.pickInChange(modeBlock.index, changeRow.index, "operation", id)
                        }
                        FieldInput {
                            objectName: editor.prefix + "ModeValue_" + modeBlock.index + "_" + changeRow.index
                            Layout.preferredWidth: 64
                            Layout.preferredHeight: 32
                            text: changeRow.modelData.value
                            color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis
                            horizontalAlignment: Text.AlignRight
                            selectByMouse: true
                            validator: RegularExpressionValidator { regularExpression: /-?\d{0,3}/ }
                            background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: parent.activeFocus ? Theme.gold : Theme.border }
                            onTextEdited: editor.typeInMode(modeBlock.index, changeRow.index, "value", text)
                        }
                        Label { visible: changeRow.modelData.operation === "add"; text: "never below"; color: Theme.muted; font.pixelSize: Theme.fontBodyLarge }
                        FieldInput {
                            objectName: editor.prefix + "ModeMin_" + modeBlock.index + "_" + changeRow.index
                            visible: changeRow.modelData.operation === "add"
                            Layout.preferredWidth: 56
                            Layout.preferredHeight: 32
                            text: changeRow.modelData.minimum
                            placeholderText: "-"
                            color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis
                            horizontalAlignment: Text.AlignRight
                            selectByMouse: true
                            validator: RegularExpressionValidator { regularExpression: /-?\d{0,3}/ }
                            background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: parent.activeFocus ? Theme.gold : Theme.border }
                            onTextEdited: editor.typeInMode(modeBlock.index, changeRow.index, "minimum", text)
                        }
                        Item { Layout.fillWidth: true }
                        PushButton { text: "\u2715"; implicitHeight: 28; Accessible.name: "Remove this change"; onClicked: editor.removeChange(modeBlock.index, changeRow.index) }
                    }
                }
            }
            PushButton { objectName: editor.prefix + "AddChange_" + modeBlock.index; Layout.leftMargin: Theme.space6; text: "+ Change another ability"; implicitHeight: 28; onClicked: editor.addChange(modeBlock.index) }
        }
    }
    PushButton { objectName: editor.prefix + "AddMode"; text: "+ Add a mode"; implicitHeight: 30; onClicked: editor.addMode() }
}
