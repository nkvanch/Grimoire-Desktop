import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder form's subrace part: its species, scores, traits and choices.
ColumnLayout {
    // what it uses from the page it sits in
    property var homebrew
    property var page
    // its parts the page reaches
    property alias srChoices: srChoices
    property alias srParent: srParent
    property alias srScores: srScores
    property alias srTraits: srTraits
    visible: page.editType === "subrace"
    spacing: Theme.space6
    ColumnLayout {
        visible: page.currentStepItem === srParent
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: srParent; text: "The species this subrace belongs to"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips {
        Layout.fillWidth: true
        pills: true
        options: homebrew.speciesFor(page.draft.rulesetId || "")
        value: page.draft.parentId || ""
        onPicked: id => page.setField("parentId", id)
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        FieldText { Layout.fillWidth: true; label: "Source"; text: (page.draft.origin && page.draft.origin.name) || ""; onEdited: v => page.setOrigin("name", v) }
        FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: (page.draft.origin && page.draft.origin.link) || ""; onEdited: v => page.setOrigin("link", v) }
    }
    }
    ColumnLayout {
        visible: page.currentStepItem === srScores
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: srScores; text: "Ability score increases"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space4
        Repeater {
            model: page.abilities
            delegate: FieldText {
                required property string modelData
                Layout.fillWidth: true
                label: modelData.toUpperCase()
                placeholder: "+"
                text: (page.draft.abiBonuses || {})[modelData] || ""
                onEdited: v => page.setAbi(modelData, v)
            }
        }
    }
    }
    ColumnLayout {
        visible: page.currentStepItem === srTraits
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: srTraits; text: "Traits"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Label {
        visible: !!page.draft.keepOriginalMechanics
        Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
        text: "This subrace came from a saved record: its traits are kept as they are unless you change the scores or the traits below."
        color: Theme.dim; font.pixelSize: Theme.fontBody
    }
    LevelFeatures {
        maxLevel: page.maxLevel
        Layout.fillWidth: true
        withLevel: false
        features: page.draft.traits || []
        blankTrait: (name) => { return homebrew.blankTrait(name) }
        searchSpells: page.spellSearch
        onEdited: next => page.setSubraceTraits(next)
    }
    }
    ColumnLayout {
        visible: page.currentStepItem === srChoices
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: srChoices; text: "Choices the player makes"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    ChoiceList {
        maxLevel: page.maxLevel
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
