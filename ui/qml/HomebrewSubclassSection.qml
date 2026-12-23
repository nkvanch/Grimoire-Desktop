import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder form's subclass part: features by level and choices.
ColumnLayout {
    // what it uses from the page it sits in
    property var basicsAnchor
    property var homebrew
    property var page
    // its parts the page reaches
    property alias subChoices: subChoices
    property alias subFeatures: subFeatures
    visible: page.editType === "subclass"
    spacing: Theme.space6
    ColumnLayout {
        visible: page.currentStepItem === basicsAnchor
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { text: "A subclass of"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips {
        Layout.fillWidth: true
        options: page.editType === "subclass" ? homebrew.parentClasses() : []
        value: page.draft.classId || ""
        onPicked: id => page.setField("classId", id)
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        FieldText { Layout.fillWidth: true; label: "Source"; text: (page.draft.origin && page.draft.origin.name) || ""; onEdited: v => page.setOrigin("name", v) }
        FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: (page.draft.origin && page.draft.origin.link) || ""; onEdited: v => page.setOrigin("link", v) }
    }
    }
    ColumnLayout {
        visible: page.currentStepItem === subFeatures
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: subFeatures; text: "Features by level"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    LevelFeatures {
        maxLevel: page.maxLevel
        Layout.fillWidth: true
        newLevel: 3
        features: page.draft.levelFeatures || []
        blankTrait: (name) => { return homebrew.blankTrait(name) }
        allowRaise: true
        searchSpells: page.spellSearch
        classResources: homebrew.classResourceChoices(page.draft.classId || "")
        onEdited: next => page.setField("levelFeatures", next)
    }
    }
    ColumnLayout {
        visible: page.currentStepItem === subChoices
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: subChoices; text: "Choices the player makes"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    ChoiceList {
        maxLevel: page.maxLevel
        Layout.fillWidth: true
        withLevel: true
        choices: page.draft.levelChoices || []
        blankChoice: (kind) => { return homebrew.blankChoice(kind) }
        errorsFor: (d) => { return homebrew.choiceErrors(d) }
        optionsFor: (kind) => { return homebrew.choiceOptions(kind) }
        categoriesFor: (kind) => { return homebrew.choiceCategories(kind) }
        blankTrait: (name) => { return homebrew.blankTrait(name) }
        onEdited: next => page.setField("levelChoices", next)
    }
    }
}
