import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder's species step: the list, its search and filters, and the subraces.
ColumnLayout {
    id: speciesStep
    // what it uses from the page it sits in
    property var detailDialog
    property var builder
    visible: builder.stepId === "species"
    spacing: Theme.space8
    ListBar { builder: speciesStep.builder; what: builder.speciesWords; sorts: [{ id: "name", label: "A\u2013Z" }, { id: "source", label: "Source" }] }
    FilterPanel {
        builder: speciesStep.builder
        FilterRow {
            title: "Source"
            Chips {
                Layout.fillWidth: true; pills: true
                options: ["SRD", "Non-SRD", "Homebrew"]
                value: builder.sourceFilter
                onPicked: (id) => { builder.sourceFilter = builder.sourceFilter === id ? "" : id }
            }
        }
        FilterRow {
            title: "Raises"
            Chips {
                Layout.fillWidth: true; pills: true; multi: true
                options: builder.abilities.map(a => ({ id: a, label: a.toUpperCase(), color: Theme.abilityColor(a) }))
                value: builder.abilityFilter
                onPicked: (id) => { builder.abilityFilter = builder.toggled(builder.abilityFilter, id) }
            }
        }
        FilterRow {
            title: "Size"
            Chips {
                Layout.fillWidth: true; pills: true
                options: builder.valuesOf(builder.options.species, "size")
                value: builder.sizeFilter
                onPicked: (id) => { builder.sizeFilter = builder.sizeFilter === id ? "" : id }
            }
        }
        FilterRow {
            title: "Movement"
            Chips {
                Layout.fillWidth: true; pills: true; multi: true
                options: builder.valuesOf(builder.options.species, "movement").map(m => ({ id: m, label: builder.capitalized(m) }))
                value: builder.movementFilter
                onPicked: (id) => { builder.movementFilter = builder.toggled(builder.movementFilter, id) }
            }
        }
        FilterRow {
            title: "Gives"
            Chips {
                Layout.fillWidth: true; pills: true; multi: true
                options: ["resistances", "proficiencies", "spells"].map(g => ({ id: g, label: builder.capitalized(g) }))
                value: builder.givesFilter
                onPicked: (id) => { builder.givesFilter = builder.toggled(builder.givesFilter, id) }
            }
        }
        RowLayout {
            spacing: Theme.space4
            Chips {
                pills: true; multi: true
                options: [{ id: "subraces", label: "Has subraces" }, { id: "darkvision", label: "Darkvision" }]
                value: (builder.subracesOnly ? ["subraces"] : []).concat(builder.darkvisionOnly ? ["darkvision"] : [])
                onPicked: (id) => { if (id === "subraces") builder.subracesOnly = !builder.subracesOnly; else builder.darkvisionOnly = !builder.darkvisionOnly }
            }
        }
    }
    ActiveFilters { builder: speciesStep.builder }
    ChoiceCards {
        Layout.fillWidth: true
        builder: speciesStep.builder
        detailDialog: speciesStep.detailDialog
        step: "species"
        options: builder.options.species
        pickedId: builder.raceId
        tintOf: Theme.speciesColor
        onPicked: id => builder.pickRace(id)
    }
    NewHomebrewButtons { builder: speciesStep.builder; type: "race"; noun: builder.speciesWord.toLowerCase() }
    ColumnLayout {
        visible: builder.subraces.length > 0
        Layout.fillWidth: true
        spacing: Theme.space3
        Label { text: "Subrace"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        // the filters of the subraces, where there is more than one source or gift to tell them apart by
        Chips {
            objectName: "subraceSources"
            readonly property var sources: builder.valuesOf(builder.subraces, "source").map(s => s.indexOf("SRD ") === 0 ? "SRD" : s)
            visible: sources.length > 1
            Layout.fillWidth: true; pills: true
            label: "Subraces from"
            options: sources
            value: builder.subraceSource
            onPicked: (id) => { builder.subraceSource = builder.subraceSource === id ? "" : id }
        }
        Chips {
            objectName: "subraceTraits"
            visible: builder.subraces.length > 1 && options.length > 1
            Layout.fillWidth: true; pills: true; multi: true
            label: "Subraces that change"
            options: builder.valuesOf(builder.subraces, "gives").map(t => ({ id: t, label: builder.traitWords[t] }))
            value: builder.subraceTraits
            onPicked: (id) => { builder.subraceTraits = builder.toggled(builder.subraceTraits, id) }
        }
        Chips {
            Layout.fillWidth: true
            pills: true
            options: [{ id: "", label: "None" }].concat(builder.shownSubraces.map(s => ({ id: s.id, label: s.name, color: Theme.typeColor("subrace") })))
            value: builder.subraceId
            onPicked: (id) => { builder.subraceId = id }
        }
        // what the picked subrace gives, so it can be judged without opening the species details
        ColumnLayout {
            id: subraceDetail
            objectName: "subraceDetail"
            readonly property var picked: builder.subraces.find(s => s.id === builder.subraceId)
            visible: !!picked
            Layout.fillWidth: true
            Layout.topMargin: Theme.space2
            spacing: Theme.space4
            Label {
                visible: text.length > 0
                text: subraceDetail.picked ? (subraceDetail.picked.bonus || "") : ""
                color: Theme.gold
                font.family: Theme.fontUi
            }
            Repeater {
                model: subraceDetail.picked ? subraceDetail.picked.traits : []
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: Theme.space1
                    Label { text: modelData.name; color: Theme.text; font.weight: Font.DemiBold }
                    Label { visible: text.length > 0; Layout.fillWidth: true; text: modelData.text; color: Theme.muted; wrapMode: Text.Wrap; elide: Text.ElideNone }
                }
            }
        }
    }
    // what the species, or the subrace in its place, asks: an ancestry (a dragonborn's dragon, an elf's lineage) and the abilities raised
    ColumnLayout {
        id: ancestryPicks
        readonly property var asked: builder.speciesAsks.ancestry || null
        readonly property var picked: asked ? asked.options.find(o => o.id === builder.ancestryId) : undefined
        visible: !!asked
        Layout.fillWidth: true
        spacing: Theme.space3
        Label {
            Layout.fillWidth: true
            text: ancestryPicks.asked ? ancestryPicks.asked.prompt : ""
            color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        Chips {
            objectName: "ancestryChips"
            Layout.fillWidth: true; pills: true
            label: "Ancestry"
            options: ancestryPicks.asked ? ancestryPicks.asked.options.map(o => ({ id: o.id, label: o.name })) : []
            value: builder.ancestryId
            onPicked: id => { builder.ancestryId = id }
        }
        Label {
            visible: text.length > 0
            Layout.fillWidth: true
            text: ancestryPicks.picked ? ancestryPicks.picked.text : ""
            color: Theme.muted; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
    }
    AbilityPicks {
        objectName: "speciesRaise"
        asked: builder.speciesAsks.raises || null
        answer: builder.speciesRaise
        onAnswered: answer => { builder.speciesRaise = answer }
    }
    NewHomebrewButtons {
        visible: builder.raceId.length > 0
        builder: speciesStep.builder; type: "subrace"; noun: "subrace"; prefill: ({ parentId: builder.raceId }); offersImport: false
    }
}
