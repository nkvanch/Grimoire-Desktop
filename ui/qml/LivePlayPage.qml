import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import QtQuick.Dialogs
import Grimoire

// Live play: the DM's side (the fight in initiative order, the one picked in detail, what has happened), kept on this computer, and
// the room: opened here for players to join from their phones or computers, or joined as a player.
Item {
    id: page
    objectName: "livePlayPage"
    property var campaigns                                   // the window's campaign book (CampaignViewModel)
    readonly property var roomCampaigns: roomTools.campaignsBackend   // for tests
    EncounterViewModel { id: enc }
    property alias fight: enc          // for the campaign's board
    property var table: null           // the TableScreen
    AddCustomFeatureDialog { id: rulingDialog; ruling: true; character: enc }
    // the character this device plays when joining someone else's room (G21 part 2a) -- a backend with no other
    // context needed, independent of whatever character happens to be open elsewhere in the app
    CharacterViewModel { id: joinCharacter; campaigns: page.campaigns }
    FileDialog {
        id: openPrepDialog
        title: "Open a session prep"
        nameFilters: ["Session prep (*.grimoire-prep)", "All files (*)"]
        onAccepted: { const why = RoomClientService.openPrepFile(selectedFile); page.prepNote = why.length > 0 ? why : RoomClientService.prepProblem.length > 0 ? "" : "Kept." }
    }
    property string prepNote: ""
    C.Menu {
        id: sendPrepMenu
        property string target: ""
        property string nickname: ""
        function openFor(id, name) { target = id; nickname = name; popup() }
        function send(view) {
            const campaignId = RoomService.campaign.campaignId || ""
            if (campaignId.length === 0 || !page.campaigns) { page.prepNote = "Link a campaign to the room first: the prep is that campaign's."; return }
            const why = RoomService.sendPrep(target, page.campaigns.prepEnvelope(campaignId, view, "the DM"))
            page.prepNote = why.length > 0 ? why : "Session prep sent to " + nickname + " (" + view + ")."
        }
        C.MenuItem { objectName: "sendPrepFull"; text: "Full: they can read it now"; onTriggered: sendPrepMenu.send("full") }
        C.MenuItem { objectName: "sendPrepBlocked"; text: "Blocked: locked until they are this campaign's DM"; onTriggered: sendPrepMenu.send("blocked") }
    }
    // a DM's accepted change that could not be applied to the attached character: said, not dropped (found 2026-11-16)
    property string acceptedChangeError: ""
    property string acceptedChangeReminder: ""   // what an accepted hit leaves to do: the concentration save
    function applyAccepted(accepted) {
        const failed = []
        const reminders = []
        for (const a of accepted) {
            const result = joinCharacter.play.applyRequestedChanges(a.changes)
            if (result.reminder) reminders.push(result.reminder)
            if (!result.ok) failed.push(result.error || "A change the DM accepted could not be applied.")
        }
        if (accepted.length > 0) acceptedChangeError = failed.join(" ")
        if (reminders.length > 0) acceptedChangeReminder = reminders.join(". ")   // stays until it is dismissed: the save is still owed
    }
    property bool reportedCharacter: false
    property string reportedPolicy: ""   // the room's campaign rules the last report was made against
    // a narrow window (or a large display scale): slimmer side panes and shorter button labels
    readonly property bool narrow: width < 1180
    readonly property bool tight: width < 960      // at the smallest window the fighter in the middle needs what the side panes can spare

    property string selectedId: ""
    property string rechargeNote: ""   // what the last "Roll d6" said
    property string hostRole: "host+dm"   // G22: the role this device starts the room with
    property string roomMode: "host"      // G21 part 1: "host" (run a fight here) or "join" (someone else's room, read-only)
    property string selectedJoinCharacterId: ""   // G21 part 2a: "" plays no character (the part-1 read-only seat)
    // G21 part 2b -- counter-proposing a DM's change request ("Modify"): the one request currently being edited
    // (its own id, or "" when none is), and the amounts being edited, index-aligned with that request's own
    // originalChanges (only meaningful at a numeric-kind index -- mirrors app/live/player.tsx's ModifyEditor)
    property string modifyingRequestId: ""
    property var modifyAmounts: []
    function openModify(request) {
        page.modifyingRequestId = request.id
        page.modifyAmounts = request.originalChanges.map(c => String(page.changeAmountOf(c)))
    }
    function closeModify() { page.modifyingRequestId = ""; page.modifyAmounts = [] }
    function setModifyAmount(i, text) {
        const next = page.modifyAmounts.slice()
        next[i] = text
        page.modifyAmounts = next
    }
    function submitModify(request) {
        const changes = request.originalChanges.map((c, i) => page.isNumericChange(c) ? page.withAmount(c, parseInt(page.modifyAmounts[i], 10) || 0) : c)
        RoomClientService.respondModify(request.id, changes, request.stale)
        page.closeModify()
    }
    // a Reward's own "modify" is a free-text counter-note (RewardKind has nothing numeric to edit the way a
    // ChangeRequest does) -- just which reward's note box is open right now
    property string modifyingRewardId: ""
    property bool personaEditing: false
    function openPersonaEditor() {
        const p = RoomClientService.persona
        const base = (p && p.enabled) ? p : { name: joinCharacter.name, hp: joinCharacter.hp, maxHp: joinCharacter.maxHp, ac: joinCharacter.armorClass }
        roomJoining.personaNameField.text = base.name || ""
        roomJoining.personaHpField.text = String(base.hp || 0)
        roomJoining.personaMaxHpField.text = String(base.maxHp || 0)
        roomJoining.personaAcField.text = String(base.ac || 0)
        page.personaEditing = true
    }
    property bool suggestOpen: false
    // ports src/session/roles.ts's describeChange/signed/formatContentId and app/live/player.tsx's
    // isNumericChange/amountOf (as changeAmountOf, to not collide with this page's existing field-reading amountOf
    // helper below)/withAmount -- the display + edit logic for a CharacterChange, shared by the DM-
    // request label/Modify editor and the resolved-request history below
    function signed(n) { return n >= 0 ? ("+" + n) : String(n) }
    function formatContentId(id) {
        return (id || "").split(/[-_]/).map(w => w.charAt(0).toUpperCase() + w.slice(1)).join(" ")
    }
    function describeChange(c) {
        switch (c.kind) {
            case "exhaustion": return "Exhaustion " + page.signed(c.delta)
            case "max_hp": return "Max HP " + page.signed(c.delta)
            case "ability": return (c.ability || "").toUpperCase() + " " + page.signed(c.delta)
            case "hp": return c.delta < 0 ? ((-c.delta) + " damage") : ("Heal " + c.delta)
            case "temp_hp": return c.amount + " temp HP"
            case "condition_add": return "Add condition: " + page.formatContentId(c.conditionId)
            case "condition_remove": return "Remove condition: " + page.formatContentId(c.conditionId)
            case "concentration_break": return "Break concentration"
            case "stabilize": return "Stabilize"
            case "heroic_inspiration": return "Heroic Inspiration"
            default: return c.kind || ""
        }
    }
    function describeChanges(changes) { return (changes || []).map(c => page.describeChange(c)).join(", ") }
    function isNumericChange(c) { return ["exhaustion", "max_hp", "ability", "hp", "temp_hp"].indexOf(c.kind) >= 0 }
    function changeAmountOf(c) { return page.isNumericChange(c) ? (c.kind === "temp_hp" ? c.amount : c.delta) : 0 }
    function withAmount(c, n) {
        if (!page.isNumericChange(c)) return c
        const next = Object.assign({}, c)
        if (c.kind === "temp_hp") next.amount = n; else next.delta = n
        return next
    }
    readonly property var selected: {
        for (const c of enc.combatants) if (c.id === selectedId) return c
        return null
    }
    readonly property bool started: enc.activeId.length > 0

    // keep a valid selection: the one in play, else the first
    function ensureSelection() {
        if (selected !== null) return
        selectedId = enc.activeId.length > 0 ? enc.activeId : (enc.combatants.length > 0 ? enc.combatants[0].id : "")
    }
    Connections { target: enc; function onChanged() { page.ensureSelection() } }
    onSelectedIdChanged: rechargeNote = ""
    Component.onCompleted: ensureSelection()

    function amountOf(field) {
        const n = parseInt(field.text)
        return isNaN(n) ? 0 : n
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // title, whose turn it is, and what the DM does most
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.max(88, titleBlock.implicitHeight + Theme.space6)
            color: "transparent"
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.space14
                anchors.rightMargin: Theme.space14
                spacing: Theme.space6
                ColumnLayout {
                    id: titleBlock
                    spacing: Theme.space1
                    Layout.fillWidth: true
                    Layout.minimumWidth: 120
                    Layout.maximumWidth: 420
                    Label { text: page.tight ? "The fight and the room" : "The fight and the room (click the name to change it)"; color: Theme.muted; font.pixelSize: Theme.fontBody }
                    FieldInput {
                        id: titleField
                        Layout.fillWidth: true
                        Layout.preferredWidth: 420
                        text: enc.name
                        color: Theme.text
                        font.family: Theme.fontSerif
                        font.pixelSize: Theme.fontHeadlineLarge
                        font.weight: Font.DemiBold
                        padding: 0
                        selectByMouse: true
                        background: null
                        onEditingFinished: enc.name = text
                    }
                    Label {
                        objectName: "fightLine"
                        Layout.fillWidth: true
                        text: enc.combatants.length === 0 ? "No one in the fight yet"
                              : (page.started ? "Round " + enc.round + " · " + enc.activeName + "'s turn · " : "Not started · ") + enc.combatants.length + " combatants"
                        color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                }
                Item { Layout.fillWidth: true }
                PushButton { text: page.narrow ? "Add" : "Add combatants"; onClicked: addDialog.openDialog() }
                PushButton { text: page.narrow ? "Initiative" : "Roll initiative"; enabled: enc.combatants.length > 0; onClicked: enc.rollInitiative(page.started) }
                PushButton { text: "Secret roll"; onClicked: hiddenDialog.openDialog() }
                PushButton { objectName: "liveTable"; text: page.table && page.table.visible ? (page.narrow ? "Close table" : "Close table screen") : (page.narrow ? "Table" : "Table screen"); onClicked: page.table.visible ? page.table.close() : page.table.start() }
                PushButton {
                    objectName: "dmRulingButton"
                    text: "DM ruling"
                    enabled: enc.rulingTargetCount > 0
                    onClicked: { rulingDialog.targetChoices = enc.rulingTargets(); rulingDialog.openDialog() }
                }
                PushButton { text: page.started ? "Next turn" : "Start the fight"; primary: true; enabled: enc.combatants.length > 0; onClicked: enc.nextTurn() }
            }
        }

        // a DM's accepted change that could not be applied, or leaves a save to make: across the page, under the header, whatever part of the page is showing; Dismiss clears it
        RowLayout {
            visible: page.acceptedChangeError.length > 0 || page.acceptedChangeReminder.length > 0
            Layout.fillWidth: true
            Layout.leftMargin: Theme.space14
            Layout.rightMargin: Theme.space14
            Layout.topMargin: Theme.space4
            spacing: Theme.space5
            Label {
                objectName: "acceptedChangeError"
                Layout.fillWidth: true
                text: [page.acceptedChangeError, page.acceptedChangeReminder].filter(t => t.length > 0).join(" ")
                color: page.acceptedChangeError.length > 0 ? Theme.red : Theme.text; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
            PushButton { text: "Dismiss"; implicitHeight: 28; onClicked: { page.acceptedChangeError = ""; page.acceptedChangeReminder = "" } }
        }
        // reinforcements still waiting: they join with their own initiative when the DM says. Across the page, so a fight whose monsters are all in waves
        // (nobody in the order yet) can still be deployed
        Rectangle {
            objectName: "wavesCard"
            visible: enc.waves.length > 0
            Layout.fillWidth: true
            Layout.leftMargin: Theme.space9
            Layout.rightMargin: Theme.space9
            Layout.bottomMargin: Theme.space4
            Layout.preferredHeight: wavesColumn.implicitHeight + 8
            radius: Theme.radiusXl; color: Theme.surface; border.color: Theme.surface
            ColumnLayout {
                id: wavesColumn
                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                spacing: 0
                SectionTitle { text: "Reinforcements"; Layout.margins: Theme.space7; Layout.bottomMargin: Theme.space4 }
                Repeater {
                    model: enc.waves
                    delegate: Item {
                        id: waveRow
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredHeight: 52
                        Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.border }
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.space7
                            anchors.rightMargin: Theme.space7
                            spacing: Theme.space5
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: Theme.space1
                                Text { text: waveRow.modelData.name; textFormat: Text.PlainText; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium; Layout.fillWidth: true; elide: Text.ElideRight }
                                Text { text: waveRow.modelData.when + (waveRow.modelData.monsters.length > 0 ? "  \u00b7  " + waveRow.modelData.monsters : ""); textFormat: Text.PlainText; color: waveRow.modelData.due ? Theme.gold : Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; elide: Text.ElideRight }
                            }
                            PushButton { objectName: "waveDeploy"; text: "Deploy"; primary: waveRow.modelData.due; implicitHeight: 30; onClicked: enc.deployWave(waveRow.modelData.id) }
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // the order
            Rectangle {
                Layout.preferredWidth: page.tight ? 220 : page.narrow ? 270 : 340
                Layout.fillHeight: true
                color: "transparent"
                Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.border }
                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space9
                        Layout.rightMargin: Theme.space7
                        Layout.topMargin: Theme.space8
                        Layout.bottomMargin: Theme.space5
                        SectionTitle { text: "Initiative"; Layout.fillWidth: true }
                        PushButton { visible: enc.combatants.length > 0; text: "Clear"; implicitHeight: 26; onClicked: clearDialog.open() }
                    }
                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        model: enc.combatants
                        delegate: Rectangle {
                            id: row
                            required property var modelData
                            readonly property bool picked: modelData.id === page.selectedId
                            width: ListView.view.width
                            height: 58
                            readonly property bool stacked: width < 300   // the numbers under the name, or no room is left for the name
                            color: modelData.now ? Theme.goldWash : (picked ? Theme.surfaceHigh : (area.containsMouse ? Qt.alpha(Theme.text, 0.025) : "transparent"))
                            opacity: modelData.down && modelData.kind === "monster" ? 0.55 : 1
                            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
                            Rectangle { visible: row.modelData.now; width: 3; height: parent.height; color: Theme.gold }
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Theme.space7
                                anchors.rightMargin: Theme.space7
                                spacing: Theme.space6
                                Text { textFormat: Text.PlainText; Layout.preferredWidth: 28; text: row.modelData.initiative; color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
                                Rectangle {
                                    Layout.preferredWidth: 34; Layout.preferredHeight: 34; radius: Theme.radiusFull
                                    color: Theme.onPage(row.modelData.tint)
                                    Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: row.modelData.mono; color: Theme.inkOnAccent; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.DemiBold }
                                    // a monster's picture, when its record has one, in place of the initials
                                    Image {
                                        objectName: "trackerPicture"
                                        anchors.fill: parent
                                        visible: (row.modelData.imageUri || "").length > 0
                                        source: row.modelData.imageUri || ""
                                        sourceSize.width: 68; sourceSize.height: 68
                                        fillMode: Image.PreserveAspectCrop
                                        Accessible.ignored: true
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: row.stacked ? Theme.hairline : Theme.space3
                                    Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: row.modelData.name; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium; elide: Text.ElideRight }
                                    RowLayout {
                                        spacing: Theme.space4
                                        Rectangle {
                                            Layout.fillWidth: true; Layout.maximumWidth: 130; Layout.preferredHeight: 6; radius: Theme.radiusMd; color: Theme.surfaceHigh
                                            Rectangle { width: parent.width * row.modelData.hpPct / 100; height: parent.height; radius: Theme.radiusSm; color: Theme.onPage(row.modelData.barColor) }
                                        }
                                        Text { visible: row.stacked; textFormat: Text.PlainText; text: row.modelData.hpText; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                                    }
                                    Label { visible: row.stacked && text.length > 0; Layout.fillWidth: true; text: row.modelData.flag; color: row.modelData.down ? Theme.red : Theme.dim; font.pixelSize: Theme.fontLabel }
                                }
                                ColumnLayout {
                                    visible: !row.stacked
                                    spacing: Theme.space1
                                    Text { textFormat: Text.PlainText; Layout.alignment: Qt.AlignRight; text: row.modelData.hpText; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
                                    Text { textFormat: Text.PlainText; Layout.alignment: Qt.AlignRight; text: row.modelData.flag; color: row.modelData.down ? Theme.red : Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel
                                           elide: Text.ElideRight; Layout.maximumWidth: 100 }
                                }
                            }
                            Tappable { id: area; anchors.fill: parent; hoverEnabled: true; name: row.modelData.name; checkable: true; checked: page.selectedId === row.modelData.id; onClicked: page.selectedId = row.modelData.id }
                        }
                        Label {
                            visible: enc.combatants.length === 0
                            anchors.centerIn: parent
                            width: parent.width - 48
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            text: "Add monsters from the library and the characters kept on this computer."
                            color: Theme.dim
                        }
                    }
                }
            }

            // the one picked
            LivePlayCombatantDetail {
                id: centerScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                enc: enc
                page: page
            }

            // what has happened
            Rectangle {
                Layout.preferredWidth: page.tight ? 230 : page.narrow ? 270 : 320
                Layout.fillHeight: true
                color: Theme.rail
                Rectangle { anchors.left: parent.left; width: 1; height: parent.height; color: Theme.border }
                ColumnLayout {
                    id: roomPane
                    anchors.fill: parent
                    anchors.leftMargin: Theme.hairline
                    spacing: 0
                    // the room: players join this fight from the phone app with a code. It scrolls when it is taller than the pane, and leaves the log some room
                    C.ScrollView {
                        id: roomScroll
                        objectName: "roomScroll"
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(contentHeight, roomPane.height - 160)
                        contentWidth: availableWidth
                        contentHeight: roomColumn.implicitHeight + 24 + Theme.space6 * 2
                        clip: true
                        C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff
                        Rectangle {
                            x: Theme.space6; y: Theme.space6
                            width: roomScroll.availableWidth - Theme.space6 * 2
                            height: roomColumn.implicitHeight + 24
                            radius: Theme.radiusXl
                            color: Theme.surface
                            border.color: RoomService.running ? Theme.goldDim : Theme.surface
                            ColumnLayout {
                                id: roomColumn
                                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                                anchors.margins: Theme.space6
                                spacing: Theme.space4
                                RowLayout {
                                    Layout.fillWidth: true
                                    SectionTitle { text: "Room"; Layout.fillWidth: true }
                                    Rectangle {
                                        // a join that stops says why in a whole sentence, which is written in full further down: here it is cut short, or this
                                        // small mark would push the whole panel out of the window
                                        Layout.preferredHeight: 22; Layout.preferredWidth: Math.min(roomState.implicitWidth + 18, roomColumn.width * 0.6); radius: Theme.radiusMd
                                        color: Theme.surfaceHigh; border.color: Theme.border
                                        Text {
                                            textFormat: Text.PlainText
                                            id: roomState; anchors.centerIn: parent; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel
                                            width: Math.min(implicitWidth, parent.width - 18); elide: Text.ElideRight
                                            color: page.roomMode === "join" ? (RoomClientService.connected ? Theme.green : Theme.dim)
                                                                             : (RoomService.running ? Theme.green : Theme.dim)
                                            text: page.roomMode === "join" ? RoomClientService.status
                                                                            : (RoomService.running ? RoomService.connected + " connected" : "Closed")
                                        }
                                    }
                                }
                                // LIVE-TRUST-001: said where a room is opened or joined, and kept until the live protocol authenticates participants and protects what it sends
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: trustNotice.implicitHeight + 16
                                    radius: Theme.radiusLg
                                    color: Theme.surfaceHigh
                                    Label {
                                        id: trustNotice
                                        objectName: "trustNotice"
                                        anchors.left: parent.left; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                                        anchors.margins: Theme.space5
                                        text: "Live play is for networks you trust, such as your own table's Wi-Fi or a phone's hotspot. A room's code is the host's address: anyone on the same network can find the room, see who is in it and join as a player. Connections between this app and the phone app are protected; an older copy of the app that cannot protect its connection is not, and what it sends is not encrypted."
                                        color: Theme.text; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                    }
                                }
                                // run a fight here, or watch someone else's (G21 part 1: read-only -- no acting yet)
                                Chips {
                                    Layout.fillWidth: true
                                    options: [{ id: "host", label: "Run a fight here" }, { id: "join", label: "Join a room" }]
                                    value: page.roomMode
                                    onPicked: id => page.roomMode = id
                                }

                                // ── hosting ──
                                LivePlayRoomHosting {
                                    Layout.fillWidth: true
                                    enc: enc
                                    endDialog: endDialog
                                    page: page
                                    roomTools: roomTools
                                    sendPrepMenu: sendPrepMenu
                                }

                                // ── joining (G21): part 1 is read-only; part 2a attaches a character and answers DM requests;
                                // part 2b adds Modify, a Public Persona, rewards and rule suggestions ──
                                LivePlayRoomJoining {
                                    id: roomJoining
                                    Layout.fillWidth: true
                                    joinCharacter: joinCharacter
                                    openPrepDialog: openPrepDialog
                                    page: page
                                }
                            }
                        }
                    }

                    SectionTitle { text: "Combat log"; Layout.margins: Theme.space8; Layout.bottomMargin: Theme.space4 }
                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        model: enc.log
                        delegate: Item {
                            id: logRow
                            required property var modelData
                            width: ListView.view.width
                            height: logColumn.implicitHeight + 20
                            Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.border }
                            Column {
                                id: logColumn
                                anchors.left: parent.left; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                                anchors.leftMargin: Theme.space8; anchors.rightMargin: Theme.space8
                                spacing: Theme.space1
                                Text { textFormat: Text.PlainText; width: parent.width; text: logRow.modelData.text; color: logRow.modelData.hidden ? Theme.gold : Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap }
                                Text { textFormat: Text.PlainText; text: "Round " + logRow.modelData.round + (logRow.modelData.hidden ? " · only you see this" : ""); color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel }
                            }
                        }
                        Label { visible: enc.log.length === 0; anchors.centerIn: parent; text: "Nothing yet."; color: Theme.dim }
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 28
            color: Theme.chrome
            Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.border }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.space8
                anchors.rightMargin: Theme.space8
                Label { text: RoomService.running ? "Room " + RoomService.roomCode : "Run from this computer"; color: Theme.dim; font.pixelSize: Theme.fontBody }
                Item { Layout.fillWidth: true }
                Label { text: enc.message.length > 0 ? enc.message : (RoomService.running ? "The room is open on this network. Players see only what you let them: how hurt a monster is, not its numbers." : "The fight is kept here between sessions."); color: enc.message.length > 0 ? Theme.gold : Theme.dim; font.pixelSize: Theme.fontBody }
            }
        }
    }

    // ── the effect over an area: who it reaches ──────────────────────────────────────────────────────────────────────────
    property int areaVersion: 0
    function areaTargets() {
        const out = []
        for (let i = 0; i < centerScroll.areaRows.count; ++i) {
            const row = centerScroll.areaRows.itemAt(i)
            if (row && row.mode !== "none") out.push({ id: row.modelData.id, saved: row.mode === "save" })
        }
        return out
    }
    function areaPreviewFor(id) {
        const amount = amountOf(centerScroll.areaAmount)
        if (amount <= 0) return null
        const targets = areaTargets()
        if (targets.length === 0) return null
        const rows = enc.previewArea(amount, centerScroll.areaHalf.checked, targets)
        for (const r of rows) if (r.id === id) return r
        return null
    }
    function resetArea() {
        for (let i = 0; i < centerScroll.areaRows.count; ++i) {
            const row = centerScroll.areaRows.itemAt(i)
            if (row) row.mode = "none"
        }
        areaVersion++
    }

    // ── adding to the fight ──────────────────────────────────────────────────────────────────────────────────────────────
    AddCombatantsDialog {
        id: addDialog
        enc: enc
        rulesetId: (RoomService.running && !!RoomService.campaign.campaignId ? RoomService.campaign : page.campaigns && page.campaigns.selected.rules || {}).rulesetId || enc.rulesetId
    }

    // ── a check only the DM sees ─────────────────────────────────────────────────────────────────────────────────────────
    SecretRollDialog { id: hiddenDialog; enc: enc }

    // ── starting over ────────────────────────────────────────────────────────────────────────────────────────────────────
    C.Popup {
        id: clearDialog
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 380
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space7
            Text { textFormat: Text.PlainText; text: "Clear the encounter?"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
            Label { Layout.fillWidth: true; text: "Everyone is removed and the log is emptied. Your characters themselves are not touched."; color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { Layout.fillWidth: true; text: "Keep it"; onClicked: clearDialog.close() }
                PushButton { Layout.fillWidth: true; text: "Clear"; primary: true; onClicked: { enc.clearEncounter(); clearDialog.close() } }
            }
        }
    }

    RoomTools { id: roomTools; campaignsBackend: page.campaigns }

    C.Popup {
        id: endDialog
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
            Text { textFormat: Text.PlainText; text: "End the session?"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
            Label { Layout.fillWidth: true; text: "Players are told it is over and the room stops taking changes. Starting a new room afterwards begins fresh."; color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { Layout.fillWidth: true; text: "Keep going"; onClicked: endDialog.close() }
                PushButton { Layout.fillWidth: true; text: "End it"; primary: true; onClicked: { RoomService.endSession(); endDialog.close() } }
            }
        }
    }
}
