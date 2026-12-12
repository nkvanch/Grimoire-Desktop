import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// What the DM can do to the table beyond the fight itself: put an effect on players, ask one of them for a change to their character,
// grant a reward, add to the session recap, and answer what players suggest. Every one goes through the room's host, which is what
// decides who is told what.
C.Popup {
    id: root
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 700
    height: Math.min(parent ? parent.height - 60 : 640, 640)
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside

    property string tab: "effect"
    property string status: ""
    // a backend with no room/character context needed, purely to persist a rules edit into its saved campaign (G23)
    // the window's one campaign book (CampaignsPage's): a second one read at start-up would write its old copy back over later changes
    property var campaignsBackend: null

    // who is here to be targeted: the players of the room
    readonly property var players: {
        const out = []
        for (const p of RoomService.participants) out.push({ id: p.id, label: p.nickname })
        return out
    }

    function say(why, done) { status = why.length === 0 ? done : why }
    function uid(prefix) { return prefix + "-" + Date.now().toString(36) + Math.floor(Math.random() * 1000) }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        spacing: Theme.space6
        RowLayout {
            Layout.fillWidth: true
            Text { textFormat: Text.PlainText; text: "Room tools"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold; Layout.fillWidth: true }
            PushButton { text: "Close"; onClicked: root.close() }
        }
        Chips {
            Layout.fillWidth: true
            pills: true
            options: [{ id: "effect", label: "Effects" }, { id: "ask", label: "Ask a player" }, { id: "reward", label: "Rewards" },
                      { id: "log", label: "Recap" }, { id: "suggest", label: "From players" }, { id: "campaign", label: "Campaign rules" }]
            value: root.tab
            onPicked: id => { root.tab = id; root.status = "" }
        }
        Label {
            visible: root.status.length > 0
            Layout.fillWidth: true
            text: root.status
            color: Theme.gold; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
        }

        C.ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true
            C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

            ColumnLayout {
                width: scroll.availableWidth
                spacing: Theme.space7

                // ── effects ─────────────────────────────────────────────────────────────────────────────────────────────
                ColumnLayout {
                    visible: root.tab === "effect"
                    Layout.fillWidth: true
                    spacing: Theme.space6
                    FieldText { id: effectName; Layout.fillWidth: true; label: "Name (players see it, unless it is secret)"; placeholder: "Bless"
                                onEdited: v => text = v }
                    Label { text: "WHAT IT CHANGES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Chips { id: effectStat; pills: true; value: "ac"
                            options: [{ id: "ac", label: "AC" }, { id: "speed", label: "Speed" }, { id: "initiative", label: "Initiative" }, { id: "save", label: "Saves" },
                                      { id: "spell_attack", label: "Spell attack" }, { id: "spell_dc", label: "Spell DC" }]
                            onPicked: id => value = id }
                    RowLayout {
                        spacing: Theme.space6
                        FieldText { id: effectAmount; Layout.preferredWidth: 120; label: "By (add)"; text: "1"; onEdited: v => text = v }
                        FieldText { id: effectRounds; Layout.preferredWidth: 160; label: "For rounds (blank: until ended)"; text: ""; onEdited: v => text = v }
                    }
                    Label { text: "WHO SEES IT"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Chips { id: effectVisibility; value: "public"
                            options: [{ id: "public", label: "Everyone" }, { id: "target", label: "Only who it is on" }, { id: "secret", label: "Secret (no name)" }]
                            onPicked: id => value = id }
                    Label { text: "ON WHOM"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Chips { id: effectTargets; multi: true; pills: true; options: root.players; value: []
                            onPicked: id => { const l = value.slice(); const i = l.indexOf(id); if (i >= 0) l.splice(i, 1); else l.push(id); value = l } }
                    PushButton {
                        text: "Put it on them"
                        primary: true
                        enabled: effectTargets.value.length > 0 && (effectVisibility.value === "secret" || effectName.text.trim().length > 0)
                        onClicked: {
                            const rounds = parseInt(effectRounds.text)
                            const fx = {
                                id: root.uid("fx"),
                                name: effectVisibility.value === "secret" ? null : effectName.text.trim(),
                                description: null, source: null,
                                visibility: effectVisibility.value,
                                components: [{ stat: effectStat.value, operation: "add", value: parseInt(effectAmount.text) || 0 }],
                                duration: rounds > 0 ? { unit: "rounds", total: rounds, remaining: rounds } : { unit: "manual" }
                            }
                            root.say(RoomService.dmOp("dm.apply_effect", { effect: fx, targets: effectTargets.value }), "Done.")
                        }
                    }
                    RowLayout {
                        visible: RoomService.effects.length > 0
                        Label { text: "RUNNING"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.fillWidth: true }
                        PushButton { text: "A round passes"; implicitHeight: 28; onClicked: root.say(RoomService.dmOp("dm.tick_rounds", { rounds: 1 }), "A round passed.") }
                    }
                    Repeater {
                        model: RoomService.effects
                        delegate: RowLayout {
                            id: fxRow
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: Theme.space5
                            Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: fxRow.modelData.name + "  ·  " + fxRow.modelData.targets + (fxRow.modelData.remaining >= 0 ? "  ·  " + fxRow.modelData.remaining + " rounds left" : "")
                                   color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight }
                            PushButton { text: "End"; implicitHeight: 26; onClicked: root.say(RoomService.dmOp("dm.end_effect", { effectId: fxRow.modelData.id }), "Ended.") }
                        }
                    }
                }

                // ── ask a player ────────────────────────────────────────────────────────────────────────────────────────
                ColumnLayout {
                    visible: root.tab === "ask"
                    Layout.fillWidth: true
                    spacing: Theme.space6
                    Label { Layout.fillWidth: true; text: "A player is asked, and accepts, changes or refuses on their phone. Nothing is done to their character until they agree."
                            color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone }
                    Chips { id: askTarget; pills: true; options: root.players; value: ""; onPicked: id => value = id }
                    RowLayout {
                        spacing: Theme.space6
                        FieldText { id: askAmount; Layout.preferredWidth: 120; label: "Amount"; text: ""; onEdited: v => text = v }
                        Chips { id: askKind; value: "damage"
                                options: [{ id: "damage", label: "Damage" }, { id: "heal", label: "Heal" }, { id: "temp", label: "Temporary HP" }]
                                onPicked: id => value = id }
                    }
                    FieldText { id: askLabel; Layout.fillWidth: true; label: "What happened"; placeholder: "Caught in the fireball"; onEdited: v => text = v }
                    PushButton {
                        text: "Ask"
                        primary: true
                        enabled: askTarget.value.length > 0 && (parseInt(askAmount.text) || 0) > 0
                        onClicked: {
                            const n = parseInt(askAmount.text)
                            const change = askKind.value === "damage" ? { kind: "hp", delta: -n } : (askKind.value === "heal" ? { kind: "hp", delta: n } : { kind: "temp_hp", amount: n })
                            root.say(RoomService.askParticipant(askTarget.value, askLabel.text.trim().length > 0 ? askLabel.text.trim() : "A change", [change]), "Asked.")
                        }
                    }
                    Label { visible: RoomService.requests.length > 0; text: "ASKED SO FAR"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Repeater {
                        model: RoomService.requests
                        delegate: RowLayout {
                            id: rqRow
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: Theme.space5
                            Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: rqRow.modelData.target + "  ·  " + rqRow.modelData.label + "  ·  " + rqRow.modelData.status.toLowerCase() + (rqRow.modelData.stale ? "  ·  their character has changed since you asked" : "")
                                   color: rqRow.modelData.stale ? Theme.gold : Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight }
                            PushButton { visible: rqRow.modelData.status === "PENDING" && rqRow.modelData.stale; text: "Ask again"; implicitHeight: 26; primary: true
                                         onClicked: root.say(RoomService.askAgain(rqRow.modelData.id), "Asked again, against their character as it is now.") }
                            PushButton { visible: rqRow.modelData.status === "PENDING"; text: "Withdraw"; implicitHeight: 26
                                         onClicked: root.say(RoomService.dmOp("dm.cancel_request", { requestId: rqRow.modelData.id }), "Withdrawn.") }
                        }
                    }
                }

                // ── rewards ─────────────────────────────────────────────────────────────────────────────────────────────
                ColumnLayout {
                    visible: root.tab === "reward"
                    Layout.fillWidth: true
                    spacing: Theme.space6
                    Chips { id: rewardTarget; pills: true; options: root.players; value: ""; onPicked: id => value = id }
                    FieldText { id: rewardLabel; Layout.fillWidth: true; label: "The reward"; placeholder: "Mark of the Forge"; onEdited: v => text = v }
                    Chips { id: rewardKind; pills: true; value: "campaign_boon"
                            options: [{ id: "campaign_boon", label: "Boon" }, { id: "resource", label: "Resource" }, { id: "proficiency", label: "Proficiency" },
                                      { id: "homebrew_feature", label: "Feature" }, { id: "reward_tier", label: "Tier" }, { id: "permanent_modifier", label: "Permanent modifier" }]
                            onPicked: id => value = id }
                    FieldText { id: rewardTrack; visible: rewardKind.value === "reward_tier"; Layout.fillWidth: true; label: "Track (a later tier replaces an earlier one)"; placeholder: "Forge"; onEdited: v => text = v }
                    PushButton {
                        text: "Grant"
                        primary: true
                        enabled: rewardTarget.value.length > 0 && rewardLabel.text.trim().length > 0
                        onClicked: {
                            const f = { rewardId: root.uid("rw"), targetId: rewardTarget.value, rewardKind: rewardKind.value, label: rewardLabel.text.trim() }
                            if (rewardKind.value === "reward_tier" && rewardTrack.text.trim().length > 0) f.tierTrack = rewardTrack.text.trim()
                            root.say(RoomService.dmOp("dm.grant_reward", f), "Granted.")
                        }
                    }
                    Label { visible: RoomService.rewards.length > 0; text: "GRANTED"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Repeater {
                        model: RoomService.rewards
                        delegate: RowLayout {
                            id: rwRow
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: Theme.space5
                            Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: rwRow.modelData.target + "  ·  " + rwRow.modelData.label + "  ·  " + rwRow.modelData.status.toLowerCase() + (rwRow.modelData.note.length > 0 ? "  ·  “" + rwRow.modelData.note + "”" : "")
                                   color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight }
                            PushButton { visible: rwRow.modelData.status === "PENDING"; text: "Withdraw"; implicitHeight: 26
                                         onClicked: root.say(RoomService.dmOp("dm.cancel_reward", { rewardId: rwRow.modelData.id }), "Withdrawn.") }
                        }
                    }
                }

                // ── the recap ───────────────────────────────────────────────────────────────────────────────────────────
                ColumnLayout {
                    visible: root.tab === "log"
                    Layout.fillWidth: true
                    spacing: Theme.space6
                    Label { Layout.fillWidth: true; text: "The recap is what the whole table can read afterwards. Add what mattered; nothing is added by itself."
                            color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone }
                    Chips { id: logKind; pills: true; value: "major_event"
                            options: [{ id: "major_event", label: "Major event" }, { id: "encounter_outcome", label: "Fight" }, { id: "npc_death", label: "NPC death" },
                                      { id: "quest_outcome", label: "Quest" }, { id: "milestone", label: "Milestone" }, { id: "rule_change", label: "Rule" }, { id: "custom_note", label: "Note" }]
                            onPicked: id => value = id }
                    FieldText { id: logText; Layout.fillWidth: true; multiline: true; label: "What happened"; onEdited: v => text = v }
                    PushButton {
                        text: "Add to the recap"
                        primary: true
                        enabled: logText.text.trim().length > 0
                        onClicked: root.say(RoomService.dmOp("dm.add_session_log", { entryId: root.uid("log"), logKind: logKind.value, text: logText.text.trim() }), "Added.")
                    }
                    Repeater {
                        model: RoomService.sessionLog
                        delegate: Text {
                            textFormat: Text.PlainText
                            required property var modelData
                            Layout.fillWidth: true
                            text: modelData.text
                            color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap
                        }
                    }
                }

                // ── the campaign's rules for the room ───────────────────────────────────────────────────────────────────
                ColumnLayout {
                    id: campaignTab
                    visible: root.tab === "campaign"
                    Layout.fillWidth: true
                    spacing: Theme.space6
                    readonly property var linked: RoomService.campaign
                    readonly property bool isLinked: !!linked.campaignId

                    function list(text) { return text.split(",").map(x => x.trim()).filter(x => x.length > 0) }
                    function fill() {
                        const c = RoomService.campaign
                        cpName.text = c.name || ""
                        cpRuleset.value = c.rulesetId || ""
                        cpMaxLevel.text = c.maxLevel ? String(c.maxLevel) : ""
                        cpVisibility.value = c.monsterHpVisibilityDefault || "standard"
                        cpAutoRewards.checked = c.permanentRewardsAutomatic === true
                        cpSuggest.checked = c.ruleSuggestionsEnabled !== false
                        cpFreeEdit.checked = c.freeEditAllowed !== false
                        cpHomebrew.checked = c.homebrewNeedsApproval === true
                        cpVariants.text = (c.combatVariants || []).join(", ")
                        cpBannedSub.text = (c.bannedSubclassIds || []).join(", ")
                        cpBannedPacks.text = (c.bannedPackIds || []).join(", ")
                        cpRequired.text = (c.requiredPacks || []).map(p => p.name).join(", ")
                    }
                    Component.onCompleted: fill()
                    onVisibleChanged: if (visible) fill()

                    Label {
                        Layout.fillWidth: true
                        text: campaignTab.isLinked ? "This room is linked to \u201C" + campaignTab.linked.name + "\u201D. Change a rule and update it; players see the new rules at once."
                                                   : "Link a campaign so players can check their character against its rules before they commit, and so the table's defaults apply."
                        color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                    FieldText { id: cpName; Layout.fillWidth: true; label: "Campaign name"; onEdited: v => text = v }
                    Label { text: "RULESET"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Chips { id: cpRuleset; value: ""
                            options: [{ id: "", label: "Any" }].concat(Rulesets.playable().map(r => ({ id: r.id, label: r.label })))
                            onPicked: id => value = id }
                    RowLayout {
                        spacing: Theme.space6
                        FieldText { id: cpMaxLevel; Layout.preferredWidth: 160; label: "Highest level (blank: none)"; onEdited: v => text = v }
                    }
                    Label { text: "HOW MUCH OF A MONSTER THE TABLE SEES, BY DEFAULT"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Chips { id: cpVisibility; value: "standard"
                            options: [{ id: "hidden", label: "Nothing" }, { id: "minimal", label: "Its name" }, { id: "standard", label: "Name, how hurt, AC" }, { id: "full", label: "Everything" }]
                            onPicked: id => value = id }
                    Toggle { id: cpAutoRewards; text: "Rewards apply at once, without the player accepting"; onToggled: checked = !checked }
                    Toggle { id: cpSuggest; text: "Players may suggest rule changes"; checked: true; onToggled: checked = !checked }
                    Toggle { id: cpFreeEdit; text: "Players may edit their own sheets freely (a reminder to the table)"; checked: true; onToggled: checked = !checked }
                    Toggle { id: cpHomebrew; text: "Homebrew needs your approval (a reminder to the table)"; onToggled: checked = !checked }
                    FieldText { id: cpVariants; Layout.fillWidth: true; label: "Table variants (comma separated)"; placeholder: "Flanking: advantage, Crit = max + roll"; onEdited: v => text = v }
                    FieldText { id: cpBannedSub; Layout.fillWidth: true; label: "Banned subclasses (ids, comma separated)"; onEdited: v => text = v }
                    FieldText { id: cpBannedPacks; Layout.fillWidth: true; label: "Banned packs (ids, comma separated)"; onEdited: v => text = v }
                    FieldText { id: cpRequired; Layout.fillWidth: true; label: "Packs players need (names, comma separated)"; onEdited: v => text = v }
                    RowLayout {
                        spacing: Theme.space4
                        PushButton {
                            text: campaignTab.isLinked ? "Update the rules" : "Link to the room"
                            primary: true
                            enabled: cpName.text.trim().length > 0
                            onClicked: {
                                const name = cpName.text.trim()
                                const slug = name.toLowerCase().replace(/[^a-z0-9]+/g, "_").replace(/^_+|_+$/g, "") || "campaign"
                                const edited = {
                                    campaignId: campaignTab.isLinked ? campaignTab.linked.campaignId : slug,
                                    name: name,
                                    bannedPackIds: campaignTab.list(cpBannedPacks.text),
                                    bannedSubclassIds: campaignTab.list(cpBannedSub.text),
                                    requiredPacks: campaignTab.list(cpRequired.text).map(n => ({ id: n.toLowerCase().replace(/[^a-z0-9]+/g, "_"), name: n })),
                                    monsterHpVisibilityDefault: cpVisibility.value,
                                    permanentRewardsAutomatic: cpAutoRewards.checked,
                                    ruleSuggestionsEnabled: cpSuggest.checked,
                                    freeEditAllowed: cpFreeEdit.checked,
                                    homebrewNeedsApproval: cpHomebrew.checked,
                                    combatVariants: campaignTab.list(cpVariants.text)
                                }
                                // The room and the saved campaign each replace their rules whole, so what this tab does not edit is carried over from what is
                                // linked: how monster hit points and armor class are shown (set on the Campaigns page), and anything a newer app wrote.
                                const policy = Object.assign({}, campaignTab.isLinked ? campaignTab.linked : {}, edited)
                                delete policy.rulesetId   // these two are edited here: left empty, they are taken away
                                delete policy.maxLevel
                                if (cpRuleset.value.length > 0) policy.rulesetId = cpRuleset.value
                                const level = parseInt(cpMaxLevel.text)
                                if (level >= 1 && level <= Rulesets.maxLevel(cpRuleset.value)) policy.maxLevel = level
                                root.say(RoomService.dmOp("dm.select_campaign", { campaignRevision: Date.now(), policy: policy }), "The room's rules are set.")
                                // G23: a harmless no-op when policy.campaignId isn't a real saved campaign; a real
                                // persisted write when it is (e.g. the room was linked from the Campaigns page)
                                if (campaignsBackend) campaignsBackend.setRules(policy.campaignId, policy)
                                if (campaignsBackend) RoomService.setCampaignDmDevice(campaignsBackend.dmDeviceOf(policy.campaignId), campaignsBackend.dmDeviceKeyOf(policy.campaignId))   // its DM device seated on joining (decision 2)
                            }
                        }
                        PushButton { visible: campaignTab.isLinked; text: "Unlink"; onClicked: root.say(RoomService.dmOp("dm.unlink_campaign", {}), "Unlinked.") }
                    }
                }

                // ── what players suggest ────────────────────────────────────────────────────────────────────────────────
                ColumnLayout {
                    visible: root.tab === "suggest"
                    Layout.fillWidth: true
                    spacing: Theme.space6
                    Label { visible: RoomService.suggestions.length === 0; text: "No one has suggested a rule."; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge }
                    Repeater {
                        model: RoomService.suggestions
                        delegate: Rectangle {
                            id: sg
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredHeight: sgColumn.implicitHeight + 24
                            radius: Theme.radiusXl; color: Theme.surface; border.color: Theme.border
                            ColumnLayout {
                                id: sgColumn
                                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                                anchors.margins: Theme.space6
                                spacing: Theme.space3
                                Text { textFormat: Text.PlainText; text: sg.modelData.player + " suggests: " + sg.modelData.rule; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium }
                                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: sg.modelData.proposedValue; color: Theme.gold; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap }
                                Text { textFormat: Text.PlainText; visible: sg.modelData.note.length > 0; Layout.fillWidth: true; text: sg.modelData.note; color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap }
                                Text { textFormat: Text.PlainText; visible: sg.modelData.status !== "PENDING"; text: sg.modelData.status.toLowerCase() + (sg.modelData.response.length > 0 ? ": " + sg.modelData.response : ""); color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                                RowLayout {
                                    visible: sg.modelData.status === "PENDING"
                                    spacing: Theme.space4
                                    PushButton { text: "Accept"; implicitHeight: 28; onClicked: root.say(RoomService.dmOp("dm.resolve_rule_suggestion", { suggestionId: sg.modelData.id, decision: "accept" }), "Accepted.") }
                                    PushButton { text: "Decline"; implicitHeight: 28; onClicked: root.say(RoomService.dmOp("dm.resolve_rule_suggestion", { suggestionId: sg.modelData.id, decision: "reject" }), "Declined.") }
                                    FieldInput {
                                        id: reply
                                        Layout.preferredWidth: 220; Layout.preferredHeight: 28
                                        placeholderText: "Or answer in your words"; placeholderTextColor: Theme.dim
                                        color: Theme.text; font.pixelSize: Theme.fontBody; font.family: Theme.fontUi
                                        background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: Theme.border }
                                    }
                                    PushButton { text: "Send"; implicitHeight: 28; enabled: reply.text.trim().length > 0
                                                 onClicked: root.say(RoomService.dmOp("dm.resolve_rule_suggestion", { suggestionId: sg.modelData.id, decision: "modify", dmResponse: reply.text.trim() }), "Answered.") }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
