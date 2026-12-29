import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import QtQuick.Dialogs
import Grimoire

// Campaigns: the games being run. Each keeps its party, the fights put aside for it, and its session notes.
Item {
    id: page
    objectName: "campaignsPage"
    CampaignViewModel { id: campaigns; onEncounterStarted: page.fightStarted() }
    PrepareFightDialog { id: prepareFightDialog; objectName: "prepareFightDialog"; campaigns: page.viewModel }
    // replacing a fight in progress and the deletes below cannot be taken back: asked first (audit of 2026-12-07, finding 15)
    AskDialog { id: ask }
    function runAsking(encounterId, what) {
        const campaignId = page.current.id
        if (!campaigns.fightInProgress()) return campaigns.runEncounter(campaignId, encounterId)
        ask.openFor("A fight is in progress on the Live play page. Start " + what + " in its place? The fight in progress is not kept: put it aside "
                    + "first to keep it.", "Start it", () => campaigns.runEncounter(campaignId, encounterId))
    }
    // session prep to a file (decision 3): full or blocked; not encrypted, which the page says
    property string prepView: "full"
    property string prepNote: ""
    FileDialog {
        id: exportPrepDialog
        title: "Export session prep"
        fileMode: FileDialog.SaveFile
        nameFilters: ["Session prep (*.grimoire-prep)"]
        defaultSuffix: "grimoire-prep"
        onAccepted: { const why = campaigns.exportPrep(page.current.id, page.prepView, selectedFile); page.prepNote = why.length > 0 ? why : "Exported. The file is not encrypted: blocked keeps it out of sight in the app, it is not a safe." }
    }
    property string pagesNote: ""       // what came of an import or an export
    onViewChanged: pagesNote = ""
    ImportPagesDialog { id: importPages; pages: campaigns.pages; into: pagesView.openFolder; onDone: message => page.pagesNote = message }
    // first what the new folder is called, then where it goes
    NameDialog { id: exportName }
    FolderDialog { id: exportWhere; property string name: ""; title: "Where to put the folder “" + name + "”"; onAccepted: page.exportPages(selectedFolder, name) }
    function exportPages(into, name) { pagesNote = campaigns.pages.exportMarkdown(into, name).message }
    function askExport() {
        exportName.openFor("Export to a new folder", current.name, "Choose where…", name => {
            exportWhere.name = name.trim()
            exportWhere.open()
            return ""
        })
    }
    FileDialog {
        id: exportFightDialog
        property string encounterId: ""
        title: "Export the fight"
        fileMode: FileDialog.SaveFile
        nameFilters: ["Grimoire prepared encounter (*.json)"]
        defaultSuffix: "json"
        onAccepted: campaigns.exportEncounter(page.current.id, encounterId, selectedFile)
    }
    // the same campaigns, for the parts of the window that touch them (deleting a character takes it out of the parties)
    property alias viewModel: campaigns

    // asked to show a character on the sheet, or to go to live play
    signal openCharacter(string id)
    signal fightStarted()

    readonly property var current: campaigns.selected
    readonly property bool has: !!current.id

    // the pages and the board are shown in place of the campaign's cards ("" shows those)
    property string view: ""
    property var table: null           // the TableScreen
    property var fight: null           // the Live play page's fight, for the board
    onHasChanged: if (!has) view = ""
    // something of a campaign, found by the quick search or named on a page
    function openHit(campaignId, kind, id) {
        if (campaigns.selectedId !== campaignId) { pagesView.leave(); campaigns.selectedId = campaignId }
        if (kind === "page") { view = "pages"; pagesView.show(id); return }
        pagesView.leave()
        view = ""
        const card = ({ quest: questsCard, log: logCard, fight: fightsCard, about: aboutField, notes: notesField })[kind]
        if (card) Qt.callLater(() => { const f = detailScroll.contentItem; f.contentY = Math.max(0, Math.min(card.y - Theme.space6, f.contentHeight - f.height)) })
    }
    function openPage(id) { openHit(current.id, "page", id) }
    // the room that is open, and whether this campaign is the one it plays by
    readonly property bool roomLinked: has && RoomService.running && RoomService.campaign.campaignId === current.id
    property string roomNote: ""

    // puts the campaign's name and its own saved rules on the room; a room that already plays by this campaign
    // keeps whatever the room itself currently holds (it may have been changed from Room tools since)
    function linkToRoom() {
        const kept = RoomService.campaign
        const defaults = {
            bannedPackIds: [], bannedSubclassIds: [], requiredPacks: [],
            monsterHpVisibilityDefault: "standard", monsterHpDisplay: "exact", bloodiedThreshold: "0.5", revealMonsterAc: "always", permanentRewardsAutomatic: false, ruleSuggestionsEnabled: true,
            freeEditAllowed: true, homebrewNeedsApproval: false, combatVariants: []
        }
        const policy = roomLinked ? Object.assign({}, kept, { name: current.name })
                                   : Object.assign({}, defaults, current.rules || {}, { campaignId: current.id, name: current.name })
        const why = RoomService.dmOp("dm.select_campaign", { campaignRevision: Date.now(), policy: policy })
        if (why.length === 0) RoomService.setCampaignDmDevice(campaigns.dmDeviceOf(current.id), campaigns.dmDeviceKeyOf(current.id))   // its DM's device is seated when it joins
        roomNote = why.length > 0 ? why : "The room now plays by this campaign. Set its rules here or in the room's Campaign rules."
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 84
            color: "transparent"
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.space14
                anchors.rightMargin: Theme.space14
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space1
                    Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: "Campaigns"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineLarge; font.weight: Font.DemiBold }
                }
                PushButton { text: "New campaign"; primary: true; onClicked: newDialog.openDialog() }
            }
        }

        // ── the pages and the board ─────────────────────────────────────────────────────────────────────────────────────
        ColumnLayout {
            visible: page.has && page.view !== ""
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            Flow {
                Layout.fillWidth: true
                Layout.margins: Theme.space6
                Layout.leftMargin: Theme.space14
                Layout.rightMargin: Theme.space14
                spacing: Theme.space4
                PushButton { implicitHeight: 38; objectName: "campaignBack"; text: "‹ " + (page.current.name || ""); onClicked: { pagesView.leave(); page.view = "" } }
                Chips {
                    objectName: "campaignView"
                    width: 200
                    label: "Show"
                    value: page.view
                    options: [{ id: "pages", label: "Pages" }, { id: "board", label: "Board" }]
                    onPicked: id => { pagesView.leave(); page.view = id }
                }
                PushButton { implicitHeight: 38; objectName: "newPage"; visible: page.view === "pages"; text: "New page"; onClicked: pagesView.addPage() }
                PushButton { implicitHeight: 38; objectName: "importPagesButton"; visible: page.view === "pages"; text: "Import…"; onClicked: { pagesView.leave(); importPages.choose() } }
                PushButton { implicitHeight: 38; objectName: "exportPagesButton"; visible: page.view === "pages"; text: "Export…"; onClicked: { pagesView.leave(); page.askExport() } }
                PushButton { implicitHeight: 38; objectName: "boardAddPage"; visible: page.view === "board"; text: "Page…"; onClicked: board.pickPage() }
                Repeater {
                    model: page.view === "board" ? [{ id: "note", label: "Note" }, { id: "party", label: "Party" }, { id: "fight", label: "Turn order" }, { id: "quests", label: "Quests" }, { id: "log", label: "Session log" }] : []
                    delegate: PushButton { implicitHeight: 38; required property var modelData; objectName: "boardAdd_" + modelData.id; text: modelData.label; onClicked: board.put(modelData.id, "") }
                }
                TableControls { table: page.table; buttonHeight: 38 }
            }
            Label { visible: page.pagesNote.length > 0; objectName: "pagesNote"; Layout.leftMargin: Theme.space14; Layout.rightMargin: Theme.space14; Layout.bottomMargin: Theme.space5; Layout.fillWidth: true; text: page.pagesNote; color: Theme.gold; wrapMode: Text.Wrap; elide: Text.ElideNone }
            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }
            CampaignPagesView {
                id: pagesView
                visible: page.view === "pages"
                Layout.fillWidth: true
                Layout.fillHeight: true
                pages: campaigns.pages
                table: page.table
                onOpenHit: (kind, id) => page.openHit(page.current.id, kind, id)
                onPutOnBoard: id => { page.view = "board"; Qt.callLater(() => board.put("page", id)) }
            }
            CampaignBoard {
                id: board
                visible: page.view === "board"
                Layout.fillWidth: true
                Layout.fillHeight: true
                campaigns: page.viewModel
                table: page.table
                fight: page.fight
                onOpenPage: id => page.openPage(id)
            }
        }

        RowLayout {
            visible: !page.has || page.view === ""
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // the campaigns
            Rectangle {
                Layout.preferredWidth: page.width < 960 ? 220 : 300
                Layout.fillHeight: true
                color: "transparent"
                Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.border }
                ListView {
                    anchors.fill: parent
                    anchors.rightMargin: Theme.hairline
                    clip: true
                    model: campaigns.campaigns
                    delegate: Rectangle {
                        id: row
                        required property var modelData
                        readonly property bool on: modelData.id === campaigns.selectedId
                        width: ListView.view.width
                        height: 64
                        color: on ? Qt.rgba(tint.r, tint.g, tint.b, 0.14) : (area.containsMouse ? Qt.alpha(Theme.text, 0.025) : "transparent")
                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
                        readonly property color tint: Theme.nameColor(modelData.name)
                        Rectangle { visible: row.on; width: 3; height: parent.height; color: row.tint }
                        Avatar { id: rowAvatar; x: 18; anchors.verticalCenter: parent.verticalCenter; size: 38; label: row.modelData.name; tint: row.tint }
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: rowAvatar.right; anchors.leftMargin: Theme.space6
                            anchors.right: parent.right; anchors.rightMargin: Theme.space8
                            spacing: Theme.space2
                            Text { textFormat: Text.PlainText; width: parent.width; text: row.modelData.name; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium; elide: Text.ElideRight }
                            Text { textFormat: Text.PlainText; text: row.modelData.summary; color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                        }
                        Tappable { id: area; anchors.fill: parent; hoverEnabled: true; name: row.modelData.name; checkable: true; checked: campaigns.selectedId === row.modelData.id; onClicked: campaigns.selectedId = row.modelData.id }
                    }
                    Label {
                        visible: campaigns.campaigns.length === 0
                        anchors.centerIn: parent
                        width: parent.width - 48
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        text: "No campaigns yet."
                        color: Theme.dim
                    }
                }
            }

            // the one picked
            C.ScrollView {
                id: detailScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: availableWidth
                contentHeight: page.has ? campaignColumn.implicitHeight : availableHeight   // said here: Qt works it out for one item only, and there are two
                clip: true
                C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

                ColumnLayout {
                    id: campaignColumn
                    width: detailScroll.availableWidth
                    spacing: Theme.space9
                    visible: page.has

                    Item { Layout.preferredHeight: 6 }

                    // a band in the campaign's own colour
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space16
                        Layout.rightMargin: Theme.space16
                        Layout.preferredHeight: 6
                        radius: Theme.radiusMd
                        color: Theme.nameColor(page.current.name || "")
                    }

                    // name
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space16
                        Layout.rightMargin: Theme.space16
                        spacing: Theme.space6
                        Avatar { size: 52; label: page.current.name || ""; tint: Theme.nameColor(page.current.name || "") }
                        FieldInput {
                            id: nameField
                            Layout.fillWidth: true
                            text: page.current.name || ""
                            color: Theme.text
                            font.family: Theme.fontSerif
                            font.pixelSize: Theme.fontDisplay
                            font.weight: Font.DemiBold
                            padding: 0
                            selectByMouse: true
                            background: null
                            onEditingFinished: if (page.has && text.trim().length > 0) campaigns.rename(page.current.id, text)
                        }
                        PushButton {
                            visible: RoomService.running
                            text: page.roomLinked ? "Update the room" : "Use in the room"
                            primary: !page.roomLinked
                            onClicked: page.linkToRoom()
                        }
                        PushButton {
                            objectName: "makeActive"
                            readonly property bool isActive: campaigns.activeCampaign.marked === true && campaigns.activeCampaign.id === page.current.id
                            text: isActive ? "Active \u2713" : "Make active"
                            primary: !isActive
                            onClicked: campaigns.setActive(isActive ? "" : page.current.id)   // pressed again: no campaign is marked
                        }
                        PushButton { text: "Delete"; onClicked: deleteDialog.open() }
                    }
                    Flow {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space16
                        Layout.rightMargin: Theme.space16
                        spacing: Theme.space4
                        PushButton { objectName: "openPages"; text: campaigns.pages.pages.length > 0 ? "Pages (" + campaigns.pages.pages.length + ")" : "Pages"; onClicked: page.view = "pages" }
                        PushButton { objectName: "openBoard"; text: "Board"; onClicked: page.view = "board" }
                        TableControls { table: page.table }
                    }
                    RowLayout {
                        objectName: "campaignPrep"
                        Layout.leftMargin: Theme.space16
                        Layout.rightMargin: Theme.space16
                        spacing: Theme.space4
                        Text { textFormat: Text.PlainText; text: "Session prep"; color: Theme.dim; font.pixelSize: Theme.fontBody }
                        Chips { objectName: "prepView"; options: [{ id: "full", label: "Full" }, { id: "blocked", label: "Blocked" }]; value: page.prepView; onPicked: id => page.prepView = id }
                        PushButton { objectName: "exportPrep"; text: "Export…"; onClicked: { exportPrepDialog.selectedFile = (page.current.name || "campaign") + ".grimoire-prep"; exportPrepDialog.open() } }
                        PushButton {
                            objectName: "updateExportedPrep"
                            visible: page.has && page.prepNote.length >= 0 && campaigns.hasExportedPrep(page.current.id)
                            text: "Update export"
                            onClicked: { const why = campaigns.updateExportedPrep(page.current.id); page.prepNote = why.length > 0 ? why : "The exported session prep is up to date." }
                        }
                    }
                    Label {
                        objectName: "prepNote"
                        visible: page.prepNote.length > 0
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space16
                        Layout.rightMargin: Theme.space16
                        text: page.prepNote
                        color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                    Label {
                        visible: page.roomLinked || page.roomNote.length > 0
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space16
                        Layout.rightMargin: Theme.space16
                        text: page.roomNote.length > 0 ? page.roomNote : "The open room plays by this campaign."
                        color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                    FieldText {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space16
                        Layout.rightMargin: Theme.space16
                        id: aboutField
                        objectName: "campaignDescription"
                        label: "About this campaign"
                        multiline: true
                        placeholder: "The premise, the tone, what the table agreed on"
                        text: campaigns.selectedDescription
                        onEdited: v => campaigns.setDescription(page.current.id, v)
                    }
                    PageLinks { Layout.fillWidth: true; Layout.leftMargin: Theme.space16; Layout.rightMargin: Theme.space16; pages: campaigns.pages; words: campaigns.selectedDescription; onOpened: id => page.openPage(id) }

                    // the campaign's own rules, saved with it (G23) -- the exact shape RoomTools.qml's Campaign tab
                    // already sends to a room, so linking this campaign to a room (above) now sends what is saved here
                    Rectangle {
                        id: rulesCard
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space16
                        Layout.rightMargin: Theme.space16
                        Layout.preferredHeight: rulesColumn.implicitHeight + 8
                        radius: Theme.radius2xl; color: Qt.rgba(Theme.rules.r, Theme.rules.g, Theme.rules.b, 0.07); border.color: Qt.rgba(Theme.rules.r, Theme.rules.g, Theme.rules.b, 0.45)

                        property string lastId: ""
                        function list(text) { return text.split(",").map(x => x.trim()).filter(x => x.length > 0) }
                        function fill() {
                            lastId = page.current.id
                            const r = page.current.rules || {}
                            rRuleset.value = r.rulesetId || ""
                            rMaxLevel.text = r.maxLevel ? String(r.maxLevel) : ""
                            rVisibility.value = r.monsterHpVisibilityDefault || "standard"
                            rHpDisplay.value = r.monsterHpDisplay || "exact"
                            rBloodied.value = String(r.bloodiedThreshold || "0.5")
                            rAcReveal.value = r.revealMonsterAc || "always"
                            rAutoRewards.checked = r.permanentRewardsAutomatic === true
                            rSuggest.checked = r.ruleSuggestionsEnabled !== false
                            rFreeEdit.checked = r.freeEditAllowed !== false
                            rHomebrew.checked = r.homebrewNeedsApproval === true
                            rVariants.text = (r.combatVariants || []).join(", ")
                            rBannedSub.text = (r.bannedSubclassIds || []).join(", ")
                            rBannedPacks.text = (r.bannedPackIds || []).join(", ")
                            rRequired.text = (r.requiredPacks || []).map(p => p.name).join(", ")
                        }
                        Component.onCompleted: fill()
                        Connections { target: page; function onCurrentChanged() { if (page.current.id !== rulesCard.lastId) rulesCard.fill() } }

                        ColumnLayout {
                            id: rulesColumn
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            spacing: Theme.space5
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.margins: Theme.space7
                                spacing: Theme.space4
                                Rectangle { Layout.preferredWidth: 4; Layout.preferredHeight: 16; radius: Theme.radiusMd; color: Theme.rules }
                                Label { text: "Rules"; color: Theme.rules; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.fillWidth: true }
                                PushButton {
                                    text: "Save rules"; implicitHeight: 28; primary: true
                                    onClicked: {
                                        const policy = {
                                            bannedPackIds: rulesCard.list(rBannedPacks.text),
                                            bannedSubclassIds: rulesCard.list(rBannedSub.text),
                                            requiredPacks: rulesCard.list(rRequired.text).map(n => ({ id: n.toLowerCase().replace(/[^a-z0-9]+/g, "_"), name: n })),
                                            monsterHpVisibilityDefault: rVisibility.value,
                                            monsterHpDisplay: rHpDisplay.value,
                                            bloodiedThreshold: rBloodied.value,
                                            revealMonsterAc: rAcReveal.value,
                                            permanentRewardsAutomatic: rAutoRewards.checked,
                                            ruleSuggestionsEnabled: rSuggest.checked,
                                            freeEditAllowed: rFreeEdit.checked,
                                            homebrewNeedsApproval: rHomebrew.checked,
                                            combatVariants: rulesCard.list(rVariants.text)
                                        }
                                        if (rRuleset.value.length > 0) policy.rulesetId = rRuleset.value
                                        const level = parseInt(rMaxLevel.text)
                                        if (level >= 1 && level <= Rulesets.maxLevel(rRuleset.value)) policy.maxLevel = level
                                        campaigns.setRules(page.current.id, policy)
                                    }
                                }
                            }
                            Label {
                                Layout.fillWidth: true; Layout.leftMargin: Theme.space7; Layout.rightMargin: Theme.space7
                                text: "Linking this campaign to a room sends these as the table's rules."
                                color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.leftMargin: Theme.space7; Layout.rightMargin: Theme.space7; Layout.bottomMargin: Theme.space7
                                spacing: Theme.space5
                                Label { text: "Ruleset"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                                Chips { id: rRuleset; value: ""
                                        options: [{ id: "", label: "Any" }].concat(Rulesets.playable().map(r => ({ id: r.id, label: r.label })))
                                        onPicked: id => value = id }
                                FieldText { id: rMaxLevel; Layout.preferredWidth: 160; label: "Highest level (blank: none)"; onEdited: v => text = v }
                                Label { text: "How much of a monster the table sees, by default"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                                Chips { id: rVisibility; value: "standard"
                                        Layout.fillWidth: true; Layout.maximumWidth: segmentWidth * options.length
                                        options: [{ id: "hidden", label: "Nothing" }, { id: "minimal", label: "Its name" }, { id: "standard", label: "Name, how hurt, AC" }, { id: "full", label: "Everything" }]
                                        onPicked: id => value = id }
                                Label { text: "Most of a monster's hit points the players may see"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                                Chips { id: rHpDisplay; objectName: "rHpDisplay"; value: "exact"
                                        options: [{ id: "off", label: "None" }, { id: "bloodied", label: "Bloodied or not" }, { id: "percent", label: "Percent (shown as bloodied or not)" }, { id: "exact", label: "Exact, unless hidden for one" }]
                                        onPicked: id => value = id }
                                Label { text: "A monster is bloodied at or below"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                                Chips { id: rBloodied; objectName: "rBloodied"; value: "0.5"
                                        options: [{ id: "0.5", label: "Half" }, { id: "0.33", label: "One third" }, { id: "0.25", label: "One quarter" }]
                                        onPicked: id => value = id }
                                Label { text: "A monster's armor class"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                                Chips { id: rAcReveal; objectName: "rAcReveal"; value: "always"
                                        options: [{ id: "never", label: "Never shown" }, { id: "after_hit", label: "Once you show it" }, { id: "always", label: "Always shown" }]
                                        onPicked: id => value = id }
                                Toggle { id: rAutoRewards; text: "Rewards apply at once, without the player accepting"; onToggled: checked = !checked }
                                Toggle { id: rSuggest; text: "Players may suggest rule changes"; checked: true; onToggled: checked = !checked }
                                Toggle { id: rFreeEdit; text: "Players may edit their own sheets freely (a reminder to the table)"; checked: true; onToggled: checked = !checked }
                                Toggle { id: rHomebrew; text: "Homebrew needs your approval (a reminder to the table)"; onToggled: checked = !checked }
                                FieldText { id: rVariants; Layout.fillWidth: true; label: "Table variants (comma separated)"; placeholder: "Flanking: advantage, Crit = max + roll"; onEdited: v => text = v }
                                FieldText { id: rBannedSub; Layout.fillWidth: true; label: "Banned subclasses (ids, comma separated)"; onEdited: v => text = v }
                                FieldText { id: rBannedPacks; Layout.fillWidth: true; label: "Banned packs (ids, comma separated)"; onEdited: v => text = v }
                                FieldText { id: rRequired; Layout.fillWidth: true; label: "Packs players need (names, comma separated)"; onEdited: v => text = v }
                            }
                        }
                    }

                    // the party
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space16
                        Layout.rightMargin: Theme.space16
                        Layout.preferredHeight: partyColumn.implicitHeight + 8
                        radius: Theme.radius2xl; color: Qt.rgba(Theme.rules.r, Theme.rules.g, Theme.rules.b, 0.07); border.color: Qt.rgba(Theme.rules.r, Theme.rules.g, Theme.rules.b, 0.45)
                        ColumnLayout {
                            id: partyColumn
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            spacing: 0
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.margins: Theme.space7
                                Rectangle { Layout.preferredWidth: 4; Layout.preferredHeight: 16; radius: Theme.radiusMd; color: Theme.rules }
                                Label { text: "Party"; color: Theme.rules; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.fillWidth: true }
                                PushButton { text: "Add a character"; implicitHeight: 28; onClicked: partyDialog.openDialog() }
                            }
                            Label {
                                visible: (page.current.party || []).length === 0
                                Layout.fillWidth: true
                                Layout.margins: Theme.space7
                                Layout.topMargin: 0
                                text: "No one yet. Add the characters kept on this computer, so a fight can start with them in it."
                                color: Theme.dim; font.pixelSize: Theme.fontBodyLarge
                            }
                            Repeater {
                                model: page.current.party || []
                                delegate: Item {
                                    id: member
                                    required property var modelData
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 50
                                    Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.border }
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: Theme.space7
                                        anchors.rightMargin: Theme.space7
                                        spacing: Theme.space5
                                        Avatar { size: 34; label: member.modelData.name; tint: member.modelData.missing ? Theme.dim : Theme.classColor(member.modelData.classId) }
                                        Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: member.modelData.name; color: member.modelData.missing ? Theme.dim : Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium; elide: Text.ElideRight }
                                        Text {
                                            textFormat: Text.PlainText
                                            objectName: "partyNotAllowed"
                                            visible: !member.modelData.missing && (member.modelData.notAllowed || "").length > 0
                                            text: member.modelData.notAllowed || ""
                                            Layout.maximumWidth: 320
                                            color: Theme.gold; font.pixelSize: Theme.fontBody; elide: Text.ElideRight
                                        }
                                        Text {
                                            textFormat: Text.PlainText
                                            objectName: "partyRulesetNotice"
                                            visible: !member.modelData.missing && (member.modelData.notice || "").length > 0
                                            text: member.modelData.notice || ""
                                            Layout.maximumWidth: 320
                                            color: Theme.gold; font.pixelSize: Theme.fontBody; elide: Text.ElideRight
                                        }
                                        Text { textFormat: Text.PlainText; visible: !member.modelData.missing; text: "Level " + member.modelData.level; color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                                        PushButton { visible: !member.modelData.missing; text: "Open"; implicitHeight: 28; onClicked: page.openCharacter(member.modelData.id) }
                                        PushButton { text: "Remove"; implicitHeight: 28; onClicked: campaigns.removeMember(page.current.id, member.modelData.id) }
                                    }
                                }
                            }
                        }
                    }

                    // the fights
                    Rectangle {
                        id: fightsCard
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space16
                        Layout.rightMargin: Theme.space16
                        Layout.preferredHeight: fightsColumn.implicitHeight + 8
                        radius: Theme.radius2xl; color: Qt.rgba(Theme.monsters.r, Theme.monsters.g, Theme.monsters.b, 0.07); border.color: Qt.rgba(Theme.monsters.r, Theme.monsters.g, Theme.monsters.b, 0.45)
                        ColumnLayout {
                            id: fightsColumn
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            spacing: 0
                            GridLayout {
                                Layout.fillWidth: true
                                Layout.margins: Theme.space7
                                columnSpacing: Theme.space4
                                rowSpacing: Theme.space4
                                columns: fightsColumn.width < 680 ? 2 : 3   // the buttons under the heading
                                Rectangle { Layout.preferredWidth: 4; Layout.preferredHeight: 16; radius: Theme.radiusMd; color: Theme.monsters }
                                Label { text: "Prepared fights"; color: Theme.monsters; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.fillWidth: true }
                                Flow {
                                    Layout.columnSpan: fightsColumn.width < 680 ? 2 : 1
                                    Layout.fillWidth: fightsColumn.width < 680
                                    spacing: Theme.space4
                                    PushButton { objectName: "prepareFight"; text: "Prepare a fight…"; implicitHeight: 28; onClicked: prepareFightDialog.openNew(page.current.id) }
                                    PushButton { text: "Save the current fight here"; implicitHeight: 28; onClicked: campaigns.saveCurrentEncounter(page.current.id, "") }
                                    PushButton { text: "Start a fight with this party"; implicitHeight: 28; primary: true; onClicked: page.runAsking("", "a new fight with this party") }
                                }
                            }
                            Label {
                                visible: campaigns.message.length > 0
                                Layout.fillWidth: true
                                Layout.leftMargin: Theme.space7; Layout.rightMargin: Theme.space7; Layout.bottomMargin: Theme.space5
                                text: campaigns.message
                                color: Theme.gold; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                            }
                            Label {
                                visible: (page.current.encounters || []).length === 0
                                Layout.fillWidth: true
                                Layout.margins: Theme.space7
                                Layout.topMargin: 0
                                text: "Nothing saved yet. Prepare a fight from the monster library, or build one in Live play and choose \u201CSave the current fight here\u201D, to keep it with this campaign and run it later."
                                color: Theme.dim; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                            }
                            Label {
                                visible: (page.current.encounters || []).some(e => e.prepared)
                                Layout.fillWidth: true
                                Layout.leftMargin: Theme.space7; Layout.rightMargin: Theme.space7; Layout.bottomMargin: Theme.space3
                                text: "Export writes the fight to a file that this app and the phone app can open."
                                color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap
                            }
                            Repeater {
                                model: page.current.encounters || []
                                delegate: Item {
                                    id: fight
                                    required property var modelData
                                    Layout.fillWidth: true
                                    readonly property bool stacked: width < 560   // the buttons under the name
                                    Layout.preferredHeight: stacked ? 94 : 58
                                    Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.border }
                                    GridLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: Theme.space7
                                        anchors.rightMargin: Theme.space7
                                        columns: fight.stacked ? 1 : 2
                                        columnSpacing: Theme.space5
                                        rowSpacing: 0
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: Theme.space1
                                            Text {
                                                objectName: "fightRowName"
                                                Layout.fillWidth: true; elide: Text.ElideRight
                                                readonly property string fightName: fight.modelData.name   // for tests
                                                text: "⚔  " + fight.modelData.name; textFormat: Text.PlainText; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium
                                            }
                                            Text {
                                                text: fight.modelData.combatants + " combatants" + (fight.modelData.prepared ? " · prepared" : " · round " + fight.modelData.round)
                                                      + (fight.modelData.savedAt.length > 0 ? (fight.modelData.prepared ? " · saved " : " · put aside ") + fight.modelData.savedAt : "")
                                                      + (fight.modelData.notes.length > 0 ? " · " + fight.modelData.notes : "")
                                                textFormat: Text.PlainText; color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody; elide: Text.ElideRight; Layout.fillWidth: true
                                            }
                                        }
                                        Row {
                                            spacing: Theme.space4
                                            PushButton { objectName: "fightRun"; text: "Run"; implicitHeight: 28; primary: true; onClicked: page.runAsking(fight.modelData.id, "“" + fight.modelData.name + "”") }
                                            PushButton { objectName: "fightEdit"; visible: fight.modelData.prepared; text: "Edit"; implicitHeight: 28; onClicked: prepareFightDialog.openEdit(page.current.id, fight.modelData.id, fight.modelData.name, fight.modelData.notes) }
                                            PushButton {
                                                objectName: "fightExport"
                                                visible: fight.modelData.prepared   // the export is a plan; a fight put aside from the tracker is a record of play
                                                text: "Export…"
                                                implicitHeight: 28
                                                onClicked: {
                                                    exportFightDialog.encounterId = fight.modelData.id
                                                    exportFightDialog.selectedFile = fight.modelData.name.replace(/[^A-Za-z0-9 _-]/g, "") + ".json"
                                                    exportFightDialog.open()
                                                }
                                            }
                                            PushButton {
                                                objectName: "fightDelete"
                                                text: "Delete"
                                                implicitHeight: 28
                                                onClicked: {
                                                    const campaignId = page.current.id, fightId = fight.modelData.id
                                                    ask.openFor("Delete the fight “" + fight.modelData.name + "”? This cannot be undone.", "Delete",
                                                                () => campaigns.deleteEncounter(campaignId, fightId))
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // quests (G23): small, structured goals -- separate from the free-text session notes below
                    Rectangle {
                        id: questsCard
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space16
                        Layout.rightMargin: Theme.space16
                        Layout.preferredHeight: questsColumn.implicitHeight + 8
                        radius: Theme.radius2xl; color: Qt.rgba(Theme.monsters.r, Theme.monsters.g, Theme.monsters.b, 0.07); border.color: Qt.rgba(Theme.monsters.r, Theme.monsters.g, Theme.monsters.b, 0.45)
                        ColumnLayout {
                            id: questsColumn
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            spacing: 0
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.margins: Theme.space7
                                spacing: Theme.space4
                                Rectangle { Layout.preferredWidth: 4; Layout.preferredHeight: 16; radius: Theme.radiusMd; color: Theme.monsters }
                                Label { text: "Quests"; color: Theme.monsters; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.fillWidth: true }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.leftMargin: Theme.space7; Layout.rightMargin: Theme.space7; Layout.bottomMargin: Theme.space5
                                spacing: Theme.space4
                                FieldInput {
                                    id: newQuestField
                                    Layout.fillWidth: true; Layout.preferredHeight: 34
                                    placeholderText: "A new quest"; placeholderTextColor: Theme.dim
                                    color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontUi
                                    leftPadding: Theme.space5
                                    background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: newQuestField.activeFocus ? Theme.gold : Theme.border }
                                    onAccepted: { if (text.trim().length > 0) { campaigns.addQuest(page.current.id, text); text = "" } }
                                }
                                PushButton { text: "Add"; implicitHeight: 34; onClicked: { if (newQuestField.text.trim().length > 0) { campaigns.addQuest(page.current.id, newQuestField.text); newQuestField.text = "" } } }
                            }
                            Label {
                                visible: (page.current.quests || []).length === 0
                                Layout.fillWidth: true; Layout.margins: Theme.space7; Layout.topMargin: 0
                                text: "No quests yet."
                                color: Theme.dim; font.pixelSize: Theme.fontBodyLarge
                            }
                            Repeater {
                                model: page.current.quests || []
                                delegate: Item {
                                    id: quest
                                    required property var modelData
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: Math.max(84, questColumn.implicitHeight + 2 * Theme.space4)
                                    Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.border }
                                    ColumnLayout {
                                        id: questColumn
                                        anchors.fill: parent
                                        anchors.leftMargin: Theme.space7; anchors.rightMargin: Theme.space7; anchors.topMargin: Theme.space4; anchors.bottomMargin: Theme.space4
                                        spacing: Theme.space3
                                        GridLayout {
                                            Layout.fillWidth: true
                                            columns: quest.width < 560 ? 2 : 3
                                            columnSpacing: Theme.space4
                                            rowSpacing: Theme.space3
                                            LinkText { Layout.columnSpan: quest.width < 560 ? 2 : 1; objectName: "questTitle"; Layout.fillWidth: true; pages: campaigns.pages; words: quest.modelData.title; font.weight: Font.Medium; wrapMode: Text.Wrap; onOpened: id => page.openPage(id) }
                                            Chips {
                                                value: quest.modelData.status
                                                options: [{ id: "active", label: "Active" }, { id: "completed", label: "Completed" }, { id: "abandoned", label: "Abandoned" }]
                                                onPicked: id => campaigns.updateQuest(page.current.id, quest.modelData.id, quest.modelData.title, id, quest.modelData.notes)
                                            }
                                            PushButton {
                                                objectName: "questRemove"
                                                text: "Remove"
                                                implicitHeight: 28
                                                onClicked: {
                                                    const campaignId = page.current.id, questId = quest.modelData.id
                                                    ask.openFor("Remove the quest “" + quest.modelData.title + "”? This cannot be undone.", "Remove",
                                                                () => campaigns.removeQuest(campaignId, questId))
                                                }
                                            }
                                        }
                                        FieldInput {
                                            Layout.fillWidth: true
                                            text: quest.modelData.notes
                                            placeholderText: "Notes"; placeholderTextColor: Theme.dim
                                            color: Theme.muted; font.pixelSize: Theme.fontBody; font.family: Theme.fontUi
                                            background: null
                                            onEditingFinished: campaigns.updateQuest(page.current.id, quest.modelData.id, quest.modelData.title, quest.modelData.status, text)
                                        }
                                        PageLinks { id: questLinks; Layout.fillWidth: true; pages: campaigns.pages; words: quest.modelData.notes; onOpened: id => page.openPage(id) }
                                    }
                                }
                            }
                            Item { Layout.preferredHeight: 10 }
                        }
                    }

                    // session log (G23): one discrete, timestamped entry at a time -- separate from the free-text notes below
                    Rectangle {
                        id: logCard
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space16
                        Layout.rightMargin: Theme.space16
                        Layout.preferredHeight: logColumn.implicitHeight + 8
                        radius: Theme.radius2xl; color: Qt.rgba(Theme.rules.r, Theme.rules.g, Theme.rules.b, 0.07); border.color: Qt.rgba(Theme.rules.r, Theme.rules.g, Theme.rules.b, 0.45)
                        ColumnLayout {
                            id: logColumn
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            spacing: 0
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.margins: Theme.space7
                                spacing: Theme.space4
                                Rectangle { Layout.preferredWidth: 4; Layout.preferredHeight: 16; radius: Theme.radiusMd; color: Theme.rules }
                                Label { text: "Session log"; color: Theme.rules; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.fillWidth: true }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.leftMargin: Theme.space7; Layout.rightMargin: Theme.space7; Layout.bottomMargin: Theme.space5
                                spacing: Theme.space4
                                Chips { id: logKind; value: "note"; options: [{ id: "note", label: "Note" }, { id: "milestone", label: "Milestone" }]; onPicked: id => value = id }
                                FieldInput {
                                    id: newLogField
                                    Layout.fillWidth: true; Layout.preferredHeight: 34
                                    placeholderText: "What happened"; placeholderTextColor: Theme.dim
                                    color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontUi
                                    leftPadding: Theme.space5
                                    background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: newLogField.activeFocus ? Theme.gold : Theme.border }
                                    onAccepted: { if (text.trim().length > 0) { campaigns.addSessionLogEntry(page.current.id, logKind.value, text); text = "" } }
                                }
                                PushButton { text: "Add"; implicitHeight: 34; onClicked: { if (newLogField.text.trim().length > 0) { campaigns.addSessionLogEntry(page.current.id, logKind.value, newLogField.text); newLogField.text = "" } } }
                            }
                            Label {
                                visible: (page.current.sessionLog || []).length === 0
                                Layout.fillWidth: true; Layout.margins: Theme.space7; Layout.topMargin: 0
                                text: "Nothing logged yet."
                                color: Theme.dim; font.pixelSize: Theme.fontBodyLarge
                            }
                            Repeater {
                                model: page.current.sessionLog || []
                                delegate: Item {
                                    id: entry
                                    required property var modelData
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 50
                                    Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.border }
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: Theme.space7; anchors.rightMargin: Theme.space7
                                        spacing: Theme.space5
                                        Text { textFormat: Text.PlainText; text: entry.modelData.kind === "milestone" ? "★" : "•"; color: Theme.dim; font.pixelSize: Theme.fontEmphasis }
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 0
                                            LinkText { objectName: "logText"; Layout.fillWidth: true; pages: campaigns.pages; words: entry.modelData.text; font.pixelSize: Theme.fontBodyLarge; onOpened: id => page.openPage(id) }
                                            Text { textFormat: Text.PlainText; text: entry.modelData.at; color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel }
                                        }
                                        PushButton {
                                            objectName: "logRemove"
                                            text: "Remove"
                                            implicitHeight: 28
                                            onClicked: {
                                                const campaignId = page.current.id, entryId = entry.modelData.id
                                                ask.openFor("Remove this log entry? This cannot be undone.", "Remove", () => campaigns.removeSessionLogEntry(campaignId, entryId))
                                            }
                                        }
                                    }
                                }
                            }
                            Item { Layout.preferredHeight: 10 }
                        }
                    }

                    // the sessions
                    FieldText {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space16
                        Layout.rightMargin: Theme.space16
                        id: notesField
                        objectName: "campaignNotes"
                        label: "Session notes"
                        multiline: true
                        placeholder: "What happened, what is owed, what the players want next"
                        text: campaigns.selectedNotes
                        onEdited: v => campaigns.setNotes(page.current.id, v)
                    }
                    PageLinks { Layout.fillWidth: true; Layout.leftMargin: Theme.space16; Layout.rightMargin: Theme.space16; pages: campaigns.pages; words: campaigns.selectedNotes; onOpened: id => page.openPage(id) }
                    Item { Layout.preferredHeight: Theme.space8 }
                }

                // nothing picked
                ColumnLayout {
                    visible: !page.has
                    x: (detailScroll.availableWidth - width) / 2
                    y: 140
                    spacing: Theme.space7
                    Text { textFormat: Text.PlainText; Layout.alignment: Qt.AlignHCenter; text: "Run a game from here"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadline }
                    Label {
                        Layout.preferredWidth: 380
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        text: "A campaign keeps the party, the fights you put aside for it, and your notes from each session."
                        color: Theme.muted
                    }
                    PushButton { Layout.alignment: Qt.AlignHCenter; text: "New campaign"; primary: true; onClicked: newDialog.openDialog() }
                }
            }
        }
    }

    // ── dialogs ──────────────────────────────────────────────────────────────────────────────────────────────────────────
    C.Popup {
        id: newDialog
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 400
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        function openDialog() { newName.text = ""; open() }
        function create() { campaigns.createCampaign(newName.text); close() }
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space7
            Text { textFormat: Text.PlainText; text: "New campaign"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
            FieldText { id: newName; Layout.fillWidth: true; label: "Name"; placeholder: "The Cinder Road"; onEdited: v => text = v }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: newDialog.close() }
                PushButton { Layout.fillWidth: true; text: "Create"; primary: true; onClicked: newDialog.create() }
            }
        }
    }

    C.Popup {
        id: partyDialog
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 420
        height: 420
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        property var available: []
        function openDialog() { available = campaigns.availableCharacters(page.current.id); open() }
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space6
            Text { textFormat: Text.PlainText; text: "Add a character"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
            Label { visible: partyDialog.available.length === 0; text: "Every character kept on this computer is in the party already."; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: Theme.space3
                model: partyDialog.available
                delegate: Rectangle {
                    id: option
                    required property var modelData
                    width: ListView.view.width
                    height: 48
                    radius: Theme.radiusLg
                    color: Theme.surface
                    border.color: Theme.surface
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.space6
                        anchors.rightMargin: Theme.space4
                        Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: option.modelData.name + "  ·  level " + option.modelData.level + (option.modelData.notice.length > 0 ? "  ·  " + option.modelData.notice : ""); color: option.modelData.notice.length > 0 ? Theme.gold : Theme.text; font.family: Theme.fontUi; font.pixelSize: option.modelData.notice.length > 0 ? Theme.fontBody : Theme.fontEmphasis; elide: Text.ElideRight }
                        PushButton {
                            objectName: "addToParty_" + option.modelData.id
                            text: "Add"; implicitHeight: 30
                            onClicked: { campaigns.addMember(page.current.id, option.modelData.id); partyDialog.available = campaigns.availableCharacters(page.current.id) }
                        }
                    }
                }
            }
            PushButton { Layout.alignment: Qt.AlignRight; text: "Done"; primary: true; onClicked: partyDialog.close() }
        }
    }

    C.Popup {
        id: deleteDialog
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 400
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space7
            Text { textFormat: Text.PlainText; text: "Delete this campaign?"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
            Label { Layout.fillWidth: true; text: "Its pages, its notes and the fights put aside in it go with it. The characters themselves are not touched."; color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { Layout.fillWidth: true; text: "Keep it"; onClicked: deleteDialog.close() }
                PushButton { Layout.fillWidth: true; text: "Delete"; primary: true; onClicked: { campaigns.deleteCampaign(page.current.id); deleteDialog.close() } }
            }
        }
    }
}
