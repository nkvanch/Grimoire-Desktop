import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder's background step: the list, its search and filters.
ColumnLayout {
    id: backgroundStep
    // what it uses from the page it sits in
    property var detailDialog
    property var builder
    visible: builder.stepId === "background"
    spacing: Theme.space8
    ListBar { builder: backgroundStep.builder; what: "backgrounds"; sorts: [{ id: "name", label: "A–Z" }, { id: "source", label: "Source" }] }
    FilterPanel {
        builder: backgroundStep.builder
        FilterRow {
            title: "Skill proficiency"
            Chips {
                Layout.fillWidth: true; pills: true; multi: true
                options: builder.allSkills
                value: builder.skillFilter
                onPicked: (id) => { builder.skillFilter = builder.toggled(builder.skillFilter, id) }
            }
        }
        FilterRow {
            title: "Source"
            Chips {
                Layout.fillWidth: true; pills: true
                options: ["SRD", "Non-SRD", "Homebrew"]
                value: builder.sourceFilter
                onPicked: (id) => { builder.sourceFilter = builder.sourceFilter === id ? "" : id }
            }
        }
    }
    ActiveFilters { builder: backgroundStep.builder }
    Flow {
        id: backgroundFlow
        objectName: "backgroundCards"
        Layout.fillWidth: true
        spacing: Theme.space6
        readonly property int columns: Math.max(1, Math.floor((width + spacing) / (260 + spacing)))
        readonly property real cardWidth: (width - (columns - 1) * spacing) / columns
        Repeater {
            model: builder.view(builder.options.backgrounds)
            delegate: ChoiceCard {
                required property var modelData
                width: backgroundFlow.cardWidth
                iconUri: modelData.imageUri || ""
                title: modelData.name
                detail: modelData.summary || ""
                source: modelData.source || ""
                tint: Theme.typeColor("background")
                on: builder.backgroundId === modelData.id
                hasDetails: true
                onPicked: builder.backgroundId = modelData.id
                onDetailsRequested: detailDialog.openFor("background", modelData.id, Theme.typeColor("background"), builder.backgroundId === modelData.id)
            }
        }
    }
    PushButton {
        text: "+ Create a new homebrew background"
        onClicked: builder.requestHomebrewCreate("background", { rulesetId: builder.rulesetId })
    }
}
