import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// The character builder, in the order of the phone app's: who (name and rules, species, class, background, ability scores), then what that
// person has to decide (skills, equipment, spells, class features, feats), then Create.
//
// The decisions are taken on a draft: once the first five steps are done the character is made but kept nowhere, so the sheet's own
// choices work on it here; Create keeps it. Changing species, class, background or scores starts the draft again (and the page says so).
Item {
    id: page
    property var character                  // CharacterViewModel that makes and opens the new character
    property var campaigns                  // CampaignViewModel the new character can join a party of
    readonly property bool narrow: width < 1180   // the steps and the summary give the step in the middle some of their room
    signal created()
    // "create and return" (C05/C06/C07/C08/C09): asks HomebrewPage to author a brand-new record of this type,
    // prefilled (e.g. a subrace's parent species already chosen); Main.qml wires this through to HomebrewPage and
    // routes its createdFor(type, id) back into the flow's receiveCreated
    signal requestHomebrewCreate(string type, var prefill)
    signal requestPackImport()
    // what the builder knows and does (BuilderFlow): the steps and dialogs below show it and change it as `builder`; Main.qml and the
    // window tests reach it as the page's `flow`. (Not called `flow` here: Flow, Grid and GridLayout have a `flow` of their own, which
    // a step's chips would read instead.)
    readonly property alias flow: builder
    BuilderFlow {
        id: builder
        character: page.character
        campaigns: page.campaigns
        onCreated: page.created()
        onRequestHomebrewCreate: (type, prefill) => page.requestHomebrewCreate(type, prefill)
        onRequestPackImport: page.requestPackImport()
        onChoiceDialogWanted: (choice) => choiceDialog.openFor(choice)
    }
    // an unfinished character is offered back the first time the page is shown
    onVisibleChanged: if (visible && builder.offerSavedOnce()) resumePopup.open()

    Component.onCompleted: {
        builder.start()
        // screenshots: GRIMOIRE_DEBUG_OPEN=step:<id> shows that step, with a name filled in (the choice steps need a draft)
        if (typeof debugOpen === "string" && debugOpen.indexOf("step:") === 0) {
            builder.charName = "Mira Ashgrove"
            builder.namesReset()
            let id = debugOpen.substring(5)
            // "class+filters": the filters panel open as well
            const withFilters = id.indexOf("+filters") >= 0
            if (withFilters) id = id.replace("+filters", "")
            Qt.callLater(() => { builder.filtersOpen = withFilters })
            if (id === "wizard") {
                builder.pickClass("wizard")
                builder.level = 3
                builder.goTo("skills")
            } else {
                builder.goTo(id)
            }
        }
    }

    // screenshots: GRIMOIRE_DEBUG_OPEN=detail:<species|class|background>:<id> opens that page
    Timer {
        running: typeof debugOpen === "string" && debugOpen.indexOf("detail:") === 0
        interval: 500
        onTriggered: {
            const parts = debugOpen.split(":")
            detailDialog.openFor(parts[1], parts[2], parts[1] === "class" ? Theme.classColor(parts[2]) : Theme.typeColor(parts[1] === "species" ? "race" : parts[1]), false)
        }
    }

    C.Popup {
        id: resumePopup
        modal: true
        focus: true
        parent: C.Overlay.overlay
        anchors.centerIn: parent
        width: 460
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space6
            Text { textFormat: Text.PlainText; text: "Resume character creation?"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
            Label {
                Layout.fillWidth: true
                text: "You have an unfinished character" + (builder.savedDraft.name ? " (\u201C" + builder.savedDraft.name + "\u201D)" : "") + ". Continue where you left off, or start a new one."
                color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                Item { Layout.fillWidth: true }
                PushButton { objectName: "resumeStartNew"; text: "Start new"; onClicked: { builder.startOver(); resumePopup.close() } }
                PushButton { objectName: "resumeContinue"; text: "Resume"; primary: true; onClicked: { builder.resume(); resumePopup.close() } }
            }
        }
    }

    ChoiceDialog {
        id: choiceDialog
        character: page.character
        // C20/C23: jump to Homebrew to author the missing item/spell, then come straight back to this exact pick
        onCreateRequested: (kind, state) => {
            builder.pendingChoiceResume = { kind: kind, state: state }
            choiceDialog.close()
            page.requestHomebrewCreate(kind, Object.assign({ rulesetId: builder.rulesetId }, state.prefill || {}))
        }
    }

    // "+ Add an extra item" (C16): one combined browse list, since findItems() already merges the person's own
    // homebrew in with the packs -- mobile's separate Library/Homebrew buttons collapse to one list here
    ExtraItemDialog { id: extraItemDialog; builder: builder }

    // "+ Make a simple custom item" (CRE-10; the phone's "Create Simple Custom Item"): a name, properties and a description; made once in the person's library
    // and taken as extra gear
    CustomItemDialog { id: customItemDialog; objectName: "customItemDialog"; builder: builder }

    PrepareSpellsDialog { id: builderPrepareDialog; objectName: "builderPrepareDialog"; character: page.character }

    // "+ Add an extra spell" (C21): kept open after a pick so a refusal (e.g. "already known") is visible, not silent
    ExtraSpellDialog { id: extraSpellDialog; builder: builder }

    // a homebrew ruleset made from the first step: saved like any rule profile, then chosen for this character
    RuleProfileDialog {
        id: builderRules
        objectName: "builderRules"
        character: page.character
        onSaved: id => { builder.refreshRules(); builder.ruleProfileId = id; builder.refreshRules(); close() }
    }

    ExtraSkillDialog { id: extraSkillDialog; builder: builder }
    ExtraLanguageDialog { id: extraLanguageDialog; builder: builder }
    ExtraToolDialog { id: extraToolDialog; builder: builder }

    CreationDetailDialog {
        id: detailDialog
        objectName: "creationDetailDialog"
        character: page.character
        onChoose: {
            if (kind === "species") builder.pickRace(recordId)
            else if (kind === "class") builder.pickClass(recordId)
            else if (kind === "background") builder.backgroundId = recordId
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ── the steps ────────────────────────────────────────────────────────────────────────────────────────────────────
        BuilderStepRail {
            Layout.preferredWidth: page.narrow ? 190 : 224
            Layout.fillHeight: true
            builder: builder
        }

        // ── the step ─────────────────────────────────────────────────────────────────────────────────────────────────────
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: Theme.space12
            spacing: Theme.space5

            Label {
                text: "Step " + (builder.stepIndex + 1) + " of " + builder.steps.length
                color: Theme.muted
                font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold
            }
            Text {
                textFormat: Text.PlainText
                text: builder.stepId === "species" ? "Choose a " + builder.speciesWord.toLowerCase()
                      : builder.stepId === "basics" ? "Name your character"
                      : builder.stepId === "class" ? "Choose a class"
                      : builder.stepId === "subclass" ? "Choose a subclass"
                      : builder.stepId === "levels" ? "Your levels"
                      : builder.stepId === "background" ? "Choose a background"
                      : builder.stepId === "scores" ? "Set the ability scores"
                      : builder.currentStep.title
                Layout.fillWidth: true; wrapMode: Text.Wrap
                color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontDisplaySmall; font.weight: Font.DemiBold
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap; elide: Text.ElideNone
                color: Theme.muted; font.pixelSize: Theme.fontBodyLarge
                text: builder.stepId === "basics" ? "The rules decide which species, classes and backgrounds you can pick from."
                      : builder.stepId === "species" ? "Your " + builder.speciesWord.toLowerCase() + " gives traits and bonuses. Open Details on a card to read all of it."
                      : builder.stepId === "class" ? "Your class decides hit points, proficiencies and what you can do. Open Details to see every level."
                      : builder.stepId === "subclass" ? "At level " + (builder.chosenClass ? builder.chosenClass.subclassLevel : 1) + " your class offers a subclass, and a character who starts at level " + builder.level + " takes one now. You can also choose later; it then waits among the class features."
                      : builder.stepId === "levels" ? (builder.rollsHitPoints ? "Your table rolls hit points: roll each level's die, or type what was rolled."
                                                                          : "Every level a new character starts with is taken now, in order. Here is what each one gives.")
                      : builder.stepId === "background" ? "Your background adds skills, tools and a feature from before the adventuring."
                      : builder.stepId === "scores" ? "Bonuses from your " + builder.speciesWord.toLowerCase() + " or background are added on the sheet, so enter the base scores."
                      : builder.currentStep.intro
            }
            Label {
                objectName: "extrasClearedNote"
                visible: builder.extrasCleared
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.gold; font.pixelSize: Theme.fontBodyLarge
                text: "Changing the class, species, background or scores started the character again, so the skills and tools added by hand were cleared. Add them again on the Skills step."
            }
            Label {
                visible: !builder.isChoiceStep && builder.choicesMade > 0
                Layout.fillWidth: true
                text: "You have already made " + builder.choicesMade + " choice" + (builder.choicesMade === 1 ? "" : "s") + " for the steps further on. Changing anything here starts them again."
                color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
            }

            C.ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: availableWidth
                clip: true
                C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

                ColumnLayout {
                    width: parent.width
                    spacing: Theme.space8

                    // 1: name and rules
                    BuilderBasicsStep {
                        Layout.fillWidth: true
                        builder: builder
                    }

                    // the table's house rules, when any are saved: the character is built under them (point buy, hit points, ability score rules)
                    BuilderHouseRules {
                        Layout.fillWidth: true
                        builderRules: builderRules
                        builder: builder
                    }

                    // 2: species
                    BuilderSpeciesStep {
                        Layout.fillWidth: true
                        detailDialog: detailDialog
                        builder: builder
                    }

                    // 3: class: each card carries its hit die in a colour that says how tough it is
                    BuilderClassStep {
                        Layout.fillWidth: true
                        detailDialog: detailDialog
                        builder: builder
                    }

                    // 3b: the subclass, once the starting level unlocks one (CRE-08): the class's subclasses as cards, and "choose later"
                    BuilderSubclassStep {
                        Layout.fillWidth: true
                        builder: builder
                    }

                    // 3c: what each level gave, and the rolls for a table that rolls its hit points (CRE-01)
                    BuilderLevelsStep {
                        Layout.fillWidth: true
                        builder: builder
                    }

                    // 4: background
                    BuilderBackgroundStep {
                        Layout.fillWidth: true
                        detailDialog: detailDialog
                        builder: builder
                    }

                    // 5: ability scores, six tiles
                    BuilderScoresStep {
                        Layout.fillWidth: true
                        builder: builder
                    }

                    // 2024 (5.5e) only: Weapon Mastery, the same panel the sheet uses afterwards
                    ColumnLayout {
                        visible: builder.stepId === "mastery"
                        Layout.fillWidth: true
                        WeaponMasteryPanel { character: page.character }
                    }

                    // 6 to 10: what the character decides, by group
                    BuilderChoicesStep {
                        Layout.fillWidth: true
                        builderPrepareDialog: builderPrepareDialog
                        choiceDialog: choiceDialog
                        customItemDialog: customItemDialog
                        extraItemDialog: extraItemDialog
                        extraItemResults: extraItemDialog.extraItemResults
                        extraItemSearch: extraItemDialog.extraItemSearch
                        extraLanguageDialog: extraLanguageDialog
                        extraSkillDialog: extraSkillDialog
                        extraSpellDialog: extraSpellDialog
                        extraSpellSearch: extraSpellDialog.extraSpellSearch
                        extraToolDialog: extraToolDialog
                        extraToolField: extraToolDialog.extraToolField
                        builder: builder
                        character: page.character
                    }
                }
            }

            // what "known" and "prepared" mean for this character's classes (CRE-05)
            Label {
                objectName: "spellsExplanation"
                visible: builder.currentStep.id === "spells" && page.character.spells.canCast
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                color: Theme.dim
                font.pixelSize: Theme.fontBody
                text: builder.preparing
                      ? "Some of your classes prepare their spells: they keep a whole list (or a spellbook) and choose which to have ready, and may change the choice after a long rest. "
                        + builder.preparedLine + ". A class that knows its spells keeps the same ones until it levels up."
                      : "Your class knows its spells: the ones you choose stay with you, and you change them only when you level up."
            }

            BuilderChosenSpells {
                Layout.fillWidth: true
                builder: builder
            }

            Label { visible: builder.error.length > 0; Layout.fillWidth: true; text: builder.error; color: Theme.red; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone }

            // ── back / next ──────────────────────────────────────────────────────────────────────────────────────────────
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { text: "Back"; enabled: builder.stepIndex > 0; onClicked: builder.back() }
                Item { Layout.fillWidth: true }
                PushButton {
                    visible: builder.stepIndex < builder.steps.length - 1
                    text: "Next: " + (builder.stepIndex < builder.steps.length - 1 ? builder.steps[builder.stepIndex + 1].label : "")
                    primary: true
                    onClicked: builder.next()
                }
            }
        }

        // ── the character as it stands ───────────────────────────────────────────────────────────────────────────────────
        BuilderSummary {
            Layout.preferredWidth: page.narrow ? 232 : 310
            Layout.fillHeight: true
            builder: builder
        }
    }
}
