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
    AddCustomFeatureDialog { id: rulingDialog; ruling: true; character: enc }
    // the character this device plays when joining someone else's room (G21 part 2a) -- a backend with no other
    // context needed, independent of whatever character happens to be open elsewhere in the app
    CharacterViewModel { id: joinCharacter; campaigns: page.campaigns }
    FileDialog {
        id: openPrepDialog
        title: "Open a session prep"
        nameFilters: ["Session prep (*.grimoire-prep)", "All files (*)"]
        onAccepted: { const why = RoomClientService.openPrepFile(selectedFile); page.prepNote = why.length > 0 ? why : "Kept." }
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
    function applyAccepted(accepted) {
        const failed = []
        for (const a of accepted) {
            const result = joinCharacter.applyRequestedChanges(a.changes)
            if (!result.ok) failed.push(result.error || "A change the DM accepted could not be applied.")
        }
        if (accepted.length > 0) acceptedChangeError = failed.join(" ")
    }
    property bool reportedCharacter: false
    property string reportedPolicy: ""   // the room's campaign rules the last report was made against
    // a narrow window (or a large display scale): slimmer side panes and shorter button labels
    readonly property bool narrow: width < 1180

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
        personaNameField.text = base.name || ""
        personaHpField.text = String(base.hp || 0)
        personaMaxHpField.text = String(base.maxHp || 0)
        personaAcField.text = String(base.ac || 0)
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
            Layout.preferredHeight: 88
            color: "transparent"
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.space14
                anchors.rightMargin: Theme.space14
                spacing: Theme.space6
                ColumnLayout {
                    spacing: Theme.space1
                    Layout.fillWidth: true
                    Layout.minimumWidth: 120
                    Layout.maximumWidth: 420
                    Label { text: "LIVE PLAY  \u00b7  the fight and the room (click the name to change it)"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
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
                        text: enc.combatants.length === 0 ? "No one in the fight yet"
                              : (page.started ? "Round " + enc.round + " · " + enc.activeName + "'s turn · " : "Not started · ") + enc.combatants.length + " combatants"
                        color: Theme.muted; font.pixelSize: Theme.fontBodyLarge
                    }
                }
                Item { Layout.fillWidth: true }
                PushButton { text: page.narrow ? "Add" : "Add combatants"; onClicked: addDialog.openDialog() }
                PushButton { text: page.narrow ? "Initiative" : "Roll initiative"; enabled: enc.combatants.length > 0; onClicked: enc.rollInitiative(page.started) }
                PushButton { text: "Secret roll"; onClicked: hiddenDialog.openDialog() }
                PushButton {
                    objectName: "dmRulingButton"
                    text: "DM ruling"
                    enabled: enc.rulingTargetCount > 0
                    onClicked: { rulingDialog.targetChoices = enc.rulingTargets(); rulingDialog.openDialog() }
                }
                PushButton { text: page.started ? "Next turn" : "Start the fight"; primary: true; enabled: enc.combatants.length > 0; onClicked: enc.nextTurn() }
            }
        }

        // a DM's accepted change that could not be applied: across the page, under the header, whatever part of the page is showing; Dismiss clears it
        RowLayout {
            visible: page.acceptedChangeError.length > 0
            Layout.fillWidth: true
            Layout.leftMargin: Theme.space14
            Layout.rightMargin: Theme.space14
            Layout.topMargin: Theme.space4
            spacing: Theme.space5
            Label {
                objectName: "acceptedChangeError"
                Layout.fillWidth: true
                text: page.acceptedChangeError
                color: Theme.red; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
            PushButton { text: "Dismiss"; implicitHeight: 28; onClicked: page.acceptedChangeError = "" }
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
            radius: Theme.radiusXl; color: Theme.surface; border.color: Theme.border
            ColumnLayout {
                id: wavesColumn
                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                spacing: 0
                Label { text: "REINFORCEMENTS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.margins: Theme.space7; Layout.bottomMargin: Theme.space4 }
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
                Layout.preferredWidth: page.narrow ? 270 : 340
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
                        Label { text: "INITIATIVE"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.fillWidth: true }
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
                            color: modelData.now ? Theme.goldWash : (picked ? Theme.surfaceHigh : (area.containsMouse ? Qt.rgba(1, 1, 1, 0.025) : "transparent"))
                            opacity: modelData.down && modelData.kind === "monster" ? 0.55 : 1
                            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
                            Rectangle { visible: row.modelData.now; width: 3; height: parent.height; color: Theme.gold }
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Theme.space7
                                anchors.rightMargin: Theme.space7
                                spacing: Theme.space6
                                Text { Layout.preferredWidth: 28; text: row.modelData.initiative; color: Theme.dim; font.family: Theme.fontMono; font.pixelSize: Theme.fontBodyLarge }
                                Rectangle {
                                    Layout.preferredWidth: 34; Layout.preferredHeight: 34; radius: Theme.radiusFull
                                    color: row.modelData.tint
                                    Text { anchors.centerIn: parent; text: row.modelData.mono; color: Theme.inkOnAccent; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.DemiBold }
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
                                    spacing: Theme.space3
                                    Text { Layout.fillWidth: true; text: row.modelData.name; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium; elide: Text.ElideRight }
                                    Rectangle {
                                        Layout.fillWidth: true; Layout.maximumWidth: 130; Layout.preferredHeight: 6; radius: Theme.radiusFull; color: Theme.surfaceHigh
                                        Rectangle { width: parent.width * row.modelData.hpPct / 100; height: parent.height; radius: Theme.radiusSm; color: row.modelData.barColor }
                                    }
                                }
                                ColumnLayout {
                                    spacing: Theme.space1
                                    Text { Layout.alignment: Qt.AlignRight; text: row.modelData.hpText; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontBodyLarge }
                                    Text { Layout.alignment: Qt.AlignRight; text: row.modelData.flag; color: row.modelData.down ? Theme.red : Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel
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
            C.ScrollView {
                id: centerScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: availableWidth
                clip: true
                C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

                ColumnLayout {
                    width: centerScroll.availableWidth
                    spacing: Theme.space8
                    visible: page.selected !== null

                    Item { Layout.preferredHeight: 6 }

                    // who
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space14
                        Layout.rightMargin: Theme.space14
                        spacing: Theme.space8
                        Rectangle {
                            Layout.preferredWidth: 56; Layout.preferredHeight: 56; radius: Theme.radiusFull
                            color: page.selected ? page.selected.tint : "transparent"
                            Text { anchors.centerIn: parent; text: page.selected ? page.selected.mono : ""; color: Theme.inkOnAccent; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space2
                            Text { text: page.selected ? page.selected.name : ""; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontDisplay; font.weight: Font.DemiBold; elide: Text.ElideRight; Layout.fillWidth: true }
                            Label {
                                text: page.selected ? page.selected.info + (page.selected.kind === "monster" && page.selected.hideHp ? " · Hidden from players: exact HP" : "") : ""
                                color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                            }
                        }
                        Rectangle {
                            Layout.preferredWidth: 110; Layout.preferredHeight: 64; radius: Theme.radiusXl; color: Theme.surface; border.color: Theme.border
                            Column {
                                anchors.centerIn: parent
                                spacing: Theme.space1
                                Label { anchors.horizontalCenter: parent.horizontalCenter; text: "HP"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: page.selected ? page.selected.hp + " / " + page.selected.maxHp : ""; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontTitleLarge }
                            }
                        }
                        Rectangle {
                            Layout.preferredWidth: 76; Layout.preferredHeight: 64; radius: Theme.radiusXl; color: Theme.surface; border.color: Theme.border
                            Column {
                                anchors.centerIn: parent
                                spacing: Theme.space1
                                Label { anchors.horizontalCenter: parent.horizontalCenter; text: "AC"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: page.selected ? page.selected.ac : ""; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontTitleLarge }
                            }
                        }
                    }

                    // hit points, initiative, conditions
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space14
                        Layout.rightMargin: Theme.space14
                        Layout.preferredHeight: hpColumn.implicitHeight + 28
                        radius: Theme.radiusXl; color: Theme.surface; border.color: Theme.border
                        ColumnLayout {
                            id: hpColumn
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: Theme.space7
                            spacing: Theme.space6
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.space5
                                FieldInput {
                                    id: amountField
                                    Layout.preferredWidth: 90; Layout.preferredHeight: 38
                                    placeholderText: "Amount"; placeholderTextColor: Theme.dim
                                    color: Theme.text; font.pixelSize: Theme.fontEmphasis; font.family: Theme.fontMono
                                    inputMethodHints: Qt.ImhDigitsOnly
                                    validator: IntValidator { bottom: 0; top: 9999 }
                                    leftPadding: Theme.space6
                                    background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: amountField.activeFocus ? Theme.gold : Theme.border }
                                }
                                FieldInput {
                                    id: typeField
                                    Layout.preferredWidth: 120; Layout.preferredHeight: 38
                                    placeholderText: "Damage type"; placeholderTextColor: Theme.dim
                                    color: Theme.text; font.pixelSize: Theme.fontEmphasis; font.family: Theme.fontUi
                                    leftPadding: Theme.space6
                                    background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: typeField.activeFocus ? Theme.gold : Theme.border }
                                }
                                PushButton { text: "Damage"; enabled: page.selected !== null && page.amountOf(amountField) > 0
                                             onClicked: { enc.damage(page.selectedId, page.amountOf(amountField), typeField.text.trim()); amountField.text = "" } }
                                PushButton { text: "Heal"; enabled: page.selected !== null && page.amountOf(amountField) > 0
                                             onClicked: { enc.heal(page.selectedId, page.amountOf(amountField)); amountField.text = "" } }
                                PushButton { text: "Set HP"; enabled: page.selected !== null && amountField.text.length > 0
                                             onClicked: { enc.setHp(page.selectedId, page.amountOf(amountField)); amountField.text = "" } }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.space5
                                Label { text: "INITIATIVE"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                                FieldInput {
                                    id: initField
                                    Layout.preferredWidth: 70; Layout.preferredHeight: 34
                                    horizontalAlignment: Text.AlignHCenter
                                    text: page.selected ? String(page.selected.initiative) : ""
                                    color: Theme.gold; font.pixelSize: Theme.fontEmphasis; font.family: Theme.fontMono
                                    inputMethodHints: Qt.ImhDigitsOnly
                                    validator: IntValidator { bottom: -10; top: 60 }
                                    background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: initField.activeFocus ? Theme.gold : Theme.border }
                                    onEditingFinished: if (page.selected) enc.setInitiative(page.selectedId, parseInt(text) || 0)
                                }
                                Item { Layout.fillWidth: true }
                                PushButton { visible: page.selected !== null && page.selected.kind === "monster"
                                             text: page.selected && page.selected.hideHp ? "Show HP to players" : "Hide HP from players"
                                             onClicked: enc.setHideHp(page.selectedId, !page.selected.hideHp) }
                                PushButton { objectName: "toggleAcReveal"
                                             visible: page.selected !== null && page.selected.kind === "monster"
                                             text: page.selected && page.selected.acRevealed ? "Hide AC from players" : "Show AC to players"
                                             onClicked: enc.setAcRevealed(page.selectedId, !page.selected.acRevealed) }
                                PushButton { text: "Remove"; onClicked: enc.removeCombatant(page.selectedId) }
                            }
                            Label { text: "CONDITIONS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            Chips {
                                Layout.fillWidth: true
                                multi: true
                                options: enc.conditions()
                                value: page.selected ? page.selected.conditions : []
                                onPicked: id => enc.toggleCondition(page.selectedId, id)
                            }
                        }
                    }

                    // what the player's phone reports beyond hit points and armor class
                    Rectangle {
                        id: vitalsCard
                        readonly property var v: {
                            RoomService.vitalsTick
                            return page.selected && page.selected.kind === "player" ? RoomService.vitalsFor(page.selected.refId) : ({ known: false })
                        }
                        visible: v.known === true
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space14
                        Layout.rightMargin: Theme.space14
                        Layout.preferredHeight: vitalsColumn.implicitHeight + 28
                        radius: Theme.radiusXl; color: Theme.surface; border.color: Theme.border
                        ColumnLayout {
                            id: vitalsColumn
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: Theme.space7
                            spacing: Theme.space4
                            Label { text: "FROM THEIR PHONE"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            Label {
                                Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                                text: {
                                    const v = vitalsCard.v
                                    const bits = []
                                    if (v.tempHp > 0) bits.push("Temporary HP " + v.tempHp)
                                    if (v.speed !== undefined) bits.push("Speed " + v.speed)
                                    if (v.exhaustion > 0) bits.push("Exhaustion " + v.exhaustion)
                                    if (v.concentration) bits.push("Concentrating on " + v.concentration)
                                    if (v.deathSaves && (v.deathSaves.successes > 0 || v.deathSaves.failures > 0 || v.deathSaves.stable))
                                        bits.push("Death saves " + v.deathSaves.successes + " ok, " + v.deathSaves.failures + " failed" + (v.deathSaves.stable ? ", stable" : ""))
                                    if (v.passives) bits.push("Passive Perception " + v.passives.perception + ", Investigation " + v.passives.investigation + ", Insight " + v.passives.insight)
                                    return bits.join("  ·  ")
                                }
                                color: Theme.text; font.pixelSize: Theme.fontBodyLarge
                            }
                            Label {
                                visible: vitalsCard.v.conditions !== undefined && vitalsCard.v.conditions.length > 0
                                Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                                text: "Conditions: " + (vitalsCard.v.conditions ? vitalsCard.v.conditions.join(", ") : "")
                                color: Theme.gold; font.pixelSize: Theme.fontBodyLarge
                            }
                            Label {
                                visible: vitalsCard.v.defenses !== undefined && (vitalsCard.v.defenses.resistances.length + vitalsCard.v.defenses.immunities.length + vitalsCard.v.defenses.vulnerabilities.length + vitalsCard.v.defenses.conditionImmunities.length) > 0
                                Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                                text: {
                                    const d = vitalsCard.v.defenses
                                    if (!d) return ""
                                    const bits = []
                                    if (d.resistances.length) bits.push("Resists " + d.resistances.join(", "))
                                    if (d.immunities.length) bits.push("Immune to " + d.immunities.join(", "))
                                    if (d.vulnerabilities.length) bits.push("Vulnerable to " + d.vulnerabilities.join(", "))
                                    if (d.conditionImmunities.length) bits.push("Cannot be " + d.conditionImmunities.join(", "))
                                    return bits.join("  ·  ")
                                }
                                color: Theme.muted; font.pixelSize: Theme.fontBody
                            }
                            Label {
                                visible: vitalsCard.v.effects !== undefined && vitalsCard.v.effects.length > 0
                                Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                                text: "Running: " + (vitalsCard.v.effects ? vitalsCard.v.effects.join(", ") : "")
                                color: Theme.muted; font.pixelSize: Theme.fontBody
                            }
                            Label {
                                visible: vitalsCard.v.resources !== undefined && vitalsCard.v.resources.length > 0
                                Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                                text: {
                                    const list = vitalsCard.v.resources || []
                                    return list.map(r => r.name + " " + r.current + "/" + r.maximum).join("  ·  ")
                                }
                                color: Theme.muted; font.pixelSize: Theme.fontBody
                            }
                            Label {
                                visible: vitalsCard.v.spellSlots !== undefined && vitalsCard.v.spellSlots !== null
                                Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                                text: {
                                    const slots = vitalsCard.v.spellSlots
                                    if (!slots) return ""
                                    const bits = []
                                    for (const tier in slots) if (slots[tier].total > 0) bits.push("L" + tier + " " + (slots[tier].total - slots[tier].used) + "/" + slots[tier].total)
                                    return bits.length ? "Slots left: " + bits.join("  ") : ""
                                }
                                color: Theme.muted; font.pixelSize: Theme.fontBody
                            }
                        }
                    }

                    // what it can do
                    Rectangle {
                        readonly property var attacks: page.selected ? enc.attacksOf(page.selectedId) : []
                        visible: attacks.length > 0
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space14
                        Layout.rightMargin: Theme.space14
                        Layout.preferredHeight: actionsColumn.implicitHeight + 8
                        radius: Theme.radiusXl; color: Theme.surface; border.color: Theme.border
                        id: actionsCard
                        ColumnLayout {
                            id: actionsColumn
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            spacing: 0
                            Label { text: "ACTIONS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.margins: Theme.space7; Layout.bottomMargin: Theme.space4 }
                            Repeater {
                                model: actionsCard.attacks
                                delegate: Item {
                                    id: attackRow
                                    required property var modelData
                                    required property int index
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 54
                                    Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.border }
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: Theme.space7
                                        anchors.rightMargin: Theme.space7
                                        spacing: Theme.space6
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: Theme.space1
                                            Text { text: attackRow.modelData.name; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium }
                                            Text { Layout.fillWidth: true; text: attackRow.modelData.note; color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody; elide: Text.ElideRight }
                                        }
                                        Text { text: attackRow.modelData.hit + (attackRow.modelData.damage.length > 0 ? "  " + attackRow.modelData.damage : ""); color: Theme.gold; font.family: Theme.fontMono; font.pixelSize: Theme.fontBodyLarge }
                                        PushButton { text: "Roll"; implicitHeight: 30; onClicked: enc.rollAttack(page.selectedId, attackRow.index) }
                                    }
                                }
                            }
                        }
                    }

                    // abilities that recharge (a dragon's breath): spent when used, back by the table's roll ("Recharged") or the app's ("Roll d6")
                    Rectangle {
                        objectName: "rechargeCard"
                        readonly property var abilities: page.selected && page.selected.abilities ? page.selected.abilities : []
                        id: rechargeCard
                        visible: abilities.length > 0
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space14
                        Layout.rightMargin: Theme.space14
                        Layout.preferredHeight: rechargeColumn.implicitHeight + 8
                        radius: Theme.radiusXl; color: Theme.surface; border.color: Theme.border
                        ColumnLayout {
                            id: rechargeColumn
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            spacing: 0
                            Label { text: "RECHARGING ABILITIES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.margins: Theme.space7; Layout.bottomMargin: Theme.space4 }
                            Repeater {
                                model: rechargeCard.abilities
                                delegate: Item {
                                    id: abilityRow
                                    required property var modelData
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 50
                                    Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.border }
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: Theme.space7
                                        anchors.rightMargin: Theme.space7
                                        spacing: Theme.space5
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: Theme.space1
                                            Text { text: abilityRow.modelData.name; textFormat: Text.PlainText; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium; Layout.fillWidth: true; elide: Text.ElideRight }
                                            Text { text: abilityRow.modelData.tag + (abilityRow.modelData.spent ? "  \u00b7  spent" : "  \u00b7  ready"); textFormat: Text.PlainText; color: abilityRow.modelData.spent ? Theme.red : Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                                        }
                                        PushButton { objectName: "abilitySpent"; visible: !abilityRow.modelData.spent; text: "Used"; implicitHeight: 30; onClicked: enc.markSpent(page.selectedId, abilityRow.modelData.name) }
                                        PushButton { objectName: "abilityRecharged"; visible: abilityRow.modelData.spent; text: "Recharged"; implicitHeight: 30; onClicked: enc.markRecharged(page.selectedId, abilityRow.modelData.name) }
                                        PushButton { objectName: "abilityRoll"; visible: abilityRow.modelData.spent; text: "Roll d6"; implicitHeight: 30; onClicked: page.rechargeNote = enc.rollRecharge(page.selectedId, abilityRow.modelData.name) }
                                    }
                                }
                            }
                            Label { objectName: "rechargeNote"; visible: page.rechargeNote.length > 0; text: page.rechargeNote; textFormat: Text.PlainText; color: Theme.muted; font.pixelSize: Theme.fontBody; Layout.margins: Theme.space7; Layout.topMargin: Theme.space2; Layout.fillWidth: true; wrapMode: Text.Wrap }
                        }
                    }

                    // the players' passive scores
                    Rectangle {
                        visible: enc.party.length > 0
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space14
                        Layout.rightMargin: Theme.space14
                        Layout.preferredHeight: partyColumn.implicitHeight + 28
                        radius: Theme.radiusXl; color: Theme.surface; border.color: Theme.border
                        ColumnLayout {
                            id: partyColumn
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: Theme.space7
                            spacing: Theme.space5
                            Label { text: "PASSIVE SCORES OF THE PARTY"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            GridLayout {
                                Layout.fillWidth: true
                                columns: 4
                                columnSpacing: Theme.space5
                                rowSpacing: Theme.space5
                                Repeater {
                                    model: enc.party
                                    delegate: Rectangle {
                                        id: passive
                                        required property var modelData
                                        Layout.fillWidth: true
                                        Layout.preferredWidth: 1
                                        Layout.preferredHeight: 58
                                        radius: Theme.radiusFull; color: Theme.surfaceHigh
                                        Column {
                                            anchors.verticalCenter: parent.verticalCenter
                                            anchors.left: parent.left; anchors.leftMargin: Theme.space6
                                            spacing: Theme.space2
                                            Text { text: passive.modelData.name; color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                                            Text { text: passive.modelData.line; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontEmphasis }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // an effect over several: look before it lands
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space14
                        Layout.rightMargin: Theme.space14
                        Layout.preferredHeight: areaColumn.implicitHeight + 28
                        radius: Theme.radiusXl; color: Theme.surface; border.color: Theme.goldDim
                        ColumnLayout {
                            id: areaColumn
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: Theme.space7
                            spacing: Theme.space6
                            RowLayout {
                                Layout.fillWidth: true
                                Label { text: "PREVIEW BEFORE YOU APPLY"; color: Theme.gold; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.fillWidth: true }
                                Rectangle {
                                    Layout.preferredHeight: 24; Layout.preferredWidth: areaChipText.implicitWidth + 20; radius: Theme.radiusFull; color: Theme.surfaceHigh; border.color: Theme.border
                                    Text { id: areaChipText; anchors.centerIn: parent; text: "Nothing changed yet"; color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                text: "Damage to several at once, with a save that can halve it. Mark each one as failing or saving, look at the result, then apply."
                                color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.space5
                                FieldInput {
                                    id: areaAmount
                                    Layout.preferredWidth: 90; Layout.preferredHeight: 38
                                    placeholderText: "Damage"; placeholderTextColor: Theme.dim
                                    color: Theme.text; font.pixelSize: Theme.fontEmphasis; font.family: Theme.fontMono
                                    inputMethodHints: Qt.ImhDigitsOnly
                                    validator: IntValidator { bottom: 0; top: 9999 }
                                    leftPadding: Theme.space6
                                    background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: areaAmount.activeFocus ? Theme.gold : Theme.border }
                                }
                                FieldInput {
                                    id: areaWhat
                                    Layout.preferredWidth: 220; Layout.preferredHeight: 38
                                    placeholderText: "What it is (Fireball, DC 15)"; placeholderTextColor: Theme.dim
                                    color: Theme.text; font.pixelSize: Theme.fontEmphasis; font.family: Theme.fontUi
                                    leftPadding: Theme.space6
                                    background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: areaWhat.activeFocus ? Theme.gold : Theme.border }
                                }
                                Toggle { id: areaHalf; text: "A save halves it"; checked: true; onToggled: checked = !checked }
                            }
                            // who it reaches: nothing, fails, saves
                            Repeater {
                                id: areaRows
                                model: enc.combatants
                                delegate: RowLayout {
                                    id: areaRow
                                    required property var modelData
                                    Layout.fillWidth: true
                                    spacing: Theme.space6
                                    property string mode: "none"   // none | fail | save
                                    Text { Layout.preferredWidth: 150; text: areaRow.modelData.name; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight }
                                    Chips {
                                        options: [{ id: "none", label: "Not hit" }, { id: "fail", label: "Fails" }, { id: "save", label: "Saves" }]
                                        value: areaRow.mode
                                        onPicked: id => { areaRow.mode = id; page.areaVersion++ }
                                    }
                                    Item { Layout.fillWidth: true }
                                    Text {
                                        readonly property var preview: { page.areaVersion; return page.areaPreviewFor(areaRow.modelData.id) }
                                        text: preview === null ? "" : (preview.down ? "takes " + preview.takes + ", down" : "takes " + preview.takes + ", " + preview.hpAfter + " left")
                                        color: preview !== null && preview.down ? Theme.red : Theme.muted
                                        font.family: Theme.fontMono; font.pixelSize: Theme.fontBody
                                    }
                                }
                            }
                            RowLayout {
                                spacing: Theme.space4
                                PushButton {
                                    text: "Apply"
                                    primary: true
                                    enabled: page.amountOf(areaAmount) > 0 && page.areaTargets().length > 0
                                    onClicked: {
                                        enc.applyArea(page.amountOf(areaAmount), areaHalf.checked, page.areaTargets(), typeField.text.trim(), areaWhat.text.trim() || "Area effect")
                                        areaAmount.text = ""
                                        page.resetArea()
                                    }
                                }
                                PushButton { text: "Clear"; onClicked: page.resetArea() }
                            }
                        }
                    }

                    Item { Layout.preferredHeight: 20 }
                }

                Label {
                    visible: page.selected === null
                    x: (centerScroll.availableWidth - width) / 2
                    y: 140
                    text: enc.combatants.length === 0 ? "To run a fight:\n1. Add combatants (monsters from the library, your characters)\n2. Roll initiative\n3. Start the fight"
                          : "Pick someone from the order to see and change them."
                    width: Math.min(implicitWidth, centerScroll.availableWidth - 24)
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    color: Theme.dim
                }
            }

            // what has happened
            Rectangle {
                Layout.preferredWidth: page.narrow ? 270 : 320
                Layout.fillHeight: true
                color: Theme.rail
                Rectangle { anchors.left: parent.left; width: 1; height: parent.height; color: Theme.border }
                ColumnLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.hairline
                    spacing: 0
                    // the room: players join this fight from the phone app with a code
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.margins: Theme.space6
                        Layout.preferredHeight: roomColumn.implicitHeight + 24
                        radius: Theme.radiusXl
                        color: Theme.surface
                        border.color: RoomService.running ? Theme.goldDim : Theme.border
                        ColumnLayout {
                            id: roomColumn
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: Theme.space6
                            spacing: Theme.space4
                            RowLayout {
                                Layout.fillWidth: true
                                Label { text: "ROOM"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.fillWidth: true }
                                Rectangle {
                                    // a join that stops says why in a whole sentence, which is written in full further down: here it is cut short, or this
                                    // small mark would push the whole panel out of the window
                                    Layout.preferredHeight: 22; Layout.preferredWidth: Math.min(roomState.implicitWidth + 18, roomColumn.width * 0.6); radius: Theme.radiusFull
                                    color: Theme.surfaceHigh; border.color: Theme.border
                                    Text {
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
                                color: Qt.rgba(Theme.gold.r, Theme.gold.g, Theme.gold.b, 0.10)
                                border.color: Theme.goldDim
                                Label {
                                    id: trustNotice
                                    objectName: "trustNotice"
                                    anchors.left: parent.left; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                                    anchors.margins: Theme.space5
                                    text: "Live play is for networks you trust, such as your own table's Wi-Fi or a phone's hotspot. A room's code is the host's address: anyone on the same network can find the room, see who is in it and join as a player. Connections between copies of this app are protected; a device that cannot protect its connection, such as the phone app today, is not, and what it sends is not encrypted."
                                    color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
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
                            ColumnLayout {
                                visible: page.roomMode === "host"
                                Layout.fillWidth: true
                                spacing: Theme.space4
                                Label {
                                    visible: !RoomService.running
                                    Layout.fillWidth: true
                                    text: "Open the room and players on the same network, a router's Wi-Fi or a hotspot, can join this fight with its code. No internet is needed."
                                    color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                                Label {
                                    visible: RoomService.error.length > 0
                                    Layout.fillWidth: true
                                    text: RoomService.error
                                    color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                                // before it is open: whether the room lets in only protected devices (the phone app cannot protect its connection yet)
                                Toggle {
                                    objectName: "requireProtection"
                                    Layout.fillWidth: true
                                    visible: !RoomService.running
                                    text: "Only let in protected devices (the phone app cannot yet)"
                                    checked: RoomService.requireProtection
                                    onToggled: RoomService.requireProtection = !RoomService.requireProtection
                                }
                                // before it is open: which network the players are on, when this computer is on more than one (a router and a hotspot it makes, say)
                                Label {
                                    visible: !RoomService.running && RoomService.addresses.length > 1
                                    text: "THE PLAYERS ARE ON"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1
                                }
                                Chips {
                                    objectName: "roomNetwork"
                                    visible: !RoomService.running && RoomService.addresses.length > 1
                                    Layout.fillWidth: true
                                    options: RoomService.addresses.map(a => ({ id: a.address, label: a.label }))
                                    value: RoomService.chosenAddress
                                    onPicked: id => RoomService.chooseAddress(id)
                                }
                                // before it is open: whether this device also plays the DM (G22) -- "Host only" just relays
                                // the network while the DM and players claim their roles from their own devices
                                Chips {
                                    visible: !RoomService.running
                                    Layout.fillWidth: true
                                    options: [{ id: "host+dm", label: "Host + DM" }, { id: "host", label: "Host only" }]
                                    value: page.hostRole
                                    onPicked: id => page.hostRole = id
                                }
                                // before it is open: a name and a limit, then a new room or the one left
                                RowLayout {
                                    visible: !RoomService.running
                                    Layout.fillWidth: true
                                    spacing: Theme.space4
                                    FieldInput {
                                        id: roomName
                                        Layout.fillWidth: true; Layout.preferredHeight: 34
                                        text: enc.name
                                        placeholderText: "Room name"; placeholderTextColor: Theme.dim
                                        color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontUi
                                        leftPadding: Theme.space5
                                        background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: roomName.activeFocus ? Theme.gold : Theme.border }
                                    }
                                    FieldInput {
                                        id: roomLimit
                                        Layout.preferredWidth: 104; Layout.preferredHeight: 34
                                        placeholderText: "Max players"; placeholderTextColor: Theme.dim
                                        color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontMono
                                        inputMethodHints: Qt.ImhDigitsOnly
                                        validator: IntValidator { bottom: 1; top: 99 }
                                        leftPadding: Theme.space5
                                        background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: roomLimit.activeFocus ? Theme.gold : Theme.border }
                                    }
                                }
                                PushButton {
                                    visible: !RoomService.running && RoomService.hasSavedRoom
                                    Layout.fillWidth: true
                                    text: "Resume the last room"
                                    primary: true
                                    onClicked: RoomService.start(roomName.text, parseInt(roomLimit.text) || 0, false, page.hostRole)
                                }
                                PushButton {
                                    visible: !RoomService.running
                                    Layout.fillWidth: true
                                    text: RoomService.hasSavedRoom ? "Start a new room" : "Open the room"
                                    primary: !RoomService.hasSavedRoom
                                    onClicked: RoomService.start(roomName.text, parseInt(roomLimit.text) || 0, true, page.hostRole)
                                }
                                Text {
                                    visible: RoomService.running
                                    Layout.alignment: Qt.AlignHCenter
                                    text: RoomService.roomCode
                                    color: Theme.gold; font.family: Theme.fontMono; font.pixelSize: Theme.fontDisplay; font.letterSpacing: 4
                                }
                                Label {
                                    visible: RoomService.running
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: "In the phone app: Live, Join, then this code. In this app: Join a room, then this code. The same network as this computer (" + RoomService.address + "). If a player cannot join, allow Grimoire through this computer's firewall for that network."
                                    color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                                Label {
                                    objectName: "roomNeedsAttention"
                                    visible: RoomService.running && RoomService.needsAttention > 0
                                    Layout.fillWidth: true
                                    text: "Needs attention: " + RoomService.needsAttention + (RoomService.needsAttention === 1 ? " character" : " characters") + ", see below."
                                    color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                                Repeater {
                                    model: RoomService.running ? RoomService.participants : []
                                    delegate: ColumnLayout {
                                        id: guest
                                        required property var modelData
                                        Layout.fillWidth: true
                                        spacing: Theme.space1
                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: Theme.space4
                                            Rectangle { Layout.preferredWidth: 8; Layout.preferredHeight: 8; radius: Theme.radiusFull; color: guest.modelData.connected ? Theme.green : Theme.dim }
                                            Text { Layout.fillWidth: true; text: guest.modelData.nickname + (guest.modelData.dm ? "  (DM)" : "") + (guest.modelData.cohost ? "  (co-host)" : ""); color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight }
                                            // the co-host takes the room over if this computer goes (decision 2); the host may choose another who is ready
                                            PushButton {
                                                objectName: "makeCohost_" + guest.modelData.id
                                                visible: guest.modelData.canCohost && !guest.modelData.cohost
                                                text: "Make co-host"
                                                implicitHeight: 24
                                                onClicked: RoomService.setCohost(guest.modelData.id)
                                            }
                                            PushButton {
                                                visible: guest.modelData.requestedDm; text: "Allow DM"; implicitHeight: 24
                                                onClicked: {
                                                    RoomService.setDm(guest.modelData.id, true)
                                                    // the linked campaign remembers this DM's device, seated at once next time (decision 2)
                                                    const linked = RoomService.campaign.campaignId || ""
                                                    if (linked.length > 0 && page.campaigns) page.campaigns.setDmDevice(linked, RoomService.deviceIdOf(guest.modelData.id))
                                                }
                                            }
                                            PushButton { visible: guest.modelData.dm; text: "Remove DM"; implicitHeight: 24; onClicked: RoomService.setDm(guest.modelData.id, false) }
                                            // the linked campaign's session prep, sealed to this device (decision 3): full or blocked
                                            PushButton {
                                                objectName: "sendPrep_" + guest.modelData.id
                                                visible: RoomService.localIsDm && guest.modelData.connected
                                                text: "Send prep"
                                                implicitHeight: 24
                                                onClicked: sendPrepMenu.openFor(guest.modelData.id, guest.modelData.nickname)
                                            }
                                        }
                                        Text {
                                            visible: guest.modelData.character.length > 0
                                            Layout.leftMargin: Theme.space8
                                            text: guest.modelData.character
                                            color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel
                                        }
                                        Label {
                                            objectName: "guestNotAllowed_" + guest.modelData.id
                                            visible: (guest.modelData.notAllowed || "").length > 0
                                            Layout.fillWidth: true
                                            Layout.leftMargin: Theme.space8
                                            text: guest.modelData.notAllowed || ""
                                            textFormat: Text.PlainText
                                            color: Theme.gold; font.pixelSize: Theme.fontLabel; wrapMode: Text.Wrap; elide: Text.ElideNone
                                        }
                                        Label {
                                            objectName: "guestRulesetNotice_" + guest.modelData.id
                                            visible: (guest.modelData.rulesetNotice || "").length > 0
                                            Layout.fillWidth: true
                                            Layout.leftMargin: Theme.space8
                                            text: guest.modelData.rulesetNotice || ""
                                            color: Theme.gold; font.pixelSize: Theme.fontLabel; wrapMode: Text.Wrap; elide: Text.ElideNone
                                        }
                                    }
                                }
                                Label {
                                    objectName: "hostPrepNote"
                                    visible: RoomService.running && page.prepNote.length > 0
                                    Layout.fillWidth: true
                                    text: page.prepNote
                                    textFormat: Text.PlainText
                                    color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                                // the takeover (decision 2): this computer took the room over, or, as the old host, the room was taken over
                                Label {
                                    objectName: "tookOverNote"
                                    visible: RoomService.running && RoomService.tookOver
                                    Layout.fillWidth: true
                                    text: "You took over the room: the host's computer went. Desktops follow by themselves; players on phones join again with this room code."
                                    color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                                RowLayout {
                                    visible: RoomService.running && RoomService.takenOverBy.length > 0
                                    Layout.fillWidth: true
                                    spacing: Theme.space4
                                    Label {
                                        objectName: "takenOverNote"
                                        Layout.fillWidth: true
                                        text: "This room was taken over by " + RoomService.takenOverBy + " while this computer was away. Join it to go on."
                                        textFormat: Text.PlainText
                                        color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                    }
                                    PushButton { objectName: "joinTakenOverRoom"; text: "Join the new room"; onClicked: RoomService.joinTakenOverRoom() }
                                }
                                Label {
                                    visible: RoomService.running && !RoomService.localIsDm
                                    Layout.fillWidth: true
                                    text: "You are hosting without the DM role. Whoever claims DM plays the fight from their own device."
                                    color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                                PushButton { visible: RoomService.running && RoomService.localIsDm; Layout.fillWidth: true; text: "Room tools"; onClicked: roomTools.open() }
                                Label {
                                    visible: RoomService.running && RoomService.ended
                                    Layout.fillWidth: true
                                    text: "The session has ended. Players have been told; nothing more is taken."
                                    color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                                PushButton { visible: RoomService.running && RoomService.localIsDm && !RoomService.ended; Layout.fillWidth: true; text: "End the session"; onClicked: endDialog.open() }
                                PushButton { visible: RoomService.running; Layout.fillWidth: true; text: "Close the room"; onClicked: RoomService.stop() }
                                // how much of what is connected is protected (the sealed transport): said plainly, and never hidden
                                Label {
                                    objectName: "roomProtection"
                                    visible: RoomService.running && RoomService.connected > 0
                                    Layout.fillWidth: true
                                    text: RoomService.unprotected > 0
                                          ? RoomService.unprotected + (RoomService.unprotected === 1 ? " connected device is" : " connected devices are") + " not protected (the phone app cannot protect its connection yet): what it sends and receives can be read by others on this network."
                                          : "Every connected device is protected."
                                    color: RoomService.unprotected > 0 ? Theme.gold : Theme.green; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                                Label {
                                    visible: RoomService.running && !RoomService.ended
                                    Layout.fillWidth: true
                                    text: "Closing keeps the room: open it again and the same players can come back."
                                    color: Theme.dim; font.pixelSize: Theme.fontLabel; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                            }

                            // ── joining (G21): part 1 is read-only; part 2a attaches a character and answers DM requests;
                            // part 2b adds Modify, a Public Persona, rewards and rule suggestions ──
                            ColumnLayout {
                                visible: page.roomMode === "join"
                                Layout.fillWidth: true
                                spacing: Theme.space4
                                Label {
                                    visible: !RoomClientService.connected
                                    Layout.fillWidth: true
                                    text: "Enter the room code the host shows (seven letters and digits), or the host's address, and the room's port (7743, unless they changed it). You must be on the same network as the host: a router's Wi-Fi or their hotspot."
                                    color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                                Label {
                                    visible: RoomClientService.error.length > 0 && !RoomClientService.connected
                                    Layout.fillWidth: true
                                    text: RoomClientService.error
                                    color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                                // join only rooms that protect their connections: the phone app's host cannot yet, so this keeps a computer from ever joining one in the clear
                                Toggle {
                                    objectName: "onlyProtected"
                                    Layout.fillWidth: true
                                    visible: !RoomClientService.connected
                                    text: "Only join protected rooms (the phone app's rooms are not yet)"
                                    checked: RoomClientService.onlyProtected
                                    onToggled: RoomClientService.onlyProtected = !RoomClientService.onlyProtected
                                }
                                // a room whose key is not the one remembered from the last join: the join stopped; only the person's decision goes on
                                PushButton {
                                    objectName: "trustNewKey"
                                    visible: RoomClientService.roomKeyChanged && !RoomClientService.connected
                                    Layout.fillWidth: true   // as wide as the panel, like Join below: its own width was more than a narrow panel has
                                    text: "Trust the new key and join"
                                    onClicked: RoomClientService.trustNewRoomKey()
                                }
                                // what became of the person's actions: any that have not reached the room yet are kept and sent when the connection is back, and a refusal is said
                                Label {
                                    objectName: "pendingActions"
                                    visible: RoomClientService.pendingActions > 0
                                    Layout.fillWidth: true
                                    text: RoomClientService.pendingActions + (RoomClientService.pendingActions === 1 ? " of your actions has" : " of your actions have") + " not reached the room yet. They are kept and sent as soon as the connection is back."
                                    color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                                Label {
                                    objectName: "lastRefusal"
                                    visible: RoomClientService.lastRefusal.length > 0
                                    Layout.fillWidth: true
                                    text: RoomClientService.lastRefusal
                                    color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                                Label {
                                    objectName: "joinProtection"
                                    visible: RoomClientService.connected
                                    Layout.fillWidth: true
                                    text: RoomClientService.protectedConnection ? "This connection is protected." : "This connection is not protected: this room does not offer protection, so what is sent can be read by others on this network."
                                    color: RoomClientService.protectedConnection ? Theme.green : Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                                // which of your own characters this plays as (G21 part 2a) -- optional: joining with
                                // none picked is still the part-1 read-only seat
                                Label {
                                    visible: !RoomClientService.connected
                                    text: "PLAY AS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1
                                }
                                Chips {
                                    visible: !RoomClientService.connected
                                    Layout.fillWidth: true
                                    options: [{ id: "", label: "Just watch" }].concat(joinCharacter.storedCharacters().map(c => ({ id: c.id, label: c.name })))
                                    value: page.selectedJoinCharacterId
                                    onPicked: id => page.selectedJoinCharacterId = id
                                }
                                RowLayout {
                                    visible: !RoomClientService.connected
                                    Layout.fillWidth: true
                                    spacing: Theme.space4
                                    FieldInput {
                                        id: joinHost
                                        Layout.fillWidth: true; Layout.preferredHeight: 34
                                        objectName: "joinHost"
                                        placeholderText: "Room code or host address"; placeholderTextColor: Theme.dim
                                        color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontUi
                                        leftPadding: Theme.space5
                                        background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: joinHost.activeFocus ? Theme.gold : Theme.border }
                                    }
                                    FieldInput {
                                        id: joinPort
                                        Layout.preferredWidth: 90; Layout.preferredHeight: 34
                                        text: "7743"
                                        color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontMono
                                        inputMethodHints: Qt.ImhDigitsOnly
                                        validator: IntValidator { bottom: 1; top: 65535 }
                                        leftPadding: Theme.space5
                                        background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: joinPort.activeFocus ? Theme.gold : Theme.border }
                                    }
                                }
                                FieldInput {
                                    id: joinNickname
                                    visible: !RoomClientService.connected
                                    Layout.fillWidth: true; Layout.preferredHeight: 34
                                    placeholderText: "Your name at the table"; placeholderTextColor: Theme.dim
                                    color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontUi
                                    leftPadding: Theme.space5
                                    background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: joinNickname.activeFocus ? Theme.gold : Theme.border }
                                }
                                PushButton {
                                    visible: !RoomClientService.connected
                                    Layout.fillWidth: true
                                    text: "Join"
                                    primary: true
                                    enabled: joinHost.text.trim().length > 0
                                    onClicked: {
                                        if (page.selectedJoinCharacterId.length > 0) joinCharacter.openStored(page.selectedJoinCharacterId)
                                        page.reportedCharacter = false
                                        RoomClientService.connectToRoom(joinHost.text.trim(), parseInt(joinPort.text) || 7743, joinNickname.text, page.selectedJoinCharacterId)
                                    }
                                }
                                // the session preps this device keeps (decision 3): a full one read-only, a blocked one locked until this device is that campaign's DM
                                ColumnLayout {
                                    objectName: "receivedPreps"
                                    Layout.fillWidth: true
                                    spacing: Theme.space2
                                    Repeater {
                                        model: RoomClientService.receivedPreps
                                        delegate: Label {
                                            required property var modelData
                                            Layout.fillWidth: true
                                            text: modelData.why.length > 0 ? modelData.campaignName + ": " + modelData.why
                                                  : modelData.locked ? "A session prep from " + modelData.from + ", locked until this device is this campaign's DM (" + modelData.campaignName + ")."
                                                  : "Session prep for " + modelData.campaignName + " from " + modelData.from + (modelData.otherDevice ? " (another device)" : "")
                                                    + ": " + (modelData.payload.quests || []).length + " quests, " + (modelData.payload.preparedFights || []).length + " saved fights. "
                                                    + (modelData.payload.notes || "")
                                            textFormat: Text.PlainText
                                            color: modelData.locked ? Theme.dim : Theme.text; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                        }
                                    }
                                    PushButton { objectName: "openPrepFile"; text: "Open a session prep file…"; onClicked: openPrepDialog.open() }
                                    Label {
                                        objectName: "joinPrepNote"
                                        visible: !RoomService.running && page.prepNote.length > 0
                                        Layout.fillWidth: true
                                        text: page.prepNote
                                        textFormat: Text.PlainText
                                        color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                    }
                                }
                                Label {
                                    objectName: "nowHostingNote"
                                    visible: !RoomService.running && RoomClientService.nowHosting.length > 0
                                    Layout.fillWidth: true
                                    text: RoomClientService.nowHosting + "'s device is now hosting: the host's computer went."
                                    textFormat: Text.PlainText
                                    color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                                RowLayout {
                                    visible: !RoomService.running && RoomClientService.restoreHeldFor.length > 0
                                    Layout.fillWidth: true
                                    spacing: Theme.space4
                                    Label {
                                        objectName: "restoreHeldNote"
                                        Layout.fillWidth: true
                                        text: "What you hid from the players is kept on this device: the room is now hosted by " + RoomClientService.restoreHeldFor
                                              + "'s device, which is not a DM's. Restoring would put it there."
                                        textFormat: Text.PlainText
                                        color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                    }
                                    PushButton { objectName: "restoreAnyway"; text: "Restore anyway"; onClicked: RoomClientService.restoreAnyway() }
                                }
                                // what the attached character holds that the room's campaign does not allow: told, not refused (the DM decides)
                                Label {
                                    objectName: "characterPolicyNote"
                                    readonly property var issues: RoomClientService.connected && page.selectedJoinCharacterId.length > 0
                                                                  ? joinCharacter.roomPolicyIssues(page.selectedJoinCharacterId, RoomClientService.campaignPolicy) : []
                                    visible: issues.length > 0
                                    Layout.fillWidth: true
                                    text: "This room's campaign does not allow some of what your character has: "
                                          + issues.map(i => i.name + " (" + i.why + ")").join("; ") + ". You can still play; the DM decides."
                                    textFormat: Text.PlainText
                                    color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                                Label {
                                    visible: RoomClientService.connected
                                    Layout.fillWidth: true
                                    text: "Watching " + (RoomClientService.roomName.length > 0 ? "“" + RoomClientService.roomName + "”" : "the room") + ". You are not yet a full player here -- you can see the table, not change it."
                                    color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                                Repeater {
                                    model: RoomClientService.connected ? RoomClientService.participants : []
                                    delegate: RowLayout {
                                        id: ally
                                        required property var modelData
                                        Layout.fillWidth: true
                                        spacing: Theme.space4
                                        Rectangle { Layout.preferredWidth: 8; Layout.preferredHeight: 8; radius: Theme.radiusFull; color: ally.modelData.connected ? Theme.green : Theme.dim }
                                        Text { Layout.fillWidth: true; text: ally.modelData.nickname + (ally.modelData.dm ? "  (DM)" : "") + (ally.modelData.self ? "  (you)" : ""); color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight }
                                    }
                                }
                                Label {
                                    visible: RoomClientService.connected && !RoomClientService.activeEncounter.name
                                    Layout.fillWidth: true
                                    text: "No fight is active yet."
                                    color: Theme.dim; font.pixelSize: Theme.fontBody
                                }
                                ColumnLayout {
                                    visible: RoomClientService.connected && !!RoomClientService.activeEncounter.name
                                    Layout.fillWidth: true
                                    spacing: Theme.space1
                                    Label { text: (RoomClientService.activeEncounter.name || "") + " · round " + (RoomClientService.activeEncounter.round || 1); color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.Medium }
                                    Repeater {
                                        model: RoomClientService.connected ? (RoomClientService.activeEncounter.combatants || []) : []
                                        delegate: Text {
                                            required property var modelData
                                            Layout.fillWidth: true
                                            text: "  " + modelData.name + (modelData.hpState ? " — " + modelData.hpState : "") + (modelData.ac ? ", AC " + modelData.ac : "")
                                            color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody
                                        }
                                    }
                                }
                                // what the DM is asking of your attached character (G21 part 2a/2b) -- accept, reject,
                                // or counter-propose your own version ("Modify")
                                Label {
                                    visible: RoomClientService.connected && page.selectedJoinCharacterId.length > 0 && RoomClientService.pendingRequests.length > 0
                                    text: "THE DM ASKS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1
                                }
                                Repeater {
                                    model: (RoomClientService.connected && page.selectedJoinCharacterId.length > 0) ? RoomClientService.pendingRequests : []
                                    delegate: ColumnLayout {
                                        id: request
                                        required property var modelData
                                        Layout.fillWidth: true
                                        spacing: Theme.space2
                                        Text { Layout.fillWidth: true; text: request.modelData.label; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.Medium; wrapMode: Text.Wrap }
                                        Text { Layout.fillWidth: true; text: page.describeChanges(request.modelData.originalChanges); color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap }
                                        Text {
                                            visible: request.modelData.stale
                                            Layout.fillWidth: true
                                            text: "Your character changed since the DM sent this. You can still accept it."
                                            color: Theme.gold; font.pixelSize: Theme.fontLabel; wrapMode: Text.Wrap
                                        }
                                        RowLayout {
                                            visible: page.modifyingRequestId !== request.modelData.id
                                            spacing: Theme.space4
                                            PushButton {
                                                text: request.modelData.stale ? "Accept anyway" : "Accept"; implicitHeight: 28; primary: true
                                                onClicked: RoomClientService.respond(request.modelData.id, "accept", request.modelData.stale)
                                            }
                                            PushButton { text: "Modify"; implicitHeight: 28; onClicked: page.openModify(request.modelData) }
                                            PushButton { text: "Reject"; implicitHeight: 28; onClicked: RoomClientService.respond(request.modelData.id, "reject") }
                                        }
                                        ColumnLayout {
                                            visible: page.modifyingRequestId === request.modelData.id
                                            Layout.fillWidth: true
                                            spacing: Theme.space3
                                            Text { Layout.fillWidth: true; text: "Change the amounts, then accept your version. The DM sees both."; color: Theme.dim; font.pixelSize: Theme.fontLabel; wrapMode: Text.Wrap }
                                            Repeater {
                                                model: request.modelData.originalChanges
                                                delegate: RowLayout {
                                                    id: amountRow
                                                    required property var modelData
                                                    required property int index
                                                    Layout.fillWidth: true
                                                    spacing: Theme.space4
                                                    Text {
                                                        visible: !page.isNumericChange(amountRow.modelData)
                                                        Layout.fillWidth: true
                                                        text: page.describeChange(amountRow.modelData)
                                                        color: Theme.muted; font.pixelSize: Theme.fontBody
                                                    }
                                                    Text {
                                                        visible: page.isNumericChange(amountRow.modelData)
                                                        Layout.fillWidth: true
                                                        text: page.describeChange(page.withAmount(amountRow.modelData, 0)).replace(/ [+-]?0( temp HP| damage)?$/, "")
                                                        color: Theme.muted; font.pixelSize: Theme.fontBody
                                                    }
                                                    FieldInput {
                                                        id: amountField
                                                        visible: page.isNumericChange(amountRow.modelData)
                                                        Layout.preferredWidth: 70; Layout.preferredHeight: 30
                                                        text: page.modifyAmounts[amountRow.index] !== undefined ? page.modifyAmounts[amountRow.index] : ""
                                                        validator: IntValidator { bottom: -999; top: 999 }
                                                        color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontMono
                                                        leftPadding: Theme.space4
                                                        background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: amountField.activeFocus ? Theme.gold : Theme.border }
                                                        onTextEdited: page.setModifyAmount(amountRow.index, text)
                                                    }
                                                }
                                            }
                                            RowLayout {
                                                spacing: Theme.space4
                                                PushButton { text: "Accept my version"; primary: true; implicitHeight: 28; onClicked: page.submitModify(request.modelData) }
                                                PushButton { text: "Cancel"; implicitHeight: 28; onClicked: page.closeModify() }
                                            }
                                        }
                                    }
                                }
                                Label {
                                    visible: RoomClientService.connected && page.selectedJoinCharacterId.length > 0 && RoomClientService.resolvedRequests.length > 0
                                    text: "RESOLVED"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1
                                }
                                Repeater {
                                    model: (RoomClientService.connected && page.selectedJoinCharacterId.length > 0) ? RoomClientService.resolvedRequests : []
                                    delegate: ColumnLayout {
                                        id: resolvedRequest
                                        required property var modelData
                                        Layout.fillWidth: true
                                        spacing: Theme.hairline
                                        Text { text: resolvedRequest.modelData.label + " — " + resolvedRequest.modelData.status.toLowerCase(); color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
                                        Text {
                                            visible: resolvedRequest.modelData.finalApplied.length > 0
                                            Layout.fillWidth: true
                                            text: "Applied: " + page.describeChanges(resolvedRequest.modelData.finalApplied)
                                            color: Theme.dim; font.pixelSize: Theme.fontLabel; wrapMode: Text.Wrap
                                        }
                                    }
                                }
                                // once the host confirms a response, apply it to the attached character and tell
                                // the room what it now looks like, so the next request's staleness check means something
                                Connections {
                                    target: RoomClientService
                                    function onChanged() {
                                        if (!RoomClientService.connected || page.selectedJoinCharacterId.length === 0) return
                                        const accepted = RoomClientService.takeAcceptedRequests()
                                        page.applyAccepted(accepted)
                                        // and again when the room's campaign rules change, so the DM sees what they do not allow (decision 8)
                                        const policy = JSON.stringify(RoomClientService.campaignPolicy)
                                        if (accepted.length > 0 || !page.reportedCharacter || policy !== page.reportedPolicy) {
                                            page.reportedCharacter = true
                                            page.reportedPolicy = policy
                                            const held = joinCharacter.roomPolicyIssues(page.selectedJoinCharacterId, RoomClientService.campaignPolicy)
                                            RoomClientService.reportCharacter({ name: joinCharacter.name, hp: joinCharacter.hp, maxHp: joinCharacter.maxHp, ac: joinCharacter.armorClass,
                                                                                rulesetId: joinCharacter.rulesetId, notAllowed: held.map(i => ({ type: i.type, id: i.id, name: i.name })) })
                                        }
                                    }
                                }

                                // public persona (G21 part 2b) -- what OTHER players see instead of your real sheet
                                Label {
                                    visible: RoomClientService.connected && page.selectedJoinCharacterId.length > 0
                                    text: "PUBLIC PERSONA"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1
                                }
                                ColumnLayout {
                                    visible: RoomClientService.connected && page.selectedJoinCharacterId.length > 0 && !page.personaEditing
                                    Layout.fillWidth: true
                                    spacing: Theme.space2
                                    Text {
                                        Layout.fillWidth: true
                                        text: RoomClientService.persona.enabled
                                              ? ("Showing a cover identity: " + RoomClientService.persona.name + " · HP " + RoomClientService.persona.hp + "/" + RoomClientService.persona.maxHp + " · AC " + RoomClientService.persona.ac)
                                              : "Showing your real sheet to other players."
                                        color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap
                                    }
                                    RowLayout {
                                        spacing: Theme.space4
                                        PushButton { text: RoomClientService.persona.enabled ? "Edit" : "Set up a cover identity"; implicitHeight: 28; onClicked: page.openPersonaEditor() }
                                        PushButton {
                                            visible: RoomClientService.persona.enabled
                                            text: "Show my real sheet"; implicitHeight: 28
                                            onClicked: RoomClientService.setPersona(false, RoomClientService.persona.name, RoomClientService.persona.hp, RoomClientService.persona.maxHp, RoomClientService.persona.ac)
                                        }
                                    }
                                }
                                ColumnLayout {
                                    visible: RoomClientService.connected && page.selectedJoinCharacterId.length > 0 && page.personaEditing
                                    Layout.fillWidth: true
                                    spacing: Theme.space3
                                    Text {
                                        Layout.fillWidth: true
                                        text: "These values replace your real name, HP, max HP and AC for every other player at the table. You always see your own real sheet, and so does the DM."
                                        color: Theme.dim; font.pixelSize: Theme.fontLabel; wrapMode: Text.Wrap
                                    }
                                    FieldInput {
                                        id: personaNameField
                                        Layout.fillWidth: true; Layout.preferredHeight: 32
                                        placeholderText: "Name shown to others"; placeholderTextColor: Theme.dim
                                        color: Theme.text; font.pixelSize: Theme.fontBodyLarge; leftPadding: Theme.space4
                                        background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: personaNameField.activeFocus ? Theme.gold : Theme.border }
                                    }
                                    RowLayout {
                                        spacing: Theme.space4
                                        FieldInput {
                                            id: personaHpField
                                            Layout.preferredWidth: 70; Layout.preferredHeight: 32
                                            placeholderText: "HP"; placeholderTextColor: Theme.dim
                                            validator: IntValidator { bottom: 0 }
                                            color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontMono; leftPadding: Theme.space4
                                            background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: personaHpField.activeFocus ? Theme.gold : Theme.border }
                                        }
                                        FieldInput {
                                            id: personaMaxHpField
                                            Layout.preferredWidth: 70; Layout.preferredHeight: 32
                                            placeholderText: "Max HP"; placeholderTextColor: Theme.dim
                                            validator: IntValidator { bottom: 1 }
                                            color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontMono; leftPadding: Theme.space4
                                            background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: personaMaxHpField.activeFocus ? Theme.gold : Theme.border }
                                        }
                                        FieldInput {
                                            id: personaAcField
                                            Layout.preferredWidth: 70; Layout.preferredHeight: 32
                                            placeholderText: "AC"; placeholderTextColor: Theme.dim
                                            validator: IntValidator { bottom: 0 }
                                            color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontMono; leftPadding: Theme.space4
                                            background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: personaAcField.activeFocus ? Theme.gold : Theme.border }
                                        }
                                    }
                                    RowLayout {
                                        spacing: Theme.space4
                                        PushButton {
                                            text: "Save"; primary: true; implicitHeight: 28
                                            enabled: personaNameField.text.trim().length > 0 && personaMaxHpField.text.length > 0
                                            onClicked: {
                                                RoomClientService.setPersona(true, personaNameField.text.trim(), parseInt(personaHpField.text, 10) || 0,
                                                                              parseInt(personaMaxHpField.text, 10) || 1, parseInt(personaAcField.text, 10) || 0)
                                                page.personaEditing = false
                                            }
                                        }
                                        PushButton { text: "Cancel"; implicitHeight: 28; onClicked: page.personaEditing = false }
                                    }
                                }

                                // rewards (G21 part 2b) -- the DM's own granted rewards, accept/modify(a free-text note)/reject
                                Label {
                                    visible: RoomClientService.connected && page.selectedJoinCharacterId.length > 0 &&
                                             (RoomClientService.pendingRewards.length > 0 || RoomClientService.resolvedRewards.length > 0)
                                    text: "REWARDS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1
                                }
                                Repeater {
                                    model: (RoomClientService.connected && page.selectedJoinCharacterId.length > 0) ? RoomClientService.pendingRewards : []
                                    delegate: ColumnLayout {
                                        id: rewardRow
                                        required property var modelData
                                        Layout.fillWidth: true
                                        spacing: Theme.space2
                                        Text {
                                            Layout.fillWidth: true
                                            text: rewardRow.modelData.label + (rewardRow.modelData.description ? " — " + rewardRow.modelData.description : "")
                                            color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap
                                        }
                                        RowLayout {
                                            visible: page.modifyingRewardId !== rewardRow.modelData.id
                                            spacing: Theme.space4
                                            PushButton { text: "Accept"; implicitHeight: 28; primary: true; onClicked: RoomClientService.respondReward(rewardRow.modelData.id, "accept") }
                                            PushButton { text: "Modify"; implicitHeight: 28; onClicked: { page.modifyingRewardId = rewardRow.modelData.id; rewardModifyNote.text = "" } }
                                            PushButton { text: "Reject"; implicitHeight: 28; onClicked: RoomClientService.respondReward(rewardRow.modelData.id, "reject") }
                                        }
                                        ColumnLayout {
                                            visible: page.modifyingRewardId === rewardRow.modelData.id
                                            Layout.fillWidth: true
                                            spacing: Theme.space3
                                            FieldInput {
                                                id: rewardModifyNote
                                                Layout.fillWidth: true; Layout.preferredHeight: 32
                                                placeholderText: "Your version"; placeholderTextColor: Theme.dim
                                                color: Theme.text; font.pixelSize: Theme.fontBodyLarge; leftPadding: Theme.space4
                                                background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: rewardModifyNote.activeFocus ? Theme.gold : Theme.border }
                                            }
                                            RowLayout {
                                                spacing: Theme.space4
                                                PushButton {
                                                    text: "Accept with my note"; primary: true; implicitHeight: 28
                                                    enabled: rewardModifyNote.text.trim().length > 0
                                                    onClicked: { RoomClientService.respondReward(rewardRow.modelData.id, "modify", rewardModifyNote.text.trim()); page.modifyingRewardId = "" }
                                                }
                                                PushButton { text: "Cancel"; implicitHeight: 28; onClicked: page.modifyingRewardId = "" }
                                            }
                                        }
                                    }
                                }
                                Repeater {
                                    model: (RoomClientService.connected && page.selectedJoinCharacterId.length > 0) ? RoomClientService.resolvedRewards : []
                                    delegate: Text {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        text: modelData.label + " — " + modelData.status.toLowerCase() + (modelData.playerNote ? " (" + modelData.playerNote + ")" : "")
                                        color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap
                                    }
                                }

                                // rule suggestions (G21 part 2b) -- propose a house-rule change for the DM to review
                                Label {
                                    visible: RoomClientService.connected && page.selectedJoinCharacterId.length > 0
                                    text: "RULE SUGGESTIONS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1
                                }
                                Repeater {
                                    model: (RoomClientService.connected && page.selectedJoinCharacterId.length > 0) ? RoomClientService.mySuggestions : []
                                    delegate: ColumnLayout {
                                        id: sugRow
                                        required property var modelData
                                        Layout.fillWidth: true
                                        spacing: Theme.hairline
                                        Text { text: sugRow.modelData.rule + " — " + sugRow.modelData.status.toLowerCase(); color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
                                        Text { Layout.fillWidth: true; text: "Proposed: " + sugRow.modelData.proposedValue; color: Theme.dim; font.pixelSize: Theme.fontLabel; wrapMode: Text.Wrap }
                                        Text { visible: !!sugRow.modelData.dmResponse; Layout.fillWidth: true; text: "DM's version: " + sugRow.modelData.dmResponse; color: Theme.dim; font.pixelSize: Theme.fontLabel; wrapMode: Text.Wrap }
                                    }
                                }
                                ColumnLayout {
                                    visible: RoomClientService.connected && page.selectedJoinCharacterId.length > 0 && page.suggestOpen
                                    Layout.fillWidth: true
                                    spacing: Theme.space3
                                    FieldInput {
                                        id: suggestRuleField
                                        Layout.fillWidth: true; Layout.preferredHeight: 32
                                        placeholderText: "Rule (e.g. Flanking)"; placeholderTextColor: Theme.dim
                                        color: Theme.text; font.pixelSize: Theme.fontBodyLarge; leftPadding: Theme.space4
                                        background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: suggestRuleField.activeFocus ? Theme.gold : Theme.border }
                                    }
                                    FieldInput {
                                        id: suggestValueField
                                        Layout.fillWidth: true; Layout.preferredHeight: 32
                                        placeholderText: "Proposed change"; placeholderTextColor: Theme.dim
                                        color: Theme.text; font.pixelSize: Theme.fontBodyLarge; leftPadding: Theme.space4
                                        background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: suggestValueField.activeFocus ? Theme.gold : Theme.border }
                                    }
                                    FieldInput {
                                        id: suggestNoteField
                                        Layout.fillWidth: true; Layout.preferredHeight: 32
                                        placeholderText: "Why (optional)"; placeholderTextColor: Theme.dim
                                        color: Theme.text; font.pixelSize: Theme.fontBodyLarge; leftPadding: Theme.space4
                                        background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: suggestNoteField.activeFocus ? Theme.gold : Theme.border }
                                    }
                                    RowLayout {
                                        spacing: Theme.space4
                                        PushButton {
                                            text: "Send"; primary: true; implicitHeight: 28
                                            enabled: suggestRuleField.text.trim().length > 0 && suggestValueField.text.trim().length > 0
                                            onClicked: {
                                                RoomClientService.suggestRule(suggestRuleField.text.trim(), suggestValueField.text.trim(), suggestNoteField.text.trim())
                                                page.suggestOpen = false; suggestRuleField.text = ""; suggestValueField.text = ""; suggestNoteField.text = ""
                                            }
                                        }
                                        PushButton { text: "Cancel"; implicitHeight: 28; onClicked: page.suggestOpen = false }
                                    }
                                }
                                PushButton {
                                    visible: RoomClientService.connected && page.selectedJoinCharacterId.length > 0 && !page.suggestOpen
                                    text: "+ Suggest a rule change"; implicitHeight: 28; onClicked: page.suggestOpen = true
                                }

                                PushButton { visible: RoomClientService.connected; Layout.fillWidth: true; text: "Leave"; onClicked: RoomClientService.disconnectFromRoom() }
                            }
                        }
                    }

                    Label { text: "COMBAT LOG"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.margins: Theme.space8; Layout.bottomMargin: Theme.space4 }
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
                                Text { width: parent.width; text: logRow.modelData.text; color: logRow.modelData.hidden ? Theme.gold : Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap }
                                Text { text: "Round " + logRow.modelData.round + (logRow.modelData.hidden ? " · only you see this" : ""); color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel }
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
        for (let i = 0; i < areaRows.count; ++i) {
            const row = areaRows.itemAt(i)
            if (row && row.mode !== "none") out.push({ id: row.modelData.id, saved: row.mode === "save" })
        }
        return out
    }
    function areaPreviewFor(id) {
        const amount = amountOf(areaAmount)
        if (amount <= 0) return null
        const targets = areaTargets()
        if (targets.length === 0) return null
        const rows = enc.previewArea(amount, areaHalf.checked, targets)
        for (const r of rows) if (r.id === id) return r
        return null
    }
    function resetArea() {
        for (let i = 0; i < areaRows.count; ++i) {
            const row = areaRows.itemAt(i)
            if (row) row.mode = "none"
        }
        areaVersion++
    }

    // ── adding to the fight ──────────────────────────────────────────────────────────────────────────────────────────────
    C.Popup {
        id: addDialog
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 760
        height: 560
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        property var kept: []
        property var monsters: []
        function openDialog() {
            searchField.text = ""
            kept = enc.keptCharacters()
            monsters = enc.findMonsters("")
            open()
        }
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: RowLayout {
            spacing: Theme.space10
            ColumnLayout {
                Layout.preferredWidth: 340
                Layout.fillHeight: true
                spacing: Theme.space5
                Text { text: "Characters"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
                Label { visible: addDialog.kept.length === 0; text: "No characters are kept on this computer yet."; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: Theme.space3
                    model: addDialog.kept
                    delegate: Rectangle {
                        id: keptRow
                        required property var modelData
                        width: ListView.view.width
                        height: 48
                        radius: Theme.radiusLg
                        color: Theme.surface
                        border.color: Theme.border
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.space6
                            anchors.rightMargin: Theme.space4
                            Text { Layout.fillWidth: true; text: keptRow.modelData.name + "  ·  level " + keptRow.modelData.level; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; elide: Text.ElideRight }
                            PushButton {
                                text: keptRow.modelData.inFight ? "In the fight" : "Add"
                                enabled: !keptRow.modelData.inFight
                                implicitHeight: 30
                                onClicked: { enc.addCharacter(keptRow.modelData.id); addDialog.kept = enc.keptCharacters() }
                            }
                        }
                    }
                }
            }
            Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.border }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: Theme.space5
                Text { text: "Monsters"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
                FieldInput {
                    id: searchField
                    Layout.fillWidth: true
                    Layout.preferredHeight: 38
                    placeholderText: "Search the library"; placeholderTextColor: Theme.dim
                    color: Theme.text; font.pixelSize: Theme.fontEmphasis; font.family: Theme.fontUi
                    leftPadding: Theme.space6
                    background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: searchField.activeFocus ? Theme.gold : Theme.border }
                    onTextEdited: addDialog.monsters = enc.findMonsters(text)
                }
                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: Theme.space3
                    model: addDialog.monsters
                    delegate: Rectangle {
                        id: monsterRow
                        required property var modelData
                        width: ListView.view.width
                        height: 50
                        radius: Theme.radiusLg
                        color: Theme.surface
                        border.color: Theme.border
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.space6
                            anchors.rightMargin: Theme.space4
                            spacing: Theme.space5
                            Text { Layout.preferredWidth: 60; text: monsterRow.modelData.cr; color: Theme.gold; font.family: Theme.fontMono; font.pixelSize: Theme.fontBody }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Text { text: monsterRow.modelData.name; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium }
                                Text { text: monsterRow.modelData.stats; color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel }
                            }
                            PushButton { text: "Add"; implicitHeight: 30; onClicked: enc.addMonster(monsterRow.modelData.id, 1) }
                            PushButton { text: "×4"; implicitHeight: 30; onClicked: enc.addMonster(monsterRow.modelData.id, 4) }
                        }
                    }
                }
                PushButton { Layout.alignment: Qt.AlignRight; text: "Done"; primary: true; onClicked: addDialog.close() }
            }
        }
    }

    // ── a check only the DM sees ─────────────────────────────────────────────────────────────────────────────────────────
    C.Popup {
        id: hiddenDialog
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 400
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        property string result: ""
        function openDialog() {
            whatField.text = ""
            modField.text = "0"
            result = ""
            open()
        }
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space6
            Text { text: "Secret roll"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
            Label { Layout.fillWidth: true; text: "A d20 roll the players are not shown. It goes in the log as a line only you see."; color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone }
            FieldText { id: whatField; Layout.fillWidth: true; label: "What for"; placeholder: "Perception of the goblin scout" }
            FieldText { id: modField; Layout.fillWidth: true; label: "Modifier"; text: "0" }
            Text {
                visible: hiddenDialog.result.length > 0
                Layout.alignment: Qt.AlignHCenter
                text: hiddenDialog.result
                color: Theme.gold; font.family: Theme.fontMono; font.pixelSize: Theme.fontHeadlineSmall
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { Layout.fillWidth: true; text: "Close"; onClicked: hiddenDialog.close() }
                PushButton {
                    Layout.fillWidth: true
                    text: "Roll"
                    primary: true
                    onClicked: {
                        const r = enc.hiddenCheck(whatField.text, parseInt(modField.text) || 0)
                        hiddenDialog.result = String(r.total)
                    }
                }
            }
        }
    }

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
            Text { text: "Clear the encounter?"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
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
            Text { text: "End the session?"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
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
