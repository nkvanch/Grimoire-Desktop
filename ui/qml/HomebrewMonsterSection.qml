import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder form's monster part: the stat block, defenses, traits and abilities.
ColumnLayout {
    // what it uses from the page it sits in
    property var homebrew
    property var page
    // its parts the page reaches
    property alias monDefenses: monDefenses
    property alias monStats: monStats
    property alias monTraits: monTraits
    visible: page.editType === "monster"
    spacing: Theme.space6
    ColumnLayout {
        visible: page.currentStepItem === monStats
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: monStats; text: "Stat block"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Label { text: "Challenge rating"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips {
        Layout.fillWidth: true
        pills: true
        options: [{ id: "0", label: "0" }, { id: "0.125", label: "1/8" }, { id: "0.25", label: "1/4" }, { id: "0.5", label: "1/2" },
                  { id: "1", label: "1" }, { id: "2", label: "2" }, { id: "3", label: "3" }, { id: "4", label: "4" }, { id: "5", label: "5" },
                  { id: "6", label: "6" }, { id: "7", label: "7" }, { id: "8", label: "8" }, { id: "9", label: "9" }, { id: "10", label: "10" },
                  { id: "12", label: "12" }, { id: "15", label: "15" }, { id: "17", label: "17" }, { id: "20", label: "20" }, { id: "24", label: "24" }, { id: "30", label: "30" }]
        value: String(page.draft.cr === undefined ? 1 : page.draft.cr)
        onPicked: id => page.setField("cr", parseFloat(id))
    }
    Label { text: "Size"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips {
        Layout.fillWidth: true
        options: ["tiny", "small", "medium", "large", "huge", "gargantuan"]
        value: page.draft.size || "medium"
        onPicked: id => page.setField("size", id)
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        FieldText { Layout.fillWidth: true; label: "Type"; placeholder: "humanoid, beast, undead..."; text: page.draft.type || ""; onEdited: v => page.setField("type", v) }
        FieldText { Layout.fillWidth: true; label: "Alignment"; placeholder: "chaotic evil, any non-lawful"; text: page.draft.alignment || ""; onEdited: v => page.setField("alignment", v) }
    }
    Label { text: "Ability scores"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space4
        Repeater {
            model: page.abilities
            delegate: FieldText {
                required property string modelData
                Layout.fillWidth: true
                label: modelData.toUpperCase()
                text: (page.draft.stats || {})[modelData] || ""
                onEdited: v => page.setStat(modelData, v)
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        FieldText { Layout.fillWidth: true; label: "Source"; text: (page.draft.origin && page.draft.origin.name) || ""; onEdited: v => page.setOrigin("name", v) }
        FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: (page.draft.origin && page.draft.origin.link) || ""; onEdited: v => page.setOrigin("link", v) }
    }
    }
    ColumnLayout {
        visible: page.currentStepItem === monDefenses
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: monDefenses; text: "Hit points, armor and speed"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        FieldText {
            Layout.fillWidth: true; label: "Hit dice"; placeholder: "2d8+2"; text: page.draft.hpDice || ""
            onEdited: v => {
                const d = Object.assign({}, page.draft)
                d.hpDice = v
                const avg = homebrew.diceAverage(v)   // the engine's dice reader: spaces and capitals too
                if (avg >= 0) d.hpAverage = String(avg)
                page.draft = d
            }
        }
        FieldText { Layout.fillWidth: true; label: "Average hit points"; text: page.draft.hpAverage || ""; onEdited: v => page.setField("hpAverage", v) }
        FieldText { Layout.preferredWidth: 100; label: "Speed (ft)"; text: page.draft.speed || ""; onEdited: v => page.setField("speed", v) }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        FieldText { Layout.preferredWidth: 120; label: "Armor class"; text: page.draft.acValue || ""; onEdited: v => page.setField("acValue", v) }
        FieldText { Layout.fillWidth: true; label: "Armor from"; placeholder: "natural armor, chain mail"; text: page.draft.acSource || ""; onEdited: v => page.setField("acSource", v) }
    }
    Label { text: "Saving throw proficiencies"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Chips {
        Layout.fillWidth: true
        multi: true
        options: page.abilities
        value: page.draft.savingThrows || []
        onPicked: id => page.toggleIn("savingThrows", id)
    }
    FieldText { Layout.fillWidth: true; label: "Senses (comma separated)"; placeholder: "darkvision 60 ft, passive Perception 12"; text: page.draft.senses || ""; onEdited: v => page.setField("senses", v) }
    FieldText { Layout.fillWidth: true; label: "Languages (comma separated)"; placeholder: "Common, Goblin"; text: page.draft.languages || ""; onEdited: v => page.setField("languages", v) }
    FieldText { Layout.preferredWidth: 260; label: "Legendary actions per round (optional)"; text: page.draft.legendaryActions || ""; onEdited: v => page.setField("legendaryActions", v) }
    }
    ColumnLayout {
        visible: page.currentStepItem === monTraits
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: monTraits; text: "Traits and abilities"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Label {
        Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
        text: !!page.draft.keepOriginalMechanics ? "This monster's traits came from a saved record and are kept unless you change them below."
              : "Passive traits and limited-use abilities. Attacks are written out in the description (for example: Bite. Melee Weapon Attack: +4 to hit, reach 5 ft. Hit: 5 (1d6+2) piercing)."
        color: Theme.dim; font.pixelSize: Theme.fontBody
    }
    LevelFeatures {
        maxLevel: page.maxLevel
        Layout.fillWidth: true
        withLevel: false
        features: page.draft.traits || []
        blankTrait: (name) => { return homebrew.blankTrait(name) }
        searchSpells: page.spellSearch
        onEdited: next => page.setMonsterTraits(next)
    }
    }
}
