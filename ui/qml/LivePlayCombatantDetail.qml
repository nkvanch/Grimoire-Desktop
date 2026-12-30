import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Live play's middle: the one picked in the order in detail (hit points, initiative, conditions, actions), the party's passives and the effect over an area.
C.ScrollView {
    id: centerScroll
    // what it uses from the page it sits in
    property var enc
    property var page
    // its parts the page reaches
    property alias areaAmount: areaAmount
    property alias areaHalf: areaHalf
    property alias areaRows: areaRows
    contentWidth: availableWidth
    contentHeight: page.selected !== null ? pickedColumn.implicitHeight : availableHeight   // said here: Qt works it out for one item only, and there are two
    clip: true
    C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

    ColumnLayout {
        id: pickedColumn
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
                color: page.selected ? Theme.onPage(page.selected.tint) : "transparent"
                Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: page.selected ? page.selected.mono : ""; color: Theme.inkOnAccent; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.space2
                Text { textFormat: Text.PlainText; text: page.selected ? page.selected.name : ""; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontDisplay; font.weight: Font.DemiBold; elide: Text.ElideRight; Layout.fillWidth: true }
                Label {
                    text: page.selected ? page.selected.info + (page.selected.kind === "monster" && page.selected.hideHp ? " · Hidden from players: exact HP" : "") : ""
                    color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
            }
            Rectangle {
                Layout.preferredWidth: 110; Layout.preferredHeight: 64; radius: Theme.radiusXl; color: Theme.surface; border.color: Theme.surface
                Column {
                    anchors.centerIn: parent
                    spacing: Theme.space1
                    Label { anchors.horizontalCenter: parent.horizontalCenter; text: "HP"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                    Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter; text: page.selected ? page.selected.hp + " / " + page.selected.maxHp : ""; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge }
                }
            }
            Rectangle {
                Layout.preferredWidth: 76; Layout.preferredHeight: 64; radius: Theme.radiusXl; color: Theme.surface; border.color: Theme.surface
                Column {
                    anchors.centerIn: parent
                    spacing: Theme.space1
                    Label { anchors.horizontalCenter: parent.horizontalCenter; text: "AC"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                    Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter; text: page.selected ? page.selected.ac : ""; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge }
                }
            }
        }

        // hit points, initiative, conditions
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.space14
            Layout.rightMargin: Theme.space14
            Layout.preferredHeight: hpColumn.implicitHeight + 28
            radius: Theme.radiusXl; color: Theme.surface; border.color: Theme.surface
            ColumnLayout {
                id: hpColumn
                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                anchors.margins: Theme.space7
                spacing: Theme.space6
                Flow {
                    Layout.fillWidth: true
                    spacing: Theme.space5
                    FieldInput {
                        id: amountField
                        width: 90; height: 38
                        placeholderText: "Amount"; placeholderTextColor: Theme.dim
                        color: Theme.text; font.pixelSize: Theme.fontEmphasis; font.family: Theme.fontUi
                        inputMethodHints: Qt.ImhDigitsOnly
                        validator: IntValidator { bottom: 0; top: 9999 }
                        leftPadding: Theme.space6
                        background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: amountField.activeFocus ? Theme.gold : Theme.border }
                    }
                    FieldInput {
                        id: typeField
                        width: 120; height: 38
                        placeholderText: "Damage type"; placeholderTextColor: Theme.dim
                        color: Theme.text; font.pixelSize: Theme.fontEmphasis; font.family: Theme.fontUi
                        leftPadding: Theme.space6
                        background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: typeField.activeFocus ? Theme.gold : Theme.border }
                    }
                    PushButton { height: 38; text: "Damage"; enabled: page.selected !== null && page.amountOf(amountField) > 0
                                 onClicked: { enc.damage(page.selectedId, page.amountOf(amountField), typeField.text.trim()); amountField.text = "" } }
                    PushButton { height: 38; text: "Heal"; enabled: page.selected !== null && page.amountOf(amountField) > 0
                                 onClicked: { enc.heal(page.selectedId, page.amountOf(amountField)); amountField.text = "" } }
                    PushButton { height: 38; text: "Set HP"; enabled: page.selected !== null && amountField.text.length > 0
                                 onClicked: { enc.setHp(page.selectedId, page.amountOf(amountField)); amountField.text = "" } }
                }
                GridLayout {
                    Layout.fillWidth: true
                    columns: page.tight ? 2 : 3
                    columnSpacing: Theme.space5
                    rowSpacing: Theme.space5
                    SectionTitle { text: "Initiative" }
                    FieldInput {
                        id: initField
                        Layout.preferredWidth: 70; Layout.preferredHeight: 34
                        horizontalAlignment: Text.AlignHCenter
                        text: page.selected ? String(page.selected.initiative) : ""
                        color: Theme.gold; font.pixelSize: Theme.fontEmphasis; font.family: Theme.fontUi
                        inputMethodHints: Qt.ImhDigitsOnly
                        validator: IntValidator { bottom: -10; top: 60 }
                        background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: initField.activeFocus ? Theme.gold : Theme.border }
                        onEditingFinished: if (page.selected) enc.setInitiative(page.selectedId, parseInt(text) || 0)
                    }
                    // from the right, and onto the next line where the panel is narrow
                    Flow {
                        Layout.fillWidth: true
                        Layout.columnSpan: page.tight ? 2 : 1
                        layoutDirection: Qt.RightToLeft
                        spacing: Theme.space5
                        PushButton { text: "Remove"; onClicked: enc.removeCombatant(page.selectedId) }
                        PushButton { objectName: "toggleAcReveal"
                                     visible: page.selected !== null && page.selected.kind === "monster"
                                     text: page.selected && page.selected.acRevealed ? "Hide AC from players" : "Show AC to players"
                                     onClicked: enc.setAcRevealed(page.selectedId, !page.selected.acRevealed) }
                        PushButton { visible: page.selected !== null && page.selected.kind === "monster"
                                     text: page.selected && page.selected.hideHp ? "Show HP to players" : "Hide HP from players"
                                     onClicked: enc.setHideHp(page.selectedId, !page.selected.hideHp) }
                    }
                }
                SectionTitle { text: "Conditions" }
                Chips {
                    Layout.fillWidth: true
                    multi: true
                    options: enc.conditions()
                    value: page.selected ? page.selected.conditions : []
                    onPicked: id => enc.toggleCondition(page.selectedId, id)
                }
            }
        }

        // what the player's device reports beyond hit points and armor class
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
            radius: Theme.radiusXl; color: Theme.surface; border.color: Theme.surface
            ColumnLayout {
                id: vitalsColumn
                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                anchors.margins: Theme.space7
                spacing: Theme.space4
                SectionTitle { text: "From their device" }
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
            radius: Theme.radiusXl; color: Theme.surface; border.color: Theme.surface
            id: actionsCard
            ColumnLayout {
                id: actionsColumn
                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                spacing: 0
                SectionTitle { text: "Actions"; Layout.margins: Theme.space7; Layout.bottomMargin: Theme.space4 }
                Repeater {
                    model: actionsCard.attacks
                    delegate: Item {
                        id: attackRow
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.max(54, attackText.implicitHeight + 18)
                        Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.border }
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.space7
                            anchors.rightMargin: Theme.space7
                            spacing: Theme.space6
                            ColumnLayout {
                                id: attackText
                                Layout.fillWidth: true
                                spacing: Theme.space1
                                Text { textFormat: Text.PlainText; Layout.fillWidth: true; wrapMode: Text.Wrap; text: attackRow.modelData.name; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium }
                                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: attackRow.modelData.note; color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap }
                            }
                            Text { textFormat: Text.PlainText; text: attackRow.modelData.hit + (attackRow.modelData.damage.length > 0 ? "  " + attackRow.modelData.damage : ""); color: Theme.gold; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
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
            radius: Theme.radiusXl; color: Theme.surface; border.color: Theme.surface
            ColumnLayout {
                id: rechargeColumn
                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                spacing: 0
                SectionTitle { text: "Recharging abilities"; Layout.margins: Theme.space7; Layout.bottomMargin: Theme.space4 }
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
            radius: Theme.radiusXl; color: Theme.surface; border.color: Theme.surface
            ColumnLayout {
                id: partyColumn
                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                anchors.margins: Theme.space7
                spacing: Theme.space5
                SectionTitle { text: "Passive scores of the party" }
                GridLayout {
                    Layout.fillWidth: true
                    columns: width > 480 ? 4 : 2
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
                            radius: Theme.radiusMd; color: Theme.surfaceHigh
                            Column {
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.left: parent.left; anchors.leftMargin: Theme.space6
                                spacing: Theme.space2
                                Text { textFormat: Text.PlainText; text: passive.modelData.name; color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                                Text { textFormat: Text.PlainText; text: passive.modelData.line; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis }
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
                    Label { text: "Preview before you apply"; color: Theme.gold; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
                    Rectangle {
                        Layout.preferredHeight: 24; Layout.preferredWidth: areaChipText.implicitWidth + 20; radius: Theme.radiusMd; color: Theme.surfaceHigh; border.color: Theme.border
                        Text { textFormat: Text.PlainText; id: areaChipText; anchors.centerIn: parent; text: "Nothing changed yet"; color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                    }
                }
                Label {
                    Layout.fillWidth: true
                    text: "Damage to several at once, with a save that can halve it. Mark each one as failing or saving, look at the result, then apply."
                    color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: Theme.space5
                    FieldInput {
                        id: areaAmount
                        width: 90; height: 38
                        placeholderText: "Damage"; placeholderTextColor: Theme.dim
                        color: Theme.text; font.pixelSize: Theme.fontEmphasis; font.family: Theme.fontUi
                        inputMethodHints: Qt.ImhDigitsOnly
                        validator: IntValidator { bottom: 0; top: 9999 }
                        leftPadding: Theme.space6
                        background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: areaAmount.activeFocus ? Theme.gold : Theme.border }
                    }
                    FieldInput {
                        id: areaWhat
                        width: 220; height: 38
                        placeholderText: "What it is (Fireball, DC 15)"; placeholderTextColor: Theme.dim
                        color: Theme.text; font.pixelSize: Theme.fontEmphasis; font.family: Theme.fontUi
                        leftPadding: Theme.space6
                        background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: areaWhat.activeFocus ? Theme.gold : Theme.border }
                    }
                    Toggle { id: areaHalf; height: 38; text: "A save halves it"; checked: true; onToggled: checked = !checked }
                }
                // who it reaches: nothing, fails, saves
                Repeater {
                    id: areaRows
                    model: enc.combatants
                    delegate: GridLayout {
                        id: areaRow
                        required property var modelData
                        readonly property bool narrow: width < 480   // then what it takes goes under the name and the chips
                        Layout.fillWidth: true
                        columnSpacing: Theme.space6
                        rowSpacing: Theme.space2
                        columns: narrow ? 2 : 4
                        property string mode: "none"   // none | fail | save
                        Text { textFormat: Text.PlainText; Layout.preferredWidth: areaRow.narrow ? 90 : 150; text: areaRow.modelData.name; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight }
                        Chips {
                            Layout.fillWidth: areaRow.narrow
                            options: [{ id: "none", label: "Not hit" }, { id: "fail", label: "Fails" }, { id: "save", label: "Saves" }]
                            value: areaRow.mode
                            onPicked: id => { areaRow.mode = id; page.areaVersion++ }
                        }
                        Item { visible: !areaRow.narrow; Layout.fillWidth: true }
                        Text {
                            textFormat: Text.PlainText
                            visible: !areaRow.narrow || preview !== null
                            Layout.columnSpan: areaRow.narrow ? 2 : 1
                            readonly property var preview: { page.areaVersion; return page.areaPreviewFor(areaRow.modelData.id) }
                            text: preview === null ? "" : (preview.down ? "takes " + preview.takes + ", down" : "takes " + preview.takes + ", " + preview.hpAfter + " left")
                            color: preview !== null && preview.down ? Theme.red : Theme.muted
                            font.family: Theme.fontUi; font.pixelSize: Theme.fontBody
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
