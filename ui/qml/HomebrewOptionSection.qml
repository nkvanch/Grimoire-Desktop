import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder form's part for an infusion, or an option for a class's list (a maneuver, an invocation): where it is offered, its words and its effect.
ColumnLayout {
    id: section
    // what it uses from the page it sits in
    property var homebrew
    property var page
    // its parts the page reaches
    property alias optOffered: optOffered
    property alias optEffect: optEffect
    readonly property bool isInfusion: page.editType === "dnd5e.infusion"
    readonly property var lists: visible && !isInfusion ? homebrew.optionLists() : []
    readonly property var chosen: page.draft.lists || []
    visible: page.ownOption
    spacing: Theme.space6
    function has(list) { return list.ids.some(id => chosen.indexOf(id) >= 0) }
    function toggle(index) {
        const list = lists[index]
        const rest = chosen.filter(id => list.ids.indexOf(id) < 0)
        page.setField("lists", has(list) ? rest : rest.concat(list.ids))
    }
    ColumnLayout {
        visible: page.currentStepItem === optOffered
        Layout.fillWidth: true
        spacing: Theme.space6
        Label { id: optOffered; text: section.isInfusion ? "The infusion" : "Where it is offered"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            objectName: "optionItemType"
            visible: section.isInfusion
            Layout.fillWidth: true
            options: ["weapon", "armor", "shield", "armor or shield", "any item"].map(t => ({ id: t, label: t.charAt(0).toUpperCase() + t.slice(1) }))
            value: page.draft.itemType || ""
            onPicked: id => page.setField("itemType", id)
        }
        Chips {
            objectName: "optionLists"
            visible: !section.isInfusion
            Layout.fillWidth: true
            multi: true
            first: 16
            options: section.lists.map((l, i) => ({ id: String(i), label: l.label }))
            value: options.filter((o, i) => section.has(section.lists[i])).map(o => o.id)
            onPicked: id => section.toggle(parseInt(id))
        }
        FieldText { Layout.preferredWidth: 260; label: "Class level needed (blank: from the start)"; text: page.draft.minLevel || ""; onEdited: v => page.setField("minLevel", v) }
        FieldText { Layout.fillWidth: true; multiline: true; label: "Description"; text: page.draft.description || ""; onEdited: v => page.setField("description", v) }
    }
    ColumnLayout {
        visible: page.currentStepItem === optEffect
        Layout.fillWidth: true
        spacing: Theme.space6
        EffectCard {
            id: optEffect
            open: true
            hint: section.isInfusion ? "On while the item carries the infusion." : "Always on, for the character who picks this."
            summary: page.effectSentence
            tint: Theme.feats
            TraitEditor {
                Layout.fillWidth: true
                showHeading: false
                excludeKinds: ["resource_ability", "spell_grant"]
                allowOwnPool: false
                onItem: section.isInfusion
                rulesetId: page.draft.rulesetId || ""
                trait: page.draft.trait || ({})
                allowLeveledGrants: false
                searchSpells: page.spellSearch
                onEdited: next => page.setTrait(next)
            }
        }
    }
}
