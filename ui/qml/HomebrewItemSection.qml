import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder form's item part: description, weapon and armor details, and its effect.
ColumnLayout {
    // what it uses from the page it sits in
    property var basicsAnchor
    property var page
    // its parts the page reaches
    property alias itemArmor: itemArmor
    property alias itemDescription: itemDescription
    property alias itemEffect: itemEffect
    property alias itemWeapon: itemWeapon
    visible: page.editType === "item"
    spacing: Theme.space6
    ColumnLayout {
        visible: page.currentStepItem === basicsAnchor
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { text: "Category"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips {
        Layout.fillWidth: true
        options: [{ id: "weapon", label: "Weapon" }, { id: "armor", label: "Armor" }, { id: "wondrous", label: "Wondrous item" }, { id: "potion", label: "Potion" },
                  { id: "scroll", label: "Scroll" }, { id: "ring", label: "Ring" }, { id: "wand", label: "Wand" }, { id: "staff", label: "Staff" },
                  { id: "rod", label: "Rod" }, { id: "tool", label: "Tool" }, { id: "gear", label: "Adventuring gear" }, { id: "other", label: "Other" }]
        value: page.draft.category || "gear"
        onPicked: id => page.setField("category", id)
    }
    Label { text: "Rarity"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips {
        Layout.fillWidth: true
        options: [{ id: "", label: "Mundane" }, "common", "uncommon", "rare", "very rare", "legendary", "artifact"]
        value: page.draft.rarity || ""
        onPicked: id => page.setField("rarity", id.length > 0 ? id : null)
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        FieldText { Layout.fillWidth: true; label: "Cost"; placeholder: "25 gp"; text: page.draft.cost || ""; onEdited: v => page.setField("cost", v) }
        FieldText { Layout.fillWidth: true; label: "Weight (lb)"; text: page.draft.weight || ""; onEdited: v => page.setField("weight", v) }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        FieldText { Layout.fillWidth: true; label: "Source"; text: (page.draft.origin && page.draft.origin.name) || ""; onEdited: v => page.setOrigin("name", v) }
        FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: (page.draft.origin && page.draft.origin.link) || ""; onEdited: v => page.setOrigin("link", v) }
    }
    }
    ColumnLayout {
        visible: page.currentStepItem === itemDescription
        Layout.fillWidth: true
        spacing: Theme.space6
    FieldText { id: itemDescription; Layout.fillWidth: true; multiline: true; label: "Description"; text: page.draft.description || ""; onEdited: v => page.setField("description", v) }

    }

    ColumnLayout {
        visible: page.currentStepItem === itemWeapon
        Layout.fillWidth: true
        spacing: Theme.space6
    ColumnLayout {
        visible: page.draft.category === "weapon"
        Layout.fillWidth: true
        spacing: Theme.space4
        Label { id: itemWeapon; text: "Weapon"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            Layout.fillWidth: true
            options: [{ id: "", label: "Class: by name" }, { id: "simple", label: "Simple" }, { id: "martial", label: "Martial" }]
            value: page.draft.weaponClass || ""
            onPicked: id => page.setField("weaponClass", id.length > 0 ? id : null)
        }
        Chips {
            options: [{ id: "", label: "Range: by name" }, { id: "melee", label: "Melee" }, { id: "ranged", label: "Ranged" }]
            value: page.draft.weaponRangeSel || ""
            onPicked: id => page.setField("weaponRangeSel", id.length > 0 ? id : null)
        }
        Chips {
            Layout.fillWidth: true
            multi: true
            options: ["finesse", "light", "heavy", "two-handed", "versatile", "thrown", "reach", "ammunition", "loading", "special"]
            value: page.draft.weaponProps || []
            onPicked: id => page.toggleIn("weaponProps", id)
        }
        // not every weapon property a sourcebook has ever printed is on this list (e.g.
        // "returning," "vicious") -- weaponProps is a plain string array engine-side, nothing
        // validates it against these 10, so a free-text add is a real escape hatch, not cosmetic
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space5
            FieldText {
                id: customWeaponProp
                Layout.fillWidth: true; label: "Other property"; placeholder: "returning, vicious, ..."
                text: ""; onEdited: v => customWeaponProp.pendingText = v
                property string pendingText: ""
            }
            PushButton {
                Layout.alignment: Qt.AlignBottom; text: "Add"; implicitHeight: 28
                enabled: customWeaponProp.pendingText.trim().length > 0
                onClicked: {
                    page.toggleIn("weaponProps", customWeaponProp.pendingText.trim().toLowerCase())
                    customWeaponProp.pendingText = ""
                    customWeaponProp.text = ""
                }
            }
        }
        Repeater {
            model: page.currentField("weaponDamage") || []
            delegate: RowLayout {
                id: damageRow
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: Theme.space5
                FieldText { Layout.preferredWidth: 120; label: "Damage"; placeholder: "1d8"; text: damageRow.modelData.dice
                            onEdited: v => { const l = (page.currentField("weaponDamage") || []).slice(); l[damageRow.index] = Object.assign({}, l[damageRow.index], { dice: v }); page.setField("weaponDamage", l) } }
                FieldText { Layout.preferredWidth: 160; label: "Type"; placeholder: "slashing"; text: damageRow.modelData.damageType
                            onEdited: v => { const l = (page.currentField("weaponDamage") || []).slice(); l[damageRow.index] = Object.assign({}, l[damageRow.index], { damageType: v }); page.setField("weaponDamage", l) } }
                Item { Layout.fillWidth: true }
                PushButton { visible: (page.currentField("weaponDamage") || []).length > 1; text: "Remove"; implicitHeight: 28
                             onClicked: { const l = (page.currentField("weaponDamage") || []).slice(); l.splice(damageRow.index, 1); page.setField("weaponDamage", l) } }
            }
        }
        PushButton {
            text: "Add a damage type"
            onClicked: { const l = (page.currentField("weaponDamage") || []).slice(); l.push({ dice: "1d6", damageType: "fire" }); page.setField("weaponDamage", l) }
        }
    }
    }

    ColumnLayout {
        visible: page.currentStepItem === itemArmor
        Layout.fillWidth: true
        spacing: Theme.space6
    ColumnLayout {
        visible: page.draft.category === "armor"
        Layout.fillWidth: true
        spacing: Theme.space4
        Label { id: itemArmor; text: "Armor"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            options: ["light armor", "medium armor", "heavy armor", "shield"]
            value: page.draft.armorCategory || "light armor"
            onPicked: id => page.setField("armorCategory", id)
        }
        RowLayout {
            spacing: Theme.space6
            FieldText { Layout.preferredWidth: 140; label: "Armor class"; text: page.draft.acValue || ""; onEdited: v => page.setField("acValue", v) }
            Chips {
                options: [{ id: "no", label: "Flat" }, { id: "yes", label: "Adds Dexterity" }]
                value: page.draft.acAddsDex ? "yes" : "no"
                onPicked: id => page.setField("acAddsDex", id === "yes")
            }
        }
    }

    FieldText { Layout.fillWidth: true; label: "Other properties (comma separated)"; text: page.draft.extraProps || ""; onEdited: v => page.setField("extraProps", v) }
    Label { visible: !!page.draft.keepOriginalMechanics; text: "This item's mechanics came from a saved record and are kept unless you change the effect below."
            color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
    }
    ColumnLayout {
        visible: page.currentStepItem === itemEffect
        Layout.fillWidth: true
        spacing: Theme.space6
    EffectCard {
        id: itemEffect
        open: true
        title: "Additional effect (optional)"
        hint: "Layers on top of the weapon damage or armor class above, with the same effects a feat uses. Granted while the item is equipped."
        summary: page.effectSentence
        tint: Theme.items
        TraitEditor { Layout.fillWidth: true; showHeading: false; rulesetId: page.draft.rulesetId || ""; trait: page.draft.trait || ({}); allowLeveledGrants: false; searchSpells: page.spellSearch; onEdited: next => page.setTrait(next) }
    }
    }
}
