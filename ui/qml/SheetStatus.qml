import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Conditions, exhaustion and death saves. `character` is the CharacterViewModel.
Card {
    id: root
    property var character
    readonly property var saves: character ? character.deathSaves : ({ atZero: false, successes: 0, failures: 0, stable: false, dead: false })
    implicitHeight: column.implicitHeight + 32
    border.color: saves.atZero ? Theme.red : (character && character.wildShape.active === true ? Theme.goldDim : Theme.border)

    function openAdd() { conditionDialog.openDialog() }

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.space8
        spacing: Theme.space6

        // Wild Shape: the form's own pool, and the way out
        ColumnLayout {
            visible: root.character.wildShape.active === true
            Layout.fillWidth: true
            spacing: Theme.space4
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space5
                Label { text: "WILD SHAPE"; color: Theme.gold; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.fillWidth: true }
                PushButton { text: "Leave the form"; implicitHeight: 26; onClicked: root.character.endWildShape() }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space5
                Text { text: root.character.wildShape.formName; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold; Layout.fillWidth: true }
                Text {
                    text: "Form " + root.character.wildShape.beastHp + " / " + root.character.wildShape.beastHpMax
                    color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontEmphasis
                }
            }
            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: 6; radius: Theme.radiusFull; color: Theme.surfaceHigh
                Rectangle {
                    height: parent.height; radius: Theme.radiusSm; color: Theme.gold
                    width: root.character.wildShape.beastHpMax > 0 ? parent.width * root.character.wildShape.beastHp / root.character.wildShape.beastHpMax : 0
                }
            }
            Label {
                Layout.fillWidth: true
                text: "Damage goes to the form first; what is left over lands on you when it falls. You last about " + root.character.wildShape.hours + (root.character.wildShape.hours === 1 ? " hour" : " hours") + "."
                color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
        }

        // a companion (G08): a summoned creature, an embedded overlay
        ColumnLayout {
            visible: root.character.companion.available === true || root.character.companion.active === true
            Layout.fillWidth: true
            spacing: Theme.space4
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space5
                Label { text: "COMPANION"; color: Theme.gold; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.fillWidth: true }
                PushButton {
                    visible: root.character.companion.active !== true
                    text: "Summon " + (root.character.companion.name ? root.character.companion.name : "")
                    implicitHeight: 26
                    onClicked: root.character.summonCompanion()
                }
                PushButton { visible: root.character.companion.active === true; text: "Dismiss"; implicitHeight: 26; onClicked: root.character.dismissCompanion() }
            }
            RowLayout {
                visible: root.character.companion.active === true
                Layout.fillWidth: true
                spacing: Theme.space5
                Text {
                    text: root.character.companion.name ? root.character.companion.name : ""
                    color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold; Layout.fillWidth: true
                }
                Text { text: "AC " + root.character.companion.ac; color: Theme.dim; font.family: Theme.fontMono; font.pixelSize: Theme.fontBodyLarge }
                Text {
                    text: root.character.companion.hp + " / " + root.character.companion.hpMax
                    color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontEmphasis
                }
            }
            Rectangle {
                visible: root.character.companion.active === true
                Layout.fillWidth: true; Layout.preferredHeight: 6; radius: Theme.radiusFull; color: Theme.surfaceHigh
                Rectangle {
                    height: parent.height; radius: Theme.radiusSm; color: Theme.gold
                    width: root.character.companion.hpMax > 0 ? parent.width * root.character.companion.hp / root.character.companion.hpMax : 0
                }
            }
            Repeater {
                model: root.character.companion.active === true ? root.character.companion.attacks : []
                delegate: Label {
                    required property var modelData
                    text: modelData.name + ": " + modelData.damageDice + " " + modelData.damageType + " (to-hit/DC: add by hand)"
                    color: Theme.muted; font.pixelSize: Theme.fontBody
                }
            }
            RowLayout {
                visible: root.character.companion.active === true
                Layout.fillWidth: true
                spacing: Theme.space4
                FieldInput {
                    id: companionAmount
                    Layout.preferredWidth: 60
                    Layout.preferredHeight: 28
                    placeholderText: "amt"
                    placeholderTextColor: Theme.dim
                    color: Theme.text
                    validator: IntValidator { bottom: 1 }
                    background: Rectangle { color: Theme.surface; radius: Theme.radiusMd; border.color: Theme.border }
                }
                PushButton {
                    text: "Damage"; implicitHeight: 26
                    onClicked: { const v = parseInt(companionAmount.text, 10); if (v > 0) root.character.damageCompanion(v, ""); companionAmount.text = "" }
                }
                PushButton {
                    text: "Heal"; implicitHeight: 26
                    onClicked: { const v = parseInt(companionAmount.text, 10); if (v > 0) root.character.healCompanion(v); companionAmount.text = "" }
                }
            }
            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
        }

        // Heroic Inspiration (core/ruleset/dnd5e/rules/HeroicInspiration): held or not, never more than one
        ColumnLayout {
            id: heroic
            objectName: "heroicInspiration"
            visible: root.character.heroicInspiration.shown === true
            Layout.fillWidth: true
            spacing: Theme.space3
            property string note: ""
            readonly property bool has: root.character.heroicInspiration.has === true
            Accessible.name: has ? "Heroic Inspiration: you have it" : "Heroic Inspiration: you do not have it"
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Label { text: "HEROIC INSPIRATION"; color: Theme.gold; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Label { objectName: "heroicState"; text: heroic.has ? "\u2605 You have it" : "None"; color: heroic.has ? Theme.gold : Theme.text; font.pixelSize: Theme.fontEmphasis }
                }
                PushButton {
                    objectName: "heroicGain"
                    visible: !heroic.has
                    text: "Gain"; implicitHeight: 26
                    Accessible.name: "Gain Heroic Inspiration"
                    onClicked: heroic.note = root.character.gainHeroicInspiration()
                }
                PushButton {
                    objectName: "heroicSpend"
                    visible: heroic.has
                    text: "Spend"; implicitHeight: 26
                    Accessible.name: "Spend Heroic Inspiration to reroll a die"
                    onClicked: heroic.note = root.character.spendHeroicInspiration("reroll")
                }
                PushButton {
                    objectName: "heroicGive"
                    visible: heroic.has
                    text: "Give away"; implicitHeight: 26
                    Accessible.name: "Give Heroic Inspiration to another player"
                    onClicked: heroic.note = root.character.spendHeroicInspiration("give")
                }
            }
            Label {
                Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.dim; font.pixelSize: Theme.fontBody
                text: "Expend it to reroll any die immediately after rolling it; you must use the new roll. You can never have more than one." +
                      (root.character.heroicInspiration.resourceful === true ? " Resourceful: you gain it whenever you finish a Long Rest." : "")
            }
            Label { objectName: "heroicNote"; visible: heroic.note.length > 0; text: heroic.note; Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.gold; font.pixelSize: Theme.fontBody }
            PushButton {
                objectName: "heroicGainAgain"
                visible: heroic.has
                text: "Something gave me another one"; implicitHeight: 26
                Accessible.name: "Record gaining another Heroic Inspiration"
                onClicked: heroic.note = root.character.gainHeroicInspiration()
            }
            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
        }

        // homebrew transformations (core/ruleset/dnd5e/rules/Transformation): the forms each feature allows, while no form is taken
        ColumnLayout {
            objectName: "transformStrip"
            visible: root.character.transformations.length > 0 && root.character.wildShape.active !== true
            Layout.fillWidth: true
            spacing: Theme.space4
            Repeater {
                model: root.character.transformations
                delegate: ColumnLayout {
                    id: shape
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: Theme.space3
                    Label { text: shape.modelData.name.toUpperCase(); textFormat: Text.PlainText; color: Theme.gold; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Label { visible: shape.modelData.forms.length === 0; text: "No form fits right now."; color: Theme.dim; font.pixelSize: Theme.fontBody }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Theme.space3
                        Repeater {
                            model: shape.modelData.forms
                            delegate: PushButton {
                                required property var modelData
                                objectName: "takeForm_" + modelData.id
                                text: modelData.name + " (AC " + modelData.ac + ", HP " + modelData.hp + ")"
                                implicitHeight: 28
                                Accessible.name: "Change into " + modelData.name
                                onClicked: root.character.transform(shape.modelData.featureId, modelData.id)
                            }
                        }
                    }
                }
            }
            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
        }

        // homebrew summons (core/ruleset/dnd5e/rules/Summons): what can be summoned, with its capacity, and the ones that are here
        ColumnLayout {
            objectName: "summonsStrip"
            visible: root.character.summonables.length > 0 || root.character.summons.length > 0
            Layout.fillWidth: true
            spacing: Theme.space4
            Label { text: "SUMMONS"; color: Theme.gold; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.fillWidth: true }
            Repeater {
                model: root.character.summonables
                delegate: RowLayout {
                    id: can
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: Theme.space4
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Label { text: can.modelData.name; textFormat: Text.PlainText; color: Theme.text; font.pixelSize: Theme.fontEmphasis; Layout.fillWidth: true; wrapMode: Text.Wrap }
                        Label {
                            objectName: "summonCapacity_" + can.modelData.featureId
                            Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; color: can.modelData.canSummon ? Theme.dim : Theme.red; font.pixelSize: Theme.fontBody
                            text: can.modelData.canSummon
                                  ? can.modelData.capacity.name + ": " + can.modelData.capacity.used + (can.modelData.capacity.max === null ? " (no limit)" : " of " + can.modelData.capacity.max)
                                  : can.modelData.reason
                        }
                    }
                    PushButton {
                        objectName: "summon_" + can.modelData.featureId
                        text: "Summon"; implicitHeight: 26
                        enabled: can.modelData.canSummon
                        Accessible.name: "Summon " + can.modelData.name
                        onClicked: root.character.summon(can.modelData.featureId)
                    }
                }
            }
            Repeater {
                model: root.character.summons
                delegate: ColumnLayout {
                    id: one
                    required property var modelData
                    objectName: "summonRow_" + modelData.id
                    Layout.fillWidth: true
                    spacing: Theme.space2
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.space5
                        Label { text: one.modelData.name; textFormat: Text.PlainText; color: Theme.text; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium; Layout.fillWidth: true }
                        Text { text: "AC " + (one.modelData.ac || 0); color: Theme.dim; font.family: Theme.fontMono; font.pixelSize: Theme.fontBodyLarge }
                        Text { objectName: "summonHp_" + one.modelData.id; text: one.modelData.hp + " / " + one.modelData.hpMax; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontEmphasis }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.space4
                        FieldInput {
                            id: summonAmount
                            Layout.preferredWidth: 60; Layout.preferredHeight: 28
                            placeholderText: "amt"; placeholderTextColor: Theme.dim; color: Theme.text
                            validator: IntValidator { bottom: 1 }
                            background: Rectangle { color: Theme.surface; radius: Theme.radiusMd; border.color: Theme.border }
                            Accessible.name: "Amount for " + one.modelData.name
                        }
                        PushButton {
                            text: "Damage"; implicitHeight: 26
                            Accessible.name: "Damage " + one.modelData.name
                            onClicked: { const v = parseInt(summonAmount.text, 10); if (v > 0) root.character.damageSummon(one.modelData.id, v); summonAmount.text = "" }
                        }
                        PushButton {
                            text: "Heal"; implicitHeight: 26
                            Accessible.name: "Heal " + one.modelData.name
                            onClicked: { const v = parseInt(summonAmount.text, 10); if (v > 0) root.character.healSummon(one.modelData.id, v); summonAmount.text = "" }
                        }
                        Item { Layout.fillWidth: true }
                        PushButton {
                            objectName: "dismiss_" + one.modelData.id
                            text: "Dismiss"; implicitHeight: 26
                            Accessible.name: "Dismiss " + one.modelData.name
                            onClicked: root.character.dismissSummon(one.modelData.id)
                        }
                    }
                }
            }
            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
        }

        // uses other characters gave this one (core/ruleset/dnd5e/rules/ResourceGift)
        ColumnLayout {
            objectName: "giftsStrip"
            visible: root.character.receivedGifts.length > 0
            Layout.fillWidth: true
            spacing: Theme.space4
            Label { text: "GIVEN TO YOU"; color: Theme.gold; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.fillWidth: true }
            Repeater {
                model: root.character.receivedGifts
                delegate: RowLayout {
                    id: gift
                    required property var modelData
                    objectName: "gift_" + modelData.id
                    Layout.fillWidth: true
                    spacing: Theme.space4
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Label {
                            Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText
                            text: gift.modelData.label + (gift.modelData.uses > 1 ? " ×" + gift.modelData.uses : "")
                            color: Theme.text; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium
                        }
                        Label { text: "from " + gift.modelData.fromName + ", " + gift.modelData.endsText; textFormat: Text.PlainText; color: Theme.dim; font.pixelSize: Theme.fontBody }
                    }
                    PushButton {
                        objectName: "useGift_" + gift.modelData.id
                        text: "Use"; implicitHeight: 26
                        Accessible.name: "Use " + gift.modelData.label + " from " + gift.modelData.fromName
                        onClicked: root.character.useGift(gift.modelData.id)
                    }
                    PushButton {
                        objectName: "returnGift_" + gift.modelData.id
                        text: "Give back"; implicitHeight: 26
                        Accessible.name: "Give " + gift.modelData.label + " back to " + gift.modelData.fromName
                        onClicked: root.character.returnGift(gift.modelData.id)
                    }
                }
            }
            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
        }

        // lasting marks this character has put on targets (core/ruleset/dnd5e/rules/Marks)
        ColumnLayout {
            objectName: "marksStrip"
            visible: root.character.marks.length > 0
            Layout.fillWidth: true
            spacing: Theme.space4
            Label { text: "MARKS ON TARGETS"; color: Theme.gold; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.fillWidth: true }
            Repeater {
                model: root.character.marks
                delegate: ColumnLayout {
                    id: mark
                    required property var modelData
                    objectName: "mark_" + modelData.id
                    Layout.fillWidth: true
                    spacing: Theme.space2
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.space5
                        Label {
                            Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText
                            text: mark.modelData.name + (mark.modelData.targetName.length > 0 ? ": " + mark.modelData.targetName : "")
                            color: Theme.text; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium
                        }
                        Label {
                            text: mark.modelData.status === "due" ? "DUE" : ""
                            visible: mark.modelData.status === "due"
                            color: Theme.red; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1
                        }
                        PushButton {
                            objectName: "endMark_" + mark.modelData.id
                            text: "End"; implicitHeight: 26
                            Accessible.name: "End " + mark.modelData.name + (mark.modelData.targetName.length > 0 ? " on " + mark.modelData.targetName : "")
                            onClicked: root.character.endMark(mark.modelData.id)
                        }
                    }
                    Label { text: mark.modelData.endsText; color: Theme.dim; font.pixelSize: Theme.fontBody; textFormat: Text.PlainText }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.space4
                        Label { text: "TARGET"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        // the name is kept when the field is left (or Enter), as one step: a step per key would rebuild the row under the cursor and fill the history
                        FieldInput {
                            objectName: "markTarget_" + mark.modelData.id
                            Layout.fillWidth: true; Layout.preferredHeight: 30
                            text: mark.modelData.targetName
                            placeholderText: "Who is it on?"; placeholderTextColor: Theme.dim; color: Theme.text
                            selectByMouse: true
                            background: Rectangle { color: Theme.surface; radius: Theme.radiusMd; border.color: parent.activeFocus ? Theme.gold : Theme.border }
                            Accessible.name: "Target of " + mark.modelData.name
                            onEditingFinished: if (text !== mark.modelData.targetName) root.character.setMarkTarget(mark.modelData.id, text)
                        }
                    }
                    RowLayout {
                        visible: mark.modelData.recordedDamage !== undefined
                        Layout.fillWidth: true
                        spacing: Theme.space4
                        Label {
                            objectName: "markDamage_" + mark.modelData.id
                            Accessible.name: mark.modelData.name + ": damage taken " + mark.modelData.recordedDamage
                            text: "Damage taken: " + mark.modelData.recordedDamage
                            color: Theme.text; font.pixelSize: Theme.fontBodyLarge
                        }
                        FieldInput {
                            id: markAmount
                            visible: mark.modelData.recording === true
                            Layout.preferredWidth: 60; Layout.preferredHeight: 28
                            placeholderText: "amt"; placeholderTextColor: Theme.dim; color: Theme.text
                            validator: IntValidator { bottom: 1 }
                            background: Rectangle { color: Theme.surface; radius: Theme.radiusMd; border.color: Theme.border }
                            Accessible.name: "Damage to add to " + mark.modelData.name
                        }
                        PushButton {
                            objectName: "addMarkDamage_" + mark.modelData.id
                            visible: mark.modelData.recording === true
                            text: "Add"; implicitHeight: 26
                            onClicked: { const v = parseInt(markAmount.text, 10); if (v > 0) root.character.addMarkDamage(mark.modelData.id, v); markAmount.text = "" }
                        }
                        Label { visible: mark.modelData.recording !== true; text: "(no longer adding up)"; color: Theme.dim; font.pixelSize: Theme.fontBody }
                    }
                }
            }
            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
        }

        WeaponMasteryPanel { character: root.character }

        // death saves: only while at 0 hit points
        ColumnLayout {
            visible: root.saves.atZero
            Layout.fillWidth: true
            spacing: Theme.space4
            Label { text: "DEATH SAVES"; color: Theme.red; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
            Label {
                Layout.fillWidth: true
                text: root.saves.dead ? "Dead: three failed death saves."
                    : root.saves.stable ? "Stable at 0 hit points. No more saves are needed; healing brings them back."
                    : "Dying. Roll a death save on each turn: 10 or higher succeeds."
                color: root.saves.dead ? Theme.red : Theme.muted
                font.pixelSize: Theme.fontBodyLarge
                wrapMode: Text.Wrap
                elide: Text.ElideNone
            }
            Repeater {
                model: [{ k: "successes", label: "Successes", color: Theme.green }, { k: "failures", label: "Failures", color: Theme.red }]
                delegate: RowLayout {
                    id: saveRow
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: Theme.space5
                    Label { text: saveRow.modelData.label; color: Theme.muted; Layout.preferredWidth: 80 }
                    Row {
                        spacing: Theme.space4
                        Repeater {
                            model: 3
                            delegate: Rectangle {
                                required property int index
                                readonly property bool on: index < root.saves[saveRow.modelData.k]
                                width: 20; height: 20; radius: Theme.radiusFull
                                color: on ? saveRow.modelData.color : "transparent"
                                border.width: 1.5
                                border.color: saveRow.modelData.color
                                Tappable {
                                    anchors.fill: parent
                                    name: (saveRow.modelData.k === "successes" ? "Death save success " : "Death save failure ") + (index + 1)
                                    checkable: true
                                    checked: parent.on
                                    ringRadius: 10
                                    onClicked: {
                                        // tapping a mark sets the count to it (tap the last lit mark again to lower it)
                                        const target = parent.on && index === root.saves[saveRow.modelData.k] - 1 ? index : index + 1
                                        if (saveRow.modelData.k === "successes") root.character.setDeathSaves(target, root.saves.failures)
                                        else root.character.setDeathSaves(root.saves.successes, target)
                                    }
                                }
                            }
                        }
                    }
                    Item { Layout.fillWidth: true }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                enabled: !root.saves.dead && !root.saves.stable
                PushButton { Layout.fillWidth: true; text: "Succeeded"; implicitHeight: 28; onClicked: root.character.deathSave(true) }
                PushButton { Layout.fillWidth: true; text: "Failed"; implicitHeight: 28; onClicked: root.character.deathSave(false) }
                PushButton { Layout.fillWidth: true; text: "Natural 20"; implicitHeight: 28; onClicked: root.character.heal(1) }
                PushButton { Layout.fillWidth: true; text: "Natural 1"; implicitHeight: 28; onClicked: { root.character.deathSave(false); root.character.deathSave(false) } }
            }
            Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            Label { text: "CONDITIONS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.fillWidth: true }
            PushButton {
                visible: {
                    for (let i = 0; i < root.character.conditions.length; ++i) if (root.character.conditions[i].rounds > 0) return true
                    return false
                }
                text: "End turn"; implicitHeight: 26
                onClicked: root.character.endTurn()
            }
            PushButton { text: "Add condition…"; implicitHeight: 26; onClicked: conditionDialog.openDialog() }
        }

        Label {
            visible: root.character.conditions.length === 0 && root.character.exhaustion === 0
            text: "None."
            color: Theme.dim
            font.pixelSize: Theme.fontBodyLarge
        }

        Flow {
            Layout.fillWidth: true
            spacing: Theme.space3
            visible: root.character.conditions.length > 0 || root.character.exhaustion > 0
            Repeater {
                model: root.character.conditions
                delegate: Rectangle {
                    id: chip
                    required property var modelData
                    height: 28
                    width: chipRow.implicitWidth + 18
                    radius: Theme.radiusFull
                    color: Qt.rgba(0.84, 0.65, 0.31, 0.12)
                    border.color: Theme.goldDim
                    Row {
                        id: chipRow
                        anchors.centerIn: parent
                        spacing: Theme.space4
                        Text {
                            text: chip.modelData.name + (chip.modelData.rounds > 0 ? "  " + chip.modelData.rounds + (chip.modelData.rounds === 1 ? " round" : " rounds") : "") + (chip.modelData.untilRest ? "  until rest" : "") + (chip.modelData.dm ? "  · DM" : "")
                                  + (chip.modelData.suppressed ? "  (suppressed)" : "")
                            textFormat: Text.PlainText   // a ruling's name is whatever the DM typed
                            color: Theme.gold; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge
                        }
                        Text {
                            text: "✕"; color: Theme.muted; font.pixelSize: Theme.fontBody
                            Tappable { anchors.fill: parent; anchors.margins: -Theme.space3; name: "Remove " + chip.modelData.name; onClicked: root.character.removeCondition(chip.modelData.id) }
                        }
                    }
                }
            }
            Rectangle {
                visible: root.character.exhaustion > 0
                height: 28
                width: exhaustRow.implicitWidth + 18
                radius: Theme.radiusFull
                color: Qt.rgba(0.82, 0.30, 0.30, 0.12)
                border.color: Theme.red
                Row {
                    id: exhaustRow
                    anchors.centerIn: parent
                    spacing: Theme.space4
                    Text { text: "Exhaustion " + root.character.exhaustion; color: Theme.red; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
                    Text {
                        text: "−1"; color: Theme.muted; font.pixelSize: Theme.fontBody
                        Tappable { anchors.fill: parent; anchors.margins: -Theme.space3; name: "Lower exhaustion by one"; onClicked: root.character.lowerExhaustion() }
                    }
                }
            }
        }
    }

    // putting a condition on
    C.Popup {
        id: conditionDialog
        modal: true
        focus: true
        parent: C.Overlay.overlay
        anchors.centerIn: parent
        width: 440
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        property string picked: ""
        function openDialog() {
            picked = ""
            roundsField.text = ""
            open()
        }
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

        contentItem: ColumnLayout {
            spacing: Theme.space7
            Text { text: "Add a condition"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
            Flow {
                Layout.fillWidth: true
                spacing: Theme.space3
                Repeater {
                    model: root.character.conditionChoices
                    delegate: Rectangle {
                        id: choice
                        required property var modelData
                        readonly property bool on: conditionDialog.picked === modelData.id
                        width: choiceLabel.implicitWidth + 20; height: 30; radius: Theme.radiusLg
                        color: on ? Qt.rgba(0.84, 0.65, 0.31, 0.15) : Theme.surface
                        border.color: on ? Theme.gold : Theme.border
                        Text { id: choiceLabel; anchors.centerIn: parent; text: choice.modelData.name; color: choice.on ? Theme.gold : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
                        Tappable { anchors.fill: parent; name: choice.modelData.name; checkable: true; checked: choice.on; onClicked: conditionDialog.picked = choice.on ? "" : choice.modelData.id }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space5
                visible: conditionDialog.picked !== "" && conditionDialog.picked !== "exhaustion"
                Label { text: "Lasts (rounds)"; color: Theme.muted }
                FieldInput {
                    id: roundsField
                    Layout.preferredWidth: 90
                    Layout.preferredHeight: 34
                    placeholderText: "until removed"
                    placeholderTextColor: Theme.dim
                    color: Theme.text
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.fontBodyLarge
                    leftPadding: Theme.space5
                    inputMethodHints: Qt.ImhDigitsOnly
                    validator: IntValidator { bottom: 1; top: 999 }
                    background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: roundsField.activeFocus ? Theme.gold : Theme.border }
                }
                Label { text: "Counts down when the turn ends."; color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: conditionDialog.close() }
                PushButton {
                    Layout.fillWidth: true
                    text: "Add"
                    primary: true
                    enabled: conditionDialog.picked !== ""
                    onClicked: {
                        root.character.addCondition(conditionDialog.picked, parseInt(roundsField.text) || 0)
                        conditionDialog.close()
                    }
                }
            }
        }
    }
}
