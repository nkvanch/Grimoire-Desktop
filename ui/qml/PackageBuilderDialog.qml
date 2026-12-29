import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import QtQuick.Dialogs
import Grimoire

// Selective homebrew package export (G20) -- core/homebrew/PackageImport.h's planExport. Pick which of your own
// records to bundle (everything starts selected, matching "export everything" unless you exclude something); a
// dependency something you picked needs is pulled in automatically and shown separately, never silently dropped;
// anything referenced but not found locally is either externalized (official content every install already has) or
// a warning (the export may be incomplete). Nothing is written until Export is pressed in the review step.
WorkPopup {
    id: builderDialog
    typed: JSON.stringify([name, author, description, selectedKeys])
    property var homebrew
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 520
    height: Math.min(560, (C.Overlay.overlay ? C.Overlay.overlay.height : 560) - 40)
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside

    property bool reviewing: false
    property var selectedKeys: ({})   // "type:id" -> true
    property string name: ""
    property string author: ""
    property string description: ""
    readonly property var selectedRefs: {
        const refs = []
        for (const key in selectedKeys) {
            if (!selectedKeys[key]) continue
            const i = key.indexOf(":")
            refs.push({ type: key.slice(0, i), id: key.slice(i + 1) })
        }
        return refs
    }
    readonly property var plan: builderDialog.homebrew && reviewing ? builderDialog.homebrew.packagePlan(builderDialog.selectedRefs) : ({})

    function keyOf(row) { return row.type + ":" + row.id }
    function openDialog() {
        reviewing = false
        name = ""; author = ""; description = ""
        homebrew.filter = ""
        const seeded = {}
        for (const row of homebrew.records) seeded[row.type + ":" + row.id] = true   // everything starts selected
        selectedKeys = seeded
        workStarts()
        open()
    }
    function toggle(row) {
        const next = Object.assign({}, selectedKeys)
        const key = keyOf(row)
        next[key] = !next[key]
        selectedKeys = next
    }
    function doExport(file) {
        const result = homebrew.exportSelectedPackage(file, builderDialog.selectedRefs, builderDialog.name, builderDialog.author, builderDialog.description)
        if (result.ok) builderDialog.closeSaved()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    FileDialog {
        id: saveDialog
        title: "Save your homebrew as a pack for the phone app"
        fileMode: FileDialog.SaveFile
        nameFilters: ["Grimoire pack (*.grimoire-pack)"]
        defaultSuffix: "grimoire-pack"
        onAccepted: builderDialog.doExport(selectedFile)
    }

    contentItem: ColumnLayout {
        spacing: Theme.space5

        // ── step 1: select ──
        ColumnLayout {
            visible: !builderDialog.reviewing
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.space4
            Text { textFormat: Text.PlainText; text: "Choose what to export"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold }
            Label { text: builderDialog.selectedRefs.length + " selected"; color: Theme.dim; font.pixelSize: Theme.fontBody }
            LongList { id: records; all: builderDialog.homebrew ? builderDialog.homebrew.records : []; words: row => row.name + " " + row.typeLabel }
            LongListSearch { list: records; what: "records"; Layout.fillWidth: true }
            C.ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                ColumnLayout {
                    width: parent.width
                    spacing: Theme.space1
                    Repeater {
                        model: records.rows
                        delegate: Toggle {
                            id: recordRow
                            required property var modelData
                            Layout.fillWidth: true
                            text: recordRow.modelData.typeLabel + " — " + recordRow.modelData.name
                            checked: !!builderDialog.selectedKeys[builderDialog.keyOf(recordRow.modelData)]
                            onToggled: builderDialog.toggle(recordRow.modelData)
                        }
                    }
                    LongListMore { list: records }
                    Label { visible: records.all.length === 0; text: "No homebrew yet."; color: Theme.dim; font.pixelSize: Theme.fontBody }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                PushButton { text: "Cancel"; onClicked: builderDialog.close() }
                Item { Layout.fillWidth: true }
                PushButton { text: "Continue…"; primary: true; enabled: builderDialog.selectedRefs.length > 0; onClicked: builderDialog.reviewing = true }
            }
        }

        // ── step 2: review ──
        C.ScrollView {
            visible: builderDialog.reviewing
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            ColumnLayout {
                width: builderDialog.availableWidth
                spacing: Theme.space5
                Text { textFormat: Text.PlainText; text: "Review"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold }
                FieldText { label: "Name"; text: builderDialog.name; placeholder: "e.g. My homebrew"; onEdited: v => builderDialog.name = v }
                FieldText { label: "Author"; text: builderDialog.author; onEdited: v => builderDialog.author = v }
                FieldText { label: "Description"; text: builderDialog.description; multiline: true; onEdited: v => builderDialog.description = v }

                Label {
                    text: (builderDialog.plan.selected ? builderDialog.plan.selected.length : 0) + " selected, "
                          + (builderDialog.plan.dependencies ? builderDialog.plan.dependencies.length : 0) + " included automatically"
                    color: Theme.muted; font.pixelSize: Theme.fontBody
                }
                LongList { id: dependencies; all: builderDialog.plan.dependencies || [] }
                Repeater {
                    model: dependencies.rows
                    delegate: Label {
                        required property var modelData
                        text: "🔗 " + modelData.name + " (included automatically)"
                        color: Theme.dim; font.pixelSize: Theme.fontBody
                    }
                }
                Label {
                    visible: (builderDialog.plan.externalized || []).length > 0
                    text: "Not bundled — official content every install already has: "
                          + (builderDialog.plan.externalized || []).map(r => r.id).join(", ")
                    color: Theme.dim; font.pixelSize: Theme.fontLabel; wrapMode: Text.Wrap; Layout.fillWidth: true
                }
                LongListMore { list: dependencies }
                LongList { id: warnings; all: builderDialog.plan.warnings || [] }
                Repeater {
                    model: warnings.rows
                    delegate: Label {
                        required property var modelData
                        text: modelData
                        color: Theme.red; font.pixelSize: Theme.fontLabel; wrapMode: Text.Wrap; Layout.fillWidth: true
                    }
                }
                LongListMore { list: warnings }

                RowLayout {
                    Layout.fillWidth: true
                    PushButton { text: "Back"; onClicked: builderDialog.reviewing = false }
                    Item { Layout.fillWidth: true }
                    PushButton { text: "Export…"; primary: true; onClicked: saveDialog.open() }
                }
            }
        }
    }
}
