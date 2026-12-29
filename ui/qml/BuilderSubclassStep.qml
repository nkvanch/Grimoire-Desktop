import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder's subclass step, once the starting level unlocks one (CRE-08): the class's subclasses as cards, and "choose later".
ColumnLayout {
    id: subclassStep
    // what it uses from the page it sits in
    property var builder
    visible: builder.stepId === "subclass"
    spacing: Theme.space8
    ListBar { builder: subclassStep.builder; what: "subclasses"; sorts: [{ id: "name", label: "A\u2013Z" }, { id: "source", label: "Source" }] }
    FilterPanel {
        builder: subclassStep.builder
        FilterRow {
            title: "Adds"
            Chips {
                Layout.fillWidth: true; pills: true; multi: true
                options: builder.valuesOf(builder.subclasses, "adds").map(a => ({ id: a, label: builder.addWords[a] }))
                value: builder.addsFilter
                onPicked: (id) => { builder.addsFilter = builder.toggled(builder.addsFilter, id) }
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
    ActiveFilters { builder: subclassStep.builder }
    Flow {
        id: subclassFlow
        objectName: "subclassCards"
        Layout.fillWidth: true
        spacing: Theme.space6
        readonly property int columns: Math.max(1, Math.floor((width + spacing) / (220 + spacing)))
        readonly property real cardWidth: (width - (columns - 1) * spacing) / columns
        Repeater {
            model: builder.view(builder.subclasses)
            delegate: ChoiceCard {
                required property var modelData
                objectName: "subclassCard_" + modelData.id
                width: subclassFlow.cardWidth
                title: modelData.name
                detail: modelData.summary || ""
                tint: Theme.typeColor("subclass")
                on: builder.subclassId === modelData.id
                onPicked: builder.subclassId = modelData.id
            }
        }
        ChoiceCard {
            objectName: "subclassCard_later"
            width: subclassFlow.cardWidth
            title: "Choose later"
            detail: "Start without one. The choice waits among the class features."
            tint: Theme.muted
            on: builder.subclassId === ""
            onPicked: builder.subclassId = ""
        }
    }
    NewHomebrewButtons { builder: subclassStep.builder; type: "subclass"; noun: "subclass"; prefill: ({ classId: builder.classId }) }
}
