import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Custom rule profiles (G03): a named, saveable bundle of campaign toggles a character can point at by reference —
// src/engine/customRuleProfiles.ts. Selecting a profile here never copies anything onto the character; editing a
// saved profile later changes every character using it the next time its rules are read.
WorkPopup {
    id: ruleProfileDialog
    typed: !editing ? "" : JSON.stringify([draftName, draftRuleset, draftHpMode, draftAbilityMode, draftHpMinHalfDie, draftAllowMulticlass,
                                           draftMulticlassPrerequisites, draftBonusFeatEveryLevel, draftMaxAbilityScore, draftCustomRules])
    property var character
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 480
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside

    property bool editing: false
    property string error: ""
    property string editingId: ""
    property string draftName: ""
    property string draftRuleset: Rulesets.defaultId()
    property string draftHpMode: "fixed"
    property string draftAbilityMode: "standard"
    property bool draftHpMinHalfDie: false
    property bool draftAllowMulticlass: true
    property bool draftMulticlassPrerequisites: true
    property bool draftBonusFeatEveryLevel: false
    property string draftMaxAbilityScore: "20"
    property var draftCustomRules: ({})
    property var draftHistory: []
    signal saved(string profileId)   // a profile was saved: its id (the Builder chooses the one it just made)

    readonly property var rulesetOptions: Rulesets.playable().map(r => ({ id: r.id, label: r.label }))

    function openDialog() { stopEditing(); open() }
    function startEditing() { error = ""; editing = true; workStarts() }
    function stopEditing() { error = ""; editing = false; workStarts() }
    function cancelEditing() { leaveWork(stopEditing) }
    function deleteProfile(row) {
        askLeave.openFor("Delete “" + row.name + "”? This cannot be undone.", "Delete", () => error = character.rules.deleteRuleProfile(row.id))
    }

    // `rulesetId`: what the new profile is based on (the Builder passes the rules the character is being built under); else the open character's, else the default
    function openNew(rulesetId) {
        editingId = ""
        draftName = ""
        const characterRuleset = ruleProfileDialog.character ? ruleProfileDialog.character.rulesetId : ""
        draftRuleset = rulesetId && rulesetId.length > 0 ? rulesetId : (characterRuleset.length > 0 ? characterRuleset : Rulesets.defaultId())
        draftHpMode = "fixed"
        draftAbilityMode = "standard"
        draftHpMinHalfDie = false
        draftAllowMulticlass = true
        draftMulticlassPrerequisites = true
        draftBonusFeatEveryLevel = false
        draftMaxAbilityScore = "20"
        const defaults = {}
        for (const def of (character ? character.rules.houseRuleCatalog() : [])) defaults[def.key] = def.default
        draftCustomRules = defaults
        draftHistory = []
        startEditing()
    }

    function openEdit(row) {
        editingId = row.id
        draftName = row.name
        draftRuleset = row.baseRulesetId
        draftHpMode = row.hpMode
        draftAbilityMode = row.abilityGenerationMode || "standard"
        draftHpMinHalfDie = row.hpMinHalfDie
        draftAllowMulticlass = row.allowMulticlass !== false
        draftMulticlassPrerequisites = row.multiclassPrerequisites !== false
        draftBonusFeatEveryLevel = row.bonusFeatEveryLevel
        draftMaxAbilityScore = row.maxAbilityScore === undefined || row.maxAbilityScore === null ? "" : String(row.maxAbilityScore)
        const defaults = {}
        for (const def of (character ? character.rules.houseRuleCatalog() : [])) defaults[def.key] = def.default
        draftCustomRules = Object.assign(defaults, row.customRules || {})
        draftHistory = row.changes || []
        startEditing()
    }

    function setCustomRule(key, value) {
        const next = Object.assign({}, draftCustomRules)
        next[key] = value
        draftCustomRules = next
    }

    // what keeps it from being saved, in words ("" for nothing)
    function problem() {
        const wrong = text => !/^[1-9]\d*$/.test(String(text).trim())
        if (draftName.trim().length === 0) return "Give the rules a name."
        if (draftMaxAbilityScore.trim().length > 0 && wrong(draftMaxAbilityScore)) return "Max ability score has to be a whole number above 0, or blank."
        const number = character.rules.houseRuleCatalog().find(def => def.kind === "number" && wrong(draftCustomRules[def.key]))
        return number ? number.label + " has to be a whole number above 0." : ""
    }

    function save() {
        error = problem()
        if (error.length > 0) return
        const draft = {
            name: draftName.trim(),
            baseRulesetId: draftRuleset,
            hpMode: draftHpMode,
            abilityGenerationMode: draftAbilityMode,
            allowMulticlass: draftAllowMulticlass,
            multiclassPrerequisites: draftMulticlassPrerequisites,
            maxAbilityScore: draftMaxAbilityScore.trim().length > 0 ? parseInt(draftMaxAbilityScore, 10) : null,
            customRules: Object.assign({}, draftCustomRules, {
                hpMinHalfDie: draftHpMinHalfDie,
                bonusFeatEveryLevel: draftBonusFeatEveryLevel,
            }),
        }
        const result = character.rules.saveRuleProfile(editingId, draft)
        if (!result.ok) { error = result.error; return }
        stopEditing()
        saved(result.id)
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    component Problem: Label {
        visible: ruleProfileDialog.error.length > 0
        Layout.fillWidth: true
        text: ruleProfileDialog.error
        color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap
    }

    contentItem: DialogBody {
        // ── the list ──
        ColumnLayout {
            objectName: "ruleProfilesList"
            visible: !ruleProfileDialog.editing
            Layout.fillWidth: true
            spacing: Theme.space6
            Text { textFormat: Text.PlainText; text: "Rules"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
            Label {
                text: "A named bundle of house rules this character can follow. Editing a saved profile changes every character using it."
                color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; Layout.fillWidth: true
            }
            Repeater {
                model: ruleProfileDialog.character ? ruleProfileDialog.character.rules.ruleProfiles() : []
                delegate: Rectangle {
                    id: profileRow
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredHeight: 56
                    radius: Theme.radiusXl
                    color: modelData.active ? Qt.alpha(Theme.gold, 0.10) : Theme.surface
                    border.color: modelData.active ? Theme.goldDim : Theme.border
                    opacity: modelData.compatible ? 1.0 : 0.5
                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.space5
                        spacing: Theme.space4
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space1
                            Label { Layout.fillWidth: true; text: profileRow.modelData.name; color: Theme.text; font.pixelSize: Theme.fontEmphasis; elide: Text.ElideRight }
                            Label {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                text: (profileRow.modelData.preset ? "Built-in • " : "") + (Rulesets.get(profileRow.modelData.baseRulesetId).label || profileRow.modelData.baseRulesetId)
                                      + (profileRow.modelData.compatible ? "" : " • not for this character's ruleset")
                                color: Theme.dim; font.pixelSize: Theme.fontLabel
                            }
                        }
                        PushButton {
                            text: profileRow.modelData.active ? "Selected" : "Select"
                            enabled: !profileRow.modelData.active && profileRow.modelData.compatible
                            onClicked: ruleProfileDialog.character.rules.selectRuleProfile(profileRow.modelData.id)
                        }
                        PushButton { visible: !profileRow.modelData.preset; text: "Edit"; onClicked: ruleProfileDialog.openEdit(profileRow.modelData) }
                        PushButton {
                            visible: !profileRow.modelData.preset
                            text: "Delete"
                            onClicked: ruleProfileDialog.deleteProfile(profileRow.modelData)
                        }
                    }
                }
            }
            Problem {}
            PushButton { text: "Use device default"; onClicked: ruleProfileDialog.character.rules.selectRuleProfile("") }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space5
                PushButton { Layout.fillWidth: true; text: "Close"; onClicked: ruleProfileDialog.close() }
                PushButton { objectName: "newRuleProfile"; Layout.fillWidth: true; text: "+ New profile…"; primary: true; onClicked: ruleProfileDialog.openNew() }
            }
        }

        // ── the editor ──
        ColumnLayout {
            visible: ruleProfileDialog.editing
            Layout.fillWidth: true
            spacing: Theme.space6
            Text {
                textFormat: Text.PlainText
                text: ruleProfileDialog.editingId.length > 0 ? "Edit rule profile" : "New rule profile"
                color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold
            }

            FieldText { objectName: "ruleProfileName"; label: "Name"; text: ruleProfileDialog.draftName; placeholder: "e.g. Our table's house rules"; onEdited: v => ruleProfileDialog.draftName = v }

            Label { text: "Based on"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
            Chips { Layout.fillWidth: true; options: ruleProfileDialog.rulesetOptions; value: ruleProfileDialog.draftRuleset; onPicked: id => ruleProfileDialog.draftRuleset = id }

            Label { text: "Hit points per level"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
            Chips {
                Layout.fillWidth: true
                options: [{ id: "fixed", label: "Fixed" }, { id: "max", label: "Maximum" }, { id: "rolled", label: "Rolled" }]
                value: ruleProfileDialog.draftHpMode
                onPicked: id => ruleProfileDialog.draftHpMode = id
            }
            Label { text: "Ability scores are made by"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
            Chips {
                Layout.fillWidth: true
                objectName: "abilityModeChips"
                options: [{ id: "standard", label: "Standard array" }, { id: "pointbuy", label: "Point buy" }, { id: "manual", label: "Manual" }, { id: "roll", label: "Roll (4d6)" }]
                value: ruleProfileDialog.draftAbilityMode
                onPicked: id => ruleProfileDialog.draftAbilityMode = id
            }
            Toggle { Layout.fillWidth: true; text: "A rolled die below half counts as half"; checked: ruleProfileDialog.draftHpMinHalfDie; onToggled: ruleProfileDialog.draftHpMinHalfDie = !ruleProfileDialog.draftHpMinHalfDie }
            Toggle { Layout.fillWidth: true; objectName: "allowMulticlassToggle"; text: "Characters may have more than one class"; checked: ruleProfileDialog.draftAllowMulticlass; onToggled: ruleProfileDialog.draftAllowMulticlass = !ruleProfileDialog.draftAllowMulticlass }
            Toggle { Layout.fillWidth: true; objectName: "multiclassPrerequisitesToggle"; enabled: ruleProfileDialog.draftAllowMulticlass; text: "A second class needs 13 in the key abilities of both classes"; checked: ruleProfileDialog.draftMulticlassPrerequisites; onToggled: ruleProfileDialog.draftMulticlassPrerequisites = !ruleProfileDialog.draftMulticlassPrerequisites }
            Toggle { Layout.fillWidth: true; text: "Bonus feat every level"; checked: ruleProfileDialog.draftBonusFeatEveryLevel; onToggled: ruleProfileDialog.draftBonusFeatEveryLevel = !ruleProfileDialog.draftBonusFeatEveryLevel }
            FieldText { label: "Max ability score (blank = no cap)"; text: ruleProfileDialog.draftMaxAbilityScore; placeholder: "20"; onEdited: v => ruleProfileDialog.draftMaxAbilityScore = v }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }
            Label { text: "Other house rules"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; wrapMode: Text.Wrap; Layout.fillWidth: true }

            Repeater {
                // the two that have their own switch above are not listed again
                model: ruleProfileDialog.character ? ruleProfileDialog.character.rules.houseRuleCatalog().filter(def => ["hpMinHalfDie", "bonusFeatEveryLevel"].indexOf(def.key) < 0) : []
                delegate: ColumnLayout {
                    id: ruleRow
                    required property var modelData
                    // the last two are kept for the phone app: the first is used there, the second by neither app yet
                    readonly property string label: modelData.label + (modelData.reminderOnly ? " (reminder only)" : modelData.key === "dmFullStatVisibility" ? " (phone app only)"
                                                                       : modelData.key === "allowHomebrew" ? " (not used yet)" : "")
                    Layout.fillWidth: true
                    spacing: Theme.space2
                    Toggle {
                        Layout.fillWidth: true
                        visible: ruleRow.modelData.kind === "boolean"
                        text: ruleRow.label
                        checked: !!ruleProfileDialog.draftCustomRules[ruleRow.modelData.key]
                        onToggled: ruleProfileDialog.setCustomRule(ruleRow.modelData.key, !ruleProfileDialog.draftCustomRules[ruleRow.modelData.key])
                    }
                    ColumnLayout {
                        visible: ruleRow.modelData.kind === "choice"
                        spacing: Theme.space2
                        Label { text: ruleRow.label; color: Theme.muted; font.pixelSize: Theme.fontBody }
                        Chips {
                            Layout.fillWidth: true
                            options: ruleRow.modelData.options
                            value: ruleProfileDialog.draftCustomRules[ruleRow.modelData.key]
                            onPicked: id => ruleProfileDialog.setCustomRule(ruleRow.modelData.key, id)
                        }
                    }
                    RowLayout {
                        visible: ruleRow.modelData.kind === "number"
                        Label { text: ruleRow.modelData.label; color: Theme.muted; font.pixelSize: Theme.fontBody; Layout.fillWidth: true }
                        FieldInput {
                            Layout.preferredWidth: 70
                            text: String(ruleProfileDialog.draftCustomRules[ruleRow.modelData.key] !== undefined ? ruleProfileDialog.draftCustomRules[ruleRow.modelData.key] : "")
                            color: Theme.text
                            font.pixelSize: Theme.fontBodyLarge
                            background: Rectangle { color: Theme.surface; radius: Theme.radiusMd; border.color: Theme.border }
                            onTextEdited: ruleProfileDialog.setCustomRule(ruleRow.modelData.key, text)
                        }
                    }
                }
            }

            // what each edit changed, newest first: house rules stay live, so a change to them is on record
            ColumnLayout {
                objectName: "ruleProfileHistory"
                visible: ruleProfileDialog.editingId.length > 0 && ruleProfileDialog.draftHistory.length > 0
                Layout.fillWidth: true
                spacing: Theme.space2
                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }
                Label { text: "Change history"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                Repeater {
                    model: ruleProfileDialog.draftHistory.slice(0, 20)
                    delegate: Label {
                        required property var modelData
                        Layout.fillWidth: true
                        text: Qt.formatDateTime(new Date(modelData.at), "yyyy-MM-dd hh:mm") + "  ·  " + modelData.summary + "  ·  " + modelData.by
                        color: Theme.muted
                        font.pixelSize: Theme.fontBody
                        wrapMode: Text.Wrap
                    }
                }
            }

            Problem {}
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space5
                PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: ruleProfileDialog.cancelEditing() }
                PushButton { objectName: "ruleProfileSave"; Layout.fillWidth: true; text: "Save"; primary: true; onClicked: ruleProfileDialog.save() }
            }
        }
    }
}
