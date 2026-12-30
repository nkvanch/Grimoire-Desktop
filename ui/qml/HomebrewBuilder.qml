import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// The homebrew builder: its steps on the left, the form in the middle and the live preview on the right.
ColumnLayout {
    id: builder
    // what it uses from the page it sits in
    property var homebrew
    property var page
    // its parts the page reaches
    property alias basicsAnchor: basicsSection.basicsAnchor
    property alias bgChoices: backgroundSection.bgChoices
    property alias bgFeatures: backgroundSection.bgFeatures
    property alias bgSkills: backgroundSection.bgSkills
    property alias classCasting: classSection.classCasting
    property alias classChoices: classSection.classChoices
    property alias classFeatures: classSection.classFeatures
    property alias classProfs: classSection.classProfs
    property alias classProgression: classSection.classProgression
    property alias classSecond: classSection.classSecond
    property alias condDescription: conditionSection.condDescription
    property alias condEffects: conditionSection.condEffects
    property alias featChoices: featSection.featChoices
    property alias featEffect: featSection.featEffect
    property alias featureEffect: featureSection.featureEffect
    property alias formColumn: formColumn
    property alias formScroll: formScroll
    property alias itemArmor: itemSection.itemArmor
    property alias itemDescription: itemSection.itemDescription
    property alias itemEffect: itemSection.itemEffect
    property alias itemWeapon: itemSection.itemWeapon
    property alias monDefenses: monsterSection.monDefenses
    property alias monStats: monsterSection.monStats
    property alias monTraits: monsterSection.monTraits
    property alias optEffect: optionSection.optEffect
    property alias optOffered: optionSection.optOffered
    property alias poolList: featSection.poolList
    property alias raceChoices: raceSection.raceChoices
    property alias raceScores: raceSection.raceScores
    property alias raceSubraces: raceSection.raceSubraces
    property alias raceTraits: raceSection.raceTraits
    property alias slAbout: spellListForm.slAbout
    property alias slSpells: spellListForm.slSpells
    property alias spellCasting: spellSection.spellCasting
    property alias spellDescription: spellSection.spellDescription
    property alias spellUpgrades: spellSection.spellUpgrades
    property alias srChoices: subraceSection.srChoices
    property alias srParent: subraceSection.srParent
    property alias srScores: subraceSection.srScores
    property alias srTraits: subraceSection.srTraits
    property alias subChoices: subclassSection.subChoices
    property alias subFeatures: subclassSection.subFeatures
    visible: page.editing
    spacing: 0

    // title, what is wrong, save
    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: Math.max(72, titleBlock.implicitHeight + Theme.space6)
        color: "transparent"
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.space14
            anchors.rightMargin: Theme.space14
            spacing: Theme.space6
            Rectangle {
                visible: !page.tight   // the line under the name says what kind it is
                Layout.preferredWidth: kindBadge.implicitWidth + 22
                Layout.preferredHeight: 26
                radius: Theme.radiusMd
                color: Qt.rgba(Theme.typeColor(page.editType).r, Theme.typeColor(page.editType).g, Theme.typeColor(page.editType).b, 0.16)
                border.color: Theme.typeColor(page.editType)
                Text { textFormat: Text.PlainText; id: kindBadge; anchors.centerIn: parent; text: (page.typeIcons[page.editType] || "") + "  " + page.kindLabel; color: Theme.typeColor(page.editType); font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
            }
            ColumnLayout {
                id: titleBlock
                Layout.fillWidth: true
                spacing: Theme.space2
                Text {
                    textFormat: Text.PlainText
                    Layout.fillWidth: true; elide: Text.ElideRight
                    text: (page.draft.name || "").trim().length > 0 ? page.draft.name.trim() : "New " + page.kindLabel
                    color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineLarge; font.weight: Font.DemiBold
                }
                Label { objectName: "kindLine"; Layout.fillWidth: true; text: page.describeKind(page.editType); color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone }
            }
            Rectangle {
                id: statusChip
                readonly property int problems: page.preview.errors.length
                Layout.preferredHeight: 30
                Layout.preferredWidth: statusRow.implicitWidth + 24
                radius: Theme.radiusMd
                color: Theme.surfaceHigh
                border.color: Theme.border
                RowLayout {
                    id: statusRow
                    anchors.centerIn: parent
                    spacing: Theme.space4
                    Rectangle { Layout.preferredWidth: 8; Layout.preferredHeight: 8; radius: Theme.radiusFull; color: statusChip.problems === 0 ? Theme.green : Theme.red }
                    Text {
                        textFormat: Text.PlainText
                        text: statusChip.problems === 0 ? (page.tight ? "No problems" : "No problems found")
                              : statusChip.problems + (statusChip.problems === 1 ? " problem" : " problems") + (page.tight ? "" : " to fix")
                        color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody
                    }
                }
            }
            PushButton { visible: page.testable; text: page.showPreview ? "Hide preview" : "Show preview"; onClicked: page.showPreview = !page.showPreview }
            PushButton {
                text: "Discard"
                onClicked: {
                    const req = page.returnRequest
                    page.returnRequest = null
                    page.editing = false
                    if (req) page.createdFor(req.type, "")
                }
            }
            PushButton { text: "Save to homebrew"; primary: true; enabled: page.preview.errors.length === 0; onClicked: page.save() }
        }
    }
    Rectangle {
        visible: page.saveProblem.length > 0
        Layout.fillWidth: true
        Layout.preferredHeight: saveProblemText.implicitHeight + 12
        color: Qt.rgba(Theme.red.r, Theme.red.g, Theme.red.b, 0.12)
        Label {
            id: saveProblemText
            objectName: "saveProblem"
            anchors.left: parent.left; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: Theme.space14; anchors.rightMargin: Theme.space14
            text: "Not saved. " + page.saveProblem
            color: Theme.red; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
    }
    Rectangle {
        visible: !!page.returnRequest
        Layout.fillWidth: true
        Layout.preferredHeight: 30
        color: Qt.rgba(Theme.gold.r, Theme.gold.g, Theme.gold.b, 0.12)
        Label {
            objectName: "returnBanner"
            anchors.fill: parent
            anchors.leftMargin: Theme.space14
            verticalAlignment: Text.AlignVCenter
            text: "Creating this for " + (page.returnRequest ? page.returnRequest.where : "") + " — saving or discarding returns you there."
            color: Theme.gold; font.pixelSize: Theme.fontBody
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 0

        // steps
        Rectangle {
            Layout.preferredWidth: page.tight ? 140 : page.narrow ? 160 : 190
            Layout.fillHeight: true
            color: "transparent"
            Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.border }
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.space7
                anchors.topMargin: Theme.space10
                spacing: Theme.space2
                Label { text: "Steps"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.leftMargin: Theme.space5; Layout.bottomMargin: Theme.space4 }
                Repeater {
                    model: page.steps
                    delegate: Rectangle {
                        id: stepRow
                        required property var modelData
                        required property int index
                        readonly property bool on: index === page.activeStep
                        readonly property string state: page.stepState(index)
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.max(34, stepName.implicitHeight + 12)
                        radius: Theme.radiusLg
                        color: on ? Theme.surfaceHigh : (stepArea.containsMouse ? Qt.alpha(Theme.text, 0.03) : "transparent")
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.space5
                            spacing: Theme.space5
                            Rectangle {
                                Layout.preferredWidth: 20; Layout.preferredHeight: 20; radius: Theme.radiusFull
                                color: stepRow.state === "done" ? Theme.green : (stepRow.state === "problem" ? Theme.red : "transparent")
                                border.width: 1.5
                                border.color: stepRow.state === "done" ? Theme.green : (stepRow.state === "problem" ? Theme.red : (stepRow.on ? Theme.gold : Theme.dim))
                                Text {
                                    textFormat: Text.PlainText
                                    anchors.centerIn: parent
                                    text: stepRow.state === "done" ? "\u2713" : (stepRow.state === "problem" ? "!" : stepRow.index + 1)
                                    color: stepRow.state === "done" ? Theme.greenInk : (stepRow.state === "problem" ? Theme.redInk : (stepRow.on ? Theme.gold : Theme.dim))
                                    font.family: Theme.fontUi; font.weight: Font.Bold; font.pixelSize: Theme.fontLabel
                                }
                            }
                            Text { id: stepName; textFormat: Text.PlainText; wrapMode: Text.Wrap; maximumLineCount: 2; text: stepRow.modelData.label; color: stepRow.on ? Theme.text : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; Layout.fillWidth: true; elide: Text.ElideRight }
                        }
                        Tappable { id: stepArea; anchors.fill: parent; hoverEnabled: true; name: stepRow.modelData.label; checkable: true; checked: stepRow.on; onClicked: page.goStep(stepRow.index) }
                    }
                }
                Item { Layout.fillHeight: true }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: hint.implicitHeight + 20
                    radius: Theme.radiusLg
                    color: Theme.surface
                    border.color: Theme.border
                    Label { id: hint; anchors.fill: parent; anchors.margins: Theme.space5
                            text: "Everything is checked as you type. Show the preview to see what a character would get."
                            color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone }
                }
            }
        }

        // the form, one step at a time, with the way on beneath it
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

        C.ScrollView {
            id: formScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true
            C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

            ColumnLayout {
                id: formColumn
                // a very large window keeps the form a readable width, to the left like a document
                width: Math.min(formScroll.availableWidth, 1000)
                spacing: Theme.space9

                Item { Layout.preferredHeight: 4 }

                Repeater {
                    model: page.preview.errors
                    delegate: Label {
                        required property string modelData
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space16
                        Layout.rightMargin: Theme.space16
                        text: "\u2022  " + page.plainError(modelData)
                        color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                }
                Repeater {
                    model: page.preview.warnings
                    delegate: Label {
                        required property string modelData
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space16
                        Layout.rightMargin: Theme.space16
                        text: modelData
                        color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                }

                // everything below sits inside the gutters
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space16
                    Layout.rightMargin: Theme.space16
                    Layout.bottomMargin: Theme.space16
                    spacing: Theme.space9

                    HomebrewBasicsSection {
                        id: basicsSection
                        Layout.fillWidth: true
                        homebrew: builder.homebrew
                        page: builder.page
                    }

                // ── feat ────────────────────────────────────────────────────────────────────────────────────────────
                HomebrewFeatSection {
                    id: featSection
                    Layout.fillWidth: true
                    basicsAnchor: basicsSection.basicsAnchor
                    homebrew: builder.homebrew
                    page: builder.page
                }

                // ── feature (G19): a standalone Feature, a bare custom feat with no prerequisite/ability/skill choice ──
                HomebrewFeatureSection {
                    id: featureSection
                    Layout.fillWidth: true
                    basicsAnchor: basicsSection.basicsAnchor
                    page: builder.page
                }

                // ── spell ───────────────────────────────────────────────────────────────────────────────────────────
                HomebrewSpellSection {
                    id: spellSection
                    Layout.fillWidth: true
                    basicsAnchor: basicsSection.basicsAnchor
                    page: builder.page
                }

                // ── item ────────────────────────────────────────────────────────────────────────────────────────────
                HomebrewItemSection {
                    id: itemSection
                    Layout.fillWidth: true
                    basicsAnchor: basicsSection.basicsAnchor
                    page: builder.page
                }

                // ── class ───────────────────────────────────────────────────────────────────────────────────────────
                HomebrewClassSection {
                    id: classSection
                    Layout.fillWidth: true
                    basicsAnchor: basicsSection.basicsAnchor
                    homebrew: builder.homebrew
                    page: builder.page
                }

                // ── subclass ────────────────────────────────────────────────────────────────────────────────────────
                HomebrewSubclassSection {
                    id: subclassSection
                    Layout.fillWidth: true
                    basicsAnchor: basicsSection.basicsAnchor
                    homebrew: builder.homebrew
                    page: builder.page
                }

                // ── species ─────────────────────────────────────────────────────────────────────────────────────────
                HomebrewRaceSection {
                    id: raceSection
                    Layout.fillWidth: true
                    basicsAnchor: basicsSection.basicsAnchor
                    homebrew: builder.homebrew
                    page: builder.page
                }

                // ── subrace ─────────────────────────────────────────────────────────────────────────────────────────
                HomebrewSubraceSection {
                    id: subraceSection
                    Layout.fillWidth: true
                    homebrew: builder.homebrew
                    page: builder.page
                }

                // ── monster ─────────────────────────────────────────────────────────────────────────────────────────
                HomebrewMonsterSection {
                    id: monsterSection
                    Layout.fillWidth: true
                    homebrew: builder.homebrew
                    page: builder.page
                }

                // ── spell list ──────────────────────────────────────────────────────────────────────────────────────
                HomebrewSpellListSection {
                    id: spellListForm
                    Layout.fillWidth: true
                    homebrew: builder.homebrew
                    page: builder.page
                }

                // ── condition ───────────────────────────────────────────────────────────────────────────────────────
                HomebrewConditionSection {
                    id: conditionSection
                    Layout.fillWidth: true
                    homebrew: builder.homebrew
                    page: builder.page
                }

                // ── infusion, class option ──────────────────────────────────────────────────────────────────────────
                HomebrewOptionSection {
                    id: optionSection
                    Layout.fillWidth: true
                    homebrew: builder.homebrew
                    page: builder.page
                }

                // ── background ──────────────────────────────────────────────────────────────────────────────────────
                HomebrewBackgroundSection {
                    id: backgroundSection
                    Layout.fillWidth: true
                    homebrew: builder.homebrew
                    page: builder.page
                }


                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 64
            color: Theme.chrome
            Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.border }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.space14
                anchors.rightMargin: Theme.space14
                spacing: Theme.space6
                PushButton { text: "Back"; enabled: page.activeStep > 0; onClicked: page.goStep(page.activeStep - 1) }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: "Step " + (page.activeStep + 1) + " of " + page.steps.length + (page.currentStepLabel.length > 0 ? " \u00b7 " + page.currentStepLabel : "")
                    color: Theme.muted; font.pixelSize: Theme.fontBodyLarge
                }
                PushButton {
                    visible: !page.lastStep
                    text: "Next: " + (page.activeStep + 1 < page.steps.length ? page.steps[page.activeStep + 1].label : "")
                    primary: true
                    onClicked: page.goStep(page.activeStep + 1)
                }
                PushButton {
                    visible: page.lastStep
                    text: page.preview.errors.length === 0 ? "Save to homebrew" : "Fix " + page.preview.errors.length + (page.preview.errors.length === 1 ? " problem" : " problems")
                    primary: page.preview.errors.length === 0
                    onClicked: {
                        if (page.preview.errors.length === 0) { page.save(); return }
                        let first = 0
                        for (let k = 0; k < page.stepProblems.length; ++k) if (page.stepProblems[k] > 0) { first = k; break }
                        page.goStep(first)
                    }
                }
            }
        }
        }

        // the live preview
        HomebrewLivePreview {
            Layout.preferredWidth: page.tight ? 270 : page.narrow ? 330 : 400
            Layout.fillHeight: true
            page: builder.page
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
            Label { text: "Checked as you type"; color: Theme.dim; font.pixelSize: Theme.fontBody }
            Item { Layout.fillWidth: true }
            Label { text: "Your homebrew stays on this computer until you export it"; color: Theme.dim; font.pixelSize: Theme.fontBody }
        }
    }
}
