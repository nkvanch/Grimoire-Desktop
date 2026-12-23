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
    Label { visible: speciesFlow.visible && builder.view(builder.options.species).length === 0; text: "Nothing matches."; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge }
    Flow {
        id: speciesFlow
        Layout.fillWidth: true
        spacing: Theme.space6
        readonly property int columns: Math.max(1, Math.floor((width + spacing) / (240 + spacing)))
        readonly property real cardWidth: (width - (columns - 1) * spacing) / columns
        Repeater {
            model: builder.view(builder.options.species)
            delegate: ChoiceCard {
                required property var modelData
                objectName: "speciesCard"
                width: speciesFlow.cardWidth
                iconUri: modelData.imageUri || ""
                title: modelData.name
                detail: modelData.summary || ""
                note: modelData.bonus || ""
                source: modelData.source || ""
                tint: Theme.speciesColor(modelData.id)
                on: builder.raceId === modelData.id
                hasDetails: true
                onPicked: builder.pickRace(modelData.id)
                onDetailsRequested: detailDialog.openFor("species", modelData.id, Theme.speciesColor(modelData.id), builder.raceId === modelData.id)
            }
        }
    }
    PushButton {
        text: "+ Create a new homebrew " + builder.speciesWord.toLowerCase()
        onClicked: builder.requestHomebrewCreate("race", { rulesetId: builder.rulesetId })
    }
    ColumnLayout {
        visible: builder.subraces.length > 0
        Layout.fillWidth: true
        spacing: Theme.space3
        Label { text: "Subrace"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            Layout.fillWidth: true
            pills: true
            options: [{ id: "", label: "None" }].concat(builder.subraces.map(s => ({ id: s.id, label: s.name, color: Theme.typeColor("subrace") })))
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
    PushButton {
        visible: builder.raceId.length > 0
        text: "+ Create a new homebrew subrace"
        onClicked: builder.requestHomebrewCreate("subrace", { parentId: builder.raceId, rulesetId: builder.rulesetId })
    }
}
