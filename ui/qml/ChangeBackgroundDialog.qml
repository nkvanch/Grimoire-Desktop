import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Changing a character's background (G06) — core/ruleset/dnd5e/rules/Background.h's swapBackground. Picker, then (when the new
// background offers one) a flexible ability-score pick, then an editable "which skills to keep" checklist defaulted
// to the computed suggestion, then a diff preview before anything is actually applied — mirrors mobile's own
// ChangeBackgroundModal, reusing this app's existing PreviewDialog for the final confirm step rather than building
// a second one (see onPreviewRequested in CharacterSheet.qml).
C.Popup {
    id: changeBgDialog
    property var character
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 460
    height: Math.min(520, (C.Overlay.overlay ? C.Overlay.overlay.height : 520) - 40)
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    signal previewRequested(string label, var rows, var confirmFn)

    property string pickedId: ""
    property string pickedName: ""
    property var flexInfo: ({flexibleAsi: null})
    property string flexFirst: ""
    property string flexSecond: ""
    property bool flexAllThree: false
    property var retrainState: ({})   // skill -> bool, seeded from backgroundSkillRetrainChecklist's `suggested`

    function openDialog() {
        pickedId = ""
        open()
    }
    function pick(row) {
        pickedId = row.id
        pickedName = row.name
        flexFirst = ""; flexSecond = ""; flexAllThree = false
        flexInfo = changeBgDialog.character.progression.backgroundFlexAsiFor(row.id)
        // each row names a skill the heuristic suggests UNtraining; the checkbox means "keep it trained instead", so
        // it starts unchecked (accept the suggestion) -- checking it is the override
        const state = {}
        for (const row2 of changeBgDialog.character.progression.backgroundSkillRetrainChecklist()) state[row2.skill] = false
        retrainState = state
    }
    function toggleRetrain(skill) {
        const next = Object.assign({}, retrainState)
        next[skill] = !next[skill]
        retrainState = next
    }
    function flexAsiPicks() {
        if (!changeBgDialog.flexInfo.flexibleAsi) return []
        if (flexAllThree) return changeBgDialog.flexInfo.flexibleAsi.restrictTo.slice(0, 3)
        if (flexFirst.length > 0 && flexSecond.length > 0) return [flexFirst, flexSecond]
        return []
    }
    function retrainOverrides() {
        // retrainState[skill] is "keep it trained" (true = keep), and the engine's skillRetrainOverrides means
        // exactly that (true = keep trained, false = untrain) -- passed straight through, no inversion needed
        return Object.assign({}, retrainState)
    }
    function continueToPreview() {
        const picks = flexAsiPicks()
        const overrides = retrainOverrides()
        const rows = changeBgDialog.character.progression.previewBackgroundSwap(pickedId, picks, overrides)
        const targetId = pickedId
        changeBgDialog.previewRequested("Change Background to " + pickedName, rows, () => {
            changeBgDialog.character.progression.changeBackground(targetId, picks, overrides)
        })
        changeBgDialog.close()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: C.ScrollView {
        clip: true
        ColumnLayout {
            width: changeBgDialog.availableWidth
            spacing: Theme.space5

            ColumnLayout {
                visible: changeBgDialog.pickedId.length === 0
                Layout.fillWidth: true
                spacing: Theme.space4
                Text { textFormat: Text.PlainText; text: "Change Background"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
                Repeater {
                    model: changeBgDialog.character ? changeBgDialog.character.progression.changeableBackgrounds() : []
                    delegate: Rectangle {
                        id: bgRow
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredHeight: 40
                        radius: Theme.radiusLg
                        color: Theme.surface
                        border.color: Theme.border
                        Label { anchors.centerIn: parent; text: bgRow.modelData.name; color: Theme.text }
                        Tappable { anchors.fill: parent; name: bgRow.modelData.name; onClicked: changeBgDialog.pick(bgRow.modelData) }
                    }
                }
                PushButton { text: "Close"; onClicked: changeBgDialog.close() }
            }

            ColumnLayout {
                visible: changeBgDialog.pickedId.length > 0
                Layout.fillWidth: true
                spacing: Theme.space5
                Text {
                    textFormat: Text.PlainText
                    text: "To " + changeBgDialog.pickedName
                    color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold
                }

                ColumnLayout {
                    visible: !!changeBgDialog.flexInfo.flexibleAsi
                    Layout.fillWidth: true
                    spacing: Theme.space3
                    Label {
                        text: changeBgDialog.flexInfo.flexibleAsi ? changeBgDialog.flexInfo.flexibleAsi.prompt : ""
                        color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; Layout.fillWidth: true
                    }
                    Toggle {
                        text: "Instead, +1 to all three"
                        checked: changeBgDialog.flexAllThree
                        onToggled: changeBgDialog.flexAllThree = !changeBgDialog.flexAllThree
                    }
                    RowLayout {
                        visible: !changeBgDialog.flexAllThree
                        Layout.fillWidth: true
                        ColumnLayout {
                            Label { text: "+2 TO"; color: Theme.dim; font.pixelSize: Theme.fontFine }
                            Chips {
                                options: changeBgDialog.flexInfo.flexibleAsi ? changeBgDialog.flexInfo.flexibleAsi.restrictTo : []
                                value: changeBgDialog.flexFirst
                                onPicked: id => changeBgDialog.flexFirst = id
                            }
                        }
                        ColumnLayout {
                            Label { text: "+1 TO"; color: Theme.dim; font.pixelSize: Theme.fontFine }
                            Chips {
                                options: changeBgDialog.flexInfo.flexibleAsi ? changeBgDialog.flexInfo.flexibleAsi.restrictTo : []
                                value: changeBgDialog.flexSecond
                                onPicked: id => changeBgDialog.flexSecond = id
                            }
                        }
                    }
                }

                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }
                Label { text: "Skills to keep"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                Label {
                    visible: changeBgDialog.character && changeBgDialog.character.progression.backgroundSkillRetrainChecklist().length === 0
                    text: "Nothing to change."; color: Theme.dim; font.pixelSize: Theme.fontBody
                }
                Repeater {
                    model: changeBgDialog.character ? changeBgDialog.character.progression.backgroundSkillRetrainChecklist() : []
                    delegate: Toggle {
                        id: skillRow
                        required property var modelData
                        text: skillRow.modelData.label
                        checked: !!changeBgDialog.retrainState[skillRow.modelData.skill]
                        onToggled: changeBgDialog.toggleRetrain(skillRow.modelData.skill)
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space4
                    PushButton { text: "Back"; onClicked: changeBgDialog.pickedId = "" }
                    Item { Layout.fillWidth: true }
                    PushButton { text: "Preview…"; primary: true; onClicked: changeBgDialog.continueToPreview() }
                }
            }
        }
    }
}
