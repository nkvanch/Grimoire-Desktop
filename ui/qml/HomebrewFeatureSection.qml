import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder form's feature part: what the feature does.
ColumnLayout {
    // what it uses from the page it sits in
    property var basicsAnchor
    property var page
    // its parts the page reaches
    property alias featureEffect: featureEffect
    visible: page.editType === "feature"
    spacing: Theme.space6
    ColumnLayout {
        visible: page.currentStepItem === basicsAnchor
        Layout.fillWidth: true
        spacing: Theme.space6
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        FieldText { Layout.fillWidth: true; label: "Source"; text: page.draft.source || ""; onEdited: v => page.setField("source", v) }
        FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: page.draft.sourceLink || ""; onEdited: v => page.setField("sourceLink", v) }
    }
    FieldText { Layout.fillWidth: true; multiline: true; label: "Description *"; text: page.draft.description || ""; onEdited: v => page.setField("description", v) }
    Label { text: "A player chooses this the same way as a real feat, when they take an ability score improvement."
            color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
    }
    ColumnLayout {
        visible: page.currentStepItem === featureEffect
        Layout.fillWidth: true
        spacing: Theme.space6
    EffectCard {
        id: featureEffect
        open: true
        hint: "Always on, for the character who takes this feature."
        summary: page.effectSentence
        tint: Theme.feats
        TraitEditor { Layout.fillWidth: true; showHeading: false; rulesetId: page.draft.rulesetId || ""; trait: page.draft.trait || ({}); allowLeveledGrants: false; searchSpells: page.spellSearch; onEdited: next => page.setTrait(next) }
    }
    }
}
