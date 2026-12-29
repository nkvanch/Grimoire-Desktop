import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder's choice steps (6 to 10): what the character decides, by group, and the extras taken on top.
ColumnLayout {
    // what it uses from the page it sits in
    property var builderPrepareDialog
    property var choiceDialog
    property var customItemDialog
    property var extraItemDialog
    property var extraItemResults
    property var extraItemSearch
    property var extraLanguageDialog
    property var extraSkillDialog
    property var extraSpellDialog
    property var extraSpellSearch
    property var extraToolDialog
    property var extraToolField
    property var builder
    property var character
    visible: builder.isChoiceStep
    spacing: Theme.space5

    // how far this group is
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 8; radius: Theme.radiusMd; color: Theme.surfaceHigh
            Rectangle {
                height: parent.height; radius: Theme.radiusSm
                color: builder.isChoiceStep ? builder.currentStep.tint : Theme.gold
                width: builder.isChoiceStep && builder.groupTotal(builder.currentStep.group) > 0
                       ? parent.width * builder.groupDone(builder.currentStep.group) / builder.groupTotal(builder.currentStep.group) : 0
                Behavior on width { NumberAnimation { duration: Theme.durationQuick } }
            }
        }
        Label {
            text: builder.isChoiceStep ? builder.groupDone(builder.currentStep.group) + " of " + builder.groupTotal(builder.currentStep.group) + " chosen" : ""
            color: Theme.muted; font.pixelSize: Theme.fontBodyLarge
        }
    }

    Label {
        visible: builder.rows.length === 0
        Layout.fillWidth: true
        text: "Nothing to choose here for this character."
        color: Theme.dim; font.pixelSize: Theme.fontBodyLarge
    }

    Repeater {
        model: builder.rows
        delegate: Rectangle {
            id: choiceRow
            required property var modelData
            objectName: "choiceRow_" + modelData.id
            readonly property color tint: builder.isChoiceStep ? builder.currentStep.tint : Theme.gold
            Layout.fillWidth: true
            implicitHeight: rowColumn.implicitHeight + 24
            radius: Theme.radius2xl
            color: modelData.resolved ? Qt.rgba(Theme.green.r, Theme.green.g, Theme.green.b, 0.07) : Qt.rgba(tint.r, tint.g, tint.b, 0.10)
            border.color: modelData.resolved ? Qt.rgba(Theme.green.r, Theme.green.g, Theme.green.b, 0.4) : Qt.rgba(tint.r, tint.g, tint.b, 0.5)
            ColumnLayout {
                id: rowColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Theme.space6
                spacing: Theme.space6
            RowLayout {
                id: rowLayout
                Layout.fillWidth: true
                spacing: Theme.space6
                Rectangle {
                    Layout.preferredWidth: 28; Layout.preferredHeight: 28; radius: Theme.radiusFull
                    color: choiceRow.modelData.resolved ? Theme.green : "transparent"
                    border.color: choiceRow.modelData.resolved ? Theme.green : choiceRow.tint
                    Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: choiceRow.modelData.resolved ? "✓" : "?"; color: choiceRow.modelData.resolved ? Theme.greenInk : choiceRow.tint; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.Bold }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space1
                    Label { Layout.fillWidth: true; text: choiceRow.modelData.prompt; wrapMode: Text.Wrap; elide: Text.ElideNone }
                    Label {
                        visible: choiceRow.modelData.resolved && choiceRow.modelData.picked.length > 0
                        Layout.fillWidth: true
                        text: choiceRow.modelData.picked
                        color: Theme.green; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                }
                PushButton {
                    objectName: "choiceOpen_" + choiceRow.modelData.id
                    visible: !choiceRow.modelData.resolved
                    // open, the row's own button only closes it: the pick is confirmed in the panel
                    text: builder.openChoiceId === choiceRow.modelData.id ? "Close" : "Choose…"
                    primary: builder.openChoiceId !== choiceRow.modelData.id
                    onClicked: builder.openChoice(choiceRow.modelData.id)
                }
                // equipment can be given up ("no item") and, once made or given up, taken back to be chosen again
                PushButton {
                    objectName: "equipSkip_" + choiceRow.modelData.id
                    visible: !choiceRow.modelData.resolved && choiceRow.modelData.kind === "equipment"
                    text: "Skip"
                    onClicked: { builder.openChoiceId = ""; character.bag.skipEquipment(choiceRow.modelData.id) }
                }
                PushButton {
                    objectName: "equipChange_" + choiceRow.modelData.id
                    visible: choiceRow.modelData.resolved && choiceRow.modelData.canReopen === true
                    text: "Change"
                    onClicked: character.bag.reopenEquipment(choiceRow.modelData.id)
                }
                PushButton {
                    // only a feat taken through "+ Add a Feat" below carries this id prefix -- a real
                    // ASI-driven feat or ability pick never grows a Remove button here
                    visible: choiceRow.modelData.resolved && choiceRow.modelData.id.indexOf("extra_feat_") === 0
                    text: "Remove"
                    onClicked: character.progression.removeFeat(choiceRow.modelData.id)
                }
            }
            // the choice itself, made here: its options, what is left to choose, and Confirm
            Loader {
                Layout.fillWidth: true
                active: builder.openChoiceId === choiceRow.modelData.id && !choiceRow.modelData.resolved && builder.pendingChoice(choiceRow.modelData.id) !== null
                visible: active
                sourceComponent: ChoicePanel {
                    character: builder.character
                    showPrompt: false
                    // an equipment pick has Change here (every shipped one: none grants more than items)
                    settleOnPick: true
                    Component.onCompleted: {
                        const c = builder.pendingChoice(choiceRow.modelData.id)
                        const back = builder.inlineResume
                        if (back && back.state.choiceId === c.id) { builder.inlineResume = null; resumeFor(c, back.state, back.kind) }
                        else openFor(c)
                    }
                    onFinished: builder.openChoiceId = ""
                    // C20/C23: jump to Homebrew to author the missing item/spell, then come straight back to this exact pick
                    onCreateRequested: (kind, state) => {
                        builder.pendingChoiceResume = { kind: kind, state: state }
                        builder.openChoiceId = ""
                        builder.requestHomebrewCreate(kind, Object.assign({ rulesetId: builder.rulesetId }, state.prefill || {}))
                    }
                }
            }
            }
        }
    }

    PushButton {
        objectName: "equipSkipRemaining"
        visible: builder.currentStep.id === "equipment" && builder.rows.some(r => !r.resolved)
        text: "Skip remaining equipment"
        onClicked: { builder.openChoiceId = ""; character.bag.skipRemainingEquipmentChoices() }
    }
    // the extra gear taken so far, each taken back by its own row
    ColumnLayout {
        objectName: "additionalEquipment"
        visible: builder.currentStep.id === "equipment" && builder.extras.length > 0
        Layout.fillWidth: true
        spacing: Theme.space3
        Label { text: "Additional equipment"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Repeater {
            model: builder.extras
            delegate: Rectangle {
                id: extraRow
                required property var modelData
                Layout.fillWidth: true
                implicitHeight: 42
                radius: Theme.radiusLg
                color: Theme.surface
                border.color: Theme.surface
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.space6
                    anchors.rightMargin: Theme.space4
                    Label { Layout.fillWidth: true; text: extraRow.modelData.name; elide: Text.ElideRight }
                    PushButton { text: "Remove"; implicitHeight: 28; onClicked: character.bag.removeAdditionalEquipment(extraRow.modelData.instanceId) }
                }
            }
        }
    }
    // another skill or tool, outside what the class and background give (D9): kept as features added by hand, removable
    ColumnLayout {
        objectName: "extraProficiencies"
        readonly property string names: builder.character.edits.customFeatures.map(f => f.name).join(", ")   // for tests
        visible: builder.currentStep.id === "skills"
        Layout.fillWidth: true
        spacing: Theme.space3
        Label {
            visible: builder.character.edits.customFeatures.length > 0
            text: "Added by hand"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold
        }
        Repeater {
            model: builder.currentStep.id === "skills" ? builder.character.edits.customFeatures : []
            delegate: Rectangle {
                id: handRow
                required property var modelData
                Layout.fillWidth: true
                implicitHeight: 42
                radius: Theme.radiusLg
                color: Theme.surface
                border.color: Theme.surface
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.space6
                    anchors.rightMargin: Theme.space4
                    Label { Layout.fillWidth: true; text: handRow.modelData.name; textFormat: Text.PlainText; elide: Text.ElideRight }
                    PushButton { objectName: "removeExtraProficiency"; text: "Remove"; implicitHeight: 28; onClicked: builder.extraError = builder.character.edits.removeCustomFeature(handRow.modelData.id) }
                }
            }
        }
        Label { visible: builder.extraError.length > 0; Layout.fillWidth: true; text: builder.extraError; textFormat: Text.PlainText; color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap }
        Flow {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { objectName: "addExtraSkill"; text: "+ Add another skill"; onClicked: { extraSkillDialog.skill = ""; builder.extraError = ""; extraSkillDialog.open() } }
            PushButton { objectName: "addExtraTool"; text: "+ Add another tool"; onClicked: { extraToolField.text = ""; builder.extraError = ""; extraToolDialog.open() } }
            PushButton { objectName: "addExtraLanguage"; text: "+ Add another language"; onClicked: { extraLanguageDialog.openDialog() } }
        }
    }
    // "+ add extra" (C16, C21, C24): reachable independently of the required picks above
    PushButton {
        objectName: "equipAddExtra"
        visible: builder.currentStep.id === "equipment"
        text: "+ Add an extra item"
        onClicked: { extraItemDialog.open(); extraItemSearch.text = ""; extraItemResults.model = character.bag.findItems("") }
    }
    PushButton {
        objectName: "equipCustomItem"
        visible: builder.currentStep.id === "equipment"
        text: "+ Make a simple custom item"
        onClicked: customItemDialog.openEmpty()
    }
    PushButton {
        objectName: "builderPrepare"
        visible: builder.currentStep.id === "spells" && builder.preparing
        text: "Prepare spells…"
        onClicked: builderPrepareDialog.openDialog()
    }
    PushButton {
        visible: builder.currentStep.id === "spells" && character.spells.canCast
        text: "+ Add an extra spell"
        onClicked: { extraSpellDialog.open(); extraSpellSearch.text = ""; extraSpellDialog.rows = character.spells.findSpells(""); builder.extraSpellError = ""; builder.extraSpellAdded = "" }
    }
    PushButton {
        visible: builder.currentStep.id === "feats" && builder.character.rules.featsEnabled && builder.freeFeat
        text: "+ Add a Feat"
        onClicked: choiceDialog.openForExtraFeat()
    }
}
