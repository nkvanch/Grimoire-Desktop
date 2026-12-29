import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import QtQuick.Dialogs
import Grimoire

// Monsters out of a pasted text or a file: a PDF, another tool's JSON, a Grimoire pack, Markdown or text. See what was found, leave out what is not wanted, add the rest.
Item {
    id: root
    signal done(var ids)
    property var leftOut: ({})   // id -> true
    readonly property int coming: monsters.found.filter(m => !root.leftOut[m.id]).length

    function openDialog() {
        pasted.text = ""
        read("")
        dialog.open()
        pasted.forceActiveFocus()
    }
    function read(text) { leftOut = {}; monsters.read(text) }
    function openFile(url) { leftOut = {}; monsters.openFile(url) }

    MonsterImport { id: monsters }
    Timer { id: typing; interval: 300; onTriggered: root.read(pasted.text) }
    FileDialog {
        id: picker
        title: "A file with monsters"
        nameFilters: ["Files with monsters (*.pdf *.json *.grimoire-pack *.md *.markdown *.txt)", "All files (*)"]
        onAccepted: root.openFile(selectedFile)
    }

    C.Popup {
        id: dialog
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: Math.min(720, (C.Overlay.overlay ? C.Overlay.overlay.width : 720) - 48)
        height: Math.min(720, (C.Overlay.overlay ? C.Overlay.overlay.height : 720) - 48)
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape
        onClosed: monsters.stop()
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            objectName: "importMonstersDialog"
            spacing: Theme.space6
            SectionTitle { text: "Import monsters"; font.pixelSize: Theme.fontHeadlineSmall }
            Label {
                Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                text: "Open a file, or copy a monster's whole stat block, from its name to its last action, and paste it here. Several at once are fine. A file can be a PDF, a text or Markdown file, a Grimoire pack (only its monsters are taken), or the JSON of Open5e, 5etools, Foundry or Improved Initiative. For a picture or a scanned page, use a tool that copies text from a picture first (on Windows, the Snipping Tool)."
                color: Theme.muted; font.pixelSize: Theme.fontBody
            }
            Rectangle {
                visible: monsters.source.length === 0
                Layout.fillWidth: true
                Layout.preferredHeight: 170
                radius: Theme.radiusLg
                color: Theme.surface
                border.color: pasted.activeFocus ? Theme.gold : Theme.border
                C.ScrollView {
                    anchors.fill: parent
                    anchors.margins: Theme.space3
                    FieldArea {
                        id: pasted
                        objectName: "monsterText"
                        placeholderText: "Mire Stalker\nLarge monstrosity, unaligned\nArmor Class 14 (natural armor)\n…"
                        Accessible.name: "Stat block text"
                        background: null
                        onTextChanged: typing.restart()
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space5
                Label { visible: monsters.source.length > 0; Layout.fillWidth: true; text: monsters.source; font.weight: Font.Medium }
                PushButton { visible: monsters.source.length > 0; text: "Paste instead"; onClicked: root.read(pasted.text) }
                PushButton { visible: monsters.reading.length === 0; objectName: "monstersOpen"; text: monsters.source.length > 0 ? "Open another file…" : "Open a file…"; onClicked: picker.open() }
                Label { visible: monsters.reading.length > 0; objectName: "monstersReading"; text: monsters.reading; color: Theme.muted }
                PushButton { visible: monsters.reading.length > 0; text: "Stop"; onClicked: monsters.stop() }
                Item { visible: monsters.source.length === 0; Layout.fillWidth: true }
            }
            Label { visible: monsters.problem.length > 0; objectName: "monsterProblem"; Layout.fillWidth: true; text: monsters.problem; color: Theme.red; wrapMode: Text.Wrap; elide: Text.ElideNone }
            Label {
                objectName: "monsterNone"
                visible: monsters.found.length === 0 && monsters.problem.length === 0 && monsters.reading.length === 0 && !typing.running && (monsters.source.length > 0 || pasted.text.trim().length > 0)
                Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                text: monsters.isData
                    ? "This file holds no monster that Grimoire can read. It knows its own packs and the files of Open5e, the 5e SRD API, 5etools, Foundry and Improved Initiative."
                    : "No stat block found. It needs the monster's name, the line with its size and type under it (“Large monstrosity, unaligned”), and its armor class."
                color: Theme.muted; font.pixelSize: Theme.fontBody
            }
            RowLayout {
                visible: monsters.found.length > 1
                Layout.fillWidth: true
                Label { Layout.fillWidth: true; text: root.coming + " of " + monsters.found.length + " monsters"; color: Theme.muted; font.pixelSize: Theme.fontBody }
                PushButton {
                    objectName: "monstersAll"
                    text: root.coming > 0 ? "Leave all out" : "Take all"
                    onClicked: root.leftOut = root.coming > 0 ? monsters.found.reduce((out, m) => { out[m.id] = true; return out }, {}) : {}
                }
            }
            ListView {
                objectName: "monstersFound"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: Theme.space5
                model: monsters.found
                C.ScrollBar.vertical: C.ScrollBar { policy: C.ScrollBar.AsNeeded }
                delegate: ColumnLayout {
                    id: row
                    required property var modelData
                    width: ListView.view.width - Theme.space7
                    spacing: Theme.space1
                    Toggle {
                        Layout.fillWidth: true
                        text: row.modelData.name
                        checked: !root.leftOut[row.modelData.id]
                        onToggled: {
                            const next = Object.assign({}, root.leftOut)
                            if (next[row.modelData.id]) delete next[row.modelData.id]; else next[row.modelData.id] = true
                            root.leftOut = next
                        }
                    }
                    Label { Layout.fillWidth: true; Layout.leftMargin: Theme.space14; text: row.modelData.about; color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone }
                    Label { visible: row.modelData.here; Layout.fillWidth: true; Layout.leftMargin: Theme.space14; text: "You have a monster of this name. This one is added beside it."; color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone }
                    Label {
                        visible: row.modelData.doubts.length > 0
                        Layout.fillWidth: true; Layout.leftMargin: Theme.space14
                        text: row.modelData.doubts.map(d => "Check: " + d).join("\n")
                        color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space5
                PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: dialog.close() }
                PushButton {
                    objectName: "monstersAdd"
                    Layout.fillWidth: true
                    primary: true
                    enabled: root.coming > 0
                    text: root.coming > 1 ? "Add " + root.coming + " monsters" : "Add monster"
                    onClicked: {
                        const ids = monsters.add(Object.keys(root.leftOut))
                        if (ids.length === 0) return
                        dialog.close()
                        root.done(ids)
                    }
                }
            }
        }
    }
}
