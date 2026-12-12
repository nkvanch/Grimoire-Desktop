import QtQuick
import QtQuick.Layouts
import QtQuick.Dialogs
import QtQuick.Controls.Basic as C
import Grimoire

Item {
    id: root
    objectName: "characterSheet"
    // the campaigns kept on this computer (CampaignViewModel), for the Campaigns action
    property var campaigns
    // the page is narrow in a small window or at a large display scale: the header takes two rows, and the AC explanation moves under the scores
    readonly property bool narrowHeader: width < 1400   // the title, the hit points and the grouped actions side by side need about 1390 px
    readonly property bool narrowBody: width < 1100
    // the three columns of the body: the scores and skills, what the character does, and spells and belongings (two columns on a narrow window)
    readonly property real bodyWidth: Math.max(0, Math.min(width - 56, contentMax))
    readonly property real leftWidth: narrowBody ? Math.max(300, (bodyWidth - 20) * 0.38) : (bodyWidth - 40) * 0.28
    readonly property real middleWidth: narrowBody ? bodyWidth - 20 - leftWidth : (bodyWidth - 40) * 0.39
    readonly property real rightWidth: narrowBody ? middleWidth : (bodyWidth - 40) * 0.33
    readonly property bool wideMiddle: !narrowBody && mode !== "combat"   // Exploration and Notes take the right column's room too
    // on a very large window the sheet keeps a readable width instead of stretching its rows across the screen
    readonly property int contentMax: 1560
    // told when content a campaign does not allow is taken; the one view model that opens the most recent character when the app starts
    CharacterViewModel { id: character; campaigns: root.campaigns; Component.onCompleted: openLast() }
    // the open character, for the parts of the window that act on it
    property alias viewModel: character
    // the waiting choice that is open for taking, in its row (one at a time)
    property string mode: "combat"   // the middle column: "combat" | "exploration" | "notes" (not saved)
    property string openChoiceId: ""
    // "create and return": a spell or item missing from a pick is made in Homebrew (Main.qml wires this through), and the pick is reopened where it was.
    // `pendingChoiceResume` is {kind, state} while away; `inlineResume` is what the reopened panel picks up
    signal requestHomebrewCreate(string type, var prefill)
    property var pendingChoiceResume: null
    property var inlineResume: null
    function receiveCreated(type, id) {
        const resume = pendingChoiceResume
        pendingChoiceResume = null
        if (!resume || resume.kind !== type) return
        for (const c of character.progression.pendingChoices) {
            if (c.id === resume.state.choiceId) { inlineResume = resume; openChoiceId = c.id; return }
        }
        // the choice is gone (settled some other way while away): nothing to come back to
    }
    // a choice that is settled (or taken back by Undo) is no longer open: its row is gone before its panel can say so
    Connections {
        target: character
        function onChanged() {
            if (root.portraitProblem.length > 0 && character.currentId() !== root.portraitProblemId) root.portraitProblem = ""
            if (root.openChoiceId !== "" && !character.progression.pendingChoices.some(c => c.id === root.openChoiceId)) root.openChoiceId = ""
        }
    }

    Component.onCompleted: {
        if (startupCharacter.toString().length > 0) character.openFile(startupCharacter)
        if (debugOpenHp) hpDialog.openDialog()   // used to render the dialog for a screenshot
        if (debugOpen === "level") levelDialog.openDialog()
        else if (debugOpen.indexOf("choice:") === 0) {
            const index = parseInt(debugOpen.substring(7))
            if (index < character.progression.pendingChoices.length) root.openChoiceId = character.progression.pendingChoices[index].id
        }
    }

    // screenshots: GRIMOIRE_DEBUG_OPEN=bag scrolls to the bag, add-item / add-condition open those dialogs
    Timer {
        running: (debugOpen === "new" || debugOpen === "create" || character.loaded) && (debugOpen === "new" || debugOpen === "create" || debugOpen === "bag" || debugOpen === "skills" || debugOpen === "add-item" || debugOpen === "add-condition")
        interval: 500
        onTriggered: {
            const bagScroll = root.narrowBody ? middleScroll : rightScroll
            bagScroll.contentItem.contentY = Math.max(0, bagScroll.contentItem.contentHeight - bagScroll.height)
            if (debugOpen === "create") character.creation.createNew({ name: "Mira Ashgrove", rulesetId: Rulesets.defaultId(), classId: "wizard", raceId: "elf", backgroundId: "acolyte",
                level: 5, subclassId: "evocation", stats: { str: 8, dex: 14, con: 13, int: 15, wis: 12, cha: 10 } })
            else if (debugOpen === "skills") leftScroll.contentItem.contentY = Math.max(0, leftColumn.skillsCard.mapToItem(leftScroll.contentItem.contentItem, 0, 0).y - 10)
            else if (debugOpen === "add-item") sideColumn.bagCard.openAdd()
            else if (debugOpen === "add-condition") sideColumn.statusCard.openAdd()
        }
    }

    // the sheet is one character's page: the window shows the list of characters, the builder and the rest around it
    signal backRequested()
    signal deleteRequested()

    // what to save the character as: the file the phone app opens, a printable sheet (three looks), or the text of it
    ExportChoiceDialog { id: exportChoice; character: character; exportDialog: exportDialog }
    FileDialog {
        id: exportDialog
        title: "Save as: " + exportChoice.current.label
        fileMode: FileDialog.SaveFile
        nameFilters: [exportChoice.current.filter]
        defaultSuffix: exportChoice.current.suffix
        onAccepted: {
            if (exportChoice.format === "character") character.exportFile(selectedFile)
            else character.exportAs(exportChoice.format, selectedFile, exportChoice.theme)
        }
    }
    // a portrait (photos plan): made the same way as a record's picture, kept on the character
    property string portraitProblem: ""
    property string portraitProblemId: ""   // the character it was about
    FileDialog {
        id: portraitDialog
        title: "Choose a portrait"
        nameFilters: ["Pictures (*.png *.jpg *.jpeg *.gif *.bmp *.webp)", "All files (*)"]
        onAccepted: { root.portraitProblemId = character.currentId(); root.portraitProblem = character.setPortraitFrom(selectedFile) }
    }

    // what is wrong with the character against the content installed now (core/ruleset/dnd5e/rules/CharacterDiagnostics); read-only
    DiagnosticsDialog { id: diagnosticsDialog; character: character }

    // damage / heal / temporary hit points: the same inputs as the phone app's HP sheet
    HitPointDialog { id: hpDialog; character: character }

    // manually correcting a custom resource (G11): the general "you gained/lost a use the rules engine couldn't predict"
    // control the sheet has for HP/hit dice but not, until now, player-made resources.
    ResourceAdjustDialog { id: resourceDialog; character: character }

    // casting a spell card from outside the sheet (the quick search): at once when nothing has to be chosen, else with the dialog
    function cast(c) {
        const simple = c.available && c.options.length === 0 && c.payments.length <= 1 && c.contexts.length <= 1
        if (simple) character.play.useCard(c.featureId, c.sourceId, "", c.payments.length > 0 ? c.payments[0].kind : "",
                                      c.payments.length > 0 ? c.payments[0].tier : "", c.contextKey, [], false)
        else useDialog.openFor(c)
    }

    // what a card or a resource is, in the words of the feature, item or spell it comes from (clicked by its name)
    C.Popup {
        id: aboutPopup
        modal: true
        anchors.centerIn: C.Overlay.overlay
        width: Math.min(480, root.width - 48)
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        property string title: ""
        property var parts: []   // [{name, text}]
        function openFor(name, about) { title = name; parts = about; open() }
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.45) }
        contentItem: ColumnLayout {
            objectName: "aboutPopup"
            spacing: Theme.space5
            Text { Layout.fillWidth: true; text: aboutPopup.title; textFormat: Text.PlainText; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold; wrapMode: Text.Wrap }
            Label { visible: aboutPopup.parts.length === 0; Layout.fillWidth: true; text: "Nothing on this character describes it."; color: Theme.dim; wrapMode: Text.Wrap; elide: Text.ElideNone }
            Repeater {
                model: aboutPopup.parts
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: Theme.space1
                    Label { visible: modelData.name.length > 0 && modelData.name !== aboutPopup.title; text: modelData.name; color: Theme.gold; font.weight: Font.DemiBold }
                    Label { objectName: "aboutText"; Layout.fillWidth: true; text: modelData.text; textFormat: Text.PlainText; color: Theme.muted; wrapMode: Text.Wrap; elide: Text.ElideNone }
                }
            }
            PushButton { Layout.fillWidth: true; text: "Close"; onClicked: aboutPopup.close() }
        }
    }

    // raising the ability cap: what it changes, asked before anything does (the phone's words)
    C.Popup {
        id: raiseCapDialog
        modal: true
        anchors.centerIn: C.Overlay.overlay
        width: Math.min(480, root.width - 48)
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        property string title: ""
        property string warning: ""
        function openFor(offer) { title = offer.title; warning = offer.warning; open() }
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.45) }
        contentItem: ColumnLayout {
            spacing: Theme.space5
            Text { Layout.fillWidth: true; text: raiseCapDialog.title; textFormat: Text.PlainText; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold; wrapMode: Text.Wrap }
            Label { objectName: "raiseCapWarning"; Layout.fillWidth: true; text: raiseCapDialog.warning; textFormat: Text.PlainText; color: Theme.muted; wrapMode: Text.Wrap; elide: Text.ElideNone }
            RowLayout {
                Layout.fillWidth: true
                PushButton { text: "Cancel"; Layout.fillWidth: true; onClicked: raiseCapDialog.close() }
                PushButton { objectName: "raiseCapConfirm"; text: "Raise the cap"; primary: true; Layout.fillWidth: true; onClicked: { raiseCapDialog.close(); character.progression.raiseCapAndRetry() } }
            }
        }
    }

    // using an ability or casting a spell when something has to be chosen first
    UseCardDialog { id: useDialog; character: character }

    // gaining a level: which class, and how the hit points are decided
    LevelUpDialog { id: levelDialog; character: character; previewDialog: previewDialog }

    // giving uses of a pool to another kept character (core/ruleset/dnd5e/rules/ResourceGift)
    GiftDialog { id: giftDialog; character: character }

    // taking a pending choice: a list of options, or an ability score improvement / feat

    // "why is this number what it is?" (G05): shared by abilities, saves, skills, initiative, passives and spellcasting
    AuditDialog { id: auditDialog; character: root.viewModel }

    // the mechanical history (G01), read-only
    HistoryDialog { id: historyDialog }
    ProgressionPlannerDialog { id: plannerDialog; character: root.viewModel }
    AddCustomFeatureDialog { id: addFeatureDialog; character: root.viewModel }
    AddCustomFeatureDialog { id: rulingDialog; ruling: true; character: root.viewModel }
    ChangeRulesetDialog { id: rulesetDialog; character: root.viewModel }
    CampaignMembershipDialog { id: campaignMembershipDialog; campaigns: root.campaigns }

    // "what would happen if" (G04), shared by rest/equip previews
    PreviewDialog { id: previewDialog }

    // swapping a granted spell for another (G06)
    // whether the character prepares spells (CRE-05); read again whenever the cards change
    readonly property bool hasPreparing: character.play.spellCards.length >= 0 && character.spells.preparedClasses().length > 0
    ReplaceSpellDialog { id: replaceSpellDialog; character: root.viewModel }
    HitPointRecalcDialog { id: hitPointRecalcDialog; character: root.viewModel }
    PrepareSpellsDialog { id: prepareSpellsDialog; objectName: "prepareSpellsDialog"; character: root.viewModel }
    ReplacePoolOptionDialog { id: replacePoolOptionDialog; character: root.viewModel }
    ChangeBackgroundDialog {
        id: changeBackgroundDialog
        character: root.viewModel
        onPreviewRequested: (label, rows, confirmFn) => previewDialog.openFor(label, rows, confirmFn)
    }

    // Free Edit: a manual, tracked correction to one derived stat (G02)
    FreeEditDialog { id: freeEditDialog; character: root.viewModel }

    // what the character has chosen, in one place
    CharacterInfoDialog { id: infoDialog; character: root.viewModel }

    // a new name, after the character is made
    RenameDialog { id: renameDialog; objectName: "renameDialog"; character: root.viewModel }

    // Custom rule profiles (G03)
    RuleProfileDialog { id: ruleProfileDialog; character: root.viewModel }

    // a long rest that needs a choice: which hit dice come back
    HitDiceRecoveryDialog { id: allocDialog; character: character }

    // header
    SheetHeader {
        id: header
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        addFeatureDialog: addFeatureDialog
        auditDialog: auditDialog
        campaignMembershipDialog: campaignMembershipDialog
        changeBackgroundDialog: changeBackgroundDialog
        character: character
        diagnosticsDialog: diagnosticsDialog
        exportChoice: exportChoice
        freeEditDialog: freeEditDialog
        historyDialog: historyDialog
        hitPointRecalcDialog: hitPointRecalcDialog
        hpDialog: hpDialog
        infoDialog: infoDialog
        levelDialog: levelDialog
        plannerDialog: plannerDialog
        portraitDialog: portraitDialog
        renameDialog: renameDialog
        replacePoolOptionDialog: replacePoolOptionDialog
        root: root
        ruleProfileDialog: ruleProfileDialog
        rulesetDialog: rulesetDialog
        rulingDialog: rulingDialog
    }

    // what the sheet has to say about the character itself: house rules gone, versions that differ, content that cannot be had, the table's reminders. It sits
    // below the header, not in it, because these grow with what there is to say and the header keeps to the title, the numbers and the actions.
    SheetNotices {
        id: noticeArea
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        character: character
        previewDialog: previewDialog
        root: root
    }


    // empty state
    Column {
        visible: !character.loaded
        anchors.centerIn: parent
        spacing: Theme.space6
        Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter; text: "No character is open"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineLarge }
        PushButton { anchors.horizontalCenter: parent.horizontalCenter; text: "All characters"; primary: true; onClicked: root.backRequested() }
        Label { visible: character.message.length > 0; anchors.horizontalCenter: parent.horizontalCenter; text: character.message; color: Theme.gold }
    }

    // body: three columns under the header, each scrolling on its own down to the bottom of the window (asked 2026-11-19): the scores and skills,
    // what the character does, and spells and belongings. On a narrow window the third goes under the second, in the second's scroll.
    // Each scroll starts 6 px left of its column and ends 14 px right of it, so focus rings are not cut and the scroll bar sits in the gap.
    Item {
        id: sheetBody
        objectName: "sheetBody"
        visible: character.loaded
        anchors.top: noticeArea.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        readonly property real bodyX: (width - root.bodyWidth) / 2
        readonly property real columnsTop: hitPointNotice.visible ? hitPointNotice.y + hitPointNotice.height + 4 : 0
        // a thin line between the columns, where the person drew the sections (17 px into the 20 px gap: the scroll bar has the first 14)
        Repeater {
            model: root.narrowBody || root.wideMiddle ? [root.leftWidth] : [root.leftWidth, root.leftWidth + 20 + root.middleWidth]
            delegate: Rectangle {
                required property real modelData
                objectName: "columnDivider"
                x: sheetBody.bodyX + modelData + 17
                y: sheetBody.columnsTop + 16
                width: 1
                height: sheetBody.height - y - 16
                color: Theme.border
            }
        }

            // a character made when new ones began from a placeholder of ten hit points has ten too many (CRE-01): said once, and the person decides
            Rectangle {
                id: hitPointNotice
                objectName: "hitPointNotice"
                visible: character.loaded && character.edits.hitPointExcess > 0
                x: (parent.width - width) / 2
                y: 20
                width: Math.min(parent.width - 56, root.contentMax)
                height: noticeColumn.implicitHeight + 24
                radius: Theme.radius2xl
                color: Qt.rgba(Theme.gold.r, Theme.gold.g, Theme.gold.b, 0.08)
                border.color: Theme.goldDim
                ColumnLayout {
                    id: noticeColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.space6
                    spacing: Theme.space4
                    Label { Layout.fillWidth: true; text: "This character has " + character.edits.hitPointExcess + " hit points too many."; color: Theme.gold; font.weight: Font.DemiBold; wrapMode: Text.Wrap; elide: Text.ElideNone }
                    Label {
                        Layout.fillWidth: true
                        text: "It was made when new characters began from a placeholder of ten hit points, and every level was added to that. Taking them off lowers the maximum from "
                              + character.maxHp + " to " + (character.maxHp - character.edits.hitPointExcess) + ". Keeping them changes nothing, and you are not asked again. Undo takes either back."
                        color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                    RowLayout {
                        spacing: Theme.space4
                        PushButton { objectName: "hitPointFix"; text: "Take them off"; primary: true; onClicked: character.edits.removeHitPointExcess() }
                        PushButton { objectName: "hitPointKeep"; text: "Keep them"; onClicked: character.edits.keepHitPoints() }
                    }
                }
            }

        C.ScrollView {
            id: leftScroll
            objectName: "leftScroll"
            x: sheetBody.bodyX - 6
            y: sheetBody.columnsTop
            width: root.leftWidth + 20
            height: sheetBody.height - y
            contentWidth: root.leftWidth + 6
            contentHeight: leftColumn.implicitHeight + 48
            clip: true
            C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

        // left: the scores, the skills, why the AC is what it is, and the passives
        SheetLeftColumn {
            id: leftColumn
            x: 6
            y: 24
            auditDialog: auditDialog
            character: character
            root: root
        }

        }

        C.ScrollView {
            id: middleScroll
            objectName: "middleScroll"
            x: sheetBody.bodyX + root.leftWidth + 20 - 6
            y: sheetBody.columnsTop
            width: middleColumn.width + 20
            height: sheetBody.height - y
            contentWidth: middleColumn.width + 6
            contentHeight: middleContent.height + 48
            clip: true
            C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff
            Item {
                id: middleContent
                x: 6
                y: 24
                width: middleColumn.width
                height: middleColumn.implicitHeight + (root.narrowBody && sideColumn.visible ? 20 + sideColumn.implicitHeight : 0)

        // middle: Combat (what the character does), Exploration or Notes; the last two take the right column's room as well
        SheetMiddleColumn {
            id: middleColumn
            aboutPopup: aboutPopup
            allocDialog: allocDialog
            character: character
            giftDialog: giftDialog
            previewDialog: previewDialog
            raiseCapDialog: raiseCapDialog
            resourceDialog: resourceDialog
            root: root
            sheetSpellDrawer: sideColumn.sheetSpellDrawer
            useDialog: useDialog
        }

            }
        }

        C.ScrollView {
            id: rightScroll
            objectName: "rightScroll"
            visible: !root.narrowBody && root.mode === "combat"
            x: sheetBody.bodyX + root.leftWidth + root.middleWidth + 40 - 6
            y: sheetBody.columnsTop
            width: root.rightWidth + 20
            height: sheetBody.height - y
            contentWidth: root.rightWidth + 6
            contentHeight: rightContent.height + 48
            clip: true
            C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff
            Item { id: rightContent; x: 6; y: 24; width: root.rightWidth; height: sideColumn.implicitHeight }
        }

        // right: spells, slots, status, equipment and what was added by hand; on a narrow window under the middle column, in its scroll
        SheetSideColumn {
            id: sideColumn
            parent: root.narrowBody ? middleContent : rightContent
            y: root.narrowBody ? middleColumn.implicitHeight + 20 : 0
            character: character
            prepareSpellsDialog: prepareSpellsDialog
            previewDialog: previewDialog
            replaceSpellDialog: replaceSpellDialog
            root: root
            hasPreparing: root.hasPreparing
        }
    }
}
