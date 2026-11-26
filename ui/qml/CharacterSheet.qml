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
    CharacterViewModel { id: character; campaigns: root.campaigns }   // told when content a campaign does not allow is taken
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
        for (const c of character.pendingChoices) {
            if (c.id === resume.state.choiceId) { inlineResume = resume; openChoiceId = c.id; return }
        }
        // the choice is gone (settled some other way while away): nothing to come back to
    }
    // a choice that is settled (or taken back by Undo) is no longer open: its row is gone before its panel can say so
    Connections {
        target: character
        function onChanged() {
            if (root.portraitProblem.length > 0 && character.currentId() !== root.portraitProblemId) root.portraitProblem = ""
            if (root.openChoiceId !== "" && !character.pendingChoices.some(c => c.id === root.openChoiceId)) root.openChoiceId = ""
        }
    }

    Component.onCompleted: {
        if (startupCharacter.toString().length > 0) character.openFile(startupCharacter)
        if (debugOpenHp) hpDialog.openDialog()   // used to render the dialog for a screenshot
        if (debugOpen === "level") levelDialog.openDialog()
        else if (debugOpen.indexOf("choice:") === 0) {
            const index = parseInt(debugOpen.substring(7))
            if (index < character.pendingChoices.length) root.openChoiceId = character.pendingChoices[index].id
        }
    }

    // screenshots: GRIMOIRE_DEBUG_OPEN=bag scrolls to the bag, add-item / add-condition open those dialogs
    Timer {
        running: (debugOpen === "new" || debugOpen === "create" || character.loaded) && (debugOpen === "new" || debugOpen === "create" || debugOpen === "bag" || debugOpen === "skills" || debugOpen === "add-item" || debugOpen === "add-condition")
        interval: 500
        onTriggered: {
            const bagScroll = root.narrowBody ? middleScroll : rightScroll
            bagScroll.contentItem.contentY = Math.max(0, bagScroll.contentItem.contentHeight - bagScroll.height)
            if (debugOpen === "create") character.createNew({ name: "Mira Ashgrove", rulesetId: Rulesets.defaultId(), classId: "wizard", raceId: "elf", backgroundId: "acolyte",
                level: 5, subclassId: "evocation", stats: { str: 8, dex: 14, con: 13, int: 15, wis: 12, cha: 10 } })
            else if (debugOpen === "skills") leftScroll.contentItem.contentY = Math.max(0, skillsCard.mapToItem(leftScroll.contentItem.contentItem, 0, 0).y - 10)
            else if (debugOpen === "add-item") bagCard.openAdd()
            else if (debugOpen === "add-condition") statusCard.openAdd()
        }
    }

    // the sheet is one character's page: the window shows the list of characters, the builder and the rest around it
    signal backRequested()
    signal deleteRequested()

    // what to save the character as: the file the phone app opens, a printable sheet (three looks), or the text of it
    C.Popup {
        id: exportChoice
        objectName: "exportChoice"
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 460
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        property string format: "pdf"
        property string theme: "illuminated"
        readonly property var formats: [
            { id: "character", label: "Character file", hint: "The file the Grimoire phone app opens, with everything on the sheet.", suffix: "json", filter: "Grimoire character (*.json)" },
            { id: "pdf", label: "PDF sheet", hint: "Two pages to print, with hit points and death saves left blank to write on.", suffix: "pdf", filter: "PDF (*.pdf)" },
            { id: "markdown", label: "Markdown", hint: "The sheet as text with headings and tables.", suffix: "md", filter: "Markdown (*.md)" },
            { id: "text", label: "Plain text", hint: "The same without the marks, to paste anywhere.", suffix: "txt", filter: "Text (*.txt)" }
        ]
        readonly property var current: formats.find(f => f.id === format) || formats[0]
        function openChoice() { theme = character.sheetTheme(); open() }
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space6
            Text { text: "Export"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
            Chips {
                objectName: "exportFormat"
                label: "Export as"
                pills: true
                Layout.fillWidth: true
                options: exportChoice.formats.map(f => ({ id: f.id, label: f.label }))
                value: exportChoice.format
                onPicked: id => exportChoice.format = id
            }
            Label { text: exportChoice.current.hint; color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap }
            Label { visible: exportChoice.format === "pdf"; text: "LOOK"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
            Chips {
                objectName: "exportTheme"
                label: "Look"
                visible: exportChoice.format === "pdf"
                Layout.fillWidth: true
                options: character.sheetThemes().map(t => ({ id: t.id, label: t.label }))
                value: exportChoice.theme
                onPicked: id => exportChoice.theme = id
            }
            Label {
                visible: exportChoice.format === "pdf"
                text: (character.sheetThemes().find(t => t.id === exportChoice.theme) || { hint: "" }).hint
                color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { text: "Cancel"; Layout.fillWidth: true; onClicked: exportChoice.close() }
                PushButton {
                    objectName: "exportChoose"
                    text: "Choose where…"; primary: true; Layout.fillWidth: true
                    onClicked: { exportChoice.close(); exportDialog.open() }
                }
            }
        }
    }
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
    C.Popup {
        id: diagnosticsDialog
        objectName: "diagnosticsDialog"
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 520
        height: Math.min(implicitHeight, C.Overlay.overlay.height - 60)
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space5
            Text { text: "Diagnostics"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
            Label { visible: character.issues.length === 0; text: "No issues found. This character opens cleanly."; color: Theme.dim; Layout.fillWidth: true; wrapMode: Text.Wrap }
            C.ScrollView {
                id: issuesScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredHeight: issuesColumn.implicitHeight
                contentWidth: availableWidth
                clip: true
                ColumnLayout {
                    id: issuesColumn
                    width: issuesScroll.availableWidth
                    spacing: Theme.space5
                    Repeater {
                        model: character.issues
                        delegate: ColumnLayout {
                            id: issue
                            required property var modelData
                            objectName: "issue_" + modelData.code
                            Layout.fillWidth: true
                            spacing: Theme.space1
                            Label {
                                Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText
                                text: (issue.modelData.severity === "error" ? "Error: " : issue.modelData.severity === "warning" ? "Warning: " : "Note: ") + issue.modelData.message
                                color: issue.modelData.severity === "error" ? Theme.red : Theme.text; font.pixelSize: Theme.fontBodyLarge
                            }
                            Label { visible: issue.modelData.suggestedFix.length > 0; text: issue.modelData.suggestedFix; Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; color: Theme.dim; font.pixelSize: Theme.fontBody }
                        }
                    }
                }
            }
            PushButton { text: "Close"; Layout.fillWidth: true; onClicked: diagnosticsDialog.close() }
        }
    }

    // damage / heal / temporary hit points: the same inputs as the phone app's HP sheet
    C.Popup {
        id: hpDialog
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 440
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        property string damageType: ""
        property bool nonmagical: false
        readonly property var damageTypes: GameVocab.damageTypes
        readonly property int amount: parseInt(amountField.text)
        readonly property bool valid: !isNaN(amount) && amount > 0

        function openDialog() {
            amountField.text = ""
            damageType = ""
            nonmagical = false
            open()
            amountField.forceActiveFocus()
        }
        function submit(kind) {
            if (!valid) return
            if (kind === "damage") character.damageForm(amount, damageType, nonmagical)
            else if (kind === "heal") character.heal(amount)
            else character.addTempHp(amount)
            close()
        }

        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

        contentItem: ColumnLayout {
            spacing: Theme.space7
            Text {
                Layout.alignment: Qt.AlignHCenter
                text: "HP: " + character.hp + " / " + character.maxHp + (character.tempHp > 0 ? "   (+" + character.tempHp + " temporary)" : "")
                color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold
            }
            Label { visible: character.dying.length > 0; Layout.alignment: Qt.AlignHCenter; text: character.dying; color: Theme.red; font.pixelSize: Theme.fontBodyLarge }
            FieldInput {
                id: amountField
                objectName: "hpAmount"
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                placeholderText: "Enter amount"
                placeholderTextColor: Theme.dim
                color: Theme.text
                font.pixelSize: Theme.fontHeadline
                font.family: Theme.fontMono
                validator: IntValidator { bottom: 0; top: 9999 }
                inputMethodHints: Qt.ImhDigitsOnly
                background: Rectangle { color: Theme.surface; radius: Theme.radiusXl; border.color: amountField.activeFocus ? Theme.gold : Theme.border }
                onAccepted: hpDialog.submit("damage")
            }
            Label { text: "Damage type (optional, only matters for resistance and immunity)"; color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; elide: Text.ElideNone; wrapMode: Text.Wrap }
            Flow {
                Layout.fillWidth: true
                spacing: Theme.space3
                Repeater {
                    model: hpDialog.damageTypes
                    delegate: Rectangle {
                        required property string modelData
                        readonly property bool on: hpDialog.damageType === modelData
                        width: chipLabel.implicitWidth + 18; height: 26; radius: Theme.radiusMd
                        color: on ? Qt.rgba(0.84, 0.65, 0.31, 0.15) : Theme.surface
                        border.color: on ? Theme.gold : Theme.border
                        Text { id: chipLabel; anchors.centerIn: parent; text: parent.modelData; color: parent.on ? Theme.gold : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                        Tappable { anchors.fill: parent; name: parent.modelData; checkable: true; checked: parent.on; onClicked: hpDialog.damageType = parent.on ? "" : parent.modelData }
                    }
                }
            }
            RowLayout {
                visible: character.wildShape.active === true && character.wildShape.nonmagicalResistance === true
                Layout.fillWidth: true
                spacing: Theme.space4
                Toggle { text: "A nonmagical weapon or attack (this form resists it)"; checked: hpDialog.nonmagical; onToggled: hpDialog.nonmagical = !hpDialog.nonmagical }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton {
                    objectName: "hpDamage"; Layout.fillWidth: true; text: "Damage"; enabled: hpDialog.valid
                    background: Rectangle { radius: Theme.radiusLg; color: Theme.red; opacity: parent.enabled ? 1 : 0.4 }
                    contentItem: Text { text: parent.text; color: "white"; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.DemiBold; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: hpDialog.submit("damage")
                }
                PushButton {
                    objectName: "hpHeal"; Layout.fillWidth: true; text: "Heal"; enabled: hpDialog.valid
                    background: Rectangle { radius: Theme.radiusLg; color: Theme.green; opacity: parent.enabled ? 1 : 0.4 }
                    contentItem: Text { text: parent.text; color: Theme.greenInk; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.DemiBold; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: hpDialog.submit("heal")
                }
                PushButton { Layout.fillWidth: true; text: "Temp HP"; enabled: hpDialog.valid; onClicked: hpDialog.submit("temp") }
            }
            PushButton { Layout.alignment: Qt.AlignHCenter; text: "Cancel"; onClicked: hpDialog.close() }
        }
    }

    // manually correcting a custom resource (G11): the general "you gained/lost a use the rules engine couldn't predict"
    // control the sheet has for HP/hit dice but not, until now, player-made resources.
    C.Popup {
        id: resourceDialog
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 360
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        property var resource: null
        readonly property int parsed: parseInt(resourceAmountField.text)
        readonly property bool valid: resource !== null && !isNaN(parsed) && parsed >= 0 && parsed <= resource.maximum

        function openFor(r) {
            resource = r
            resourceAmountField.text = r.current.toString()
            open()
            resourceAmountField.forceActiveFocus()
            resourceAmountField.selectAll()
        }
        function submit() {
            if (!valid) return
            character.setCustomResource(resource.id, parsed)
            close()
        }

        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

        contentItem: ColumnLayout {
            spacing: Theme.space7
            Text {
                Layout.alignment: Qt.AlignHCenter
                text: resourceDialog.resource ? resourceDialog.resource.name + " (max " + resourceDialog.resource.maximum + ")" : ""
                color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitleSmall; font.weight: Font.DemiBold
            }
            FieldInput {
                id: resourceAmountField
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                placeholderText: "Current value"
                placeholderTextColor: Theme.dim
                color: Theme.text
                font.pixelSize: Theme.fontHeadline
                font.family: Theme.fontMono
                validator: IntValidator { bottom: 0; top: 9999 }
                inputMethodHints: Qt.ImhDigitsOnly
                background: Rectangle { color: Theme.surface; radius: Theme.radiusXl; border.color: resourceAmountField.activeFocus ? Theme.gold : Theme.border }
                onAccepted: resourceDialog.submit()
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: resourceDialog.close() }
                PushButton { Layout.fillWidth: true; text: "Set"; primary: true; enabled: resourceDialog.valid; onClicked: resourceDialog.submit() }
            }
        }
    }

    // casting a spell card from outside the sheet (the quick search): at once when nothing has to be chosen, else with the dialog
    function cast(c) {
        const simple = c.available && c.options.length === 0 && c.payments.length <= 1 && c.contexts.length <= 1
        if (simple) character.useCard(c.featureId, c.sourceId, "", c.payments.length > 0 ? c.payments[0].kind : "",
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
                PushButton { objectName: "raiseCapConfirm"; text: "Raise the cap"; primary: true; Layout.fillWidth: true; onClicked: { raiseCapDialog.close(); character.raiseCapAndRetry() } }
            }
        }
    }

    // using an ability or casting a spell when something has to be chosen first
    C.Popup {
        id: useDialog
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 460
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        property var card: ({ name: "", description: "", options: [], payments: [], contexts: [] })
        property string optionId: ""
        property string payKind: ""
        property string payTier: ""
        property string contextKey: ""
        property var blocks: []   // what keeps the card from being used that the person may go ahead past
        // a picked option past its limits (a beast form past the Druid's, decision 10): going ahead overrules them too
        readonly property var pickedOption: { for (const o of card.options) if (o.id === optionId) return o; return ({}) }
        readonly property string pickedReason: pickedOption.overruleReason || ""
        readonly property bool overruling: blocks.length > 0 || pickedReason.length > 0
        property bool showPast: false   // the options past the limits wait behind one row
        readonly property int pastCount: card.options.filter(o => (o.overruleReason || "").length > 0).length
        property bool ritual: false
        function openFor(c) {
            card = c
            optionId = c.options.length > 0 ? c.options[0].id : ""
            payKind = c.payments.length > 0 ? c.payments[0].kind : ""
            payTier = c.payments.length > 0 ? c.payments[0].tier : ""
            contextKey = c.contextKey || ""
            blocks = !c.available && c.blocks ? c.blocks : []
            showPast = false
            ritual = false
            open()
        }
        function go() {
            const ids = blocks.map(b => b.id).concat(pickedReason.length > 0 ? [pickedOption.overruleId] : [])
            character.useCard(card.featureId, card.sourceId, optionId, ritual ? "" : payKind, ritual ? "" : payTier, contextKey,
                              overruling ? ids : [], ritual)
            close()
        }
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space6
            Text { text: useDialog.card.name; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
            Label {
                Layout.fillWidth: true
                text: useDialog.card.description.length > 260 ? useDialog.card.description.substring(0, 260) + "\u2026" : useDialog.card.description
                color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
            // which source casts it
            Label { visible: useDialog.card.contexts.length > 1; text: "CAST AS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
            Repeater {
                model: useDialog.card.contexts
                delegate: Rectangle {
                    id: ctxRow
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: 34
                    radius: Theme.radiusLg
                    color: useDialog.contextKey === modelData.key ? Qt.rgba(0.84, 0.65, 0.31, 0.15) : Theme.surface
                    border.color: useDialog.contextKey === modelData.key ? Theme.gold : Theme.border
                    Label { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: Theme.space6; text: ctxRow.modelData.label }
                    Tappable { anchors.fill: parent; name: ctxRow.modelData.label || ctxRow.modelData.key; role: Accessible.RadioButton; checkable: true; checked: useDialog.contextKey === ctxRow.modelData.key; onClicked: useDialog.contextKey = ctxRow.modelData.key }
                }
            }
            // which option
            Label { visible: useDialog.card.options.length > 0; text: "HOW"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
            Repeater {
                model: useDialog.card.options
                delegate: Rectangle {
                    id: optRow
                    required property var modelData
                    objectName: "useOption_" + modelData.id
                    visible: (modelData.overruleReason || "").length === 0 || useDialog.showPast
                    Layout.fillWidth: true
                    implicitHeight: 34
                    radius: Theme.radiusLg
                    color: useDialog.optionId === modelData.id ? Qt.rgba(0.84, 0.65, 0.31, 0.15) : Theme.surface
                    border.color: useDialog.optionId === modelData.id ? Theme.gold : Theme.border
                    Label { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: Theme.space6; text: optRow.modelData.label }
                    Tappable { anchors.fill: parent; name: optRow.modelData.label || optRow.modelData.id; role: Accessible.RadioButton; checkable: true; checked: useDialog.optionId === optRow.modelData.id; onClicked: useDialog.optionId = optRow.modelData.id }
                }
            }
            PushButton {
                objectName: "showPastLimits"
                visible: useDialog.pastCount > 0 && !useDialog.showPast
                Layout.fillWidth: true
                text: "Show " + useDialog.pastCount + " past your limits (Overrule)"
                onClicked: useDialog.showPast = true
            }
            Label {
                objectName: "useOverruleReason"
                visible: useDialog.pickedReason.length > 0
                Layout.fillWidth: true
                text: useDialog.pickedReason
                textFormat: Text.PlainText
                color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
            // which slot pays
            Label { visible: useDialog.card.payments.length > 1 && !useDialog.ritual; text: "SLOT"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
            Flow {
                visible: useDialog.card.payments.length > 1 && !useDialog.ritual
                Layout.fillWidth: true
                spacing: Theme.space3
                Repeater {
                    model: useDialog.card.payments
                    delegate: Rectangle {
                        id: payChip
                        required property var modelData
                        readonly property bool on: useDialog.payKind === modelData.kind && useDialog.payTier === modelData.tier
                        width: chipText.implicitWidth + 20; height: 30; radius: Theme.radiusLg
                        color: on ? Qt.rgba(0.84, 0.65, 0.31, 0.15) : Theme.surface
                        border.color: on ? Theme.gold : Theme.border
                        Text { id: chipText; anchors.centerIn: parent; text: payChip.modelData.label; color: payChip.on ? Theme.gold : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
                        Tappable { anchors.fill: parent; name: payChip.modelData.label || payChip.modelData.kind; role: Accessible.RadioButton; checkable: true; checked: payChip.on; onClicked: { useDialog.payKind = payChip.modelData.kind; useDialog.payTier = payChip.modelData.tier } }
                    }
                }
            }
            // overrides
            C.CheckBox { visible: useDialog.card.ritualEligible; text: "Cast as a ritual (no slot)"; checked: useDialog.ritual; onToggled: useDialog.ritual = checked
                contentItem: Text { text: parent.text; color: Theme.text; leftPadding: parent.indicator.width + Theme.space4; verticalAlignment: Text.AlignVCenter; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge } }
            // what keeps it from being used, and that the person may go ahead past it
            ColumnLayout {
                objectName: "useBlocks"
                visible: useDialog.overruling
                Layout.fillWidth: true
                spacing: Theme.space2
                Label { text: "STANDING IN THE WAY"; color: Theme.red; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                Repeater {
                    model: useDialog.blocks
                    delegate: Label {
                        required property var modelData
                        Layout.fillWidth: true
                        text: "• " + modelData.reason
                        color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { text: "Cancel"; Layout.fillWidth: true; onClicked: useDialog.close() }
                PushButton { objectName: "useGo"; text: useDialog.overruling ? "Overrule" : "Go"; primary: true; Layout.fillWidth: true; onClicked: useDialog.go() }
            }
        }
    }

    // gaining a level: which class, and how the hit points are decided
    C.Popup {
        id: levelDialog
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 500
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        property string classId: ""
        property string className: ""
        property int hpDie: 0
        property bool isNew: false
        readonly property bool rolled: character.hpMode === "rolled"
        readonly property int roll: parseInt(rollField.text)
        readonly property bool rollOk: !rolled || (!isNaN(roll) && roll >= 1 && roll <= hpDie)
        // what the new class asks of the abilities that the character does not have; empty for a class it has or one it meets the requirement of
        readonly property string needs: { if (!isNew) return ""; for (const c of character.addableClasses) if (c.classId === classId) return c.needs || ""; return "" }
        // why this level cannot be taken at all (the top level, the table's cap, a class it may not take), known as soon as the class is picked,
        // so no die roll is asked for a level that will be refused. A class that only asks for abilities is not this: it has Overrule.
        readonly property var firstLook: classId.length === 0 || needs.length > 0 ? ({}) : character.previewLevelUp(classId, 0, false)
        readonly property string refusal: firstLook.ok === false ? firstLook.note : ""
        // the campaign's package rules do not allow the class: said, never a refusal (decision 8)
        readonly property string campaignNotice: firstLook.campaignNotice || ""
        function openDialog() {
            classId = ""
            className = ""
            hpDie = 0
            isNew = false
            rollField.text = ""
            open()
        }
        function pick(id, name, die, fresh) {
            classId = id
            className = name
            hpDie = die
            isNew = fresh
            rollField.text = ""
        }
        function confirm() {
            if (classId.length === 0 || !rollOk || needs.length > 0) return
            character.levelUp(classId, rolled ? roll : 0)
            close()
        }
        // what the level would give, before taking it; Confirm there takes it the same way the dialog's own button does
        function preview() {
            if (classId.length === 0) return
            const p = character.previewLevelUp(classId, rolled && rollOk ? roll : 0, false)
            const notes = p.note && p.ok ? [p.note] : []
            const whyNot = !p.ok ? p.note : (needs.length > 0 ? "This class asks for " + needs + "." : (!rollOk ? "Enter the roll to take the level." : ""))
            previewDialog.openFor((isNew ? "Take " : "Level up ") + className, p.rows || [], () => { levelDialog.confirm() }, notes, whyNot)
        }
        // the abilities are short and the person decides to take the class anyway
        function overrule() {
            if (classId.length === 0 || !rollOk) return
            character.levelUpOverruling(classId, rolled ? roll : 0)
            close()
        }
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space6
            Text { text: "Level up"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadline; font.weight: Font.DemiBold }
            Label { text: "HIT POINTS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
            Flow {
                Layout.fillWidth: true
                spacing: Theme.space3
                Repeater {
                    model: [
                        { id: "fixed", label: "Average" },
                        { id: "max", label: "Maximum" },
                        { id: "rolled", label: "Rolled at the table" }
                    ]
                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool on: character.hpMode === modelData.id
                        width: hpChipLabel.implicitWidth + 22; height: 30; radius: Theme.radiusLg
                        color: on ? Qt.rgba(0.84, 0.65, 0.31, 0.15) : Theme.surface
                        border.color: on ? Theme.gold : Theme.border
                        Text { id: hpChipLabel; anchors.centerIn: parent; text: parent.modelData.label; color: parent.on ? Theme.gold : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
                        Tappable { anchors.fill: parent; name: parent.modelData.label; role: Accessible.RadioButton; checkable: true; checked: parent.on; onClicked: character.setHpMode(parent.modelData.id) }
                    }
                }
            }
            Label { text: "CLASS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
            Repeater {
                model: character.levelTargets
                delegate: Rectangle {
                    id: targetRow
                    objectName: "levelTarget_" + modelData.classId
                    required property var modelData
                    readonly property bool on: levelDialog.classId === modelData.classId && !levelDialog.isNew
                    Layout.fillWidth: true
                    implicitHeight: 40
                    radius: Theme.radiusLg
                    opacity: modelData.canLevel ? 1 : 0.55
                    color: on ? Qt.rgba(0.84, 0.65, 0.31, 0.15) : Theme.surface
                    border.color: on ? Theme.gold : Theme.border
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.space6
                        anchors.rightMargin: Theme.space6
                        Label { text: targetRow.modelData.name + "  " + targetRow.modelData.level + " → " + targetRow.modelData.next; Layout.fillWidth: true }
                        Label { text: targetRow.modelData.canLevel ? "d" + targetRow.modelData.hpDie : targetRow.modelData.reason; color: Theme.dim; font.pixelSize: Theme.fontBody }
                    }
                    Tappable {
                        anchors.fill: parent
                        enabled: targetRow.modelData.canLevel
                        name: "Level up " + targetRow.modelData.name
                        onClicked: levelDialog.pick(targetRow.modelData.classId, targetRow.modelData.name, targetRow.modelData.hpDie, false)
                    }
                }
            }
            Label { visible: character.addableClasses.length > 0; text: "OR TAKE A NEW CLASS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
            Flow {
                Layout.fillWidth: true
                spacing: Theme.space3
                Repeater {
                    model: character.addableClasses
                    delegate: Rectangle {
                        id: addRow
                        required property var modelData
                        objectName: "addClass_" + modelData.classId
                        readonly property bool on: levelDialog.classId === modelData.classId && levelDialog.isNew
                        readonly property bool lacking: (modelData.needs || "").length > 0
                        opacity: lacking ? 0.6 : 1
                        width: addLabel.implicitWidth + 22; height: 30; radius: Theme.radiusLg
                        color: on ? Qt.rgba(0.84, 0.65, 0.31, 0.15) : Theme.surface
                        border.color: on ? Theme.gold : Theme.border
                        Text { id: addLabel; anchors.centerIn: parent; text: addRow.modelData.name; color: addRow.on ? Theme.gold : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
                        Tappable { anchors.fill: parent; name: "Take " + addRow.modelData.name; onClicked: levelDialog.pick(addRow.modelData.classId, addRow.modelData.name, addRow.modelData.hpDie, true) }
                    }
                }
            }
            Label {
                objectName: "newClassNeeds"
                readonly property string needs: levelDialog.needs
                visible: needs.length > 0
                Layout.fillWidth: true
                text: needs + "."
                color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
            Label {
                objectName: "levelCampaignNotice"
                visible: levelDialog.campaignNotice.length > 0
                Layout.fillWidth: true
                text: levelDialog.campaignNotice
                textFormat: Text.PlainText
                color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
            Label {
                objectName: "levelRefusal"
                visible: levelDialog.refusal.length > 0
                Layout.fillWidth: true
                text: levelDialog.refusal
                textFormat: Text.PlainText
                color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
            RowLayout {
                visible: levelDialog.rolled && levelDialog.classId.length > 0 && levelDialog.refusal.length === 0
                Layout.fillWidth: true
                spacing: Theme.space5
                Label { text: "Result of the d" + levelDialog.hpDie + ":"; Layout.fillWidth: true }
                FieldInput {
                    id: rollField
                    Layout.preferredWidth: 90
                    horizontalAlignment: Text.AlignHCenter
                    color: Theme.text
                    font.pixelSize: Theme.fontTitle
                    font.family: Theme.fontMono
                    validator: IntValidator { bottom: 1; top: 100 }
                    inputMethodHints: Qt.ImhDigitsOnly
                    background: Rectangle { color: Theme.surface; radius: Theme.radiusLg; border.color: rollField.activeFocus ? Theme.gold : Theme.border }
                    onAccepted: levelDialog.confirm()
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { text: "Cancel"; Layout.fillWidth: true; onClicked: levelDialog.close() }
                PushButton {
                    objectName: "levelPreview"
                    Layout.fillWidth: true
                    enabled: levelDialog.classId.length > 0
                    text: "Preview"
                    onClicked: levelDialog.preview()
                }
                PushButton {
                    objectName: "overruleRequirements"
                    visible: levelDialog.needs.length > 0
                    Layout.fillWidth: true
                    enabled: levelDialog.rollOk
                    text: "Overrule"
                    onClicked: levelDialog.overrule()
                }
                PushButton {
                    objectName: "levelConfirm"
                    Layout.fillWidth: true
                    primary: true
                    enabled: levelDialog.classId.length > 0 && levelDialog.rollOk && levelDialog.needs.length === 0 && levelDialog.refusal.length === 0
                    text: levelDialog.classId.length === 0 ? "Choose a class" : (levelDialog.isNew ? "Take " + levelDialog.className : "Level up " + levelDialog.className)
                    onClicked: levelDialog.confirm()
                }
            }
        }
    }

    // giving uses of a pool to another kept character (core/ruleset/dnd5e/rules/ResourceGift)
    C.Popup {
        id: giftDialog
        objectName: "giftDialog"
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 440
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        property var pool: ({ id: "", name: "", current: 0 })
        property var receivers: []
        property string receiverId: ""
        property string problem: ""
        function openFor(p) {
            pool = p
            receivers = character.giftReceivers()
            receiverId = receivers.length > 0 ? receivers[0].id : ""
            giftAmount.text = "1"
            problem = ""
            open()
        }
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space6
            Text { text: "Give " + giftDialog.pool.name; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold; textFormat: Text.PlainText }
            Label { text: giftDialog.pool.current + " left"; color: Theme.dim; font.pixelSize: Theme.fontBody }
            Label { visible: giftDialog.receivers.length === 0; text: "There is no other kept character to give to."; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge; Layout.fillWidth: true; wrapMode: Text.Wrap }
            Label { visible: giftDialog.receivers.length > 0; text: "TO"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
            Chips {
                objectName: "giftReceiver"
                label: "Give to"
                visible: giftDialog.receivers.length > 0
                Layout.fillWidth: true
                options: giftDialog.receivers.map(r => ({ id: r.id, label: r.name }))
                value: giftDialog.receiverId
                onPicked: id => giftDialog.receiverId = id
            }
            RowLayout {
                spacing: Theme.space5
                Label { text: "How many" }
                FieldInput {
                    id: giftAmount
                    objectName: "giftAmount"
                    Layout.preferredWidth: 70
                    color: Theme.text
                    validator: IntValidator { bottom: 1; top: 999 }
                    background: Rectangle { color: Theme.surface; radius: Theme.radiusLg; border.color: giftAmount.activeFocus ? Theme.gold : Theme.border }
                    Accessible.name: "How many to give"
                }
            }
            Label { visible: giftDialog.problem.length > 0; text: giftDialog.problem; color: Theme.red; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText }
            Label { text: "A gift is not undone with Undo; the one who gets it can give it back."; color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { text: "Cancel"; Layout.fillWidth: true; onClicked: giftDialog.close() }
                PushButton {
                    objectName: "giftConfirm"
                    text: "Give"; primary: true; Layout.fillWidth: true
                    enabled: giftDialog.receiverId.length > 0 && parseInt(giftAmount.text) > 0
                    onClicked: {
                        const why = character.giveResource(giftDialog.receiverId, giftDialog.pool.id, parseInt(giftAmount.text))
                        if (why.length > 0) giftDialog.problem = why
                        else giftDialog.close()
                    }
                }
            }
        }
    }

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
    readonly property bool hasPreparing: character.spellCards.length >= 0 && character.preparedClasses().length > 0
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
    C.Popup {
        id: allocDialog
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 420
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        property var chosen: ({})
        readonly property int used: {
            let n = 0
            for (let k in chosen) n += chosen[k]
            return n
        }
        function openDialog() { chosen = ({}); open() }
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space6
            Text { text: "Choose the hit dice to recover"; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold }
            Label { text: "You can recover " + character.hitDiceBudget + " hit dice. Chosen: " + allocDialog.used; color: Theme.muted; font.pixelSize: Theme.fontBodyLarge }
            Repeater {
                model: character.hitDicePools
                delegate: RowLayout {
                    id: allocRow
                    required property var modelData
                    readonly property int expended: modelData.total - modelData.remaining
                    readonly property int value: allocDialog.chosen[modelData.die] || 0
                    Layout.fillWidth: true
                    spacing: Theme.space5
                    Label { text: "d" + allocRow.modelData.die + "   " + allocRow.expended + " spent of " + allocRow.modelData.total; Layout.fillWidth: true }
                    PushButton { text: "\u2212"; implicitWidth: 34; enabled: allocRow.value > 0
                        onClicked: { const c = allocDialog.chosen; c[allocRow.modelData.die] = allocRow.value - 1; allocDialog.chosen = Object.assign({}, c) } }
                    Text { text: String(allocRow.value); color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontTitleSmall; Layout.preferredWidth: 24; horizontalAlignment: Text.AlignHCenter }
                    PushButton { text: "+"; implicitWidth: 34; enabled: allocRow.value < allocRow.expended && allocDialog.used < character.hitDiceBudget
                        onClicked: { const c = allocDialog.chosen; c[allocRow.modelData.die] = allocRow.value + 1; allocDialog.chosen = Object.assign({}, c) } }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { text: "Cancel"; Layout.fillWidth: true; onClicked: allocDialog.close() }
                PushButton {
                    text: "Take the long rest"; primary: true; Layout.fillWidth: true
                    onClicked: {
                        const list = []
                        for (let k in allocDialog.chosen) list.push({ dieSize: parseInt(k), recover: allocDialog.chosen[k] })
                        character.longRest(list)
                        allocDialog.close()
                    }
                }
            }
        }
    }

    // header
    Rectangle {
        id: header
        objectName: "sheetHeader"
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        // as tall as what it holds: the rows wrap at a narrow window, and a fixed height let the line below cross the hit points (2026-11-19)
        height: Math.max(104, headerGrid.implicitHeight + headerGrid.anchors.topMargin + headerGrid.anchors.bottomMargin)
        color: "transparent"
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }

        GridLayout {
            id: headerGrid
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(parent.width - 56, root.contentMax)
            anchors.topMargin: root.narrowHeader ? Theme.space6 : 0
            anchors.bottomMargin: root.narrowHeader ? Theme.space6 : 0
            columns: root.narrowHeader ? 2 : 3
            columnSpacing: Theme.space7
            rowSpacing: Theme.space6

            RowLayout {
                Layout.row: 0
                Layout.column: 0
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: Theme.space7
            // the portrait, when the character has one (photos plan)
            Avatar {
                objectName: "sheetPortrait"
                visible: character.loaded && character.portraitUri.length > 0
                size: 64
                label: character.name
                tint: Theme.gold
                imageUri: character.portraitUri
            }
            ColumnLayout {
                objectName: "identityColumn"
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: Theme.space3
                Text {
                    id: backLink
                    text: "‹  All characters"
                    color: backArea.containsMouse ? Theme.gold : Theme.dim
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.fontBody
                    Tappable { id: backArea; anchors.fill: parent; hoverEnabled: true; name: "All characters"; onClicked: root.backRequested() }
                }
                Text {
                    id: nameText
                    objectName: "sheetName"
                    text: character.loaded ? character.name : "Grimoire"
                    color: nameArea.containsMouse ? Theme.gold : Theme.text
                    font.family: Theme.fontSerif
                    font.pixelSize: Theme.fontDisplayLarge
                    font.weight: Font.DemiBold
                    Tappable { id: nameArea; anchors.fill: parent; hoverEnabled: true; enabled: character.loaded && !character.drafting; name: "Rename " + character.name; onClicked: renameDialog.openDialog() }
                }
                Label {
                    objectName: "sheetSubtitle"
                    text: character.loaded ? character.subtitle : ""
                    color: subtitleArea.containsMouse ? Theme.gold : Theme.muted
                    font.pixelSize: Theme.fontBodyLarge
                    Tappable { id: subtitleArea; anchors.fill: parent; hoverEnabled: true; enabled: character.loaded; name: "Character info"; onClicked: infoDialog.openDialog() }
                }
                Label {
                    visible: root.portraitProblem.length > 0
                    text: root.portraitProblem
                    color: Theme.red
                    font.pixelSize: Theme.fontBody
                }
            }
            }
            // the hit points and the four numbers beside them
            RowLayout {
                objectName: "hitPointsRow"
                Layout.row: root.narrowHeader ? 1 : 0
                Layout.column: root.narrowHeader ? 0 : 1
                Layout.columnSpan: root.narrowHeader ? 2 : 1
                Layout.fillWidth: true   // it gives way before the actions run off the window, and never grows past its size
                Layout.preferredWidth: 760
                Layout.maximumWidth: root.narrowHeader ? 100000 : 760
                Layout.alignment: Qt.AlignVCenter
                spacing: Theme.space7

            Card {
                visible: character.loaded
                Layout.minimumWidth: root.narrowHeader ? 240 : 340
                Layout.preferredWidth: 400
                Layout.fillWidth: true
                Layout.maximumWidth: root.narrowHeader ? 100000 : 400
                Layout.preferredHeight: 72
                RowLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.space8
                    spacing: Theme.space8
                    ColumnLayout {
                        spacing: 0
                        Label { text: "HIT POINTS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Row {
                            spacing: Theme.space3
                            Text { text: character.hp; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontDisplay }
                            Text { text: "/ " + character.maxHp; color: Theme.dim; font.family: Theme.fontMono; font.pixelSize: Theme.fontTitleSmall; anchors.bottom: parent.bottom; anchors.bottomMargin: Theme.space3 }
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Theme.space4
                        Rectangle {
                            Layout.fillWidth: true; Layout.preferredHeight: 8; radius: Theme.radiusFull; color: Theme.surfaceHigh
                            Rectangle {
                                height: parent.height; radius: Theme.radiusSm
                                width: character.maxHp > 0 ? parent.width * character.hp / character.maxHp : 0
                                color: character.hp * 4 > character.maxHp ? Theme.green : Theme.red
                                Behavior on width { NumberAnimation { duration: Theme.durationQuick } }
                            }
                        }
                        Row {
                            spacing: Theme.space4
                            PushButton { objectName: "actHp"; text: "Damage or heal…"; implicitHeight: 28; onClicked: hpDialog.openDialog() }
                            Label {
                                visible: character.tempHp > 0
                                anchors.verticalCenter: parent.verticalCenter
                                text: "+" + character.tempHp + " temp"
                                color: Theme.blue
                                font.pixelSize: Theme.fontBody
                            }
                        }
                    }
                }
            }

            Repeater {
                model: character.loaded ? [
                    { k: "AC", v: String(character.armorClass), stat: "ac" },
                    { k: "INIT", v: character.initiative, stat: "initiative" },
                    { k: "SPEED", v: String(character.speed), stat: "speed" },
                    { k: "PROF", v: "+" + character.proficiency, stat: "" }
                ] : []
                delegate: Card {
                    required property var modelData
                    Layout.preferredWidth: 76
                    Layout.preferredHeight: 72
                    Column {
                        anchors.centerIn: parent
                        spacing: Theme.space1
                        Label { anchors.horizontalCenter: parent.horizontalCenter; text: modelData.k; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter; text: modelData.v; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontHeadline
                            Tappable { objectName: "explainTop_" + modelData.k; anchors.fill: parent; anchors.margins: -Theme.space3; enabled: modelData.stat.length > 0; name: "Why " + modelData.k + " is " + modelData.v; onClicked: auditDialog.openFor(modelData.stat, modelData.k) }
                        }
                    }
                }
            }

            }

            // what can be done to this character, by purpose: the one main action, the history, the table's settings, and the rest in a menu
            ColumnLayout {
                objectName: "headerActions"
                Layout.row: 0
                Layout.column: root.narrowHeader ? 1 : 2
                Layout.alignment: Qt.AlignVCenter | Qt.AlignRight
                spacing: Theme.space4
                visible: character.loaded

                RowLayout {
                    Layout.alignment: Qt.AlignRight
                    spacing: Theme.space4
                    PushButton {
                        objectName: "actLevelUp"
                        text: "Level up…"
                        primary: character.loaded && character.pendingChoices.length === 0
                        onClicked: levelDialog.openDialog()
                    }
                    // History: take a step back or forward, or read what happened
                    Rectangle {
                        objectName: "historyGroup"
                        implicitWidth: historyRow.implicitWidth + 8
                        implicitHeight: historyRow.implicitHeight + 8
                        radius: Theme.radiusXl
                        color: Theme.surface
                        border.color: Theme.border
                        Row {
                            id: historyRow
                            anchors.centerIn: parent
                            spacing: Theme.space2
                            PushButton { objectName: "actUndo"; text: "Undo"; enabled: character.canUndo; onClicked: character.undo() }
                            PushButton { objectName: "actRedo"; text: "Redo"; enabled: character.canRedo; onClicked: character.redo() }
                            PushButton { objectName: "actHistory"; text: "History…"; onClicked: historyDialog.openFor(character.timeline()) }
                        }
                    }
                }
                RowLayout {
                    Layout.alignment: Qt.AlignRight
                    spacing: Theme.space4
                    // Table: what the table's rules and campaigns decide about this character
                    Rectangle {
                        objectName: "tableGroup"
                        implicitWidth: tableRow.implicitWidth + 8
                        implicitHeight: tableRow.implicitHeight + 8
                        radius: Theme.radiusXl
                        color: Theme.surface
                        border.color: Theme.border
                        Row {
                            id: tableRow
                            anchors.centerIn: parent
                            spacing: Theme.space2
                            PushButton { objectName: "actFreeEdit"; text: "Free Edit…"; enabled: !character.freeEditLocked; onClicked: freeEditDialog.openDialog() }
                            PushButton {
                                objectName: "actRules"
                                text: character.activeRuleProfileName.length > 0 ? "Rules: " + character.activeRuleProfileName : "Rules…"
                                width: Math.min(implicitWidth, 190)
                                onClicked: ruleProfileDialog.openDialog()
                            }
                            PushButton {
                                objectName: "actCampaigns"
                                text: "Campaigns…"
                                visible: !character.drafting
                                onClicked: campaignMembershipDialog.openFor(character.currentId(), character.name)
                            }
                        }
                    }
                    PushButton {
                        objectName: "actMore"
                        text: "More"
                        implicitWidth: 78
                        onClicked: moreMenu.open()
                        // a chevron, drawn: the UI font has no arrow glyph
                        Canvas {
                            anchors.right: parent.right
                            anchors.rightMargin: Theme.space6
                            anchors.verticalCenter: parent.verticalCenter
                            width: 10
                            height: 6
                            onPaint: {
                                const ctx = getContext("2d")
                                ctx.clearRect(0, 0, width, height)
                                ctx.strokeStyle = String(Theme.muted)
                                ctx.lineWidth = 1.6
                                ctx.beginPath()
                                ctx.moveTo(1, 1)
                                ctx.lineTo(5, 5)
                                ctx.lineTo(9, 1)
                                ctx.stroke()
                            }
                        }
                        C.Menu {
                            id: moreMenu
                            x: parent.width - width
                            y: parent.height + 4
                            width: 210
                            padding: Theme.space2
                            background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radiusXl; border.color: Theme.borderStrong }
                            MenuAction { objectName: "menuCharacterInfo"; text: "Character info…"; onTriggered: infoDialog.openDialog() }
                            MenuAction { objectName: "menuRename"; text: "Rename…"; visible: !character.drafting; onTriggered: renameDialog.openDialog() }
                            MenuAction {
                                objectName: "menuChangeBackground"
                                text: "Change background…"
                                onTriggered: changeBackgroundDialog.openDialog()
                            }
                            MenuAction {
                                objectName: "menuReplaceOption"
                                text: "Replace option…"
                                visible: character.pendingChoices.length >= 0 && character.replaceablePoolOptions().length > 0   // the first part is what re-reads it when a choice is made
                                onTriggered: replacePoolOptionDialog.openDialog()
                            }
                            MenuAction {
                                objectName: "menuRecalculateHitPoints"
                                text: "Recalculate hit points…"
                                visible: !character.drafting
                                onTriggered: hitPointRecalcDialog.openDialog()
                            }
                            C.MenuSeparator { contentItem: Rectangle { implicitHeight: 1; color: Theme.border } }
                            MenuAction { objectName: "menuPlanLevels"; text: "Plan levels…"; onTriggered: plannerDialog.openDialog() }
                            MenuAction {
                                objectName: "menuAddFeature"
                                text: "Add a feature by hand…"
                                enabled: !character.freeEditLocked
                                onTriggered: addFeatureDialog.openDialog()
                            }
                            MenuAction { objectName: "menuChangeRuleset"; text: "Change ruleset\u2026"; enabled: !character.freeEditLocked; onTriggered: rulesetDialog.openDialog() }
                            MenuAction { objectName: "menuDmRuling"; text: "DM ruling…"; onTriggered: rulingDialog.openDialog() }
                            MenuAction { objectName: "menuSetPortrait"; text: character.portraitUri.length > 0 ? "Change portrait…" : "Set portrait…"; onTriggered: portraitDialog.open() }
                            MenuAction { objectName: "menuRemovePortrait"; text: "Remove portrait"; visible: character.portraitUri.length > 0; onTriggered: character.setPortrait("") }
                            MenuAction {
                                objectName: "menuDiagnostics"
                                visible: character.issues.length > 0
                                text: (character.issues.some(i => i.severity === "error") ? "\u26D4 " : character.issues.some(i => i.severity === "warning") ? "\u26A0 " : "\u2139 ") + "Diagnostics (" + character.issues.length + ")…"
                                onTriggered: diagnosticsDialog.open()
                            }
                            MenuAction { objectName: "menuExport"; text: "Export…"; onTriggered: exportChoice.openChoice() }
                            MenuAction { objectName: "menuDelete"; text: "Delete…"; danger: true; onTriggered: root.deleteRequested() }
                        }
                    }
                }
            }
        }
    }

    // what the sheet has to say about the character itself: house rules gone, versions that differ, content that cannot be had, the table's reminders. It sits
    // below the header, not in it, because these grow with what there is to say and the header keeps to the title, the numbers and the actions.
    Item {
        id: noticeArea
        objectName: "noticeArea"
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: noticeBar.implicitHeight > 0 ? noticeBar.implicitHeight + 16 : 0
        ColumnLayout {
            id: noticeBar
            anchors.top: parent.top
            anchors.topMargin: Theme.space4
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(parent.width - 56, root.contentMax)
            spacing: Theme.space2
            // the house rules this character names are gone or for another game: said, not silently replaced by the book's (MIG-022)
            Label {
                objectName: "ruleProfileWarning"
                visible: character.loaded && character.ruleProfileWarning.length > 0
                text: "Rules: " + character.ruleProfileWarning
                color: Theme.gold
                font.pixelSize: Theme.fontBody
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            // what this character was resolved with differs from what is installed now: told, and nothing is changed (ADR-005)
            Label {
                objectName: "versionNotice"
                visible: character.loaded && character.versionNotice.length > 0
                text: "Versions: " + character.versionNotice
                color: Theme.gold
                font.pixelSize: Theme.fontBody
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            // the upgrade: what differs and what would change on the sheet, then the person's approval; undo is the way back (ADR-005)
            PushButton {
                objectName: "reviewVersions"
                visible: character.loaded && character.versionNotice.length > 0
                text: "Review…"
                implicitHeight: 26
                onClicked: {
                    const p = character.upgradePreview()
                    previewDialog.openFor("Use the installed versions", p.effects, () => { character.pinToInstalled() }, p.differences, p.canApprove ? "" : p.refusal)
                }
            }
            // content this character was pinned to that cannot be had exactly: the automatic steps that read it are off, and what is shown for it is the
            // installed version, for inspection only (ADR-005, VER-001)
            Label {
                objectName: "unavailableContent"
                visible: character.loaded && character.unavailableContent.length > 0
                text: character.unavailableContentText
                color: Theme.gold
                font.pixelSize: Theme.fontBody
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            // the table's own notes (reminder-only rules): told here, since the app resolves no attacks and counts no actions
            Repeater {
                model: character.loaded ? character.tableReminders : []
                delegate: Label {
                    required property string modelData
                    objectName: "tableReminder"
                    text: "Table rule: " + modelData
                    color: Theme.muted
                    font.pixelSize: Theme.fontBody
                }
            }
        }
    }


    // empty state
    Column {
        visible: !character.loaded
        anchors.centerIn: parent
        spacing: Theme.space6
        Text { anchors.horizontalCenter: parent.horizontalCenter; text: "No character is open"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineLarge }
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
                visible: character.loaded && character.hitPointExcess > 0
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
                    Label { Layout.fillWidth: true; text: "This character has " + character.hitPointExcess + " hit points too many."; color: Theme.gold; font.weight: Font.DemiBold; wrapMode: Text.Wrap; elide: Text.ElideNone }
                    Label {
                        Layout.fillWidth: true
                        text: "It was made when new characters began from a placeholder of ten hit points, and every level was added to that. Taking them off lowers the maximum from "
                              + character.maxHp + " to " + (character.maxHp - character.hitPointExcess) + ". Keeping them changes nothing, and you are not asked again. Undo takes either back."
                        color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                    RowLayout {
                        spacing: Theme.space4
                        PushButton { objectName: "hitPointFix"; text: "Take them off"; primary: true; onClicked: character.removeHitPointExcess() }
                        PushButton { objectName: "hitPointKeep"; text: "Keep them"; onClicked: character.keepHitPoints() }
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
        ColumnLayout {
            id: leftColumn
            objectName: "leftColumn"
            x: 6
            y: 24
            width: root.leftWidth
            spacing: Theme.space7

            // the scores scroll with the rest of the column (asked 2026-11-19; they were pinned to its top before)
            GridLayout {
                id: abilitiesGrid
                objectName: "abilitiesColumn"
                Layout.fillWidth: true
                columns: 3
                columnSpacing: Theme.space5
                rowSpacing: Theme.space5
                Repeater {
                    model: character.abilities
                    delegate: Card {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredHeight: 96
                        Column {
                            anchors.centerIn: parent
                            spacing: Theme.space1
                            Label { anchors.horizontalCenter: parent.horizontalCenter; text: modelData.abbr; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter; text: modelData.mod; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontHeadline
                                Tappable { anchors.fill: parent; anchors.margins: -Theme.space4; name: "Why " + modelData.abbr + " is " + modelData.mod; onClicked: auditDialog.openFor(modelData.abbr.toLowerCase(), modelData.abbr) }
                            }
                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: String(modelData.score); color: Theme.dim; font.family: Theme.fontMono; font.pixelSize: Theme.fontBody }
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter; text: "save " + modelData.save; color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: Theme.fontLabel
                                Tappable { anchors.fill: parent; anchors.margins: -Theme.space2; name: "Why the " + modelData.abbr + " save is " + modelData.save; onClicked: auditDialog.openFor("save_" + modelData.abbr.toLowerCase(), modelData.abbr + " save") }
                            }
                        }
                    }
                }
            }

            SheetSkills {
                id: skillsCard
                objectName: "sheetSkills"
                Layout.fillWidth: true
                Layout.preferredHeight: implicitHeight
                character: character
                onExplainRequested: (stat, label) => auditDialog.openFor(stat, label)
            }

            // explanation
            Card {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                Layout.preferredHeight: explain.implicitHeight + 32
                ColumnLayout {
                    id: explain
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.space8
                    spacing: Theme.space5
                    Label { text: "WHY IS MY AC " + character.armorClass + "?"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Repeater {
                        model: character.acBreakdown
                        delegate: RowLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            Label { text: modelData.label; color: Theme.muted; Layout.fillWidth: true }
                            Text { text: modelData.value; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontEmphasis }
                        }
                    }
                }
            }

            // passive scores and spellcasting numbers (not shown on the sheet at all before this, not just unexplained)
            Card {
                objectName: "passivesCard"
                visible: character.loaded
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                Layout.preferredHeight: passivesColumn.implicitHeight + 32
                ColumnLayout {
                    id: passivesColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.space8
                    spacing: Theme.space5
                    Label { text: "PASSIVES & SPELLCASTING"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Repeater {
                        model: [
                            { label: "Passive Perception", stat: "passivePerception", value: character.passives.perception },
                            { label: "Passive Investigation", stat: "passiveInvestigation", value: character.passives.investigation },
                            { label: "Passive Insight", stat: "passiveInsight", value: character.passives.insight },
                            { label: "Spell Save DC", stat: "spellSaveDC", value: character.spellSaveDC },
                            { label: "Spell Attack Bonus", stat: "spellAttackBonus", value: character.spellAttackBonus },
                            { label: "Ki Save DC", stat: "kiSaveDC", value: character.kiSaveDC },
                        ].filter(row => row.value !== null && row.value !== undefined)
                        delegate: RowLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            Label { text: modelData.label; color: Theme.muted; Layout.fillWidth: true }
                            Text {
                                text: String(modelData.value); color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontEmphasis
                                Tappable { anchors.fill: parent; anchors.margins: -Theme.space3; name: "Why " + modelData.label + " is " + modelData.value; onClicked: auditDialog.openFor(modelData.stat, modelData.label) }
                            }
                        }
                    }
                }
            }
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
        ColumnLayout {
            id: middleColumn
            objectName: "middleColumn"
            width: root.wideMiddle ? root.middleWidth + 20 + root.rightWidth : root.middleWidth
            spacing: Theme.space7

            // Combat, Exploration (D2) or Notes
            Chips {
                objectName: "sheetMode"
                options: [{ id: "combat", label: "Combat" }, { id: "exploration", label: "Exploration" }, { id: "notes", label: "Notes" }]
                value: root.mode
                onPicked: id => root.mode = id
            }
            SheetExploration {
                objectName: "sheetExploration"
                visible: root.mode === "exploration"
                Layout.fillWidth: true
                character: character
            }
            SheetNotes {
                objectName: "sheetNotes"
                visible: root.mode === "notes"
                Layout.fillWidth: true
                Layout.preferredHeight: implicitHeight
                character: character
            }
            ColumnLayout {
                visible: root.mode === "combat"
                Layout.fillWidth: true
                spacing: Theme.space7

                Card {
                    visible: character.pendingChoices.length > 0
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
                        Label { text: "CHOICES WAITING (" + character.pendingChoices.length + ")"; color: Theme.gold; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.bottomMargin: Theme.space3 }
                        Repeater {
                            model: character.pendingChoices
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
                                            root.requestHomebrewCreate(kind, { rulesetId: character.rulesetId })
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                Card {
                    objectName: "missingPacksBanner"
                    visible: character.packShortfalls.length > 0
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
                        text: "Content packs this character needs: " + character.packShortfalls.map(s => s.text).join(". ") + ". Some of its content will be missing until " +
                              (character.packShortfalls.length === 1 ? "it is" : "they are") + " installed. Import the pack file under Homebrew, Installed packages."
                    }
                }

                Card {
                    visible: character.missingContent.length > 0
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
                        text: "Not installed on this computer: " + character.missingContent.join(", ") + ". The character keeps them; the sheet may be incomplete until that content is installed."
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
                        Label { text: "ATTACKS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Label {
                            visible: character.largeDiceNote.length > 0
                            text: character.largeDiceNote
                            color: Theme.rules; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                        }
                        Label {
                            visible: character.flankingNote.length > 0
                            text: character.flankingNote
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
                                    Text { text: attackRow.modelData.bonus; color: Theme.gold; font.family: Theme.fontMono; font.pixelSize: Theme.fontEmphasis; Layout.preferredWidth: 44; horizontalAlignment: Text.AlignRight }
                                    Text { text: attackRow.modelData.damage; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontBodyLarge; Layout.preferredWidth: 190; horizontalAlignment: Text.AlignRight }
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
                    visible: character.actionCards.length > 0
                    Layout.fillWidth: true
                    Layout.preferredHeight: actionsColumn.implicitHeight + 32
                    ColumnLayout {
                        id: actionsColumn
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: Theme.space8
                        spacing: 0
                        Label { text: "ABILITIES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.bottomMargin: Theme.space3 }
                        Repeater {
                            model: character.actionCards
                            delegate: CardRow {
                                required property var modelData
                                card: modelData
                                onAct: (c) => {
                                    const simple = c.available && c.options.length === 0
                                    if (simple) character.useCard(c.featureId, c.sourceId, "", "", "", "", [], false)
                                    else useDialog.openFor(c)
                                }
                                onDetails: (c) => { aboutPopup.openFor(c.name, (c.description || "").length > 0 ? [{ name: "", text: c.description }] : []) }
                                onFavorite: (c) => { character.toggleFavorite(c.featureId, c.sourceId) }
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
                        Label { text: "REST AND RESOURCES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        // the rests wrap onto a second line in a narrow column instead of running past the card
                        Flow {
                            Layout.fillWidth: true
                            spacing: Theme.space4
                            PushButton { text: "Short rest (" + character.shortRestLength + ")"; onClicked: character.shortRest() }
                            PushButton {
                                text: "Preview…"; implicitHeight: 28
                                onClicked: previewDialog.openFor("Short rest (" + character.shortRestLength + ")", character.previewShortRest(), () => { character.shortRest() })
                            }
                            PushButton {
                                text: "Long rest (" + character.longRestLength + ")"; primary: true
                                onClicked: { if (character.needsHitDiceChoice) allocDialog.openDialog(); else character.longRest([]) }
                            }
                            PushButton {
                                text: "Preview…"; implicitHeight: 28
                                visible: !character.needsHitDiceChoice
                                onClicked: previewDialog.openFor("Long rest (" + character.longRestLength + ")", character.previewLongRest([]), () => { character.longRest([]) })
                            }
                            PushButton { text: "New day (dawn)"; onClicked: character.newDay() }
                        }
                        Repeater {
                            model: character.hitDicePools
                            delegate: RowLayout {
                                id: dieRow
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: Theme.space6
                                Label { text: "Hit dice d" + dieRow.modelData.faces; Layout.fillWidth: true; color: Theme.muted }
                                Text { text: dieRow.modelData.remaining + " / " + dieRow.modelData.total; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontEmphasis }
                                PushButton { objectName: "spendHitDie_" + dieRow.modelData.die; text: dieRow.modelData.remaining > 0 ? "Roll and heal" : "Overrule…"; implicitHeight: 28
                                    onClicked: character.spendHitDie(dieRow.modelData.die, 0) }
                            }
                        }
                        Repeater {
                            model: character.resourcePools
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
                                Text { text: poolRow.modelData.current + " / " + poolRow.modelData.maximum; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontEmphasis }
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
                        Label { text: "FAVORITES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Label {
                            visible: character.favoriteGroups.length === 0
                            Layout.fillWidth: true
                            text: "Star an ability, a weapon or a spell (\u2606 beside it) to keep it here."
                            color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                        }
                        Repeater {
                            model: character.favoriteGroups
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
                                        onTogglePrepare: (c) => { character.togglePrepared(c.featureId) }
                                        onAct: (c) => {
                                            if (favoriteGroup.modelData.group === "spells") { root.cast(c); return }
                                            if (c.available && c.options.length === 0) character.useCard(c.featureId, c.sourceId, "", "", "", "", [], false)
                                            else useDialog.openFor(c)
                                        }
                                        onDetails: (c) => {
                                            if (favoriteGroup.modelData.group === "spells") sheetSpellDrawer.openFor(c.featureId)
                                            else aboutPopup.openFor(c.name, (c.description || "").length > 0 ? [{ name: "", text: c.description }] : [])
                                        }
                                        onFavorite: (c) => { character.toggleFavorite(c.featureId, c.sourceId) }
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
        ColumnLayout {
            id: sideColumn
            objectName: "sideColumn"
            parent: root.narrowBody ? middleContent : rightContent
            y: root.narrowBody ? middleColumn.implicitHeight + 20 : 0
            visible: root.mode === "combat"
            width: root.rightWidth
            spacing: Theme.space7

            Card {
                objectName: "spellsCard"
                // a class that prepares has nothing to show until it has prepared, and the card is where it prepares
                visible: character.spellCards.length > 0 || hasPreparing
                Layout.fillWidth: true
                Layout.preferredHeight: spellsColumn.implicitHeight + 32
                ColumnLayout {
                    id: spellsColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.space8
                    spacing: 0
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: "SPELLS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.fillWidth: true }
                        Label {
                            objectName: "preparedLine"
                            readonly property var summary: character.spellCards.length >= 0 ? character.preparedSummary() : ({})
                            visible: summary.applies === true
                            text: summary.line + (summary.over ? " (over the usual number)" : "")
                            color: summary.over ? Theme.red : Theme.gold
                            font.pixelSize: Theme.fontBody
                        }
                        PushButton {
                            objectName: "prepareButton"
                            visible: hasPreparing
                            text: "Prepare…"
                            implicitHeight: 24
                            onClicked: prepareSpellsDialog.openDialog()
                        }
                        PushButton { objectName: "replaceSpellButton"; text: "Replace…"; implicitHeight: 24; onClicked: replaceSpellDialog.openDialog() }
                        Label { visible: character.concentrating.length > 0; text: "Concentrating on " + character.concentrating; color: Theme.gold; font.pixelSize: Theme.fontBody }
                        PushButton { visible: character.concentrating.length > 0; text: "Stop"; implicitHeight: 24; onClicked: character.stopConcentrating() }
                    }
                    Repeater {
                        model: character.spellCards
                        delegate: CardRow {
                            required property var modelData
                            card: modelData
                            isSpell: true
                            onTogglePrepare: (c) => { character.togglePrepared(c.featureId) }
                            onAct: (c) => { root.cast(c) }   // the same decision as casting from the quick search: one place
                            onDetails: (c) => { sheetSpellDrawer.openFor(c.featureId) }
                            onFavorite: (c) => { character.toggleFavorite(c.featureId, c.sourceId) }
                        }
                    }
                    SpellDetailDrawer { id: sheetSpellDrawer; character: character; removable: true }
                }
            }

            Card {
                visible: character.spellSlots.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: slotsColumn.implicitHeight + 32
                ColumnLayout {
                    id: slotsColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.space8
                    spacing: Theme.space5
                    Label { text: "SPELL SLOTS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Repeater {
                        model: character.spellSlots
                        delegate: RowLayout {
                            id: slotRow
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            Text { text: "Level " + slotRow.modelData.tier; color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; Layout.preferredWidth: 70 }
                            Row {
                                spacing: Theme.space3
                                Repeater {
                                    model: slotRow.modelData.total
                                    delegate: Rectangle {
                                        required property int index
                                        width: 16; height: 16; radius: Theme.radiusSm
                                        color: "transparent"
                                        border.width: 1.5
                                        border.color: Theme.gold
                                        Rectangle {
                                            anchors.fill: parent
                                            anchors.margins: Theme.space1
                                            radius: Theme.radiusXs
                                            color: Theme.gold
                                            visible: parent.index < slotRow.modelData.total - slotRow.modelData.used
                                        }
                                    }
                                }
                            }
                            Item { Layout.fillWidth: true }
                            PushButton { text: "Spend"; implicitHeight: 28; onClicked: character.spendSlot(slotRow.modelData.tier) }
                            PushButton { text: "Restore"; implicitHeight: 28; onClicked: character.restoreSlot(slotRow.modelData.tier) }
                        }
                    }
                }
            }

            SheetStatus {
                id: statusCard
                Layout.fillWidth: true
                Layout.preferredHeight: implicitHeight
                character: character
            }

            SheetBag {
                objectName: "sheetBag"
                id: bagCard
                Layout.fillWidth: true
                Layout.preferredHeight: implicitHeight
                character: character
                onPreviewRequested: (label, rows, confirmFn) => previewDialog.openFor(label, rows, confirmFn)
            }

            // the features added by hand (D9): marked as such, each removable on its own
            Card {
                objectName: "customFeaturesCard"
                readonly property string names: character.customFeatures.map(f => f.name).join(", ")   // for tests
                visible: character.customFeatures.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: customColumn.implicitHeight + 32
                ColumnLayout {
                    id: customColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.space8
                    spacing: Theme.space4
                    Label { text: "ADDED BY HAND"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Repeater {
                        model: character.customFeatures
                        delegate: RowLayout {
                            id: customRow
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: Theme.space4
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: Theme.space1
                                Text { text: customRow.modelData.name + (customRow.modelData.dm ? "  ·  DM ruling" : ""); textFormat: Text.PlainText; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; Layout.fillWidth: true; elide: Text.ElideRight }
                                Text {
                                    visible: customRow.modelData.description.length > 0
                                    text: customRow.modelData.description
                                    textFormat: Text.PlainText
                                    color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; Layout.fillWidth: true
                                }
                                // a feature that works in more than one way: its modes, the one in force lit (core FeatureModes)
                                Repeater {
                                    model: customRow.modelData.modes || []
                                    delegate: Chips {
                                        required property var modelData
                                        objectName: "modeSwitch_" + modelData.key
                                        pills: true
                                        options: modelData.options
                                        value: modelData.active
                                        onPicked: (id) => { character.setMode(modelData.key, id) }
                                    }
                                }
                            }
                            PushButton {
                                objectName: "removeCustomFeature"
                                text: "Remove"
                                implicitHeight: 28
                                enabled: !character.freeEditLocked || customRow.modelData.dm
                                onClicked: character.removeCustomFeature(customRow.modelData.id)
                            }
                        }
                    }
                }
            }
        }
    }
}
