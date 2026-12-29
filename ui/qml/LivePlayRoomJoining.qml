import QtQuick
import QtQuick.Layouts
import Grimoire

// The room panel's joining part (G21): joining someone else's room, playing a character there, answering the DM's requests, a public persona, rewards and rule suggestions.
ColumnLayout {
    // what it uses from the page it sits in
    property var joinCharacter
    property var openPrepDialog
    property var page
    // its parts the page reaches
    property alias personaAcField: personaAcField
    property alias personaHpField: personaHpField
    property alias personaMaxHpField: personaMaxHpField
    property alias personaNameField: personaNameField
    visible: page.roomMode === "join"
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
        text: "Only join protected rooms"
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
        text: "Play as"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold
    }
    Chips {
        visible: !RoomClientService.connected
        Layout.fillWidth: true
        options: [{ id: "", label: "Just watch" }].concat(joinCharacter.kept.storedCharacters().map(c => ({ id: c.id, label: c.name })))
        value: page.selectedJoinCharacterId
        onPicked: id => page.selectedJoinCharacterId = id
    }
    GridLayout {
        visible: !RoomClientService.connected
        Layout.fillWidth: true
        columns: page.tight ? 1 : 2
        columnSpacing: Theme.space4
        rowSpacing: Theme.space4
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
            objectName: "joinPort"
            Layout.preferredWidth: 90; Layout.preferredHeight: 34
            text: "7743"
            color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontUi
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
            objectName: "prepProblem"
            visible: RoomClientService.prepProblem.length > 0
            Layout.fillWidth: true
            text: RoomClientService.prepProblem
            textFormat: Text.PlainText
            color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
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
                                      ? joinCharacter.kept.roomPolicyIssues(page.selectedJoinCharacterId, RoomClientService.campaignPolicy) : []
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
            Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: ally.modelData.nickname + (ally.modelData.dm ? "  (DM)" : "") + (ally.modelData.self ? "  (you)" : ""); color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight }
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
                textFormat: Text.PlainText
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
        text: "The DM asks"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold
    }
    Repeater {
        model: (RoomClientService.connected && page.selectedJoinCharacterId.length > 0) ? RoomClientService.pendingRequests : []
        delegate: ColumnLayout {
            id: request
            required property var modelData
            Layout.fillWidth: true
            spacing: Theme.space2
            Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: request.modelData.label; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.Medium; wrapMode: Text.Wrap }
            Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: page.describeChanges(request.modelData.originalChanges); color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap }
            Text {
                textFormat: Text.PlainText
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
                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: "Change the amounts, then accept your version. The DM sees both."; color: Theme.dim; font.pixelSize: Theme.fontLabel; wrapMode: Text.Wrap }
                Repeater {
                    model: request.modelData.originalChanges
                    delegate: RowLayout {
                        id: amountRow
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        spacing: Theme.space4
                        Text {
                            textFormat: Text.PlainText
                            visible: !page.isNumericChange(amountRow.modelData)
                            Layout.fillWidth: true
                            text: page.describeChange(amountRow.modelData)
                            color: Theme.muted; font.pixelSize: Theme.fontBody
                        }
                        Text {
                            textFormat: Text.PlainText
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
                            color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontUi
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
        text: "Resolved"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold
    }
    Repeater {
        model: (RoomClientService.connected && page.selectedJoinCharacterId.length > 0) ? RoomClientService.resolvedRequests : []
        delegate: ColumnLayout {
            id: resolvedRequest
            required property var modelData
            Layout.fillWidth: true
            spacing: Theme.hairline
            Text { textFormat: Text.PlainText; text: resolvedRequest.modelData.label + " — " + resolvedRequest.modelData.status.toLowerCase(); color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
            Text {
                textFormat: Text.PlainText
                visible: resolvedRequest.modelData.finalApplied.length > 0
                Layout.fillWidth: true
                text: "Applied: " + page.describeChanges(resolvedRequest.modelData.finalApplied)
                color: Theme.dim; font.pixelSize: Theme.fontLabel; wrapMode: Text.Wrap
            }
        }
    }
    // What the DM reads of the character: its name, the hit points a hit reaches (a beast form's own while in one) and AC. A change on the character's own
    // sheet is told to the room too; one made here is told below, before this runs.
    readonly property string looks: [joinCharacter.name, joinCharacter.shownHp, joinCharacter.shownMaxHp, joinCharacter.armorClass].join("/")
    property string reportedLooks: ""
    onLooksChanged: Qt.callLater(reportNewLooks)
    function reportNewLooks() {
        if (RoomClientService.connected && page.selectedJoinCharacterId.length > 0 && page.reportedCharacter && looks !== reportedLooks) reportCharacter()
    }
    function reportCharacter() {
        reportedLooks = looks
        page.reportedPolicy = JSON.stringify(RoomClientService.campaignPolicy)
        const held = joinCharacter.kept.roomPolicyIssues(page.selectedJoinCharacterId, RoomClientService.campaignPolicy)
        RoomClientService.reportCharacter({ name: joinCharacter.name, hp: joinCharacter.shownHp, maxHp: joinCharacter.shownMaxHp, ac: joinCharacter.armorClass,
                                            rulesetId: joinCharacter.rulesetId, notAllowed: held.map(i => ({ type: i.type, id: i.id, name: i.name })) })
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
            if (accepted.length > 0 || !page.reportedCharacter || JSON.stringify(RoomClientService.campaignPolicy) !== page.reportedPolicy) {
                page.reportedCharacter = true
                reportCharacter()
            }
        }
    }

    // public persona (G21 part 2b) -- what OTHER players see instead of your real sheet
    Label {
        visible: RoomClientService.connected && page.selectedJoinCharacterId.length > 0
        text: "Public persona"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold
    }
    ColumnLayout {
        visible: RoomClientService.connected && page.selectedJoinCharacterId.length > 0 && !page.personaEditing
        Layout.fillWidth: true
        spacing: Theme.space2
        Text {
            textFormat: Text.PlainText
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
            textFormat: Text.PlainText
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
                color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontUi; leftPadding: Theme.space4
                background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: personaHpField.activeFocus ? Theme.gold : Theme.border }
            }
            FieldInput {
                id: personaMaxHpField
                Layout.preferredWidth: 70; Layout.preferredHeight: 32
                placeholderText: "Max HP"; placeholderTextColor: Theme.dim
                validator: IntValidator { bottom: 1 }
                color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontUi; leftPadding: Theme.space4
                background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: personaMaxHpField.activeFocus ? Theme.gold : Theme.border }
            }
            FieldInput {
                id: personaAcField
                Layout.preferredWidth: 70; Layout.preferredHeight: 32
                placeholderText: "AC"; placeholderTextColor: Theme.dim
                validator: IntValidator { bottom: 0 }
                color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontUi; leftPadding: Theme.space4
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
        text: "Rewards"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold
    }
    Repeater {
        model: (RoomClientService.connected && page.selectedJoinCharacterId.length > 0) ? RoomClientService.pendingRewards : []
        delegate: ColumnLayout {
            id: rewardRow
            required property var modelData
            Layout.fillWidth: true
            spacing: Theme.space2
            Text {
                textFormat: Text.PlainText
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
            textFormat: Text.PlainText
            required property var modelData
            Layout.fillWidth: true
            text: modelData.label + " — " + modelData.status.toLowerCase() + (modelData.playerNote ? " (" + modelData.playerNote + ")" : "")
            color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap
        }
    }

    // rule suggestions (G21 part 2b) -- propose a house-rule change for the DM to review
    Label {
        visible: RoomClientService.connected && page.selectedJoinCharacterId.length > 0
        text: "Rule suggestions"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold
    }
    Repeater {
        model: (RoomClientService.connected && page.selectedJoinCharacterId.length > 0) ? RoomClientService.mySuggestions : []
        delegate: ColumnLayout {
            id: sugRow
            required property var modelData
            Layout.fillWidth: true
            spacing: Theme.hairline
            Text { textFormat: Text.PlainText; text: sugRow.modelData.rule + " — " + sugRow.modelData.status.toLowerCase(); color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
            Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: "Proposed: " + sugRow.modelData.proposedValue; color: Theme.dim; font.pixelSize: Theme.fontLabel; wrapMode: Text.Wrap }
            Text { textFormat: Text.PlainText; visible: !!sugRow.modelData.dmResponse; Layout.fillWidth: true; text: "DM's version: " + sugRow.modelData.dmResponse; color: Theme.dim; font.pixelSize: Theme.fontLabel; wrapMode: Text.Wrap }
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
