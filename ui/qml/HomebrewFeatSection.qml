import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder form's feat part: what the feat does and the choices it gives.
ColumnLayout {
    // what it uses from the page it sits in
    property var basicsAnchor
    property var homebrew
    property var page
    // its parts the page reaches
    property alias featChoices: featChoices
    property alias featEffect: featEffect
    property alias poolList: poolList
    visible: page.editType === "feat"
    spacing: Theme.space6
    ColumnLayout {
        visible: page.currentStepItem === basicsAnchor
        Layout.fillWidth: true
        spacing: Theme.space6
    FieldText { Layout.fillWidth: true; label: "Prerequisite (optional)"; placeholder: "Strength 13 or higher"; text: page.draft.prerequisite || ""; onEdited: v => page.setField("prerequisite", v) }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        FieldText { Layout.fillWidth: true; label: "Source"; text: page.draft.source || ""; onEdited: v => page.setField("source", v) }
        FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: page.draft.sourceLink || ""; onEdited: v => page.setField("sourceLink", v) }
    }
    FieldText { Layout.fillWidth: true; multiline: true; label: "Description *"; text: page.draft.description || ""; onEdited: v => page.setField("description", v) }
    Label { visible: !!page.draft.keepOriginalMechanics; text: "This feat's mechanics came from a saved record and are kept unless you change the effect below."
            color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
    }
    ColumnLayout {
        visible: page.currentStepItem === featEffect
        Layout.fillWidth: true
        spacing: Theme.space6
    EffectCard {
        id: featEffect
        open: true
        hint: "Always on, for the character who takes the feat."
        summary: page.effectSentence
        tint: Theme.feats
        TraitEditor { Layout.fillWidth: true; showHeading: false; rulesetId: page.draft.rulesetId || ""; trait: page.draft.trait || ({}); allowLeveledGrants: false; searchSpells: page.spellSearch; onEdited: next => page.setTrait(next) }
    }
    }

    ColumnLayout {
        visible: page.currentStepItem === featChoices
        Layout.fillWidth: true
        spacing: Theme.space6
    // an ability the player chooses
    Label { id: featChoices; text: "Ability score choice"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips {
        options: [{ id: "off", label: "None" }, { id: "on", label: "Raises one ability the player picks" }]
        value: page.draft.abilityChoice ? "on" : "off"
        onPicked: id => page.setField("abilityChoice", id === "on" ? { options: ["str"], amount: "1", grantsSaveProficiency: false } : null)
    }
    ColumnLayout {
        visible: !!page.draft.abilityChoice
        Layout.fillWidth: true
        spacing: Theme.space4
        Chips {
            Layout.fillWidth: true
            multi: true
            options: page.abilities
            value: page.draft.abilityChoice ? page.draft.abilityChoice.options : []
            onPicked: id => {
                const a = Object.assign({}, page.draft.abilityChoice)
                const list = (a.options || []).slice()
                const i = list.indexOf(id)
                if (i >= 0) list.splice(i, 1)
                else list.push(id)
                a.options = list
                page.setField("abilityChoice", a)
            }
        }
        RowLayout {
            spacing: Theme.space6
            FieldText {
                Layout.preferredWidth: 100; label: "Amount"
                text: page.draft.abilityChoice ? page.draft.abilityChoice.amount : ""
                onEdited: v => { const a = Object.assign({}, page.draft.abilityChoice); a.amount = v; page.setField("abilityChoice", a) }
            }
            Chips {
                options: [{ id: "no", label: "Saves unchanged" }, { id: "yes", label: "Also grants that saving throw" }]
                value: page.draft.abilityChoice && page.draft.abilityChoice.grantsSaveProficiency ? "yes" : "no"
                onPicked: id => { const a = Object.assign({}, page.draft.abilityChoice); a.grantsSaveProficiency = id === "yes"; page.setField("abilityChoice", a) }
            }
        }
    }

    // skills the player chooses
    Label { text: "Skill picks"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Repeater {
        model: page.currentField("skillPicks") || []
        delegate: RowLayout {
            id: pickRow
            required property var modelData
            required property int index
            Layout.fillWidth: true
            spacing: Theme.space5
            Chips {
                options: [{ id: "proficiency", label: "Proficiency" }, { id: "expertise", label: "Expertise" }]
                value: pickRow.modelData.mode
                onPicked: id => { const l = (page.currentField("skillPicks") || []).slice(); l[pickRow.index] = Object.assign({}, l[pickRow.index], { mode: id }); page.setField("skillPicks", l) }
            }
            Chips {
                options: [{ id: "any", label: "Any skill" }, { id: "proficient", label: "One you have" }]
                value: pickRow.modelData.from
                onPicked: id => { const l = (page.currentField("skillPicks") || []).slice(); l[pickRow.index] = Object.assign({}, l[pickRow.index], { from: id }); page.setField("skillPicks", l) }
            }
            Item { Layout.fillWidth: true }
            PushButton { text: "Remove"; implicitHeight: 28; onClicked: { const l = (page.currentField("skillPicks") || []).slice(); l.splice(pickRow.index, 1); page.setField("skillPicks", l) } }
        }
    }
    PushButton {
        text: "Add a skill pick"
        onClicked: {
            const l = (page.currentField("skillPicks") || []).slice()
            l.push({ id: "pick_" + (l.length + 1), label: "Choose a skill", mode: "proficiency", from: "any" })
            page.setField("skillPicks", l)
        }
    }

    Label { text: "Choices the player makes"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    ChoiceList {
        maxLevel: page.maxLevel
        id: poolList
        Layout.fillWidth: true
        withLevel: false
        choices: page.draft.pendingChoices || []
        blankChoice: (kind) => { return homebrew.blankChoice(kind) }
        errorsFor: (d) => { return homebrew.choiceErrors(d) }
        optionsFor: (kind) => { return homebrew.choiceOptions(kind) }
        categoriesFor: (kind) => { return homebrew.choiceCategories(kind) }
        blankTrait: (name) => { return homebrew.blankTrait(name) }
        onEdited: next => page.setField("pendingChoices", next)
    }
    }
}
