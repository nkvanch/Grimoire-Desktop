import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// The Exploration view (D2, the phone's TabExploration): what a player reaches for out of combat, in the sheet's middle column. Speeds and senses
// set by hand, languages and tools, features starred for exploration, and notes and clues. It shows and forwards; the view model does the rest.
ColumnLayout {
    id: root
    property var character
    readonly property var view: character ? character.exploration : ({})
    spacing: Theme.space7

    function label(id) { return id ? id.charAt(0).toUpperCase() + id.slice(1).replace(/_/g, " ") : "" }

    component SectionCard: Card {
        id: sectionCard
        default property alias content: body.data
        property string title: ""
        property string actionText: ""
        property string actionName: ""
        signal actionClicked()
        Layout.fillWidth: true
        Layout.preferredHeight: body.implicitHeight + 32
        ColumnLayout {
            id: body
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Theme.space8
            spacing: Theme.space4
            RowLayout {
                Layout.fillWidth: true
                Label { text: title; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.fillWidth: true }
                PushButton { visible: actionText.length > 0; objectName: actionName; text: actionText; implicitHeight: 26; onClicked: sectionCard.actionClicked() }
            }
        }
    }

    component Field: FieldInput {
        implicitHeight: 32
        leftPadding: Theme.space5
        color: Theme.text
        placeholderTextColor: Theme.dim
        font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontUi
        background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: parent.activeFocus ? Theme.gold : Theme.border }
    }

    // ── travel ──────────────────────────────────────────────────────────────────────────────────────────────────────────────
    SectionCard {
        id: travel
        objectName: "explorationSpeeds"
        readonly property string summary: (root.view.speeds || []).map(s => s.type + " " + s.range).join(", ")
        property bool editing: false
        property var draft: []
        title: "TRAVEL"
        actionText: editing ? "" : "Edit"
        actionName: "editMovement"
        onActionClicked: { draft = (root.view.manualMovement || []).map(m => ({ type: m.type, range: m.range })); editing = true }
        Flow {
            Layout.fillWidth: true
            spacing: Theme.space4
            Repeater {
                model: root.view.speeds || []
                delegate: Rectangle {
                    required property var modelData
                    width: speedText.implicitWidth + 18; height: 28; radius: Theme.radiusFull
                    color: Theme.surface; border.color: Theme.border
                    Text { id: speedText; objectName: "speedPill"; anchors.centerIn: parent; textFormat: Text.PlainText; text: root.label(parent.modelData.type) + " " + parent.modelData.range + " ft"; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
                }
            }
        }
        Repeater {
            model: travel.editing ? travel.draft : []
            delegate: ColumnLayout {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: Theme.space3
                Chips {
                    Layout.fillWidth: true
                    options: ["fly", "swim", "climb", "burrow"].map(t => ({ id: t, label: root.label(t) }))
                    value: modelData.type
                    onPicked: id => { const d = travel.draft.slice(); d[index] = { type: id, range: d[index].range }; travel.draft = d }
                }
                RowLayout {
                Layout.fillWidth: true
                Field {
                    objectName: "moveRange"
                    Layout.preferredWidth: 70
                    text: modelData.range > 0 ? String(modelData.range) : ""
                    placeholderText: "ft"
                    onTextEdited: travel.draft[index].range = parseInt(text) || 0   // in place: replacing the list would rebuild this field mid-typing
                }
                Item { Layout.fillWidth: true }
                PushButton { text: "Remove"; implicitHeight: 28; onClicked: { const d = travel.draft.slice(); d.splice(index, 1); travel.draft = d } }
                }
            }
        }
        RowLayout {
            visible: travel.editing
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { objectName: "addMove"; text: "Add a speed"; implicitHeight: 28; onClicked: travel.draft = travel.draft.concat([{ type: "fly", range: 0 }]) }
            Item { Layout.fillWidth: true }
            PushButton { text: "Cancel"; implicitHeight: 28; onClicked: travel.editing = false }
            PushButton { objectName: "movementSave"; text: "Save"; primary: true; implicitHeight: 28; onClicked: { root.character.setManualMovement(travel.draft); travel.editing = false } }
        }
    }

    // ── vision and senses ───────────────────────────────────────────────────────────────────────────────────────────────────
    SectionCard {
        id: sensesCard
        property bool editing: false
        property var draft: []
        title: "VISION & SENSES"
        actionText: editing ? "" : "Edit"
        actionName: "editSenses"
        onActionClicked: { draft = (root.view.manualSenses || []).map(s => ({ type: s.type, range: s.range, note: s.note })); editing = true }
        Label { visible: (root.view.senses || []).length === 0 && !sensesCard.editing; text: "No special senses."; color: Theme.muted; font.pixelSize: Theme.fontBodyLarge }
        Repeater {
            model: sensesCard.editing ? [] : (root.view.senses || [])
            delegate: Text {
                required property var modelData
                Layout.fillWidth: true
                text: root.label(modelData.type) + " " + modelData.range + " ft" + (modelData.note ? " (" + modelData.note + ")" : "")
                textFormat: Text.PlainText
                color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap
            }
        }
        Repeater {
            model: sensesCard.editing ? sensesCard.draft : []
            delegate: ColumnLayout {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: Theme.space3
                function put(key, value) { const d = sensesCard.draft.slice(); const row = Object.assign({}, d[index]); row[key] = value; d[index] = row; sensesCard.draft = d }
                Chips {
                    Layout.fillWidth: true
                    options: ["darkvision", "blindsight", "tremorsense", "truesight"].map(t => ({ id: t, label: root.label(t) }))
                    value: modelData.type
                    onPicked: id => put("type", id)
                }
                RowLayout {
                Layout.fillWidth: true
                Field { objectName: "senseRange"; Layout.preferredWidth: 70; text: modelData.range > 0 ? String(modelData.range) : ""; placeholderText: "ft"; onTextEdited: sensesCard.draft[index].range = parseInt(text) || 0 }   // in place, as above
                Field { Layout.fillWidth: true; text: modelData.note; placeholderText: "Note"; onTextEdited: sensesCard.draft[index].note = text }
                PushButton { text: "Remove"; implicitHeight: 28; onClicked: { const d = sensesCard.draft.slice(); d.splice(index, 1); sensesCard.draft = d } }
                }
            }
        }
        RowLayout {
            visible: sensesCard.editing
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { objectName: "addSense"; text: "Add a sense"; implicitHeight: 28; onClicked: sensesCard.draft = sensesCard.draft.concat([{ type: "darkvision", range: 0, note: "" }]) }
            Item { Layout.fillWidth: true }
            PushButton { text: "Cancel"; implicitHeight: 28; onClicked: sensesCard.editing = false }
            PushButton { objectName: "sensesSave"; text: "Save"; primary: true; implicitHeight: 28; onClicked: { root.character.setManualSenses(sensesCard.draft); sensesCard.editing = false } }
        }
    }

    // ── languages and tools ─────────────────────────────────────────────────────────────────────────────────────────────────
    SectionCard {
        title: "LANGUAGES"
        Text { Layout.fillWidth: true; text: (root.view.languages || []).length > 0 ? root.view.languages.join(", ") : "None"; textFormat: Text.PlainText; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap }
    }
    SectionCard {
        title: "TOOLS"
        Text { Layout.fillWidth: true; text: (root.view.tools || []).length > 0 ? root.view.tools.join(", ") : "None"; textFormat: Text.PlainText; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap }
    }

    // ── features, starred first ─────────────────────────────────────────────────────────────────────────────────────────────
    SectionCard {
        id: featuresCard
        readonly property var starred: (root.view.features || []).filter(f => f.starred)
        title: "FEATURES & ABILITIES"
        Label { text: "★ STARRED (" + featuresCard.starred.length + ")"; color: Theme.gold; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
        Label { visible: featuresCard.starred.length === 0; text: "No starred features yet: star one below to keep it here."; color: Theme.muted; font.pixelSize: Theme.fontBody }
        Repeater { model: featuresCard.starred; delegate: featureRow }
        Label { text: "ALL FEATURES (" + (root.view.features || []).length + ")"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.topMargin: Theme.space3 }
        Repeater { model: root.view.features || []; delegate: featureRow }
    }
    Component {
        id: featureRow
        RowLayout {
            id: frow
            required property var modelData
            Layout.fillWidth: true
            spacing: Theme.space4
            Text {
                textFormat: Text.PlainText
                objectName: "explorationStar"
                property bool starred: frow.modelData.starred
                text: starred ? "★" : "☆"
                color: starred ? Theme.gold : Theme.dim
                font.pixelSize: Theme.fontTitle
                Layout.alignment: Qt.AlignTop
                Tappable { anchors.fill: parent; anchors.margins: -Theme.space3; name: "Star " + frow.modelData.name; checkable: true; checked: frow.modelData.starred; onClicked: root.character.toggleExplorationStar(frow.modelData.id) }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.space1
                Text { Layout.fillWidth: true; text: frow.modelData.name; textFormat: Text.PlainText; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; elide: Text.ElideRight }
                Text {
                    visible: text.length > 0
                    Layout.fillWidth: true
                    text: frow.modelData.description
                    textFormat: Text.PlainText
                    color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; maximumLineCount: 3; elide: Text.ElideRight
                }
            }
        }
    }

    // ── notes and clues ─────────────────────────────────────────────────────────────────────────────────────────────────────
    SectionCard {
        id: notesCard
        title: "NOTES & CLUES"
        readonly property var notes: root.view.notes || ({ scratch: "", objectives: [], npcs: [], clues: [], locations: [] })
        function save(key, list) {
            const n = { scratch: notes.scratch, objectives: notes.objectives, npcs: notes.npcs, clues: notes.clues, locations: notes.locations }
            n[key] = list
            root.character.setExplorationNotes(n)
        }
        Repeater {
            model: [{ key: "objectives", label: "Objectives", name: "objective" }, { key: "npcs", label: "NPCs", name: "npc" },
                    { key: "clues", label: "Clues", name: "clue" }, { key: "locations", label: "Locations", name: "location" }]
            delegate: ColumnLayout {
                id: cat
                required property var modelData
                readonly property var items: notesCard.notes[modelData.key] || []
                Layout.fillWidth: true
                spacing: Theme.space2
                Label { text: cat.modelData.label; color: Theme.muted; font.pixelSize: Theme.fontBody }
                Repeater {
                    model: cat.items
                    delegate: RowLayout {
                        required property string modelData
                        required property int index
                        Layout.fillWidth: true
                        Text { Layout.fillWidth: true; text: "• " + modelData; textFormat: Text.PlainText; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap }
                        Text {
                            textFormat: Text.PlainText
                            text: "✕"; color: Theme.dim; font.pixelSize: Theme.fontBody
                            Tappable { anchors.fill: parent; anchors.margins: -Theme.space3; name: "Remove " + modelData; onClicked: { const l = cat.items.slice(); l.splice(index, 1); notesCard.save(cat.modelData.key, l) } }
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Field { id: input; objectName: cat.modelData.name + "Input"; Layout.fillWidth: true; placeholderText: "Add to " + cat.modelData.label.toLowerCase(); onAccepted: add.clicked() }
                    PushButton {
                        id: add
                        objectName: cat.modelData.name + "Add"
                        text: "Add"; implicitHeight: 30
                        onClicked: { const v = input.text.trim(); if (v.length === 0) return; notesCard.save(cat.modelData.key, cat.items.concat([v])); input.text = "" }
                    }
                }
            }
        }
        Label { text: "Scratch"; color: Theme.muted; font.pixelSize: Theme.fontBody }
        FieldArea {
            Layout.fillWidth: true
            Layout.preferredHeight: 80
            text: notesCard.notes.scratch
            wrapMode: TextEdit.Wrap
            color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontUi
            background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: parent.activeFocus ? Theme.gold : Theme.border }
            onActiveFocusChanged: if (!activeFocus && text !== notesCard.notes.scratch) {
                const n = { scratch: text, objectives: notesCard.notes.objectives, npcs: notesCard.notes.npcs, clues: notesCard.notes.clues, locations: notesCard.notes.locations }
                root.character.setExplorationNotes(n)
            }
        }
    }
}
