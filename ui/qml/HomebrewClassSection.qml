import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder form's class part: proficiencies, multiclassing, spellcasting, progression, features and choices.
ColumnLayout {
    // what it uses from the page it sits in
    property var basicsAnchor
    property var homebrew
    property var page
    // its parts the page reaches
    property alias classCasting: classCasting
    property alias classChoices: classChoices
    property alias classFeatures: classFeatures
    property alias classProfs: classProfs
    property alias classProgression: classProgression
    property alias classSecond: classSecond
    visible: page.editType === "class"
    spacing: Theme.space6
    ColumnLayout {
        visible: page.currentStepItem === basicsAnchor
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { text: "Hit die"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips {
        options: [{ id: "4", label: "d4" }, { id: "6", label: "d6" }, { id: "8", label: "d8" }, { id: "10", label: "d10" }, { id: "12", label: "d12" }]
        value: String(page.draft.hitDie === undefined ? 8 : page.draft.hitDie)
        onPicked: id => page.setField("hitDie", parseInt(id))
    }
    Label { text: "Hit points use the modifier of"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips { options: page.abilities; value: page.draft.hpAbility || "con"; onPicked: id => page.setField("hpAbility", id) }
    FieldText { Layout.fillWidth: true; multiline: true; label: "Description"; text: page.draft.description || ""; onEdited: v => page.setField("description", v) }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        FieldText { Layout.fillWidth: true; label: "Source"; text: (page.draft.origin && page.draft.origin.name) || ""; onEdited: v => page.setOrigin("name", v) }
        FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: (page.draft.origin && page.draft.origin.link) || ""; onEdited: v => page.setOrigin("link", v) }
    }
    }
    ColumnLayout {
        visible: page.currentStepItem === classProfs
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: classProfs; text: "Saving throws"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips { multi: true; options: page.abilities; value: page.draft.savingThrows || []; onPicked: id => page.toggleIn("savingThrows", id) }
    Label { text: "Armor and weapons"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips { multi: true; options: [{ id: "light", label: "Light armor" }, { id: "medium", label: "Medium armor" }, { id: "heavy", label: "Heavy armor" }, { id: "shield", label: "Shields" }]
            value: page.draft.armorProfs || []; onPicked: id => page.toggleIn("armorProfs", id) }
    Chips { multi: true; options: [{ id: "simple", label: "Simple weapons" }, { id: "martial", label: "Martial weapons" }]
            value: page.draft.weaponProfs || []; onPicked: id => page.toggleIn("weaponProfs", id) }
    ColumnLayout {
        id: classToolSection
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
                text: classToolSection.newTool
                onEdited: v => classToolSection.newTool = v
            }
            PushButton {
                text: "Add"
                onClicked: {
                    const v = classToolSection.newTool.trim()
                    if (v.length > 0 && (page.draft.toolProfs || []).indexOf(v) < 0) page.toggleIn("toolProfs", v)
                    classToolSection.newTool = ""
                }
            }
        }
    }
    FieldText {
        Layout.fillWidth: true; label: "Starting equipment (item ids, comma separated)"; placeholder: "dagger, backpack"
        text: (page.draft.startingEquipment || []).join(", ")
        onEdited: v => page.setField("startingEquipment", v.split(",").map(x => x.trim()).filter(x => x.length > 0))
    }
    FieldText { Layout.fillWidth: true; label: "Other starting gear (notes)"; text: page.draft.equipmentNotes || ""; onEdited: v => page.setField("equipmentNotes", v) }
    }

    ColumnLayout {
        visible: page.currentStepItem === classSecond
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: classSecond; text: "When taken as a second class"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Label {
        Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
        text: "What a character who already has another class gains from this one: the multiclassing rules give a reduced set. Leave it empty to grant nothing."
        color: Theme.dim; font.pixelSize: Theme.fontBody
    }
    Chips { multi: true; options: [{ id: "light", label: "Light armor" }, { id: "medium", label: "Medium armor" }, { id: "heavy", label: "Heavy armor" }, { id: "shield", label: "Shields" }]
            value: page.draft.multiclassArmor || []; onPicked: id => page.toggleIn("multiclassArmor", id) }
    Chips { multi: true; options: [{ id: "simple", label: "Simple weapons" }, { id: "martial", label: "Martial weapons" }]
            value: page.draft.multiclassWeapons || []; onPicked: id => page.toggleIn("multiclassWeapons", id) }
    FieldText {
        Layout.fillWidth: true; label: "Tools (comma separated)"; placeholder: "Thieves' Tools"
        text: (page.draft.multiclassTools || []).join(", ")
        onEdited: v => page.setField("multiclassTools", v.split(",").map(x => x.trim()).filter(x => x.length > 0))
    }
    Label { text: "Abilities needed"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Label {
        Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
        text: "A character needs these scores to take this class, and to leave it for another. The book asks for 13 in the class's key ability. Leave it empty to ask for nothing. A table can turn the requirement off, and a player can overrule it."
        color: Theme.dim; font.pixelSize: Theme.fontBody
    }
    Chips {
        objectName: "multiclassNeedsChips"
        multi: true
        options: [{ id: "str", label: "Strength" }, { id: "dex", label: "Dexterity" }, { id: "con", label: "Constitution" }, { id: "int", label: "Intelligence" }, { id: "wis", label: "Wisdom" }, { id: "cha", label: "Charisma" }]
        value: page.draft.multiclassNeeds || []
        onPicked: id => page.toggleIn("multiclassNeeds", id)
    }
    RowLayout {
        visible: (page.draft.multiclassNeeds || []).length > 0
        Layout.fillWidth: true
        spacing: Theme.space6
        FieldText {
            Layout.preferredWidth: 140; label: "At least"
            text: String(page.draft.multiclassNeedsMinimum === undefined ? 13 : page.draft.multiclassNeedsMinimum)
            onEdited: v => { const n = parseInt(v, 10); page.setField("multiclassNeedsMinimum", isNaN(n) ? 13 : n) }
        }
        Toggle {
            objectName: "multiclassNeedsAny"
            visible: (page.draft.multiclassNeeds || []).length > 1
            text: "Any one is enough"
            checked: page.draft.multiclassNeedsAny === true
            onToggled: page.setField("multiclassNeedsAny", !(page.draft.multiclassNeedsAny === true))
        }
    }
    }

    ColumnLayout {
        visible: page.currentStepItem === classCasting
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: classCasting; text: "Spellcasting"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips {
        options: [{ id: "no", label: "Not a spellcaster" }, { id: "yes", label: "Casts spells" }]
        value: page.draft.isCaster ? "yes" : "no"
        onPicked: id => page.setField("isCaster", id === "yes")
    }
    ColumnLayout {
        visible: !!page.draft.isCaster
        Layout.fillWidth: true
        spacing: Theme.space4
        Label { text: "Casting ability (pick several to let the player choose)"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            multi: true; options: page.abilities; value: page.draft.spellAbilities || []
            onPicked: id => {
                const list = (page.draft.spellAbilities || []).slice()
                const i = list.indexOf(id)
                if (i >= 0) { if (list.length > 1) list.splice(i, 1) } else list.push(id)
                page.setField("spellAbilities", list)
            }
        }
        Label { text: "Spell slots"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            options: [{ id: "full", label: "Full caster" }, { id: "half", label: "Half caster" }, { id: "pact", label: "Pact magic" }]
            value: page.draft.spellStyle || "full"; onPicked: id => page.setField("spellStyle", id)
        }
        Label { text: "Spells are"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            options: [{ id: "known", label: "Known (fixed list)" }, { id: "spellbook_prepared", label: "Spellbook, prepared daily" }, { id: "full_list_prepared", label: "Prepared from the whole list" }]
            value: page.draft.spellPrepPolicy || "known"; onPicked: id => page.setField("spellPrepPolicy", id)
        }
        FieldText { Layout.preferredWidth: 160; label: "First level with spells"; text: page.draft.spellStartLevel || "1"; onEdited: v => page.setField("spellStartLevel", v) }
        Label { text: "Spells come from"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            readonly property string current: page.draft.spellSource || "own"
            options: [{ id: "own", label: "Its own tagged spells" }, { id: "class", label: "Another class's list" }, { id: "list", label: "A spell list I made" }]
            value: current.indexOf("class:") === 0 ? "class" : current.indexOf("list:") === 0 ? "list" : "own"
            onPicked: id => {
                if (id === "own") page.setField("spellSource", "own")
                else if (id === "class") { const c = homebrew.parentClasses(); page.setField("spellSource", "class:" + (c.length > 0 ? c[0].id : "")) }
                else { const l = homebrew.spellLists(page.draft.rulesetId || ""); page.setField("spellSource", "list:" + (l.length > 0 ? l[0].id : "")) }
            }
        }
        Chips {
            visible: (page.draft.spellSource || "").indexOf("class:") === 0
            Layout.fillWidth: true
            pills: true
            options: homebrew.parentClasses()
            value: (page.draft.spellSource || "").substring(6)
            onPicked: id => page.setField("spellSource", "class:" + id)
        }
        Chips {
            visible: (page.draft.spellSource || "").indexOf("list:") === 0
            Layout.fillWidth: true
            pills: true
            options: homebrew.spellLists(page.draft.rulesetId || "")
            value: (page.draft.spellSource || "").substring(5)
            onPicked: id => page.setField("spellSource", "list:" + id)
        }
        Label {
            visible: (page.draft.spellSource || "").indexOf("list:") === 0 && homebrew.spellLists(page.draft.rulesetId || "").length === 0
            text: "No spell list yet. Make one under Homebrew, then pick it here."
            color: Theme.dim; font.pixelSize: Theme.fontBody
        }
    }
    }

    ColumnLayout {
        visible: page.currentStepItem === classProgression
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: classProgression; text: "Ability score improvements at levels"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips {
        Layout.fillWidth: true
        multi: true
        options: ["1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17", "18", "19", "20"]
        value: (page.draft.asiLevels || []).map(n => String(n))
        onPicked: id => {
            const n = parseInt(id)
            const list = (page.draft.asiLevels || []).slice()
            const i = list.indexOf(n)
            if (i >= 0) list.splice(i, 1)
            else list.push(n)
            list.sort((a, b) => a - b)
            page.setField("asiLevels", list)
        }
    }
    FieldText {
        Layout.preferredWidth: 260; label: "Subclass is chosen at level (blank for none)"
        text: page.draft.subclassLevel || ""
        onEdited: v => page.setField("subclassLevel", v)
    }
    }
    ColumnLayout {
        visible: page.currentStepItem === classFeatures
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: classFeatures; text: "Features by level"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    LevelFeatures {
        maxLevel: page.maxLevel
        Layout.fillWidth: true
        features: page.draft.levelFeatures || []
        blankTrait: (name) => { return homebrew.blankTrait(name) }
        allowRaise: true
        searchSpells: page.spellSearch
        onEdited: next => page.setField("levelFeatures", next)
    }
    }

    ColumnLayout {
        visible: page.currentStepItem === classChoices
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: classChoices; text: "Choices the player makes"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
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
