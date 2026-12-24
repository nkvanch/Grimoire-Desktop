import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder's class step: each card carries its hit die in a colour that says how tough it is; more classes and their levels.
ColumnLayout {
    id: classStep
    // what it uses from the page it sits in
    property var detailDialog
    property var builder
    visible: builder.stepId === "class"
    spacing: Theme.space8
    RowLayout {
        spacing: Theme.space7
        Label { text: "Hit die"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Repeater {
            model: [6, 8, 10, 12]
            delegate: RowLayout {
                required property int modelData
                spacing: Theme.space2
                Rectangle { Layout.preferredWidth: 10; Layout.preferredHeight: 10; radius: Theme.radiusFull; color: Theme.hitDieColor(modelData) }
                Text { textFormat: Text.PlainText; text: "d" + modelData; color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
            }
        }
        Label { text: "the bigger the die, the more hit points"; color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
    }
    ListBar { builder: classStep.builder; what: "classes"; sorts: [{ id: "name", label: "A\u2013Z" }, { id: "die", label: "Hit die" }, { id: "caster", label: "Caster type" }, { id: "source", label: "Source" }] }
    FilterPanel {
        builder: classStep.builder
        FilterRow {
            title: "Caster type"
            Chips {
                Layout.fillWidth: true; pills: true
                options: ["Full Caster", "Half Caster", "Martial"]
                value: builder.casterFilter
                onPicked: (id) => { builder.casterFilter = builder.casterFilter === id ? "" : id }
            }
        }
        FilterRow {
            title: "Hit die"
            Chips {
                Layout.fillWidth: true; pills: true
                options: builder.allDice.map(d => ({ id: String(d), label: "d" + d, color: Theme.hitDieColor(d) }))
                value: builder.dieFilter > 0 ? String(builder.dieFilter) : ""
                onPicked: (id) => { builder.dieFilter = builder.dieFilter === parseInt(id) ? 0 : parseInt(id) }
            }
        }
        FilterRow {
            title: "Saving throw"
            Chips {
                Layout.fillWidth: true; pills: true; multi: true
                options: builder.abilities.map(a => ({ id: a, label: a.toUpperCase(), color: Theme.abilityColor(a) }))
                value: builder.saveFilter
                onPicked: (id) => { builder.saveFilter = builder.toggled(builder.saveFilter, id) }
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
    ActiveFilters { builder: classStep.builder }
    Flow {
        id: classFlow
        Layout.fillWidth: true
        spacing: Theme.space6
        readonly property int columns: Math.max(1, Math.floor((width + spacing) / (220 + spacing)))
        readonly property real cardWidth: (width - (columns - 1) * spacing) / columns
        Repeater {
            model: builder.view(builder.options.classes)
            delegate: ChoiceCard {
                required property var modelData
                width: classFlow.cardWidth
                iconUri: modelData.imageUri || ""
                title: modelData.name
                detail: modelData.summary || ""
                badge: modelData.hitDie > 0 ? "d" + modelData.hitDie : ""
                badgeTint: Theme.hitDieColor(modelData.hitDie)
                source: modelData.source || ""
                tint: Theme.classColor(modelData.id)
                on: builder.classId === modelData.id
                hasDetails: true
                onPicked: builder.pickClass(modelData.id)
                onDetailsRequested: detailDialog.openFor("class", modelData.id, Theme.classColor(modelData.id), builder.classId === modelData.id)
            }
        }
    }
    PushButton {
        text: "+ Create a new homebrew class"
        onClicked: builder.requestHomebrewCreate("class", { rulesetId: builder.rulesetId })
    }
    RowLayout {
        spacing: Theme.space5
        Label { text: "Starting level"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        PushButton { objectName: "classLevelMinus"; text: "−"; implicitWidth: 32; implicitHeight: 28; onClicked: builder.level = Math.max(1, builder.level - 1) }
        Text { textFormat: Text.PlainText; objectName: "classLevel"; text: builder.level; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleSmall; Layout.preferredWidth: 26; horizontalAlignment: Text.AlignHCenter }
        PushButton { objectName: "classLevelPlus"; text: "+"; implicitWidth: 32; implicitHeight: 28; onClicked: builder.level = Math.min(20 - builder.extraLevels, builder.level + 1) }
        Label { text: builder.level > 1 ? (builder.rollsHitPoints ? "Hit points are rolled: roll them in the Levels step." : "Hit points use the average of the die.") : "Level 1: the whole hit die."; color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
    }
    // a second class, taken now with its levels (CRE-01): the character's levels are the first class's and these, twenty at most
    ColumnLayout {
        visible: builder.classId.length > 0 && builder.tableRules.allowMulticlass !== false
        Layout.fillWidth: true
        spacing: Theme.space4
        Label { text: "Additional classes"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Repeater {
            model: builder.extraClasses
            delegate: Rectangle {
                id: extraRow
                required property var modelData
                // the subclasses this class offers, and whether the levels taken reach the one that unlocks them
                readonly property var schools: builder.character.creation.subclassesFor(modelData.classId)
                readonly property bool offersSchool: schools.length > 0 && builder.classUnlockLevel(modelData.classId) > 0 && modelData.level >= builder.classUnlockLevel(modelData.classId)
                objectName: "extraClass_" + modelData.classId
                Layout.fillWidth: true
                implicitHeight: extraBody.implicitHeight + 12
                radius: Theme.radiusLg
                color: Theme.surface
                border.color: Theme.surface
                ColumnLayout {
                    id: extraBody
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.leftMargin: Theme.space6
                    anchors.rightMargin: Theme.space4
                    anchors.topMargin: Theme.space3
                    spacing: Theme.space3
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space4
                    Label { Layout.fillWidth: true; text: builder.nameIn(builder.options.classes, extraRow.modelData.classId); font.weight: Font.Medium; elide: Text.ElideRight }
                    PushButton { objectName: "extraClassMinus_" + extraRow.modelData.classId; text: "−"; implicitWidth: 32; implicitHeight: 28; onClicked: builder.setExtraLevel(extraRow.modelData.classId, extraRow.modelData.level - 1) }
                    Text { textFormat: Text.PlainText; text: extraRow.modelData.level; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleSmall; Layout.preferredWidth: 26; horizontalAlignment: Text.AlignHCenter }
                    PushButton { objectName: "extraClassPlus_" + extraRow.modelData.classId; text: "+"; implicitWidth: 32; implicitHeight: 28; onClicked: builder.setExtraLevel(extraRow.modelData.classId, extraRow.modelData.level + 1) }
                    PushButton { objectName: "extraClassRemove_" + extraRow.modelData.classId; text: "Remove"; implicitHeight: 28; onClicked: builder.removeExtraClass(extraRow.modelData.classId) }
                }
                // its subclass, taken now or left among the class features to choose later
                Chips {
                    objectName: "extraSubclass_" + extraRow.modelData.classId
                    visible: extraRow.offersSchool
                    Layout.fillWidth: true
                    pills: true
                    options: extraRow.schools.map(c => ({ id: c.id, label: c.name }))
                    value: extraRow.modelData.subclassId || ""
                    onPicked: (id) => { builder.setExtraSubclass(extraRow.modelData.classId, id) }
                }
                }
            }
        }
        Chips {
            objectName: "addClassChips"
            visible: builder.totalLevels < builder.maxLevel && builder.addableClasses.length > 0
            Layout.fillWidth: true
            pills: true
            options: builder.addableClasses
            value: ""
            onPicked: (id) => { builder.addExtraClass(id) }
        }
        Label {
            objectName: "multiclassNeeds"
            visible: builder.multiclassNeeds.length > 0
            Layout.fillWidth: true
            text: "Short on abilities: " + builder.multiclassNeeds.map(n => n.text).join("; ") + ". The character is made as asked; a table that holds to this asks for it when a level is taken in a new class."
            color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        Label {
            Layout.fillWidth: true
            text: builder.extraClasses.length > 0 ? "A class taken after the first brings no starting proficiencies of its own beyond those a multiclass character gets. " + builder.totalLevels + " levels in all."
                                               : "Pick a class above to take it as well: a character who starts with more than one class."
            color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
    }
}
