import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C

// The choices a thing asks of the player: pick N skills for expertise, N tool proficiencies, N languages, from everything, from some
// categories, or from a short list. A class gives each choice the level it is gained at. A "feature pool" is the other kind: the
// player picks N options and each option grants its own feature (a Fighting Style, a maneuver), written here as a short list of traits.
// A "spell pick" asks for N spells from some classes' lists (none: the class's own) at some levels (none: what the slots reach).
ColumnLayout {
    id: root
    property int maxLevel: Rulesets.maxLevel("")   // the highest level of the record's ruleset (the page sets it)
    property var choices: []
    property bool withLevel: false
    property int newLevel: 1
    property var blankChoice: (kind) => { return ({}) }
    property var errorsFor: (draft) => { return [] }
    property var optionsFor: (kind) => { return [] }
    property var categoriesFor: (kind) => { return [] }
    property var blankTrait: (name) => { return ({}) }       // a new draft trait, for a pool option
    property string openOption: ""                                 // "<choice index>:<option index>" of the option being edited
    signal edited(var next)
    spacing: Theme.space5

    // a spell pick only where the choices come with a class level (a class, a subclass): a species', background's or feat's pick could not be made by a
    // character who casts no spells
    readonly property var kinds: [{ id: "expertise", label: "Expertise" }, { id: "tool", label: "Tool proficiency" }, { id: "language", label: "Language" }]
                                 .concat(withLevel ? [{ id: "spell", label: "Spell pick" }] : [])
    readonly property var spellLevelOptions: [{ id: 0, label: "Cantrip" }, { id: 1, label: "1st" }, { id: 2, label: "2nd" }, { id: 3, label: "3rd" }, { id: 4, label: "4th" },
                                              { id: 5, label: "5th" }, { id: 6, label: "6th" }, { id: 7, label: "7th" }, { id: 8, label: "8th" }, { id: 9, label: "9th" }]
    readonly property var addKinds: kinds.concat([{ id: "feature_pool", label: "Feature pool" }, { id: "point_budget", label: "Point budget" }])
    readonly property var timings: [{ id: "", label: "Never" }, { id: "level_up", label: "When the character levels up" },
                                    { id: "rest", label: "After a rest" }, { id: "long_rest", label: "After a long rest" }]

    // Same root cause and fix as LevelFeatures.qml's replaceAt/FieldText's own binding fix: `Repeater { model:
    // root.choices }` (and the nested `Repeater { model: card.modelData.options }` for a feature pool's own
    // options) sit over plain arrays with no per-item identity, so reassigning `root.choices` synchronously on
    // every keystroke destroys and recreates every delegate -- including the currently-focused field, which is
    // why an option's Name/Description (or a plain choice's own fields) would lose characters while typing. Only
    // one choice card's worth of edits is ever in flight interactively at a time in practice, so one shared
    // pending-change slot, merged and debounced, is enough; flushed immediately before any structural change
    // (add/remove a choice or an option) so a fast click right after typing can't race the debounce.
    property int pendingIndex: -1
    property var pendingChange: null
    // what was last sent up, until the page's own `choices` catch up: the page holds an edit a moment too, and a click in between read its old list and
    // dropped the first pick (backlog "two quick spell-level clicks lose one under load", 2026-11-20)
    property var lastSent: null
    onChoicesChanged: lastSent = null
    function latest() { return root.lastSent || root.choices }
    function send(list) { root.lastSent = list; root.edited(list) }
    function patchAt(index, change) {
        if (pendingIndex >= 0 && pendingIndex !== index) flushPendingChange()
        pendingIndex = index
        pendingChange = Object.assign({}, pendingChange, change)
        patchTimer.restart()
    }
    function flushPendingChange() {
        if (pendingIndex < 0) return
        const list = root.latest().slice()
        list[pendingIndex] = Object.assign({}, list[pendingIndex], pendingChange)
        pendingIndex = -1
        pendingChange = null
        root.send(list)
    }
    Timer { id: patchTimer; interval: 200; onTriggered: root.flushPendingChange() }
    // the feature pools another choice can wait on (a choice cannot wait on itself), and the options of one, by name
    function pools(except) {
        const out = []
        for (let i = 0; i < root.choices.length; ++i) {
            const c = root.choices[i]
            if (i === except || c.kind !== "feature_pool") continue
            out.push({ id: c.localId, label: (c.prompt && c.prompt.length > 0) ? c.prompt : c.localId })
        }
        return out
    }
    function optionNames(localId) {
        for (const c of root.choices) {
            if (c.localId !== localId) continue
            return (c.options || []).filter(o => o.trait && o.trait.name).map(o => ({ id: o.trait.name, label: o.trait.name }))
        }
        return []
    }
    function toggleIn(index, key, id) {
        // a pick not yet saved (the edit waits a moment) counts: two quick clicks keep both
        const pending = root.pendingIndex === index && root.pendingChange && root.pendingChange[key]
        const list = (pending || root.latest()[index][key] || []).slice()
        const i = list.indexOf(id)
        if (i >= 0) list.splice(i, 1)
        else list.push(id)
        root.patchAt(index, ({ [key]: list }))
    }

    Label { visible: root.choices.length === 0; text: "None. Add one if the player should pick something here."; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge }

    Repeater {
        model: root.choices
        delegate: Rectangle {
            id: card
            required property var modelData
            required property int index
            readonly property var problems: root.errorsFor(modelData)
            readonly property var categories: root.categoriesFor(modelData.kind)
            readonly property bool isBudget: modelData.kind === "point_budget"
            readonly property bool isPool: modelData.kind === "feature_pool" || isBudget
            readonly property bool isSpell: modelData.kind === "spell"
            // A card's own `options` array, layering any not-yet-flushed pending edit for THIS card on top of the
            // last-committed `modelData.options` -- without this, two quick edits to different fields of the SAME
            // option (e.g. Name then Description) would each read `modelData.options` fresh, and since neither has
            // flushed yet, the second would silently overwrite the first's change (both patch the same top-level
            // "options" key, so patchAt's shallow merge keeps only the most recent one). Reading through this
            // property instead keeps every option-editing call site working off the most current data, pending or not.
            readonly property var currentOptions: (root.pendingIndex === card.index && root.pendingChange && root.pendingChange.options) || card.modelData.options || []
            property string newOptionName: ""
            Layout.fillWidth: true
            implicitHeight: cardColumn.implicitHeight + 24
            radius: Theme.radiusXl
            color: Theme.surfaceHigh
            border.color: problems.length > 0 ? Theme.red : Theme.border

            ColumnLayout {
                id: cardColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Theme.space6
                spacing: Theme.space4
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space5
                    Label { visible: card.isPool; text: card.isBudget ? "Point budget" : "Feature pool"; font.weight: Font.Medium }
                    Chips { visible: !card.isPool; options: root.kinds; value: card.modelData.kind; onPicked: id => root.patchAt(card.index, { kind: id, poolMode: "all", categories: [], restrictedIds: [], spellLists: [], spellLevels: [] }) }
                    Item { Layout.fillWidth: true }
                    PushButton {
                        text: "Remove"; implicitHeight: 28
                        onClicked: {
                            root.flushPendingChange()
                            const list = root.latest().slice(); list.splice(card.index, 1); root.send(list)
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space6
                    FieldText {
                        visible: root.withLevel
                        Layout.preferredWidth: 90; label: "At level"; text: String(card.modelData.level || 1)
                        onEdited: v => { const n = parseInt(v); if (n >= 1 && n <= root.maxLevel) root.patchAt(card.index, { level: n }) }
                    }
                    FieldText { visible: !card.isBudget; Layout.preferredWidth: 90; label: "How many"; text: card.modelData.count || ""; onEdited: v => root.patchAt(card.index, { count: v }) }
                    FieldText {
                        Layout.fillWidth: true; label: "What the player is told (optional)"
                        text: card.modelData.prompt || ""; onEdited: v => root.patchAt(card.index, { prompt: v })
                    }
                }
                // ── asked only after an earlier answer (a chain of choices) ───────────────────────────────────────────────────
                ColumnLayout {
                    objectName: "chainSection"
                    Layout.fillWidth: true
                    spacing: Theme.space3
                    readonly property var others: root.pools(card.index)
                    visible: others.length > 0 || (card.modelData.unlockedByChoice || "").length > 0
                    Label { text: "Asked"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                    Chips {
                        objectName: "chainChoice"
                        Layout.fillWidth: true
                        options: [{ id: "", label: "Always" }].concat(parent.others)
                        value: card.modelData.unlockedByChoice || ""
                        onPicked: id => root.patchAt(card.index, { unlockedByChoice: id, unlockedByOption: "" })
                    }
                    Label { visible: (card.modelData.unlockedByChoice || "").length > 0; text: "Only if the player took"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                    Chips {
                        objectName: "chainOption"
                        visible: (card.modelData.unlockedByChoice || "").length > 0
                        Layout.fillWidth: true
                        options: root.optionNames(card.modelData.unlockedByChoice || "")
                        value: card.modelData.unlockedByOption || ""
                        onPicked: id => root.patchAt(card.index, { unlockedByOption: id })
                    }
                }
                // ── a spell pick: whose lists, and which levels ──────────────────────────────────────────────────────────────
                Label { visible: card.isSpell; text: "From the spell lists of (none: the class's own)"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                Chips {
                    objectName: "spellLists"
                    visible: card.isSpell
                    Layout.fillWidth: true
                    multi: true
                    options: card.isSpell ? root.optionsFor("spell") : []
                    value: card.modelData.spellLists || []
                    onPicked: id => root.toggleIn(card.index, "spellLists", id)
                }
                Label { visible: card.isSpell; text: "Spell levels (none: what the character's slots reach)"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                Chips {
                    objectName: "spellLevels"
                    visible: card.isSpell
                    Layout.fillWidth: true
                    multi: true
                    options: root.spellLevelOptions
                    value: card.modelData.spellLevels || []
                    onPicked: id => root.toggleIn(card.index, "spellLevels", id)
                }
                Label { visible: !card.isPool && !card.isSpell; text: "The player picks from"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                Chips {
                    objectName: "pickFrom"
                    visible: !card.isPool && !card.isSpell
                    options: card.categories.length > 0
                        ? [{ id: "all", label: "Everything" }, { id: "category", label: "Some categories" }, { id: "restricted", label: "A short list" }]
                        : [{ id: "all", label: "Everything" }, { id: "restricted", label: "A short list" }]
                    value: card.modelData.poolMode || "all"
                    onPicked: id => root.patchAt(card.index, { poolMode: id })
                }
                Chips {
                    visible: !card.isPool && !card.isSpell && card.modelData.poolMode === "category"
                    Layout.fillWidth: true
                    multi: true
                    options: card.categories
                    value: card.modelData.categories || []
                    onPicked: id => root.toggleIn(card.index, "categories", id)
                }
                Chips {
                    visible: !card.isPool && !card.isSpell && card.modelData.poolMode === "restricted"
                    Layout.fillWidth: true
                    multi: true
                    options: root.optionsFor(card.modelData.kind).map(o => ({ id: o.id, label: o.label }))
                    value: card.modelData.restrictedIds || []
                    onPicked: id => root.toggleIn(card.index, "restrictedIds", id)
                }
                // ── a point budget: the points, what a step costs, and whether all must be spent ─────────────────────────────
                ColumnLayout {
                    objectName: "budgetSettings"
                    visible: card.isBudget
                    Layout.fillWidth: true
                    spacing: Theme.space4
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        FieldText { objectName: "budgetPoints"; Layout.preferredWidth: 110; label: "Points to spend"; text: card.modelData.budget || ""; onEdited: v => root.patchAt(card.index, { budget: v }) }
                        FieldText { objectName: "budgetCost"; Layout.preferredWidth: 130; label: "Points per step"; text: card.modelData.costPerStep || ""; onEdited: v => root.patchAt(card.index, { costPerStep: v }) }
                        Toggle {
                            objectName: "budgetSpendAll"
                            text: "All the points must be spent"
                            checked: !!card.modelData.spendAll
                            onToggled: root.patchAt(card.index, { spendAll: !card.modelData.spendAll })
                        }
                    }
                    Label {
                        Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; color: Theme.dim; font.pixelSize: Theme.fontBody
                        text: "Each entry below can be bought up to its most steps. In an entry's formulas, the word points means the steps bought on that entry."
                    }
                }
                // ── a feature pool: its options, each a trait the player may take ────────────────────────────────────────────
                ColumnLayout {
                    visible: card.isPool
                    Layout.fillWidth: true
                    spacing: Theme.space4
                    Label { text: card.isBudget ? "The player can spend the points again" : "The player can swap a pick"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                    Chips {
                        Layout.fillWidth: true
                        options: root.timings
                        value: card.modelData.replaceTiming || ""
                        onPicked: id => root.patchAt(card.index, { replaceTiming: id })
                    }
                    FieldText {
                        visible: (card.modelData.replaceTiming || "") !== ""
                        Layout.fillWidth: true; label: "The rule, in its own words (optional)"; text: card.modelData.replaceRule || ""
                        onEdited: v => root.patchAt(card.index, { replaceRule: v })
                    }
                    Label { text: "Options"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                    Label { visible: card.currentOptions.length === 0; text: "No options yet. Add the first one below."; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge }
                    Repeater {
                        model: card.currentOptions
                        delegate: Rectangle {
                            id: option
                            required property var modelData
                            required property int index
                            readonly property string key: card.index + ":" + index
                            readonly property bool open: root.openOption === key
                            Layout.fillWidth: true
                            implicitHeight: optionColumn.implicitHeight + 20
                            radius: Theme.radiusLg
                            color: Theme.surface
                            border.color: open ? Theme.gold : Theme.border
                            ColumnLayout {
                                id: optionColumn
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: Theme.space5
                                spacing: Theme.space4
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.space5
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 0
                                        Label { text: option.modelData.trait.name || "(unnamed)"; font.weight: Font.Medium; Layout.fillWidth: true }
                                        Label {
                                            visible: card.isBudget
                                            text: "Up to " + (option.modelData.maxSteps || "1") + (option.modelData.maxSteps === "1" || !option.modelData.maxSteps ? " step" : " steps"); color: Theme.dim; font.pixelSize: Theme.fontBody
                                        }
                                        Label {
                                            visible: (option.modelData.minLevel || "").length > 0
                                            text: "Needs level " + option.modelData.minLevel; color: Theme.dim; font.pixelSize: Theme.fontBody
                                        }
                                        Label {
                                            visible: (option.modelData.requiresOptionName || "").length > 0
                                            text: "Requires: " + option.modelData.requiresOptionName; color: Theme.dim; font.pixelSize: Theme.fontBody
                                        }
                                    }
                                    PushButton { text: option.open ? "Done" : "Edit"; implicitHeight: 28; onClicked: root.openOption = option.open ? "" : option.key }
                                    PushButton {
                                        text: "Remove"; implicitHeight: 28
                                        onClicked: {
                                            const options = card.currentOptions.slice()
                                            options.splice(option.index, 1)
                                            root.openOption = ""
                                            root.patchAt(card.index, { options: options })
                                        }
                                    }
                                }
                                ColumnLayout {
                                    id: optionBody
                                    visible: option.open
                                    Layout.fillWidth: true
                                    spacing: Theme.space5
                                    function replace(next) {
                                        const options = card.currentOptions.slice()
                                        options[option.index] = Object.assign({}, options[option.index], next)
                                        root.patchAt(card.index, { options: options })
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Theme.space6
                                        FieldText {
                                            Layout.fillWidth: true; label: "Name"; text: option.modelData.trait.name || ""
                                            onEdited: v => optionBody.replace({ trait: Object.assign({}, option.modelData.trait, { name: v }) })
                                        }
                                        FieldText {
                                            visible: !card.isBudget
                                            Layout.preferredWidth: 130; label: "Needs level (optional)"; text: option.modelData.minLevel || ""
                                            onEdited: v => optionBody.replace({ minLevel: v })
                                        }
                                        FieldText {
                                            objectName: "entryMostSteps"
                                            visible: card.isBudget
                                            Layout.preferredWidth: 130; label: "Most steps"; placeholder: "1"; text: option.modelData.maxSteps || ""
                                            onEdited: v => optionBody.replace({ maxSteps: v })
                                        }
                                    }
                                    // Not hardcoded: the engine already supports a "has_option" prerequisite
                                    // (core/ruleset/dnd5e/rules/Choices.cpp's checkPrerequisites/dependentsOf), used today by
                                    // official content like Eldritch Invocations -- this builder just never let an
                                    // author write one. Stored here by the OTHER option's own name, not its
                                    // compiled id, since an author never sees compiled ids; Homebrew.cpp's compile
                                    // step resolves the name to an id in a second pass once every option in the
                                    // pool has been compiled once (see the two-pass loop there).
                                    ColumnLayout {
                                        visible: !card.isBudget
                                        Layout.fillWidth: true
                                        spacing: Theme.space3
                                        Label { text: "Requires another option (optional)"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                                        Chips {
                                            Layout.fillWidth: true
                                            options: [{ id: "", label: "None" }].concat(
                                                card.currentOptions
                                                    .map((o, i) => ({ id: (o.trait && o.trait.name) || "", label: (o.trait && o.trait.name) || "(unnamed)", i: i }))
                                                    .filter(o => o.i !== option.index && o.id.length > 0))
                                            value: option.modelData.requiresOptionName || ""
                                            onPicked: id => optionBody.replace({ requiresOptionName: id })
                                        }
                                    }
                                    FieldText {
                                        Layout.fillWidth: true; multiline: true; label: "Description"; text: option.modelData.trait.description || ""
                                        onEdited: v => optionBody.replace({ trait: Object.assign({}, option.modelData.trait, { description: v }) })
                                    }
                                    TraitEditor {
                                        Layout.fillWidth: true
                                        trait: option.modelData.trait
                                        inPointBudget: card.isBudget
                                        allowOwnPool: card.isBudget
                                        excludeKinds: card.isBudget ? ["spell_grant"] : ["resource_ability", "spell_grant"]
                                        onEdited: next => optionBody.replace({ trait: next })
                                    }
                                }
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        FieldText { Layout.fillWidth: true; label: "New option"; placeholder: "Name"; text: card.newOptionName; onEdited: v => card.newOptionName = v }
                        PushButton {
                            Layout.alignment: Qt.AlignBottom
                            text: "Add option"
                            primary: true
                            enabled: card.newOptionName.trim().length > 0
                            onClicked: {
                                const options = card.currentOptions.slice()
                                options.push(card.isBudget ? { trait: root.blankTrait(card.newOptionName.trim()), maxSteps: "1" } : { trait: root.blankTrait(card.newOptionName.trim()), minLevel: "" })
                                card.newOptionName = ""
                                root.openOption = card.index + ":" + (options.length - 1)
                                root.patchAt(card.index, { options: options })
                            }
                        }
                    }
                }
                Repeater {
                    model: card.problems
                    delegate: Label {
                        required property string modelData
                        Layout.fillWidth: true
                        text: modelData
                        color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                }
            }
        }
    }

    Flow {
        Layout.fillWidth: true
        spacing: Theme.space4
        Repeater {
            model: root.addKinds
            delegate: PushButton {
                required property var modelData
                text: "Add: " + modelData.label
                onClicked: {
                    root.flushPendingChange()
                    const draft = root.blankChoice(modelData.id)
                    if (root.withLevel) draft.level = root.newLevel
                    const list = root.latest().slice()
                    list.push(draft)
                    root.send(list)
                }
            }
        }
    }
}
