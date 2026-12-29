import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder form's species part: scores and senses, traits, subraces and choices.
ColumnLayout {
    // what it uses from the page it sits in
    property var basicsAnchor
    property var homebrew
    property var page
    // its parts the page reaches
    property alias raceChoices: raceChoices
    property alias raceScores: raceScores
    property alias raceSubraces: raceSubraces
    property alias raceTraits: raceTraits
    visible: page.editType === "race"
    spacing: Theme.space6
    ColumnLayout {
        visible: page.currentStepItem === basicsAnchor
        Layout.fillWidth: true
        spacing: Theme.space6
    FieldText { Layout.fillWidth: true; multiline: true; label: "Description"; text: page.draft.description || ""; onEdited: v => page.setField("description", v) }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        FieldText { Layout.fillWidth: true; label: "Age"; placeholder: "Up to 100 years"; text: page.draft.age || ""; onEdited: v => page.setField("age", v) }
        FieldText { Layout.preferredWidth: 110; label: "Speed (ft)"; text: page.draft.speed || ""; onEdited: v => page.setField("speed", v) }
        FieldText { Layout.fillWidth: true; label: "Languages"; text: page.draft.languages || ""; onEdited: v => page.setField("languages", v) }
    }
    Label { text: "Size"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    // was missing Huge/Gargantuan entirely (Phase 0 audit) -- a real homebrew species can be
    // any of the 6 SRD sizes, not just the 4 most player races happen to use. Capitalized to
    // match how every official SRD race's own "size" field is actually cased (the monster
    // builder's size picker below uses lowercase instead, matching ITS own records' casing --
    // these are two genuinely different, already-established conventions, not one bug to unify)
    Chips { options: ["Tiny", "Small", "Medium", "Large", "Huge", "Gargantuan"]; value: page.draft.size || ""; onPicked: id => page.setField("size", id) }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        FieldText { Layout.fillWidth: true; label: "Source"; text: (page.draft.origin && page.draft.origin.name) || ""; onEdited: v => page.setOrigin("name", v) }
        FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: (page.draft.origin && page.draft.origin.link) || ""; onEdited: v => page.setOrigin("link", v) }
    }
    }
    ColumnLayout {
        visible: page.currentStepItem === raceScores
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: raceScores; text: "Ability score bonuses"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space4
        Repeater {
            model: page.abilities
            delegate: FieldText {
                required property string modelData
                Layout.fillWidth: true
                label: modelData
                text: page.draft.abiBonuses ? (page.draft.abiBonuses[modelData] || "") : ""
                onEdited: v => { const b = Object.assign({}, page.draft.abiBonuses); b[modelData] = v; page.setField("abiBonuses", b) }
            }
        }
    }
    Label { text: "Senses (feet, blank for none)"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space4
        Repeater {
            model: ["darkvision", "blindsight", "tremorsense", "truesight"]
            delegate: FieldText {
                id: senseField
                required property string modelData
                Layout.fillWidth: true
                label: modelData
                text: {
                    const list = page.draft.senses || []
                    for (let i = 0; i < list.length; ++i) if (list[i].type === modelData) return String(list[i].range)
                    return ""
                }
                onEdited: v => {
                    const list = (page.draft.senses || []).filter(s => s.type !== modelData)
                    const n = parseInt(v)
                    if (n > 0) list.push({ type: modelData, range: n })
                    page.setField("senses", list)
                }
            }
        }
    }
    Label { text: "Other movement (feet, blank for none)"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space4
        Repeater {
            model: ["fly", "swim", "climb", "burrow"]
            delegate: FieldText {
                required property string modelData
                Layout.fillWidth: true
                label: modelData
                text: page.draft.movement && page.draft.movement[modelData] ? String(page.draft.movement[modelData]) : ""
                onEdited: v => {
                    const m = Object.assign({}, page.draft.movement)
                    const n = parseInt(v)
                    if (n > 0) m[modelData] = n
                    else delete m[modelData]
                    page.setField("movement", m)
                }
            }
        }
    }
    }
    ColumnLayout {
        visible: page.currentStepItem === raceTraits
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: raceTraits; text: "Traits"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Label {
        visible: text.length > 0
        Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
        text: page.keptNote(page.draft.keptNames)
        color: Theme.dim; font.pixelSize: Theme.fontBody
    }
    LevelFeatures {
        maxLevel: page.maxLevel
        Layout.fillWidth: true
        withLevel: false
        features: page.draft.traits || []
        blankTrait: (name) => { return homebrew.blankTrait(name) }
        searchSpells: page.spellSearch
        onEdited: next => page.setField("traits", next)
    }
    }
    ColumnLayout {
        visible: page.currentStepItem === raceSubraces
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: raceSubraces; text: "Subraces"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Label {
        visible: text.length > 0
        Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
        text: page.keptNote(page.draft.keptSubraces)
        color: Theme.dim; font.pixelSize: Theme.fontBody
    }
    Repeater {
        model: page.currentField("subraces") || []
        delegate: Rectangle {
            id: srRow
            required property var modelData
            required property int index
            Layout.fillWidth: true
            implicitHeight: srColumn.implicitHeight + 24
            radius: Theme.radiusXl
            color: Theme.surfaceHigh
            border.color: Theme.border
            ColumnLayout {
                id: srColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Theme.space6
                spacing: Theme.space5
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space6
                    FieldText {
                        Layout.fillWidth: true; label: "Subrace name"; text: srRow.modelData.name
                        onEdited: v => { const l = (page.currentField("subraces") || []).slice(); l[srRow.index] = Object.assign({}, l[srRow.index], { name: v }); page.setField("subraces", l) }
                    }
                    PushButton {
                        Layout.alignment: Qt.AlignBottom; text: "Remove"; implicitHeight: 28
                        onClicked: { const l = (page.currentField("subraces") || []).slice(); l.splice(srRow.index, 1); page.setField("subraces", l) }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space4
                    Repeater {
                        model: page.abilities
                        delegate: FieldText {
                            required property string modelData
                            Layout.fillWidth: true
                            label: modelData
                            text: srRow.modelData.abiBonuses ? (srRow.modelData.abiBonuses[modelData] || "") : ""
                            onEdited: v => {
                                const l = (page.currentField("subraces") || []).slice()
                                const b = Object.assign({}, l[srRow.index].abiBonuses)
                                b[modelData] = v
                                l[srRow.index] = Object.assign({}, l[srRow.index], { abiBonuses: b })
                                page.setField("subraces", l)
                            }
                        }
                    }
                }
                LevelFeatures {
                    maxLevel: page.maxLevel
                    objectName: "subraceTraits_" + srRow.index
                    Layout.fillWidth: true
                    withLevel: false
                    features: srRow.modelData.traits || []
                    blankTrait: (name) => { return homebrew.blankTrait(name) }
                    searchSpells: page.spellSearch   // as the species' own traits: a spell-granting trait names its spells (found 2026-11-19)
                    onEdited: next => { const l = (page.currentField("subraces") || []).slice(); l[srRow.index] = Object.assign({}, l[srRow.index], { traits: next }); page.setField("subraces", l) }
                }
            }
        }
    }
    PushButton {
        text: "Add a subrace"
        onClicked: {
            const l = (page.currentField("subraces") || []).slice()
            l.push({ localId: "sr_" + Date.now().toString(36) + l.length, name: "New subrace",
                     abiBonuses: { str: "", dex: "", con: "", int: "", wis: "", cha: "" }, traits: [] })
            page.setField("subraces", l)
        }
    }
    }

    ColumnLayout {
        visible: page.currentStepItem === raceChoices
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: raceChoices; text: "Choices the player makes"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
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
