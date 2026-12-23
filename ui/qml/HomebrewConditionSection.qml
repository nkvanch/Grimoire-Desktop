import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder form's condition part: description and effects.
ColumnLayout {
    // what it uses from the page it sits in
    property var homebrew
    property var page
    // its parts the page reaches
    property alias condDescription: condDescription
    property alias condEffects: condEffects
    visible: page.editType === "condition"
    spacing: Theme.space6
    ColumnLayout {
        visible: page.currentStepItem === condDescription
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: condDescription; text: "What it does to the creature"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    FieldText { Layout.fillWidth: true; multiline: true; label: "Description"; text: page.draft.description || ""; onEdited: v => page.setField("description", v) }
    Label {
        visible: !!page.draft.keepOriginalMechanics
        text: "This condition's effects came from a saved record and are kept unless you change the effects below."
        color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        FieldText { Layout.fillWidth: true; label: "Source"; text: (page.draft.origin && page.draft.origin.name) || ""; onEdited: v => page.setOrigin("name", v) }
        FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: (page.draft.origin && page.draft.origin.link) || ""; onEdited: v => page.setOrigin("link", v) }
    }
    }
    ColumnLayout {
        visible: page.currentStepItem === condEffects
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: condEffects; text: "Effects while it is on"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    LevelFeatures {
        maxLevel: page.maxLevel
        Layout.fillWidth: true
        withLevel: false
        excludeKinds: ["resource_ability", "spell_grant"]
        features: page.draft.traits || []
        blankTrait: (name) => { return homebrew.blankTrait(name) }
        searchSpells: page.spellSearch
        onEdited: next => page.setConditionTraits(next)
    }
    }
}
