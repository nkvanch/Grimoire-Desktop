import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Changing the character's ruleset (phone features, Task 6): pick another ruleset of the same game, see what would not resolve there, then confirm. Nothing the
// character has is removed or replaced: what no longer fits is only listed. Read-only until Confirm.
C.Popup {
    id: dialog
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 560
    height: Math.min(680, (parent ? parent.height : 680) - 40)
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property var character: null
    property string target: ""
    property var choices: []
    property var preview: ({})
    property string error: ""

    function openDialog() {
        choices = character.rules.rulesetChoices().filter(c => !c.current)
        target = choices.length > 0 ? choices[0].id : ""
        error = ""
        refreshPreview()
        open()
    }
    function refreshPreview() { preview = target.length > 0 ? character.rules.previewRulesetChange(target) : ({}) }
    function pick(id) { target = id; error = ""; refreshPreview() }
    function confirm() {
        error = character.rules.changeRuleset(target)
        if (error.length === 0) close()
    }
    readonly property string targetLabel: (choices.find(c => c.id === target) || { label: target }).label

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        objectName: "changeRulesetForm"
        spacing: Theme.space5
        Text { textFormat: Text.PlainText; text: "Change ruleset"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
        Label {
            visible: dialog.choices.length === 0
            Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge
            text: "There is no other ruleset of this character's game to change to."
        }
        Chips {
            objectName: "rulesetTarget"
            label: "Change to"
            visible: dialog.choices.length > 0
            Layout.fillWidth: true
            options: dialog.choices.map(c => ({ id: c.id, label: c.label }))
            value: dialog.target
            onPicked: id => dialog.pick(id)
        }
        Label {
            visible: dialog.choices.length > 0
            Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.dim; font.pixelSize: Theme.fontBody
            text: "Changing the ruleset changes which content its pickers and checks look in. Nothing the character has is removed or replaced."
        }
        C.ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true
            visible: dialog.choices.length > 0
            ColumnLayout {
                width: scroll.availableWidth
                spacing: Theme.space4
                Label {
                    objectName: "rulesetBlocked"
                    visible: dialog.preview.blocked === true
                    Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; color: Theme.red; font.pixelSize: Theme.fontBodyLarge
                    text: dialog.preview.blockedReason || ""
                }
                Label {
                    objectName: "rulesetSummary"
                    visible: dialog.preview.blocked !== true && dialog.preview.compatible !== undefined
                    Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.text; font.pixelSize: Theme.fontBodyLarge
                    text: (dialog.preview.compatible || 0) + " fit, " + (dialog.preview.incompatible || 0) + " belong to another ruleset, " + (dialog.preview.unresolved || 0) + " are not installed."
                }
                Repeater {
                    model: dialog.preview.content || []
                    delegate: Label {
                        required property var modelData
                        Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; font.pixelSize: Theme.fontBodyLarge
                        color: modelData.category === "unresolved" ? Theme.red : Theme.text
                        text: modelData.type + ": " + modelData.name + (modelData.category === "unresolved" ? " (not installed)" : " (for another ruleset)")
                    }
                }
                Repeater {
                    model: dialog.preview.changes || []
                    delegate: Label {
                        required property var modelData
                        Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; color: Theme.text; font.pixelSize: Theme.fontBodyLarge
                        text: modelData.label + ": " + modelData.before + " → " + modelData.after
                    }
                }
                Label {
                    visible: (dialog.preview.pending || []).length > 0
                    Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; color: Theme.dim; font.pixelSize: Theme.fontBody
                    text: "Choices still waiting (switching adds none): " + (dialog.preview.pending || []).join("; ")
                }
                Label {
                    visible: (dialog.preview.invalidated || []).length > 0
                    Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; color: Theme.red; font.pixelSize: Theme.fontBody
                    text: "Answers that no longer fit, to revisit: " + (dialog.preview.invalidated || []).join("; ")
                }
            }
        }
        Label { visible: dialog.error.length > 0; text: dialog.error; textFormat: Text.PlainText; color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; Layout.fillWidth: true }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: dialog.close() }
            PushButton {
                objectName: "rulesetConfirm"
                Layout.fillWidth: true
                primary: true
                text: "Change to " + dialog.targetLabel
                enabled: dialog.preview.canApply === true
                onClicked: dialog.confirm()
            }
        }
    }
}
