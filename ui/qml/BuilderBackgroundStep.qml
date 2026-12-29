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
            title: "Tools"
            Chips {
                Layout.fillWidth: true; pills: true; multi: true
                options: builder.valuesOf(builder.options.backgrounds, "tools")
                value: builder.toolFilter
                onPicked: (id) => { builder.toolFilter = builder.toggled(builder.toolFilter, id) }
            }
        }
        FilterRow {
            title: "Raises"
            visible: builder.options.backgrounds.some(b => b.bonusAbilities.length > 0)
            Chips {
                Layout.fillWidth: true; pills: true; multi: true
                options: builder.valuesOf(builder.options.backgrounds, "bonusAbilities").map(a => ({ id: a, label: a.toUpperCase(), color: Theme.abilityColor(a) }))
                value: builder.raisesFilter
                onPicked: (id) => { builder.raisesFilter = builder.toggled(builder.raisesFilter, id) }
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
    ChoiceCards {
        Layout.fillWidth: true
        builder: backgroundStep.builder
        detailDialog: backgroundStep.detailDialog
        step: "background"
        options: builder.options.backgrounds
        pickedId: builder.backgroundId
        minimumWidth: 260
        tintOf: () => Theme.typeColor("background")
        onPicked: id => { builder.backgroundId = id }
    }
    AbilityPicks {
        objectName: "backgroundRaise"
        asked: builder.backgroundAsks.raises || null
        answer: builder.backgroundRaise
        onAnswered: answer => { builder.backgroundRaise = answer }
    }
    NewHomebrewButtons { builder: backgroundStep.builder; type: "background"; noun: "background" }
}
