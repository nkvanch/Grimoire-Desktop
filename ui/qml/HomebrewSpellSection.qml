import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder form's spell part: casting, description and cantrip upgrades.
ColumnLayout {
    // what it uses from the page it sits in
    property var basicsAnchor
    property var page
    // its parts the page reaches
    property alias spellCasting: spellCasting
    property alias spellDescription: spellDescription
    property alias spellUpgrades: spellUpgrades
    visible: page.editType === "spell"
    spacing: Theme.space6
    ColumnLayout {
        visible: page.currentStepItem === basicsAnchor
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { text: "Level"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips {
        Layout.fillWidth: true
        options: [{ id: "0", label: "Cantrip" }, { id: "1", label: "1" }, { id: "2", label: "2" }, { id: "3", label: "3" }, { id: "4", label: "4" },
                  { id: "5", label: "5" }, { id: "6", label: "6" }, { id: "7", label: "7" }, { id: "8", label: "8" }, { id: "9", label: "9" }]
        value: String(page.draft.level === undefined ? 0 : page.draft.level)
        onPicked: id => page.setField("level", parseInt(id))
    }
    Label { text: "School"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips {
        Layout.fillWidth: true
        options: ["Abjuration", "Conjuration", "Divination", "Enchantment", "Evocation", "Illusion", "Necromancy", "Transmutation"]
        value: page.draft.school || ""
        onPicked: id => page.setField("school", id)
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        FieldText { Layout.fillWidth: true; label: "Source"; text: (page.draft.origin && page.draft.origin.name) || ""; onEdited: v => page.setOrigin("name", v) }
        FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: (page.draft.origin && page.draft.origin.link) || ""; onEdited: v => page.setOrigin("link", v) }
    }
    }
    ColumnLayout {
        visible: page.currentStepItem === spellCasting
        Layout.fillWidth: true
        spacing: Theme.space6
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        FieldText { id: spellCasting; Layout.fillWidth: true; label: "Casting time *"; text: page.draft.castingTime || ""; onEdited: v => page.setField("castingTime", v) }
        FieldText { Layout.fillWidth: true; label: "Range *"; text: page.draft.range || ""; onEdited: v => page.setField("range", v) }
        FieldText { Layout.fillWidth: true; label: "Duration *"; text: page.draft.duration || ""; onEdited: v => page.setField("duration", v) }
    }
    Label { text: "Components"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips {
        multi: true
        options: [{ id: "V", label: "Verbal" }, { id: "S", label: "Somatic" }, { id: "M", label: "Material" }]
        value: page.draft.components || []
        onPicked: id => page.toggleIn("components", id)
    }
    Chips {
        multi: true
        options: [{ id: "concentration", label: "Concentration" }, { id: "ritual", label: "Ritual" }]
        value: [page.draft.concentration ? "concentration" : "", page.draft.ritual ? "ritual" : ""]
        onPicked: id => page.setField(id, !page.draft[id])
    }
    Label { text: "Kind"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips {
        Layout.fillWidth: true
        multi: true
        options: ["Damage", "Buff", "Debuff", "Healing", "Control", "Utility", "Summoning"]
        value: page.draft.spellTypes || []
        onPicked: id => page.toggleIn("spellTypes", id)
    }
    }
    ColumnLayout {
        visible: page.currentStepItem === spellDescription
        Layout.fillWidth: true
        spacing: Theme.space6
    FieldText { id: spellDescription; Layout.fillWidth: true; multiline: true; label: "Description *"; text: page.draft.description || ""; onEdited: v => page.setField("description", v) }
    FieldText { Layout.fillWidth: true; multiline: true; label: "At higher levels (optional)"; text: page.draft.upcast || ""; onEdited: v => page.setField("upcast", v) }
    }

    ColumnLayout {
        visible: page.currentStepItem === spellUpgrades
        Layout.fillWidth: true
        spacing: Theme.space6
    ColumnLayout {
        visible: page.draft.level === 0
        Layout.fillWidth: true
        spacing: Theme.space4
        Label { id: spellUpgrades; text: "Cantrip upgrades by character level"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Repeater {
            model: page.currentField("tiers") || []
            delegate: RowLayout {
                id: tierRow
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: Theme.space5
                FieldText { Layout.preferredWidth: 90; label: "Level"; text: tierRow.modelData.level; onEdited: v => { const l = (page.currentField("tiers") || []).slice(); l[tierRow.index] = Object.assign({}, l[tierRow.index], { level: v }); page.setField("tiers", l) } }
                FieldText { Layout.preferredWidth: 140; label: "Dice"; placeholder: "2d10"; text: tierRow.modelData.dice; onEdited: v => { const l = (page.currentField("tiers") || []).slice(); l[tierRow.index] = Object.assign({}, l[tierRow.index], { dice: v }); page.setField("tiers", l) } }
                FieldText { Layout.preferredWidth: 90; label: "Beams"; text: tierRow.modelData.count; onEdited: v => { const l = (page.currentField("tiers") || []).slice(); l[tierRow.index] = Object.assign({}, l[tierRow.index], { count: v }); page.setField("tiers", l) } }
                Item { Layout.fillWidth: true }
                PushButton { text: "Remove"; implicitHeight: 28; onClicked: { const l = (page.currentField("tiers") || []).slice(); l.splice(tierRow.index, 1); page.setField("tiers", l) } }
            }
        }
        PushButton {
            text: "Add an upgrade"
            onClicked: { const l = (page.currentField("tiers") || []).slice(); l.push({ level: "5", dice: "", count: "" }); page.setField("tiers", l) }
        }
    }
    }
}
