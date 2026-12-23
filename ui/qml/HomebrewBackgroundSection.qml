import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder form's background part: proficiencies, features and choices.
ColumnLayout {
    // what it uses from the page it sits in
    property var homebrew
    property var page
    // its parts the page reaches
    property alias bgChoices: bgChoices
    property alias bgFeatures: bgFeatures
    property alias bgSkills: bgSkills
    visible: page.editType === "background"
    spacing: Theme.space6
    ColumnLayout {
        visible: page.currentStepItem === bgSkills
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: bgSkills; text: "Skill proficiencies"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips {
        Layout.fillWidth: true
        multi: true
        options: ["athletics", "acrobatics", "sleight_of_hand", "stealth", "arcana", "history", "investigation", "nature", "religion",
                  "animal_handling", "insight", "medicine", "perception", "survival", "deception", "intimidation", "performance", "persuasion"]
        value: page.draft.skills || []
        onPicked: id => page.toggleIn("skills", id)
    }
    ColumnLayout {
        id: bgToolSection
        Layout.fillWidth: true
        spacing: Theme.space3
        property string newTool: ""
        Label { text: "Tool proficiencies"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Label { text: "Tap to add a common tool, or type your own below."; color: Theme.dim; font.pixelSize: Theme.fontLabel }
        Chips {
            Layout.fillWidth: true; multi: true; pills: true
            options: page.commonTools
            value: page.draft.toolProfs || []
            onPicked: id => page.toggleIn("toolProfs", id)
        }
        Chips {
            Layout.fillWidth: true; multi: true; pills: true
            readonly property var extra: (page.draft.toolProfs || []).filter(t => page.commonTools.indexOf(t) < 0)
            visible: extra.length > 0
            options: extra
            value: extra
            onPicked: id => page.toggleIn("toolProfs", id)
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            FieldText {
                Layout.fillWidth: true; placeholder: "Something not listed above"
                text: bgToolSection.newTool
                onEdited: v => bgToolSection.newTool = v
            }
            PushButton {
                text: "Add"
                onClicked: {
                    const v = bgToolSection.newTool.trim()
                    if (v.length > 0 && (page.draft.toolProfs || []).indexOf(v) < 0) page.toggleIn("toolProfs", v)
                    bgToolSection.newTool = ""
                }
            }
        }
    }
    FieldText { Layout.fillWidth: true; label: "Languages"; text: page.draft.languages || ""; onEdited: v => page.setField("languages", v) }
    FieldText { Layout.fillWidth: true; multiline: true; label: "Equipment"; text: page.draft.equipmentNote || ""; onEdited: v => page.setField("equipmentNote", v) }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        FieldText { Layout.fillWidth: true; label: "Source"; text: (page.draft.origin && page.draft.origin.name) || ""; onEdited: v => page.setOrigin("name", v) }
        FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: (page.draft.origin && page.draft.origin.link) || ""; onEdited: v => page.setOrigin("link", v) }
    }
    }
    ColumnLayout {
        visible: page.currentStepItem === bgFeatures
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: bgFeatures; text: "Features"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Repeater {
        model: page.currentField("features") || []
        delegate: ColumnLayout {
            id: bgFeature
            required property var modelData
            required property int index
            Layout.fillWidth: true
            spacing: Theme.space3
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space6
                FieldText {
                    Layout.fillWidth: true; label: "Name"; text: bgFeature.modelData.name
                    onEdited: v => { const l = (page.currentField("features") || []).slice(); l[bgFeature.index] = Object.assign({}, l[bgFeature.index], { name: v }); page.setField("features", l) }
                }
                PushButton {
                    Layout.alignment: Qt.AlignBottom; text: "Remove"; implicitHeight: 28
                    onClicked: { const l = (page.currentField("features") || []).slice(); l.splice(bgFeature.index, 1); page.setField("features", l) }
                }
            }
            FieldText {
                Layout.fillWidth: true; multiline: true; label: "Description"; text: bgFeature.modelData.description || ""
                onEdited: v => { const l = (page.currentField("features") || []).slice(); l[bgFeature.index] = Object.assign({}, l[bgFeature.index], { description: v }); page.setField("features", l) }
            }
        }
    }
    PushButton {
        text: "Add a feature"
        onClicked: {
            const l = (page.currentField("features") || []).slice()
            l.push({ localId: "f_" + Date.now().toString(36) + l.length, name: "New feature", description: "" })
            page.setField("features", l)
        }
    }
    }

    ColumnLayout {
        visible: page.currentStepItem === bgChoices
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: bgChoices; text: "Choices the player makes"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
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
