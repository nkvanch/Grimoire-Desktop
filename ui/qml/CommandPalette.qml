import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Ctrl+K: search every list of the library at once. The left side lists what matches, grouped by kind; the right shows the one that is
// highlighted, with what can be done with it.
C.Popup {
    objectName: "commandPalette"
    id: root
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: Math.min(920, (C.Overlay.overlay ? C.Overlay.overlay.width : 920) - 40)
    height: Math.min(600, (C.Overlay.overlay ? C.Overlay.overlay.height : 600) - 40)
    padding: 0
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside

    // the character the spell would be added to (a CharacterViewModel), or null
    property var character: null
    // the pages, quests and logs of the campaigns kept here (a CampaignPagesModel), or null
    property var campaigns: null
    readonly property bool hasCharacter: character !== null && character.loaded
    readonly property string ruleset: hasCharacter && character.rulesetId.length > 0 ? character.rulesetId : Rulesets.defaultId()
    // "" is everything; Tab walks through the kinds
    property string scope: ""
    property string status: ""
    property var groups: []
    property var results: []        // the rows only, in the order shown
    property int current: 0

    readonly property var scopes: [
        { id: "", label: "Everything" }, { id: "spells", label: "Spells" }, { id: "items", label: "Items" },
        { id: "monsters", label: "Monsters" }, { id: "feats", label: "Feats" }, { id: "conditions", label: "Conditions" }, { id: "rules", label: "Rules" },
        { id: "characters", label: "Characters" }, { id: "campaign", label: "Campaigns" }, { id: "actions", label: "Actions" }
    ]
    readonly property string scopeLabel: { for (const s of scopes) if (s.id === scope) return s.label; return "Everything" }
    readonly property var picked: current >= 0 && current < results.length ? results[current] : null
    // what the right side shows for the highlighted result
    readonly property var detail: {
        if (!picked) return ({})
        if (picked.category === "characters") {
            return ({ title: picked.name, chip: picked.summary, subtitle: picked.current ? "Open now" : "",
                      sections: picked.note.length > 0 ? [{ heading: "", text: picked.note }] : [], facts: [], abilities: [], tags: [], source: "" })
        }
        if (picked.category === "actions") return lib.detailFor("spells", ruleset, picked.spellId)
        if (picked.category === "campaign") return campaigns.searchDetail(picked)
        return lib.detailFor(picked.category, ruleset, picked.id)
    }

    // asked to show a record in the library
    signal openInLibrary(string category, string ruleset, string id, string name)
    // asked to make a kept character the open one, or to cast one of the open character's spells
    signal openCharacter(string id)
    signal openInCampaign(string campaignId, string kind, string id)
    signal castSpell(var card)

    LibraryViewModel { id: lib }

    function refresh() {
        const q = field.text
        const everything = scope === ""
        const kinds = scope === "characters" || scope === "campaign" || scope === "actions" ? "-" : scope
        const found = lib.search(q, kinds, ruleset, everything ? 5 : 40)
        // the characters kept here, by name or by a spell they know
        if (character !== null && (everything || scope === "characters")) {
            const people = character.kept.findCharacters(q)
            if (people.length > 0) {
                found.push({ category: "characters", label: "Your characters", total: people.length,
                             rows: people.slice(0, everything ? 4 : 40).map(c => ({ category: "characters", id: c.id, name: c.name, a: "Lv " + c.level,
                                    b: c.note.length > 0 ? c.note : c.summary, summary: c.summary, note: c.note, current: c.current, source: "", homebrew: false })) })
            }
        }
        // what the campaigns hold: pages, quests, the session log, fights and notes
        if (campaigns !== null && (everything || scope === "campaign")) {
            const hits = campaigns.search(q)
            if (hits.length > 0) found.push({ category: "campaign", label: "Your campaigns", total: hits.length, rows: hits.slice(0, everything ? 5 : 40) })
        }
        // casting a spell the open character has
        if (hasCharacter && (everything || scope === "actions") && q.trim().length > 0) {
            const needle = q.trim().toLowerCase()
            const acts = []
            for (const card of character.play.spellCards) {
                if (card.name.toLowerCase().indexOf(needle) < 0) continue
                acts.push({ category: "actions", id: "cast:" + card.featureId, spellId: card.featureId, card: card,
                            name: "Cast " + card.name + " with " + character.name, a: card.spellLevel === 0 ? "C" : String(card.spellLevel),
                            b: card.available ? "" : "Not available", source: "", homebrew: false })
            }
            if (acts.length > 0) found.push({ category: "actions", label: "Actions", total: acts.length, rows: acts.slice(0, everything ? 4 : 40) })
        }
        groups = found
        const flat = []
        for (const g of groups) for (const r of g.rows) flat.push(r)
        results = flat
        current = 0
        status = ""
    }
    function cycleScope() {
        let i = 0
        for (let k = 0; k < scopes.length; ++k) if (scopes[k].id === scope) i = k
        scope = scopes[(i + 1) % scopes.length].id
        refresh()
    }
    function move(by) {
        if (results.length === 0) return
        current = (current + by + results.length) % results.length
        resultList.positionViewAtIndex(rowIndexOf(current), ListView.Contain)
    }
    // the position of the nth result in the list that also holds the group headings
    function rowIndexOf(n) {
        let seen = -1
        for (let i = 0; i < listModel.length; ++i) {
            if (listModel[i].kind === "row") { seen++; if (seen === n) return i }
        }
        return 0
    }
    readonly property var listModel: {
        const out = []
        let n = 0
        for (const g of groups) {
            out.push({ kind: "header", label: g.label + (g.total > g.rows.length ? "  (" + g.rows.length + " of " + g.total + ")" : "") })
            for (const r of g.rows) out.push({ kind: "row", row: r, n: n++ })
        }
        return out
    }
    // Enter: what the highlighted result is for
    function openSelected() {
        if (!picked) return
        if (picked.category === "characters") { if (!picked.current) openCharacter(picked.id); close(); return }
        if (picked.category === "actions") { castSpell(picked.card); close(); return }
        if (picked.category === "campaign") { openInCampaign(picked.campaignId, picked.kind, picked.id); close(); return }
        showInLibrary()
    }
    function showInLibrary() {
        if (!picked) return
        if (picked.category === "actions") openInLibrary("spells", ruleset, picked.spellId, picked.card.name)
        else openInLibrary(picked.category, ruleset, picked.id, picked.name)
        close()
    }
    function addSelected() {
        if (!picked || !hasCharacter) return
        const why = character.spells.addSpell(picked.id)
        status = why.length === 0 ? "Added " + picked.name + " to " + character.name + "." : why
    }
    // for screenshots: types into the search box
    function setSearch(text) {
        field.text = text
        refresh()
    }
    function show() {
        scope = ""
        field.text = ""
        groups = []
        results = []
        current = 0
        status = ""
        open()
        field.forceActiveFocus()
    }

    background: Rectangle { color: Theme.surface; radius: Theme.radius3xl; border.color: Theme.borderRaised; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0.03, 0.035, 0.043, 0.72) }

    contentItem: ColumnLayout {
        spacing: 0

        // the search
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 62
            Layout.leftMargin: Theme.space10
            Layout.rightMargin: Theme.space10
            spacing: Theme.space7
            Text { textFormat: Text.PlainText; text: "⌕"; color: Theme.gold; font.pixelSize: Theme.fontHeadline }
            FieldInput {
                id: field
                Layout.fillWidth: true
                placeholderText: "Search spells, items, monsters, rules and your campaigns"
                placeholderTextColor: Theme.dim
                color: Theme.text
                font.pixelSize: Theme.fontTitle
                font.family: Theme.fontUi
                background: null
                selectByMouse: true
                onTextEdited: root.refresh()
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Down) { root.move(1); event.accepted = true }
                    else if (event.key === Qt.Key_Up) { root.move(-1); event.accepted = true }
                    else if (event.key === Qt.Key_Tab) { root.cycleScope(); event.accepted = true }
                    else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) { root.openSelected(); event.accepted = true }
                }
            }
            Rectangle {
                Layout.preferredHeight: 24
                Layout.preferredWidth: scopeText.implicitWidth + 20
                radius: Theme.radiusMd
                color: Theme.surfaceHigh
                border.color: root.scope.length > 0 ? Theme.goldDim : Theme.border
                Text { textFormat: Text.PlainText; id: scopeText; anchors.centerIn: parent; text: root.scopeLabel; color: root.scope.length > 0 ? Theme.gold : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
            }
            Rectangle {
                Layout.preferredHeight: 20; Layout.preferredWidth: 38; radius: Theme.radiusMd; color: Theme.field; border.color: Theme.border
                Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: "Esc"; color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel }
            }
        }
        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // what matches
            Item {
                Layout.preferredWidth: 480
                Layout.fillHeight: true
                clip: true
                ListView {
                    id: resultList
                    anchors.fill: parent
                    anchors.margins: Theme.space6
                    clip: true
                    spacing: Theme.space1
                    model: root.listModel
                    delegate: Item {
                        id: entry
                        required property var modelData
                        width: ListView.view.width
                        height: modelData.kind === "header" ? 30 : 48
                        Label {
                            visible: entry.modelData.kind === "header"
                            anchors.left: parent.left; anchors.leftMargin: Theme.space5; anchors.bottom: parent.bottom; anchors.bottomMargin: Theme.space3
                            text: entry.modelData.kind === "header" ? entry.modelData.label.toUpperCase() : ""
                            color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold
                        }
                        Rectangle {
                            visible: entry.modelData.kind === "row"
                            anchors.fill: parent
                            radius: Theme.radiusLg
                            color: entry.modelData.kind === "row" && entry.modelData.n === root.current ? Theme.surfaceHigh : "transparent"
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Theme.space7
                                anchors.rightMargin: Theme.space7
                                spacing: Theme.space6
                                Text { textFormat: Text.PlainText; Layout.preferredWidth: 64; text: entry.modelData.kind === "row" ? entry.modelData.row.a : ""; color: Theme.gold; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight }
                                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: entry.modelData.kind === "row" ? entry.modelData.row.name : ""; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium; elide: Text.ElideRight }
                                Text { textFormat: Text.PlainText; text: entry.modelData.kind === "row" ? entry.modelData.row.b : ""; color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody; elide: Text.ElideRight; Layout.maximumWidth: 230 }
                            }
                            MouseArea {
                                objectName: "pointerOnly"   // the keyboard drives this list from the search field: Up and Down move, Enter opens
                                anchors.fill: parent
                                onClicked: root.current = entry.modelData.n
                                onDoubleClicked: { root.current = entry.modelData.n; root.openSelected() }
                            }
                        }
                    }
                    Label {
                        visible: root.listModel.length === 0
                        anchors.centerIn: parent
                        width: parent.width - 40
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        text: field.text.trim().length === 0 ? "Type a name. Tab narrows the search to one kind." : "Nothing matches “" + field.text.trim() + "”."
                        color: Theme.dim
                    }
                }
                Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.border }
            }

            // the highlighted one
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0
                RecordDetail { Layout.fillWidth: true; Layout.fillHeight: true; detail: root.detail; copyOffered: false }
                Label {
                    visible: root.status.length > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space13
                    Layout.rightMargin: Theme.space13
                    text: root.status
                    color: root.status.indexOf("Added") === 0 ? Theme.green : Theme.red
                    font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
                RowLayout {
                    visible: root.picked !== null
                    Layout.fillWidth: true
                    Layout.margins: Theme.space10
                    Layout.leftMargin: Theme.space13
                    spacing: Theme.space4
                    PushButton {
                        visible: root.picked !== null && root.picked.category === "characters"
                        text: root.picked !== null && root.picked.current ? "Already open" : "Open " + (root.picked !== null ? root.picked.name : "")
                        primary: true
                        enabled: root.picked !== null && !root.picked.current
                        onClicked: root.openSelected()
                    }
                    PushButton {
                        visible: root.picked !== null && root.picked.category === "actions"
                        text: "Cast with " + (root.hasCharacter ? root.character.name : "")
                        primary: true
                        onClicked: root.openSelected()
                    }
                    PushButton {
                        visible: root.picked !== null && root.picked.category === "spells" && root.hasCharacter
                        text: "Add to " + (root.hasCharacter ? root.character.name : "")
                        primary: true
                        onClicked: root.addSelected()
                    }
                    PushButton {
                        visible: root.picked !== null && root.picked.category === "campaign"
                        text: "Open"
                        primary: true
                        onClicked: root.openSelected()
                    }
                    PushButton { visible: root.picked !== null && root.picked.category !== "characters" && root.picked.category !== "campaign"; text: "Open in Library"; onClicked: root.showInLibrary() }
                }
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            Layout.leftMargin: Theme.space9
            Layout.rightMargin: Theme.space9
            spacing: Theme.space9
            Label { text: "Up and Down move"; color: Theme.dim; font.pixelSize: Theme.fontBody }
            Label { text: "Enter opens, or casts"; color: Theme.dim; font.pixelSize: Theme.fontBody }
            Label { text: "Tab narrows to one kind"; color: Theme.dim; font.pixelSize: Theme.fontBody }
            Item { Layout.fillWidth: true }
        }
    }
}
