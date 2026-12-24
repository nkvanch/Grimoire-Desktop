import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// The progression planner (src/components/sheet/ProgressionPlannerModal.tsx): what the character gains level by level up to a chosen level,
// worked out on a copy. A look only: Close is the one way out, nothing is taken.
C.Popup {
    id: planner
    objectName: "progressionPlanner"
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 560
    height: Math.min(600, (C.Overlay.overlay ? C.Overlay.overlay.height : 600) - 40)
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property var character: null
    readonly property int maxLevel: Rulesets.maxLevel(character ? character.rulesetId : "")
    property string classId: ""
    property string mode: "single"   // single: one class up to a level | mix: a class picked for each level
    property var mixSteps: []        // the class id of each planned level, in order (mix mode)
    property var plan: ({ ok: true, note: "", steps: [], rows: [] })
    readonly property var classes: character ? character.progression.levelTargets : []
    readonly property int currentLevel: { let n = 0; for (const c of classes) n += c.level; return n }
    // every class a level could be taken in: the character's own, then the ones it could add
    readonly property var allClasses: {
        const out = classes.map(c => ({ id: c.classId, label: c.name }))
        for (const c of (character ? character.progression.addableClasses : [])) if (!out.some(o => o.id === c.classId)) out.push({ id: c.classId, label: c.name })
        return out
    }

    function openDialog() {
        classId = classes.length > 0 ? classes[0].classId : ""
        mode = "single"
        mixSteps = []
        targetField.value = Math.min(maxLevel, currentLevel + 1)
        refresh()
        open()
    }
    function refresh() {
        if (!character) return
        if (mode === "mix") { plan = mixSteps.length > 0 ? character.progression.projectLevels(mixSteps) : { ok: true, note: "", steps: [], rows: [] }; return }
        if (classId.length === 0) return
        const ids = []
        for (let i = currentLevel; i < targetField.value; ++i) ids.push(classId)
        plan = character.progression.projectLevels(ids)
    }
    function addStep(id) { if (currentLevel + mixSteps.length < maxLevel) { mixSteps = mixSteps.concat([id]); refresh() } }
    function removeStep() { mixSteps = mixSteps.slice(0, -1); refresh() }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        spacing: Theme.space5
        Text { textFormat: Text.PlainText; text: "Plan levels"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
        Chips {
            objectName: "plannerMode"
            options: [{ id: "single", label: "One class" }, { id: "mix", label: "Mix classes" }]
            value: planner.mode
            onPicked: id => { planner.mode = id; planner.refresh() }
        }
        RowLayout {
            visible: planner.mode === "single"
            Layout.fillWidth: true
            spacing: Theme.space5
            Label { text: "Up to level"; color: Theme.muted }
            C.SpinBox {
                id: targetField
                objectName: "plannerTargetLevel"
                from: Math.min(planner.maxLevel, planner.currentLevel + 1); to: planner.maxLevel
                onValueChanged: planner.refresh()
            }
            Chips {
                objectName: "plannerClass"
                visible: planner.classes.length > 1
                Layout.fillWidth: true
                options: planner.classes.map(c => ({ id: c.classId, label: c.name }))
                value: planner.classId
                onPicked: id => { planner.classId = id; planner.refresh() }
            }
        }
        ColumnLayout {
            visible: planner.mode === "mix"
            Layout.fillWidth: true
            spacing: Theme.space3
            Label { text: "Add a level in"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
            Chips {
                objectName: "plannerAddStep"
                Layout.fillWidth: true; pills: true
                options: planner.allClasses
                value: ""
                onPicked: id => planner.addStep(id)
            }
            RowLayout {
                Layout.fillWidth: true
                Label {
                    text: planner.mixSteps.length === 0 ? "Pick a class for each level, in order." : planner.mixSteps.length + (planner.mixSteps.length === 1 ? " level planned" : " levels planned")
                    color: Theme.muted; font.pixelSize: Theme.fontBody; Layout.fillWidth: true
                }
                PushButton { objectName: "plannerRemoveStep"; text: "Remove the last level"; enabled: planner.mixSteps.length > 0; onClicked: planner.removeStep() }
            }
        }
        Label {
            objectName: "plannerNote"
            visible: text.length > 0
            text: planner.plan.note || ""
            textFormat: Text.PlainText
            color: planner.plan.ok ? Theme.muted : Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        ListView {
            objectName: "plannerSteps"
            // the steps as one line, for tests
            readonly property string summary: (planner.plan.steps || []).map(s => s.characterLevel + " " + s.className + " " + s.classLevel + ": " + s.newFeatures.join(", ")).join("|")
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: Theme.space3
            model: planner.plan.steps || []
            delegate: Rectangle {
                id: step
                required property var modelData
                width: ListView.view.width
                height: stepText.implicitHeight + 16
                radius: Theme.radiusLg
                color: Theme.surface
                border.color: Theme.surface
                ColumnLayout {
                    id: stepText
                    anchors.fill: parent
                    anchors.margins: Theme.space4
                    anchors.leftMargin: Theme.space6
                    spacing: Theme.space1
                    Text {
                        text: "Level " + step.modelData.characterLevel + "  ·  " + step.modelData.className + " " + step.modelData.classLevel
                              + (step.modelData.newChoices > 0 ? "  ·  " + step.modelData.newChoices + (step.modelData.newChoices === 1 ? " choice" : " choices") : "")
                        textFormat: Text.PlainText
                        color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis
                    }
                    Text {
                        visible: step.modelData.newFeatures.length > 0
                        text: step.modelData.newFeatures.join(", ")
                        textFormat: Text.PlainText
                        color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; Layout.fillWidth: true
                    }
                }
            }
        }
        Repeater {
            model: planner.plan.rows || []
            delegate: RowLayout {
                required property var modelData
                visible: modelData.label !== "New features"   // listed per level above
                Layout.fillWidth: true
                Label { text: modelData.label; textFormat: Text.PlainText; Layout.fillWidth: true; color: Theme.muted; font.pixelSize: Theme.fontBodyLarge }
                Text { textFormat: Text.PlainText; text: modelData.before; color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
                Text { textFormat: Text.PlainText; text: "→"; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge }
                Text { textFormat: Text.PlainText; text: modelData.after; color: Theme.gold; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.DemiBold }
            }
        }
        PushButton { objectName: "plannerClose"; Layout.alignment: Qt.AlignHCenter; text: "Close"; onClicked: planner.close() }
    }
}
