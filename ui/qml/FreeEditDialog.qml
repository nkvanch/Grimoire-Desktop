import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Free Edit (G02): a manual, labeled, cancelable correction to one derived stat — "you gained a blessing mid-session the
// rules engine can't predict" — rather than silently editing raw data. Mirrors mobile's FreeEditModal's own stat list
// exactly: the six ability scores, AC, speed, initiative, passive Perception, and the six saving throws.
C.Popup {
    id: freeEditDialog
    property var character
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 420
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property string stat: "str"
    property string operation: "set"

    readonly property var statOptions: [
        { id: "str", label: "STR" }, { id: "dex", label: "DEX" }, { id: "con", label: "CON" },
        { id: "int", label: "INT" }, { id: "wis", label: "WIS" }, { id: "cha", label: "CHA" },
        { id: "ac", label: "AC" }, { id: "speed", label: "Speed" }, { id: "initiative", label: "Initiative" },
        { id: "passivePerception", label: "Passive Perception" },
        { id: "savingThrows.str", label: "STR Save" }, { id: "savingThrows.dex", label: "DEX Save" },
        { id: "savingThrows.con", label: "CON Save" }, { id: "savingThrows.int", label: "INT Save" },
        { id: "savingThrows.wis", label: "WIS Save" }, { id: "savingThrows.cha", label: "CHA Save" },
    ].concat(freeEditDialog.customResourceOptions)
    // a custom resource's own current/maximum (Blood Debt, Ki, a homebrew pool, ...), dynamically appended: not a
    // fixed list, since resources are something the PLAYER's own class/subclass/items authored, different for every
    // character. Consumed by core/ruleset/dnd5e/rules/Rest.cpp's reconcileEntity via the "resource.<id>.current"/".maximum"
    // convention, not by EffectPipeline.cpp like every other stat above (a custom resource isn't one of its stats).
    readonly property var customResourceOptions: {
        const out = []
        for (const r of (freeEditDialog.character ? freeEditDialog.character.play.resourcePools : [])) {
            out.push({ id: "resource." + r.id + ".current", label: r.name + " (current)" })
            out.push({ id: "resource." + r.id + ".maximum", label: r.name + " (max)" })
        }
        return out
    }
    function statLabel(id) {
        for (const o of statOptions) if (o.id === id) return o.label
        return id
    }

    function openDialog() {
        stat = "str"; operation = "set"
        valueField.text = ""
        labelField.text = ""
        open()
    }
    function apply() {
        const v = parseFloat(valueField.text)
        if (isNaN(v)) return
        const label = labelField.text.trim().length > 0 ? labelField.text.trim() : (statLabel(stat) + " override")
        freeEditDialog.character.edits.applyCharacterOverride(stat, operation, v, label)
        valueField.text = ""
        labelField.text = ""
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        spacing: Theme.space6
        Text { textFormat: Text.PlainText; text: "Free Edit"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
        Label { text: "A manual correction, tracked and cancelable — not a raw edit."; color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; Layout.fillWidth: true }

        Label { text: "Stat"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            Layout.fillWidth: true
            pills: true
            options: freeEditDialog.statOptions
            value: freeEditDialog.stat
            onPicked: id => freeEditDialog.stat = id
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space5
            ColumnLayout {
                spacing: Theme.space2
                Label { text: "Operation"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                Chips {
                    options: [{ id: "set", label: "Set to" }, { id: "add", label: "Add" }]
                    value: freeEditDialog.operation
                    onPicked: id => freeEditDialog.operation = id
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.space2
                Label { text: "Value"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                FieldInput {
                    id: valueField
                    Layout.fillWidth: true
                    Layout.preferredHeight: 34
                    placeholderText: "e.g. 18 or -2"
                    placeholderTextColor: Theme.dim
                    color: Theme.text
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.fontEmphasis
                    validator: RegularExpressionValidator { regularExpression: /-?\d*\.?\d*/ }
                    background: Rectangle { color: Theme.surface; radius: Theme.radiusLg; border.color: valueField.activeFocus ? Theme.gold : Theme.border }
                }
            }
        }
        Label {
            objectName: "freeEditHint"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Theme.muted
            font.pixelSize: Theme.fontBody
            text: freeEditDialog.operation === "set"
                  ? "Set to is the final number you want to see: what your species, class, background and items give is not added on top."
                  : "Add changes the number the sheet shows now by this much."
        }
        FieldInput {
            id: labelField
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            placeholderText: "Why? (shown in the audit trail)"
            placeholderTextColor: Theme.dim
            color: Theme.text
            font.pixelSize: Theme.fontBodyLarge
            background: Rectangle { color: Theme.surface; radius: Theme.radiusLg; border.color: labelField.activeFocus ? Theme.gold : Theme.border }
        }
        PushButton { Layout.fillWidth: true; text: "Apply"; primary: true; onClicked: freeEditDialog.apply() }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }
        Label { text: "Active overrides"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Label {
            visible: freeEditDialog.character && freeEditDialog.character.edits.characterOverrides.length === 0
            text: "None right now."; color: Theme.dim; font.pixelSize: Theme.fontBody
        }
        Repeater {
            model: freeEditDialog.character ? freeEditDialog.character.edits.characterOverrides : []
            delegate: RowLayout {
                id: overrideRow
                required property var modelData
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    text: overrideRow.modelData.label + " (" + freeEditDialog.statLabel(overrideRow.modelData.stat) + " "
                          + (overrideRow.modelData.operation === "set" ? "= " : "+") + overrideRow.modelData.value + ")"
                    color: Theme.muted; font.pixelSize: Theme.fontBody; elide: Text.ElideRight
                }
                PushButton { text: "Cancel"; implicitHeight: 26; onClicked: freeEditDialog.character.edits.cancelCharacterOverride(overrideRow.modelData.id) }
            }
        }
        PushButton { Layout.alignment: Qt.AlignHCenter; text: "Close"; onClicked: freeEditDialog.close() }
    }
}
