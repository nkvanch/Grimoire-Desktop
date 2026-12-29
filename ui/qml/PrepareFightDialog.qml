import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// A prepared fight (D6; the phone's encounter builder): a name, notes, and monsters from the library with how many of each. Kept with the campaign and
// run in the tracker like any saved fight; editing one rebuilds it from this list.
WorkPopup {
    id: dialog
    typed: JSON.stringify([nameField.text, notesField.text, chosen, waves])
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 640
    height: Math.min(720, (parent ? parent.height : 720) - 40)
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape
    property var campaigns                 // CampaignViewModel
    property string campaignId: ""
    property string encounterId: ""        // "" for a new fight
    property string fightName: ""
    property string notes: ""
    property var chosen: []                // [{monsterId, name, count, installed, wave}]
    property var waves: []                 // [{id, name, trigger, round, note}]: reinforcements, in the fight only when the DM deploys them
    readonly property var results: visible ? campaigns.findMonsters(searchField.text, editions.value) : []
    property string error: ""

    function openNew(campaign) {
        campaignId = campaign; encounterId = ""; fightName = ""; notes = ""; chosen = []; waves = []; error = ""
        nameField.text = ""; notesField.text = ""; searchField.text = ""
        workStarts()
        open()
    }
    function openEdit(campaign, encounter, name, fightNotes) {
        campaignId = campaign; encounterId = encounter; fightName = name; notes = fightNotes; error = ""
        chosen = campaigns.encounterMonsters(campaign, encounter)
        waves = campaigns.encounterWaves(campaign, encounter)
        nameField.text = name; notesField.text = fightNotes; searchField.text = ""
        workStarts()
        open()
    }
    function add(m) {
        const next = chosen.slice()
        const at = next.findIndex(c => c.monsterId === m.id && (c.wave || "") === "")
        if (at >= 0) next[at] = Object.assign({}, next[at], { count: Math.min(20, next[at].count + 1) })
        else next.push({ monsterId: m.id, name: m.name, count: 1, installed: true, wave: "" })
        chosen = next
    }
    function setWave(index, wave) {
        const next = chosen.slice()
        next[index] = Object.assign({}, next[index], { wave: wave })
        chosen = next
    }
    function addWave() {
        let n = waves.length + 1
        while (waves.some(w => w.id === "wave_" + n)) ++n
        waves = waves.concat([{ id: "wave_" + n, name: "Reinforcements " + (waves.length + 1), trigger: "manual", round: 0, note: "" }])
    }
    function setWaveField(index, key, value) {
        const next = waves.slice()
        next[index] = Object.assign({}, next[index], { [key]: value })
        waves = next
    }
    function removeWave(index) {
        const gone = waves[index].id
        waves = waves.filter((w, i) => i !== index)
        // what was in it is in the fight from the start again
        chosen = chosen.map(c => c.wave === gone ? Object.assign({}, c, { wave: "" }) : c)
    }
    function setCount(index, count) {
        const next = chosen.slice()
        next[index] = Object.assign({}, next[index], { count: Math.max(1, Math.min(20, count)) })
        chosen = next
    }
    function save() {
        const rows = chosen.map(c => ({ monsterId: c.monsterId, count: c.count, wave: c.wave || "" }))
        if (encounterId.length === 0) {
            const id = campaigns.prepareEncounter(campaignId, nameField.text, notesField.text, rows, waves)
            if (id.length === 0) { error = campaigns.message; return }
        } else {
            const why = campaigns.updatePreparedEncounter(campaignId, encounterId, nameField.text, notesField.text, rows, waves)
            if (why.length > 0) { error = why; return }
        }
        closeSaved()
    }

    component Field: FieldInput {
        implicitHeight: 34
        leftPadding: Theme.space5
        color: Theme.text
        placeholderTextColor: Theme.dim
        font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontUi
        background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: parent.activeFocus ? Theme.gold : Theme.border }
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        objectName: "prepareFightDialog"
        spacing: Theme.space5
        Text { textFormat: Text.PlainText; text: dialog.encounterId.length > 0 ? "Edit the fight" : "Prepare a fight"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
        C.ScrollView {
            id: form
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true
            C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff
            ColumnLayout {
                width: form.availableWidth
                spacing: Theme.space5
                Field { id: nameField; objectName: "fightName"; Layout.fillWidth: true; placeholderText: "Name, e.g. Ambush at the bridge" }
                Field { id: notesField; objectName: "fightNotes"; Layout.fillWidth: true; placeholderText: "Notes for the DM (optional)" }

                SectionTitle { text: "Monsters in the fight" }
                Label { visible: dialog.chosen.length === 0; text: "None yet: add some from the library below."; color: Theme.muted; font.pixelSize: Theme.fontBodyLarge }
                Repeater {
                    model: dialog.chosen
                    delegate: ColumnLayout {
                        id: row
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        spacing: Theme.space2
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space4
                            Text { Layout.fillWidth: true; text: row.modelData.name; textFormat: Text.PlainText; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; elide: Text.ElideRight }
                            Rectangle {
                                visible: !row.modelData.installed
                                width: missingText.implicitWidth + 14; height: 22; radius: Theme.radiusMd; color: "transparent"; border.color: Theme.red
                                Text { textFormat: Text.PlainText; id: missingText; anchors.centerIn: parent; text: "Not installed"; color: Theme.red; font.pixelSize: Theme.fontLabel }
                            }
                            PushButton { objectName: "fightCountMinus"; text: "−"; implicitHeight: 28; implicitWidth: 32; onClicked: dialog.setCount(row.index, row.modelData.count - 1) }
                            Text { textFormat: Text.PlainText; objectName: "fightCount"; text: String(row.modelData.count); color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; Layout.preferredWidth: 24; horizontalAlignment: Text.AlignHCenter }
                            PushButton { objectName: "fightCountPlus"; text: "+"; implicitHeight: 28; implicitWidth: 32; onClicked: dialog.setCount(row.index, row.modelData.count + 1) }
                            PushButton { objectName: "fightRemove"; text: "Remove"; implicitHeight: 28; onClicked: { const n = dialog.chosen.slice(); n.splice(row.index, 1); dialog.chosen = n } }
                        }
                        // on a line of its own: the names of the waves would push the buttons off the side
                        Chips {
                            objectName: "fightWave"
                            visible: dialog.waves.length > 0
                            label: "Comes in with"
                            options: [{ id: "", label: "The start" }].concat(dialog.waves.map(w => ({ id: w.id, label: w.name })))
                            value: row.modelData.wave || ""
                            onPicked: id => dialog.setWave(row.index, id)
                        }
                    }
                }

                SectionTitle { text: "Reinforcement waves"; Layout.topMargin: Theme.space3 }
                Label { visible: dialog.waves.length === 0; text: "None: everyone is in the fight from the start. A wave waits until you deploy it."; color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; Layout.fillWidth: true }
                Repeater {
                    model: dialog.waves.length   // a count, so typing in a wave's name does not rebuild its row
                    delegate: RowLayout {
                        id: waveEdit
                        required property int index
                        readonly property var wave: dialog.waves[index] || ({ id: "", name: "", trigger: "manual", round: 0, note: "" })
                        Layout.fillWidth: true
                        spacing: Theme.space4
                        Field { objectName: "waveName"; Layout.fillWidth: true; Layout.preferredWidth: 170; Layout.maximumWidth: 170; text: waveEdit.wave.name; placeholderText: "Name"; onTextEdited: dialog.setWaveField(waveEdit.index, "name", text) }
                        Chips {
                            objectName: "waveTrigger"
                            label: "When"
                            options: [{ id: "manual", label: "When I say" }, { id: "round", label: "At a round" }, { id: "descriptive", label: "Described" }]
                            value: waveEdit.wave.trigger
                            onPicked: id => dialog.setWaveField(waveEdit.index, "trigger", id)
                        }
                        Field {
                            objectName: "waveRound"
                            visible: waveEdit.wave.trigger === "round"
                            Layout.preferredWidth: 60
                            text: waveEdit.wave.round > 0 ? String(waveEdit.wave.round) : ""
                            placeholderText: "Round"
                            validator: IntValidator { bottom: 1; top: 99 }
                            onTextEdited: dialog.setWaveField(waveEdit.index, "round", parseInt(text) || 0)
                        }
                        Field { objectName: "waveNote"; Layout.fillWidth: true; visible: waveEdit.wave.trigger === "descriptive"; text: waveEdit.wave.note; placeholderText: "e.g. when the alarm bell rings"; onTextEdited: dialog.setWaveField(waveEdit.index, "note", text) }
                        Item { Layout.fillWidth: waveEdit.wave.trigger !== "descriptive" }
                        PushButton { objectName: "waveRemove"; text: "Remove"; implicitHeight: 28; onClicked: dialog.removeWave(waveEdit.index) }
                    }
                }
                PushButton { objectName: "fightAddWave"; text: "Add a reinforcement wave"; implicitHeight: 28; onClicked: dialog.addWave() }

                SectionTitle { text: "The library"; Layout.topMargin: Theme.space3 }
                MonsterEditions { id: editions; rulesetId: (dialog.campaigns && dialog.campaigns.selected.rules || {}).rulesetId || "" }
                Field { id: searchField; objectName: "fightSearch"; Layout.fillWidth: true; placeholderText: "Search monsters by name" }
                Label { objectName: "noMonsters"; visible: dialog.results.length === 0; text: "No monsters found: search for another name, or pick the other edition."; color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; Layout.fillWidth: true }
                ListView {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.max(170, form.availableHeight - y)   // the rest of the dialog; the form scrolls once that is too little
                    clip: true
                    spacing: Theme.space2
                    model: dialog.results
                    delegate: Rectangle {
                        id: hit
                        required property var modelData
                        width: ListView.view.width
                        height: 40
                        radius: Theme.radiusLg
                        color: Theme.surface
                        border.color: Theme.border
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.space6
                            anchors.rightMargin: Theme.space4
                            spacing: Theme.space5
                            Text { Layout.fillWidth: true; text: hit.modelData.name; textFormat: Text.PlainText; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight }
                            Text { textFormat: Text.PlainText; text: hit.modelData.cr + "  ·  " + hit.modelData.stats; color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                            PushButton { objectName: "fightAddMonster"; text: "Add"; implicitHeight: 28; onClicked: dialog.add(hit.modelData) }
                        }
                    }
                }
            }
        }
        Label { visible: dialog.error.length > 0; Layout.fillWidth: true; text: dialog.error; textFormat: Text.PlainText; color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: dialog.close() }
            PushButton { objectName: "fightSave"; Layout.fillWidth: true; primary: true; text: "Save"; enabled: dialog.chosen.length > 0; onClicked: dialog.save() }
        }
    }
}
