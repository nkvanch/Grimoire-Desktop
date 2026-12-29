import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// taking a pending choice: a list of options, or an ability score improvement / feat. The body of the choice, with no window of its own: the Builder
// shows it in the step under the choice (CRE-04), and ChoiceDialog puts the same body in a dialog for the places that still want one.
Item {
    id: choiceDialog   // the name the body below has always used for itself
    property var character                  // the CharacterViewModel whose choice is taken
    // the choice is settled or given up: the host closes whatever shows it
    signal finished()
    property bool showPrompt: true            // off where the row above already says it
    function open() { }
    function close() { finished() }
    implicitWidth: body.implicitWidth
    implicitHeight: body.implicitHeight
    property var choice: ({ id: "", prompt: "", mode: "", count: 1, options: [], reason: "" })
    property var picked: []
    // options whose prerequisites the person set aside (overruled): option id -> true. Only the ones picked count when the choice is taken.
    property var overruledPicks: ({})
    // the restrictions to go ahead past for what is picked: the blockedBy ids of every picked option that was set aside
    function overruledFor(ids) {
        const out = []
        for (const id of ids) {
            if (overruledPicks[id] !== true) continue
            for (const o of choice.options) {
                if (o.id !== id || !o.blockedBy) continue
                for (const b of o.blockedBy) if (out.indexOf(b.id) < 0) out.push(b.id)
            }
        }
        return out
    }
    function setAside(id, on) {
        const next = Object.assign({}, overruledPicks)
        if (on) next[id] = true
        else delete next[id]
        overruledPicks = next
    }
    // an equipment option with its own itemFilter (e.g. "two martial weapons") opens this sub-picker instead of
    // selecting directly; itemFilterPicks are the item ids chosen so far (duplicates allowed, same item twice is fine)
    property var pendingItemFilterOption: null
    property var itemFilterPicks: []
    property string asiKind: "two"
    property var asiPicks: []
    property var feats: []
    // "+ Add a Feat" (C24): confirm() grants directly -- there is no real pending choice behind this picker
    property bool extraFeatMode: false
    property string featId: ""
    property string featAbility: ""
    property var featSkills: ({})   // pick id -> the skill chosen for it
    property string spellListId: "" // a spell list the player picked for a spell choice ("" = the class's own)
    property var spellLists: []
    // create-and-return mid-pick (C20/C23): BuilderPage switches to Homebrew, then calls resumeFor() below once the
    // person is back, so a half-made equipment/spell pick survives the trip -- a freshly saved homebrew item/spell
    // needs no extra "add it to the list" step, since findItemsMatching/the spell search already include homebrew
    // content the moment it's saved; the person just searches for what they made like anything else
    signal createRequested(string kind, var resumeState)
    // the options as shown: a spell choice follows the spell list picked for it
    readonly property var shownOptions: choice.mode === "allocate" ? [] : (choice.mode === "spell" && spellListId.length > 0) ? character.spells.spellOptions(choice.id, spellListId) : choice.options
    // a point-budget choice: the steps bought on each entry (entry id -> steps), what is spent and left
    readonly property bool isAllocation: choice.mode === "allocate"
    property var steps: ({})
    readonly property int spent: {
        let total = 0
        for (const o of choice.options) total += (steps[o.id] || 0) * (choice.costPerStep || 1)
        return total
    }
    readonly property int pointsLeft: (choice.budget || 0) - spent
    function stepsOn(id) { return steps[id] || 0 }
    function canAddStep(o) { return stepsOn(o.id) < o.max && pointsLeft >= (choice.costPerStep || 1) }
    function addStep(o, delta) {
        const now = stepsOn(o.id)
        if (delta > 0 && !canAddStep(o)) return
        if (delta < 0 && now <= 0) return
        const next = Object.assign({}, steps)
        next[o.id] = now + delta
        steps = next
    }
    readonly property bool isAsi: choice.mode === "asi"
    readonly property bool single: choice.count === 1   // one pick is a round mark, several are boxes
    readonly property bool isSpellChoice: choice.mode === "spell" && !pendingItemFilterOption
    // the spells the character already has from elsewhere are not offered again (asked 2026-11-19); this choice's own picks stay
    readonly property var takenSpells: isSpellChoice && character ? (character.play.spellCards, character.spells.spellsTaken(choice.id)) : []
    // a choice of starting equipment whose options say what they give: shown as cards (CRE-04)
    readonly property bool isEquipmentCards: choice.kind === "equipment" && choice.mode === "pick" && !pendingItemFilterOption && choice.options.length > 0 && choice.options[0].items !== undefined
    // where a pick made can be taken back (the Builder's Change), an equipment pick is taken by the click itself: a one-card choice by its card, an item list
    // by its last item. Elsewhere (the sheet) it waits for Confirm.
    property bool settleOnPick: false
    readonly property bool settlesOnClick: settleOnPick && isEquipmentCards && choice.count === 1
    // which paths the table allows at this choice (its asiMode): "asi", "feat" or "either"
    readonly property string allow: choice.allow || "either"
    readonly property var asiPaths: {
        const paths = []
        if (allow !== "feat") paths.push({ id: "two", label: "+2 to one ability" }, { id: "split", label: "+1 to two abilities" })
        if (allow !== "asi") paths.push({ id: "feat", label: "Take a feat" })
        return paths
    }
    readonly property var abilities: Rulesets.abilities(character ? character.rulesetId : "")
    // a skill choice the background has partly covered: how many picks can be made from what is offered (the table's skillOverlapMode),
    // the class's skills already held, and the skills from outside the list that a "replacement" table opens
    readonly property bool isSkill: choice.kind === "skill"
    readonly property int achievable: choice.achievable !== undefined ? choice.achievable : choice.count
    readonly property int heldCount: choice.held !== undefined ? choice.held : 0               // how many listed skills the character has, as core counts them
    readonly property int replacementCount: choice.replacements !== undefined ? choice.replacements : 0
    readonly property int losing: isSkill ? Math.max(0, choice.count - achievable) : 0
    readonly property int needed: (isAsi || isAllocation) ? 0 : Math.min(isSkill ? achievable : choice.count, choice.options.length)
    readonly property var selectedFeat: {
        for (let i = 0; i < feats.length; ++i) if (feats[i].id === featId) return feats[i]
        return null
    }
    function openFor(c) {
        choice = c
        picked = []
        overruledPicks = ({})
        asiKind = c.allow === "feat" ? "feat" : "two"
        asiPicks = []
        featId = ""
        featAbility = ""
        featSkills = ({})
        spellListId = ""
        spellLists = c.mode === "spell" ? character.spells.spellListChoices() : []
        searchField.text = ""
        steps = ({})
        feats = c.mode === "asi" ? character.progression.featList() : []
        pendingItemFilterOption = null
        itemFilterPicks = []
        extraFeatMode = false
        open()
    }
    // a voluntary extra feat (the table's own allowance), independent of any ASI/feat choice: skips straight to
    // feat-picking, no raise-an-ability option, and confirm() grants it directly rather than resolving a choice
    function openForExtraFeat() {
        choice = { id: "", prompt: "Take an extra feat (when the table allows it).", mode: "asi", count: 0, options: [], reason: "" }
        picked = []
        asiKind = "feat"
        asiPicks = []
        featId = ""
        featAbility = ""
        featSkills = ({})
        spellListId = ""
        spellLists = []
        searchField.text = ""
        feats = character.progression.featList()
        pendingItemFilterOption = null
        itemFilterPicks = []
        extraFeatMode = true
        open()
    }
    // re-opens a pending choice after a create-and-return trip to Homebrew (C20/C23), restoring whatever sub-state
    // was captured before the trip (state comes from a createRequested signal's own resumeState, built below)
    function resumeFor(c, state, kind) {
        openFor(c)
        if (kind === "item" && state.itemFilterOptionId) {
            for (let i = 0; i < c.options.length; ++i) {
                if (c.options[i].id === state.itemFilterOptionId) { openItemFilter(c.options[i]); break }
            }
            itemFilterPicks = state.itemFilterPicks || []
        } else if (kind === "spell") {
            spellListId = state.spellListId || ""
            picked = state.picked || []
        } else if (state.picked) {
            picked = state.picked
        }
    }
    function openItemFilter(option) {
        pendingItemFilterOption = option
        itemFilterPicks = []
        itemFilterSearchField.text = ""
    }
    function addItemFilterPick(id) {
        const quantity = pendingItemFilterOption.itemFilter.quantity || 1
        if (itemFilterPicks.length >= quantity) return
        const next = itemFilterPicks.slice()
        next.push(id)
        itemFilterPicks = next
        if (settleOnPick && next.length === quantity) confirmItemFilter()   // the last one asked for takes the option (Change takes it back)
    }
    function removeItemFilterPick(index) {
        const next = itemFilterPicks.slice()
        next.splice(index, 1)
        itemFilterPicks = next
    }
    // Settling a choice takes it out of the list it was shown in, and the hosts unload this panel with it. Nothing of the panel can be relied on after that (its own close() was
    // called on a panel that was already gone, and "finished" never reached the host). So everything is read first, the panel says it is finished, and the character is then changed
    // from what was read.
    function confirmItemFilter() {
        const quantity = pendingItemFilterOption.itemFilter.quantity || 1
        if (itemFilterPicks.length !== quantity) return
        const who = character, choiceId = choice.id, optionId = pendingItemFilterOption.id, picks = itemFilterPicks
        close()
        who.bag.resolveEquipmentChoice(choiceId, optionId, picks)
    }
    function toggle(id) {
        const i = picked.indexOf(id)
        const next = picked.slice()
        if (i >= 0) next.splice(i, 1)
        else if (next.length < choice.count) next.push(id)
        else if (choice.count === 1) { next.length = 0; next.push(id) }
        picked = next
    }
    function toggleAbility(a) {
        const limit = asiKind === "two" ? 1 : 2
        const i = asiPicks.indexOf(a)
        const next = asiPicks.slice()
        if (i >= 0) next.splice(i, 1)
        else if (next.length < limit) next.push(a)
        else { next.shift(); next.push(a) }
        asiPicks = next
    }
    readonly property bool canConfirm: {
        if (isAllocation) return pointsLeft >= 0 && (!choice.spendAll || pointsLeft === 0)
        if (isAsi) {
            if (asiKind === "two") return asiPicks.length === 1
            if (asiKind === "split") return asiPicks.length === 2
            if (!selectedFeat) return false
            for (let i = 0; i < selectedFeat.skillPicks.length; ++i) {
                if (!featSkills[selectedFeat.skillPicks[i].id]) return false
            }
            if (selectedFeat.abilityOptions.length > 0 && featAbility.length === 0) return false
            return true
        }
        return picked.length === needed
    }
    function confirm() {
        if (!canConfirm) return
        const who = character
        let act
        if (extraFeatMode) {
            const feat = featId, ability = featAbility, skills = featSkills
            act = () => who.progression.addFeat(feat, ability, skills)
        } else if (isAsi) {
            const id = choice.id
            if (asiKind === "two") { const picks = [asiPicks[0], asiPicks[0]]; act = () => who.progression.takeAsi(id, picks) }
            else if (asiKind === "split") { const picks = asiPicks; act = () => who.progression.takeAsi(id, picks) }
            else { const feat = featId, ability = featAbility, skills = featSkills; act = () => who.progression.takeFeat(id, feat, ability, skills) }
        } else if (isAllocation) {
            const id = choice.id, taken = []
            for (const o of choice.options) if (stepsOn(o.id) > 0) taken.push(o.id + ":" + stepsOn(o.id))
            act = () => who.progression.resolvePending(id, "allocate", taken, [])
        } else {
            // a smaller pick (a warn table) is sent as it is: core fills the rest with the skills already held
            const id = choice.id, mode = choice.mode, taken = picked, overruled = overruledFor(picked)
            act = () => who.progression.resolvePending(id, mode, taken, overruled)
        }
        close()
        act()
    }
    ColumnLayout {
        id: body
        anchors.left: parent.left
        anchors.right: parent.right
        spacing: Theme.space5
        Label { visible: choiceDialog.showPrompt; text: choiceDialog.choice.prompt; color: Theme.text; font.pixelSize: Theme.fontTitleSmall; font.weight: Font.DemiBold; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
        // what is picked so far and Confirm, above the list, where they are seen without scrolling past it (an equipment card is taken by the click itself)
        RowLayout {
            objectName: "choiceTopBar"
            Layout.fillWidth: true
            spacing: Theme.space4
            visible: !choiceDialog.pendingItemFilterOption && !choiceDialog.settlesOnClick
            Label {
                objectName: "choiceRemaining"
                visible: !choiceDialog.isAsi && !choiceDialog.isAllocation
                Layout.fillWidth: true
                text: Math.max(0, choiceDialog.needed - choiceDialog.picked.length) + " left · " + choiceDialog.picked.length + " of " + choiceDialog.needed + " picked"
                color: choiceDialog.picked.length >= choiceDialog.needed ? Theme.green : Theme.dim; font.pixelSize: Theme.fontBodyLarge
            }
            Item { visible: choiceDialog.isAsi || choiceDialog.isAllocation; Layout.fillWidth: true }
            PushButton {
                objectName: "choiceConfirm"
                text: choiceDialog.losing > 0 ? "Confirm (losing " + choiceDialog.losing + (choiceDialog.losing === 1 ? " pick" : " picks") + ")" : "Confirm"
                primary: true; enabled: choiceDialog.canConfirm; onClicked: choiceDialog.confirm()
            }
        }

        // a point budget: steps bought on each entry
        ColumnLayout {
            objectName: "allocation"
            visible: choiceDialog.isAllocation
            Layout.fillWidth: true
            spacing: Theme.space3
            Label {
                objectName: "pointsLeft"
                Layout.fillWidth: true
                text: choiceDialog.pointsLeft + " of " + (choiceDialog.choice.budget || 0) + " points left" +
                      ((choiceDialog.choice.costPerStep || 1) > 1 ? " (" + choiceDialog.choice.costPerStep + " points a step)" : "") +
                      (choiceDialog.choice.spendAll ? ". All of them must be spent." : "")
                color: choiceDialog.pointsLeft === 0 ? Theme.green : Theme.text; font.pixelSize: Theme.fontBodyLarge
                Accessible.name: text
            }
            Repeater {
                model: choiceDialog.isAllocation ? choiceDialog.choice.options : []
                delegate: Rectangle {
                    id: entryRow
                    required property var modelData
                    objectName: "entry_" + modelData.id
                    Layout.fillWidth: true
                    implicitHeight: entryColumn.implicitHeight + 16
                    radius: Theme.radiusLg; color: Theme.surface; border.color: choiceDialog.stepsOn(modelData.id) > 0 ? Theme.gold : Theme.border
                    ColumnLayout {
                        id: entryColumn
                        anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: Theme.space4
                        spacing: Theme.space1
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space4
                            Label { text: entryRow.modelData.label; font.weight: Font.Medium; Layout.fillWidth: true; textFormat: Text.PlainText }
                            PushButton {
                                objectName: "less_" + entryRow.modelData.id
                                text: "−"; implicitHeight: 28; implicitWidth: 32
                                enabled: choiceDialog.stepsOn(entryRow.modelData.id) > 0
                                Accessible.name: "Take a point from " + entryRow.modelData.label
                                onClicked: choiceDialog.addStep(entryRow.modelData, -1)
                            }
                            Label {
                                objectName: "steps_" + entryRow.modelData.id
                                text: choiceDialog.stepsOn(entryRow.modelData.id) + " / " + entryRow.modelData.max
                                color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge
                                Layout.preferredWidth: 52; horizontalAlignment: Text.AlignHCenter
                                Accessible.name: entryRow.modelData.label + ": " + text.replace("/", "of") + " steps"
                            }
                            PushButton {
                                objectName: "more_" + entryRow.modelData.id
                                text: "+"; implicitHeight: 28; implicitWidth: 32
                                enabled: choiceDialog.canAddStep(entryRow.modelData)
                                Accessible.name: "Add a point to " + entryRow.modelData.label
                                onClicked: choiceDialog.addStep(entryRow.modelData, 1)
                            }
                        }
                        Label {
                            visible: (entryRow.modelData.description || "").length > 0
                            Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText
                            text: entryRow.modelData.description; color: Theme.dim; font.pixelSize: Theme.fontBody
                        }
                    }
                }
            }
        }

        // ability score improvement or a feat
        Flow {
            visible: choiceDialog.isAsi && !choiceDialog.extraFeatMode
            Layout.fillWidth: true
            spacing: Theme.space3
            Repeater {
                model: choiceDialog.asiPaths
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool on: choiceDialog.asiKind === modelData.id
                    width: kindLabel.implicitWidth + 22; height: 30; radius: Theme.radiusLg
                    color: on ? Qt.alpha(Theme.gold, 0.15) : Theme.surface
                    border.color: on ? Theme.gold : Theme.border
                    Text { textFormat: Text.PlainText; id: kindLabel; anchors.centerIn: parent; text: parent.modelData.label; color: parent.on ? Theme.gold : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
                    Tappable { anchors.fill: parent; name: parent.modelData.label; checkable: true; checked: parent.on; onClicked: { choiceDialog.asiKind = parent.modelData.id; choiceDialog.asiPicks = [] } }
                }
            }
        }
        Flow {
            visible: choiceDialog.isAsi && choiceDialog.asiKind !== "feat"
            Layout.fillWidth: true
            spacing: Theme.space3
            Repeater {
                model: choiceDialog.abilities
                delegate: Rectangle {
                    required property string modelData
                    readonly property bool on: choiceDialog.asiPicks.indexOf(modelData) >= 0
                    width: 64; height: 36; radius: Theme.radiusLg
                    color: on ? Qt.alpha(Theme.gold, 0.15) : Theme.surface
                    border.color: on ? Theme.gold : Theme.border
                    Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: parent.modelData.toUpperCase(); color: parent.on ? Theme.gold : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis }
                    Tappable { anchors.fill: parent; name: parent.modelData.toUpperCase(); checkable: true; checked: parent.on; onClicked: choiceDialog.toggleAbility(parent.modelData) }
                }
            }
        }

        // a spell choice can draw on a spell list the person made instead of the class's own
        ColumnLayout {
            visible: choiceDialog.choice.mode === "spell" && choiceDialog.spellLists.length > 0
            Layout.fillWidth: true
            spacing: Theme.space3
            Label { text: "Spell list"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
            Chips {
                Layout.fillWidth: true
                pills: true
                options: [{ id: "", label: "The class's own" }].concat(choiceDialog.spellLists)
                value: choiceDialog.spellListId
                onPicked: id => { choiceDialog.spellListId = id; choiceDialog.picked = [] }
            }
        }

        // a spell choice is narrowed by name, level, school, concentration and ritual, and a spell is read in full in a drawer (CRE-05)
        SpellFilterBar {
            id: spellBar
            objectName: "spellFilters"
            visible: choiceDialog.isSpellChoice
            Layout.fillWidth: true
            character: choiceDialog.character
            spellIds: choiceDialog.isSpellChoice ? choiceDialog.shownOptions.map(o => o.id) : []
        }
        SpellDetailDrawer { id: spellDrawer; character: choiceDialog.character }

        // a list of options (also the feats)
        FieldInput {
            id: searchField
            objectName: "choiceSearch"
            visible: !choiceDialog.pendingItemFilterOption && !choiceDialog.isSpellChoice && !choiceDialog.isAllocation &&
                     ((choiceDialog.isAsi && choiceDialog.asiKind === "feat") || (!choiceDialog.isAsi && choiceDialog.choice.options.length > 12))
            Layout.fillWidth: true
            placeholderText: "Search"
            placeholderTextColor: Theme.dim
            color: Theme.text
            font.pixelSize: Theme.fontEmphasis
            background: Rectangle { color: Theme.surface; radius: Theme.radiusLg; border.color: searchField.activeFocus ? Theme.gold : Theme.border }
        }
        // a skill choice the background has partly covered: what the table's rule does about it
        Label {
            objectName: "skillOverlapNote"
            visible: choiceDialog.isSkill && choiceDialog.heldCount > 0 && (choiceDialog.replacementCount > 0 || choiceDialog.losing > 0)
            Layout.fillWidth: true
            wrapMode: Text.Wrap; elide: Text.ElideNone
            font.pixelSize: Theme.fontBody
            color: choiceDialog.losing > 0 ? Theme.gold : Theme.rules
            text: choiceDialog.losing > 0
                  ? "Your background already covers " + choiceDialog.heldCount + " of this choice's skills, so you can pick " + choiceDialog.achievable + " instead of " + choiceDialog.choice.count + " (losing " + choiceDialog.losing + ")."
                  : "Your background already covers " + choiceDialog.heldCount + " of this choice's skills. " + choiceDialog.replacementCount + " other skills are open below as replacements, so you lose no pick."
        }
        // the options as cards, side by side when there is room: the name of the option, the items it gives one to a line, and a pick it still asks for
        Label {
            visible: choiceDialog.isEquipmentCards && (choiceDialog.choice.group || "").length > 0
            text: (choiceDialog.choice.group || "").toUpperCase()
            color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold
        }
        GridLayout {
            id: equipGrid
            objectName: "choiceOptions"
            visible: choiceDialog.isEquipmentCards
            readonly property int count: choiceDialog.isEquipmentCards ? choiceDialog.shownOptions.length : 0
            Layout.fillWidth: true
            columns: width >= 560 ? 3 : (width >= 340 ? 2 : 1)
            columnSpacing: Theme.space5
            rowSpacing: Theme.space5
            Repeater {
                model: choiceDialog.isEquipmentCards ? choiceDialog.shownOptions : []
                delegate: Rectangle {
                    id: equipCard
                    required property var modelData
                    objectName: "equipCard_" + modelData.id
                    readonly property bool on: choiceDialog.picked.indexOf(modelData.id) >= 0
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    implicitHeight: cardColumn.implicitHeight + 28
                    radius: Theme.radiusMd
                    color: on ? Qt.alpha(Theme.gold, 0.15) : Theme.surface
                    border.color: on ? Theme.gold : (cardArea.containsMouse ? Theme.borderStrong : Theme.border)
                    border.width: on ? 2 : 1
                    Tappable {
                        id: cardArea
                        anchors.fill: parent
                        hoverEnabled: true
                        name: equipCard.modelData.label || ""
                        checkable: true
                        checked: equipCard.on
                        ringRadius: 10
                        onClicked: {
                            if (equipCard.modelData.itemFilter) choiceDialog.openItemFilter(equipCard.modelData)
                            else if (choiceDialog.settlesOnClick) { choiceDialog.picked = [equipCard.modelData.id]; choiceDialog.confirm() }
                            else choiceDialog.toggle(equipCard.modelData.id)
                        }
                    }
                    ColumnLayout {
                        id: cardColumn
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: Theme.space7
                        spacing: Theme.space3
                        RowLayout {
                            Layout.fillWidth: true
                            Label { text: equipCard.modelData.label; font.weight: Font.DemiBold; font.pixelSize: Theme.fontEmphasis; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
                            Rectangle {
                                width: 18; height: 18; radius: choiceDialog.single ? Theme.radiusFull : Theme.radiusMd
                                color: equipCard.on ? Theme.gold : "transparent"
                                border.color: equipCard.on ? Theme.gold : Theme.borderStrong
                                Text { textFormat: Text.PlainText; anchors.centerIn: parent; visible: equipCard.on; text: "✓"; color: Theme.goldInk; font.pixelSize: Theme.fontBody; font.weight: Font.Bold }
                            }
                        }
                        Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border; visible: equipCard.modelData.items.length > 0 }
                        Repeater {
                            model: equipCard.modelData.items
                            delegate: RowLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: Theme.space3
                                Label { text: "•"; color: Theme.dim }
                                Label { text: parent.modelData.name; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone; font.pixelSize: Theme.fontBodyLarge }
                                Label { visible: parent.modelData.quantity > 1; text: "× " + parent.modelData.quantity; color: Theme.gold; font.pixelSize: Theme.fontBodyLarge }
                            }
                        }
                        Label {
                            visible: (equipCard.modelData.filterNote || "").length > 0
                            text: (equipCard.modelData.items.length > 0 ? "+ " : "") + (equipCard.modelData.filterNote || "")
                            color: Theme.gold; font.pixelSize: Theme.fontBody; font.italic: true
                            Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                        }
                    }
                }
            }
        }
        ListView {
            id: optionList
            objectName: "choiceOptions"
            visible: !choiceDialog.pendingItemFilterOption && !choiceDialog.isEquipmentCards && (!choiceDialog.isAsi || choiceDialog.asiKind === "feat")
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, Math.max(160, (C.Overlay.overlay ? C.Overlay.overlay.height : 700) - 330))
            clip: true
            spacing: Theme.space3
            model: {
                const q = searchField.text.toLowerCase()
                const src = choiceDialog.isAsi ? choiceDialog.feats : choiceDialog.shownOptions
                const name = choiceDialog.isAsi ? "name" : "label"
                return src.filter(o => (q.length === 0 || o[name].toLowerCase().indexOf(q) >= 0)
                                       && (!choiceDialog.isSpellChoice || (spellBar.allows(o.id) && choiceDialog.takenSpells.indexOf(o.id) < 0)))
            }
            delegate: Rectangle {
                id: optRow
                required property var modelData
                readonly property bool held: !choiceDialog.isAsi && modelData.alreadyTrained === true
                // prerequisites unmet that a person may set aside (overrule): the row says so, and can be picked once they have
                readonly property bool overrulable: !choiceDialog.isAsi && !held && modelData.unmet.length > 0 && modelData.blockedBy !== undefined && modelData.blockedBy.length > 0
                readonly property bool setAside: overrulable && choiceDialog.overruledPicks[modelData.id] === true
                // the campaign's package rules do not allow it: shown, and takeable all the same; the campaign is told (decision 8 of 2026-11-25)
                readonly property bool refusedByCampaign: modelData.campaignRefusal !== undefined
                readonly property bool blocked: (!choiceDialog.isAsi && ((modelData.unmet.length > 0 && !setAside) || held))
                readonly property bool on: choiceDialog.isAsi ? choiceDialog.featId === modelData.id : choiceDialog.picked.indexOf(modelData.id) >= 0
                width: optionList.width
                implicitHeight: optColumn.implicitHeight + 16
                radius: Theme.radiusLg
                opacity: blocked ? 0.5 : 1
                color: on ? Qt.alpha(Theme.gold, 0.15) : Theme.surface
                border.color: on ? Theme.gold : Theme.border
                Rectangle {
                    id: optBox
                    visible: !choiceDialog.isAsi
                    x: 12
                    anchors.verticalCenter: parent.verticalCenter
                    width: 18; height: 18
                    radius: choiceDialog.single ? Theme.radiusFull : Theme.radiusMd
                    color: optRow.on ? Theme.gold : "transparent"
                    border.color: optRow.on ? Theme.gold : Theme.borderStrong
                    Text { textFormat: Text.PlainText; anchors.centerIn: parent; visible: optRow.on; text: "✓"; color: Theme.goldInk; font.pixelSize: Theme.fontBody; font.weight: Font.Bold }
                }
                ColumnLayout {
                    id: optColumn
                    z: 1   // over the row's own click area, for the link in it
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: Theme.space6
                    anchors.leftMargin: choiceDialog.isAsi ? Theme.space6 : optBox.x + optBox.width + Theme.space5
                    readonly property int buttonRoom: 96   // the room an option row keeps on its right for its detail and overrule buttons
                    anchors.rightMargin: (choiceDialog.isSpellChoice || optRow.overrulable) ? buttonRoom : Theme.space6
                    spacing: Theme.space1
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.space4
                        // the option's record's picture, small (photos plan)
                        Image {
                            objectName: "optionPicture"
                            visible: (optRow.modelData.imageUri || "").length > 0
                            source: optRow.modelData.imageUri || ""
                            Layout.preferredWidth: 22; Layout.preferredHeight: 22
                            sourceSize.width: 44; sourceSize.height: 44
                            fillMode: Image.PreserveAspectCrop
                            Accessible.ignored: true
                        }
                        Label { text: choiceDialog.isAsi ? optRow.modelData.name : optRow.modelData.label; font.weight: Font.Medium; Layout.fillWidth: true }
                        Label { visible: optRow.modelData.homebrew === true; text: "Homebrew"; color: Theme.homebrew; font.pixelSize: Theme.fontBody }
                        // the ability a skill is based on
                        Label {
                            objectName: "optionAbility"
                            visible: text.length > 0
                            text: (optRow.modelData.ability || "").toUpperCase()
                            color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold
                        }
                    }
                    Label {
                        visible: text.length > 0
                        text: choiceDialog.isAsi ? (optRow.modelData.prerequisite.length > 0 ? "Requires " + optRow.modelData.prerequisite : "") : optRow.modelData.detail
                        color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                        maximumLineCount: 3
                    }
                    Label {
                        objectName: "requires_" + optRow.modelData.id
                        visible: !choiceDialog.isAsi && !optRow.held && optRow.modelData.unmet.length > 0
                        text: visible ? (optRow.setAside ? "Requirement set aside: " : "Requires: ") + optRow.modelData.unmet.join(", ") : ""
                        color: optRow.setAside ? Theme.gold : Theme.red; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                    Label {
                        objectName: "campaignRefusal_" + optRow.modelData.id
                        visible: optRow.refusedByCampaign
                        text: visible ? "Not allowed in this campaign: " + optRow.modelData.campaignRefusal : ""
                        textFormat: Text.PlainText
                        color: Theme.red; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                    Label {
                        visible: optRow.held
                        text: "Already trained"
                        color: Theme.green; font.pixelSize: Theme.fontBody; Layout.fillWidth: true
                    }
                    // the feat that is picked, in full; an infusion says what it does before it is picked
                    Label {
                        visible: (choiceDialog.isAsi && optRow.on) || choiceDialog.choice.mode === "infusion"
                        text: visible ? optRow.modelData.description : ""
                        color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                    SourceLine { Layout.fillWidth: true; origin: choiceDialog.isAsi && optRow.on ? optRow.modelData.origin : null }
                }
                Tappable {
                    anchors.fill: parent
                    enabled: !optRow.blocked
                    name: ((choiceDialog.isAsi ? optRow.modelData.name : optRow.modelData.label) || "") + (optRow.modelData.ability ? ", " + optRow.modelData.ability.toUpperCase() : "")
                    checkable: true
                    checked: optRow.on
                    onClicked: {
                        if (choiceDialog.isAsi) { choiceDialog.featId = optRow.modelData.id; choiceDialog.featAbility = ""; choiceDialog.featSkills = ({}) }
                        else if (optRow.modelData.itemFilter) choiceDialog.openItemFilter(optRow.modelData)
                        else choiceDialog.toggle(optRow.modelData.id)
                    }
                }
                PushButton {
                    objectName: "overrulePick_" + optRow.modelData.id
                    visible: optRow.overrulable
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.space4
                    anchors.verticalCenter: parent.verticalCenter
                    implicitHeight: 24
                    text: optRow.setAside ? "Undo" : "Overrule"
                    onClicked: {
                        const was = optRow.setAside
                        choiceDialog.setAside(optRow.modelData.id, !was)
                        if (was && choiceDialog.picked.indexOf(optRow.modelData.id) >= 0) choiceDialog.toggle(optRow.modelData.id)   // set aside no more: no longer a pick
                    }
                }
                PushButton {
                    objectName: "spellDetails_" + optRow.modelData.id
                    visible: choiceDialog.isSpellChoice
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.space4
                    anchors.verticalCenter: parent.verticalCenter
                    implicitHeight: 24
                    text: "Details"
                    onClicked: spellDrawer.openFor(optRow.modelData.id)
                }
            }
        }
        // a feat that raises an ability asks which
        Flow {
            visible: choiceDialog.isAsi && choiceDialog.asiKind === "feat" && choiceDialog.selectedFeat && choiceDialog.selectedFeat.abilityOptions.length > 0
            Layout.fillWidth: true
            spacing: Theme.space3
            Repeater {
                model: choiceDialog.selectedFeat ? choiceDialog.selectedFeat.abilityOptions : []
                delegate: Rectangle {
                    required property string modelData
                    readonly property bool on: choiceDialog.featAbility === modelData
                    width: 64; height: 32; radius: Theme.radiusLg
                    color: on ? Qt.alpha(Theme.gold, 0.15) : Theme.surface
                    border.color: on ? Theme.gold : Theme.border
                    Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: "+" + choiceDialog.selectedFeat.amount + " " + parent.modelData.toUpperCase(); color: parent.on ? Theme.gold : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                    Tappable { anchors.fill: parent; name: parent.modelData.toUpperCase(); checkable: true; checked: parent.on; onClicked: choiceDialog.featAbility = parent.modelData }
                }
            }
        }
        // a feat that grants skills asks which: proficiency in a skill not yet trained, expertise in one that is
        Repeater {
            model: choiceDialog.isAsi && choiceDialog.asiKind === "feat" && choiceDialog.selectedFeat ? choiceDialog.selectedFeat.skillPicks : []
            delegate: ColumnLayout {
                id: skillPick
                required property var modelData
                Layout.fillWidth: true
                spacing: Theme.space3
                readonly property var eligible: {
                    const out = []
                    const mine = skillPick.modelData
                    for (let i = 0; i < character.skills.length; ++i) {
                        const s = character.skills[i]
                        let takenByOther = false
                        for (const pid in choiceDialog.featSkills) {
                            if (pid !== mine.id && choiceDialog.featSkills[pid] === s.id) takenByOther = true
                        }
                        if (takenByOther) continue
                        if (mine.from === "proficient" ? s.trained : !s.trained) out.push(s)
                    }
                    return out
                }
                Label { text: skillPick.modelData.label.length > 0 ? skillPick.modelData.label + ":" : "Choose a skill:"; color: Theme.muted; font.pixelSize: Theme.fontBody }
                Label {
                    visible: skillPick.eligible.length === 0
                    text: skillPick.modelData.from === "proficient" ? "No proficient skills are available for expertise." : "No untrained skills are available."
                    color: Theme.red; font.pixelSize: Theme.fontBody
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: Theme.space3
                    Repeater {
                        model: skillPick.eligible
                        delegate: Rectangle {
                            required property var modelData
                            readonly property bool on: choiceDialog.featSkills[skillPick.modelData.id] === modelData.id
                            width: skillChipLabel.implicitWidth + 18; height: 28; radius: Theme.radiusLg
                            color: on ? Qt.alpha(Theme.gold, 0.15) : Theme.surface
                            border.color: on ? Theme.gold : Theme.border
                            Text { textFormat: Text.PlainText; id: skillChipLabel; anchors.centerIn: parent; text: parent.modelData.name + " (" + parent.modelData.ability + ")"; color: parent.on ? Theme.gold : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                            Tappable {
                                anchors.fill: parent
                                name: parent.modelData.name
                                checkable: true
                                checked: parent.on
                                onClicked: {
                                    const next = Object.assign({}, choiceDialog.featSkills)
                                    if (parent.on) delete next[skillPick.modelData.id]
                                    else next[skillPick.modelData.id] = parent.modelData.id
                                    choiceDialog.featSkills = next
                                }
                            }
                        }
                    }
                }
            }
        }
        // C23: don't see a spell you want? author one and come straight back to this exact pick
        PushButton {
            visible: choiceDialog.choice.mode === "spell" && !choiceDialog.pendingItemFilterOption
            text: "+ Create a new homebrew spell"
            onClicked: choiceDialog.createRequested("spell", {
                choiceId: choiceDialog.choice.id,
                picked: choiceDialog.picked.slice(),
                spellListId: choiceDialog.spellListId
            })
        }

        // the same for an infusion, or one more option in this class's list
        PushButton {
            objectName: "createOwnOption"
            visible: choiceDialog.choice.mode === "infusion" || choiceDialog.choice.takesOwnOptions === true
            text: "+ Create a new homebrew " + (choiceDialog.choice.mode === "infusion" ? "infusion" : "option")
            onClicked: choiceDialog.createRequested(choiceDialog.choice.mode === "infusion" ? "dnd5e.infusion" : "dnd5e.option", {
                choiceId: choiceDialog.choice.id,
                picked: choiceDialog.picked.slice(),
                prefill: choiceDialog.choice.mode === "infusion" ? {} : { lists: [choiceDialog.choice.listId] }
            })
        }

        // satisfying one equipment option's own itemFilter: pick N real items matching its constraint (duplicates allowed)
        ColumnLayout {
            visible: !!choiceDialog.pendingItemFilterOption
            Layout.fillWidth: true
            spacing: Theme.space4
            Label {
                text: choiceDialog.pendingItemFilterOption ? "Choose " + (choiceDialog.pendingItemFilterOption.itemFilter.quantity || 1) +
                      ": " + choiceDialog.itemFilterPicks.length + " picked" : ""
                color: Theme.dim; font.pixelSize: Theme.fontBody
            }
            Flow {
                Layout.fillWidth: true
                spacing: Theme.space3
                Repeater {
                    model: choiceDialog.itemFilterPicks
                    delegate: Rectangle {
                        required property string modelData
                        required property int index
                        width: pickLabel.implicitWidth + 24; height: 26; radius: Theme.radiusLg
                        color: Qt.alpha(Theme.gold, 0.15); border.color: Theme.gold
                        Text { textFormat: Text.PlainText; id: pickLabel; anchors.centerIn: parent; text: parent.modelData; color: Theme.gold; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                        Tappable { anchors.fill: parent; name: "Remove " + parent.modelData; onClicked: choiceDialog.removeItemFilterPick(parent.index) }
                    }
                }
            }
            FieldInput {
                id: itemFilterSearchField
                Layout.fillWidth: true
                placeholderText: "Search items"
                placeholderTextColor: Theme.dim
                color: Theme.text
                font.pixelSize: Theme.fontEmphasis
                background: Rectangle { color: Theme.surface; radius: Theme.radiusLg; border.color: itemFilterSearchField.activeFocus ? Theme.gold : Theme.border }
            }
            ListView {
                id: itemFilterList
            objectName: "itemFilterList"
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, Math.max(160, (C.Overlay.overlay ? C.Overlay.overlay.height : 700) - 420))
                clip: true
                spacing: Theme.space3
                model: {
                    if (!choiceDialog.pendingItemFilterOption) return []
                    const constraint = choiceDialog.pendingItemFilterOption.itemFilter.constraint || {}
                    return character.bag.findItemsMatching(constraint.category || "", constraint.weaponClass || "",
                                                         constraint.weaponRange || "", itemFilterSearchField.text)
                }
                delegate: Rectangle {
                    id: matchRow
                    required property var modelData
                    readonly property bool full: choiceDialog.itemFilterPicks.length >= (choiceDialog.pendingItemFilterOption ? (choiceDialog.pendingItemFilterOption.itemFilter.quantity || 1) : 0)
                    width: itemFilterList.width
                    implicitHeight: 40
                    radius: Theme.radiusLg
                    opacity: full ? 0.5 : 1
                    color: Theme.surface
                    border.color: Theme.border
                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.space5
                        Label { text: matchRow.modelData.name; Layout.fillWidth: true; elide: Text.ElideRight }
                        Label { text: matchRow.modelData.cost; color: Theme.dim; font.pixelSize: Theme.fontBody }
                    }
                    Tappable { anchors.fill: parent; enabled: !matchRow.full; name: "Add " + matchRow.modelData.name; onClicked: choiceDialog.addItemFilterPick(matchRow.modelData.id) }
                }
            }
            // C20: don't see a matching item? author one and come straight back to this exact pick, progress intact
            PushButton {
                text: "+ Create a new homebrew item"
                Layout.fillWidth: true
                onClicked: choiceDialog.createRequested("item", {
                    choiceId: choiceDialog.choice.id,
                    itemFilterOptionId: choiceDialog.pendingItemFilterOption.id,
                    itemFilterPicks: choiceDialog.itemFilterPicks.slice()
                })
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { text: "Back"; Layout.fillWidth: true; onClicked: { choiceDialog.pendingItemFilterOption = null; choiceDialog.itemFilterPicks = [] } }
                PushButton {
                    objectName: "itemFilterConfirm"
                    visible: !choiceDialog.settleOnPick
                    text: "Confirm"; primary: true; Layout.fillWidth: true
                    enabled: choiceDialog.pendingItemFilterOption && choiceDialog.itemFilterPicks.length === (choiceDialog.pendingItemFilterOption.itemFilter.quantity || 1)
                    onClicked: choiceDialog.confirmItemFilter()
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            visible: !choiceDialog.pendingItemFilterOption
            PushButton { text: "Cancel"; Layout.fillWidth: true; onClicked: choiceDialog.close() }
        }
    }
}
