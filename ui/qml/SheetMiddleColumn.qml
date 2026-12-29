import QtQuick
import QtQuick.Layouts
import Grimoire

// The sheet's middle column: Combat (what the character does), Exploration or Notes.
ColumnLayout {
    id: middleColumn
    objectName: "middleColumn"
    // what it uses from the page it sits in
    property var aboutPopup
    property var allocDialog
    property var character
    property var giftDialog
    property var previewDialog
    property var raiseCapDialog
    property var resourceDialog
    property var root
    property var sheetSpellDrawer
    property var useDialog
    width: root.wideMiddle ? root.middleWidth + 20 + root.rightWidth : root.middleWidth
    spacing: Theme.space7

    // Combat, Exploration (D2) or Notes
    Chips {
        objectName: "sheetMode"
        tabs: true
        options: [{ id: "combat", label: "Combat" }, { id: "exploration", label: "Exploration" }, { id: "notes", label: "Notes" }]
        value: root.mode
        onPicked: id => root.mode = id
    }
    SheetExploration {
        objectName: "sheetExploration"
        visible: root.mode === "exploration"
        Layout.fillWidth: true
        character: middleColumn.character
    }
    SheetNotes {
        objectName: "sheetNotes"
        visible: root.mode === "notes"
        Layout.fillWidth: true
        Layout.preferredHeight: implicitHeight
        character: middleColumn.character
    }
    ColumnLayout {
        visible: root.mode === "combat"
        Layout.fillWidth: true
        spacing: Theme.space7

        Card {
            visible: character.progression.pendingChoices.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: choicesColumn.implicitHeight + 32
            border.color: Theme.goldDim
            ColumnLayout {
                id: choicesColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Theme.space8
                spacing: 0
                Label { text: "Choices waiting (" + character.progression.pendingChoices.length + ")"; color: Theme.gold; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.bottomMargin: Theme.space3 }
                Repeater {
                    model: character.progression.pendingChoices
                    delegate: ColumnLayout {
                        id: choiceRow
                        required property var modelData
                        readonly property bool open: root.openChoiceId === modelData.id
                        Layout.fillWidth: true
                        spacing: 0
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: choiceRowLayout.implicitHeight + 20
                            color: "transparent"
                            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
                            RowLayout {
                                id: choiceRowLayout
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: Theme.space6
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.space1
                                    Label { text: choiceRow.modelData.prompt; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
                                    Label {
                                        visible: choiceRow.modelData.mode === "unsupported"
                                        text: choiceRow.modelData.reason
                                        color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                                    }
                                }
                                PushButton {
                                    objectName: "chooseWaiting_" + choiceRow.modelData.id
                                    visible: choiceRow.modelData.mode !== "unsupported"
                                    text: choiceRow.open ? "Close" : "Choose…"
                                    primary: !choiceRow.open
                                    Layout.preferredWidth: 110
                                    implicitHeight: 28
                                    onClicked: root.openChoiceId = choiceRow.open ? "" : choiceRow.modelData.id
                                }
                            }
                        }
                        // the choice itself, made here: its options, what is left to choose, and Confirm
                        Loader {
                            Layout.fillWidth: true
                            Layout.topMargin: Theme.space5
                            Layout.bottomMargin: Theme.space3
                            active: choiceRow.open && choiceRow.modelData.mode !== "unsupported"
                            visible: active
                            sourceComponent: ChoicePanel {
                                character: root.viewModel
                                showPrompt: false
                                Component.onCompleted: {
                                    const back = root.inlineResume
                                    if (back && back.state.choiceId === choiceRow.modelData.id) { root.inlineResume = null; resumeFor(choiceRow.modelData, back.state, back.kind) }
                                    else openFor(choiceRow.modelData)
                                }
                                onFinished: root.openChoiceId = ""
                                onCreateRequested: (kind, state) => {
                                    root.pendingChoiceResume = { kind: kind, state: state }
                                    root.openChoiceId = ""
                                    root.requestHomebrewCreate(kind, Object.assign({ rulesetId: middleColumn.character.rulesetId }, state.prefill || {}))
                                }
                            }
                        }
                    }
                }
            }
        }

        Card {
            objectName: "missingPacksBanner"
            visible: character.versions.packShortfalls.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: packsText.implicitHeight + 28
            border.color: Theme.gold
            Label {
                id: packsText
                anchors.fill: parent
                anchors.margins: Theme.space7
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                textFormat: Text.PlainText
                color: Theme.text
                font.pixelSize: Theme.fontBodyLarge
                text: "Content packs this character needs: " + character.versions.packShortfalls.map(s => s.text).join(". ") + ". Some of its content will be missing until " +
                      (character.versions.packShortfalls.length === 1 ? "it is" : "they are") + " installed. Import the pack file under Homebrew, Installed packages."
            }
        }

        Card {
            visible: character.versions.missingContent.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: missingText.implicitHeight + 28
            border.color: Theme.red
            Label {
                id: missingText
                anchors.fill: parent
                anchors.margins: Theme.space7
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                color: Theme.text
                font.pixelSize: Theme.fontBodyLarge
                text: "Not installed on this computer: " + character.versions.missingContent.join(", ") + ". The character keeps them; the sheet may be incomplete until that content is installed."
            }
        }

        Card {
            visible: character.caveats.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: caveatText.implicitHeight + 28
            border.color: Theme.goldDim
            Label {
                id: caveatText
                anchors.fill: parent
                anchors.margins: Theme.space7
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                color: Theme.gold
                font.pixelSize: Theme.fontBodyLarge
                text: "Some numbers on this sheet may differ from the phone app: " + character.caveats.join("; ") + "."
            }
        }

        Card {
            objectName: "attacksCard"
            visible: character.attacks.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: attacksColumn.implicitHeight + 32
            ColumnLayout {
                id: attacksColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Theme.space8
                spacing: Theme.space5
                SectionTitle { text: "Attacks" }
                Label {
                    visible: character.rules.largeDiceNote.length > 0
                    text: character.rules.largeDiceNote
                    color: Theme.rules; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
                Label {
                    visible: character.rules.flankingNote.length > 0
                    text: character.rules.flankingNote
                    color: Theme.rules; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
                Repeater {
                    model: character.attacks
                    delegate: ColumnLayout {
                        id: attackRow
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Theme.space1
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            Label { text: attackRow.modelData.name; Layout.fillWidth: true; font.weight: Font.Medium }
                            Text { textFormat: Text.PlainText; text: attackRow.modelData.bonus; color: Theme.gold; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; Layout.preferredWidth: 44; horizontalAlignment: Text.AlignRight }
                            Text { textFormat: Text.PlainText; text: attackRow.modelData.damage; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; Layout.preferredWidth: 190; horizontalAlignment: Text.AlignRight }
                        }
                        // a rule the person rolling applies (Great Weapon Fighting): the app rolls no dice
                        Label {
                            objectName: "attackNote"
                            visible: (attackRow.modelData.note || "").length > 0
                            text: attackRow.modelData.note || ""
                            color: Theme.rules; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                        }
                    }
                }
            }
        }

        Card {
            visible: character.play.actionCards.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: actionsColumn.implicitHeight + 32
            ColumnLayout {
                id: actionsColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Theme.space8
                spacing: 0
                SectionTitle { text: "Abilities"; Layout.bottomMargin: Theme.space3 }
                Repeater {
                    model: character.play.actionCards
                    delegate: CardRow {
                        required property var modelData
                        card: modelData
                        onAct: (c) => {
                            const simple = c.available && c.options.length === 0
                            if (simple) character.play.useCard(c.featureId, c.sourceId, "", "", "", "", [], false)
                            else useDialog.openFor(c)
                        }
                        onDetails: (c) => { aboutPopup.openFor(c.name, (c.description || "").length > 0 ? [{ name: "", text: c.description }] : []) }
                        onFavorite: (c) => { character.play.toggleFavorite(c.featureId, c.sourceId) }
                    }
                }
            }
        }

        Card {
            Layout.fillWidth: true
            Layout.preferredHeight: restColumn.implicitHeight + 32
            ColumnLayout {
                id: restColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Theme.space8
                spacing: Theme.space6
                SectionTitle { text: "Rest and resources" }
                // the rests wrap onto a second line in a narrow column instead of running past the card
                Flow {
                    Layout.fillWidth: true
                    spacing: Theme.space4
                    // each rest wraps together with its preview
                    Row {
                        spacing: Theme.space4
                        PushButton { text: "Short rest (" + character.rules.shortRestLength + ")"; onClicked: character.play.shortRest() }
                        PushButton {
                            text: "Preview…"; implicitHeight: 28; anchors.verticalCenter: parent.verticalCenter
                            onClicked: previewDialog.openFor("Short rest (" + character.rules.shortRestLength + ")", character.play.previewShortRest(), () => { character.play.shortRest() })
                        }
                    }
                    Row {
                        spacing: Theme.space4
                        PushButton {
                            text: "Long rest (" + character.rules.longRestLength + ")"; primary: true
                            onClicked: { if (character.play.needsHitDiceChoice) allocDialog.openDialog(); else character.play.longRest([]) }
                        }
                        PushButton {
                            text: "Preview…"; implicitHeight: 28; anchors.verticalCenter: parent.verticalCenter
                            visible: !character.play.needsHitDiceChoice
                            onClicked: previewDialog.openFor("Long rest (" + character.rules.longRestLength + ")", character.play.previewLongRest([]), () => { character.play.longRest([]) })
                        }
                    }
                    PushButton { text: "New day (dawn)"; onClicked: character.play.newDay() }
                }
                Repeater {
                    model: character.play.hitDicePools
                    delegate: RowLayout {
                        id: dieRow
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        Label { text: "Hit dice d" + dieRow.modelData.faces; Layout.fillWidth: true; color: Theme.muted }
                        Text { textFormat: Text.PlainText; text: dieRow.modelData.remaining + " / " + dieRow.modelData.total; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis }
                        PushButton { objectName: "spendHitDie_" + dieRow.modelData.die; text: dieRow.modelData.remaining > 0 ? "Roll and heal" : "Overrule…"; implicitHeight: 28
                            onClicked: character.play.spendHitDie(dieRow.modelData.die, 0) }
                    }
                }
                Repeater {
                    model: character.play.resourcePools
                    delegate: RowLayout {
                        id: poolRow
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        Label {
                            objectName: "resourceName_" + poolRow.modelData.id
                            text: poolRow.modelData.name; Layout.fillWidth: true; color: Theme.muted
                            Tappable { anchors.fill: parent; name: "What " + poolRow.modelData.name + " is for"; onClicked: aboutPopup.openFor(poolRow.modelData.name, poolRow.modelData.about || []) }
                        }
                        Label { text: poolRow.modelData.recharge; color: Theme.dim; font.pixelSize: Theme.fontBody }
                        Text { textFormat: Text.PlainText; text: poolRow.modelData.current + " / " + poolRow.modelData.maximum; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis }
                        PushButton {
                            objectName: "give_" + poolRow.modelData.id
                            visible: poolRow.modelData.giftable === true
                            text: "Give…"; implicitHeight: 28
                            Accessible.name: "Give " + poolRow.modelData.name + " to another character"
                            onClicked: giftDialog.openFor(poolRow.modelData)
                        }
                        PushButton { text: "Adjust…"; implicitHeight: 28; onClicked: resourceDialog.openFor(poolRow.modelData) }
                    }
                }
            }
        }

        // what the person starred, by kind, to keep at hand in a fight (asked 2026-11-19)
        Card {
            objectName: "favoritesCard"
            Layout.fillWidth: true
            Layout.preferredHeight: favoritesColumn.implicitHeight + 32
            ColumnLayout {
                id: favoritesColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Theme.space8
                spacing: Theme.space3
                SectionTitle { text: "Favorites" }
                Label {
                    visible: character.play.favoriteGroups.length === 0
                    Layout.fillWidth: true
                    text: "Star an ability, a weapon or a spell (\u2606 beside it) to keep it here."
                    color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
                Repeater {
                    model: character.play.favoriteGroups
                    delegate: ColumnLayout {
                        id: favoriteGroup
                        required property var modelData
                        objectName: "favorites_" + modelData.group
                        Layout.fillWidth: true
                        spacing: 0
                        Label { text: favoriteGroup.modelData.title; color: Theme.gold; font.pixelSize: Theme.fontBody; Layout.topMargin: Theme.space3; Layout.bottomMargin: Theme.space1 }
                        Repeater {
                            model: favoriteGroup.modelData.cards
                            delegate: CardRow {
                                required property var modelData
                                card: modelData
                                isSpell: favoriteGroup.modelData.group === "spells"
                                onTogglePrepare: (c) => { character.spells.togglePrepared(c.featureId) }
                                onAct: (c) => {
                                    if (favoriteGroup.modelData.group === "spells") { root.cast(c); return }
                                    if (c.available && c.options.length === 0) character.play.useCard(c.featureId, c.sourceId, "", "", "", "", [], false)
                                    else useDialog.openFor(c)
                                }
                                onDetails: (c) => {
                                    if (favoriteGroup.modelData.group === "spells") sheetSpellDrawer.openFor(c.featureId)
                                    else aboutPopup.openFor(c.name, (c.description || "").length > 0 ? [{ name: "", text: c.description }] : [])
                                }
                                onFavorite: (c) => { character.play.toggleFavorite(c.featureId, c.sourceId) }
                            }
                        }
                    }
                }
            }
        }
    }
    Label {
        visible: character.message.length > 0
        Layout.fillWidth: true
        text: character.message
        color: Theme.gold
        font.pixelSize: Theme.fontBodyLarge
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }
    RowLayout {
        spacing: Theme.space4
        PushButton {
            objectName: "overruleLast"
            visible: character.overrulable.reasons !== undefined && character.overrulable.reasons.length > 0
            text: "Overrule"
            implicitHeight: 28
            onClicked: character.overruleLast()
        }
        // an improvement refused at the cap: the cap raised for this character from now on (decision 1, widened), asked first
        PushButton {
            objectName: "raiseCap"
            visible: character.overrulable.raiseCap !== undefined
            text: visible ? character.overrulable.raiseCap.label : ""
            implicitHeight: 28
            onClicked: raiseCapDialog.openFor(character.overrulable.raiseCap)
        }
    }
}
