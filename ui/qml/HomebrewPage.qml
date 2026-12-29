import QtQuick
import QtQuick.Layouts
import QtQuick.Dialogs
import QtQuick.Controls.Basic as C
import Grimoire

// The homebrew library and its builders: a list of what was made, and a builder with its steps on the left, the form in the middle and
// a live preview on the right (the card as it will appear, and what it changes on a character of the chosen level).
Item {
    id: page
    objectName: "homebrewPage"
    HomebrewViewModel { id: homebrew; objectName: "homebrew" }
    // Custom Rule Profiles (G19): a standalone entry point for the same dialog/backend a character's own sheet already
    // uses (core/ruleset/dnd5e/rules/RuleProfiles.h via G03) -- this host is never given an open character; ruleProfiles()/
    // saveRuleProfile()/deleteRuleProfile() don't need one, only a row's own active/compatible flags would.
    CharacterViewModel { id: profileHost }
    RuleProfileDialog { id: standaloneRuleProfiles; character: profileHost }
    // a narrow window (or a large display scale): the library header takes two rows, and the builder's side panes slim down
    readonly property bool narrow: width < 1180
    readonly property bool tight: width < 980
    // the preview of what a character would get: shown beside the form when there is room, one click away when there is not
    property bool showPreview: width >= 1300
    // what the thing does, as the preview words it
    readonly property string effectSentence: {
        const list = (editing && preview.effects) ? preview.effects : []
        const words = []
        for (const e of list) {
            const text = typeof e === "string" ? e : (e && (e.text || e.label || e.summary)) || ""
            if (text.length > 0) words.push(text)
        }
        return words.join(" \u00b7 ")
    }
    // a line about what is being made, from the hub's own words
    function describeKind(type) {
        for (const g of makeGroups) for (const it of g.items) if (it.t === type) return it.d
        return ""
    }
    // "name: required string" as a person would say it
    function plainError(message) {
        const m = /^(.*?)[.:]*\s*([A-Za-z]+): required string$/.exec(message)
        if (!m) return message
        const field = m[2]
        const words = { name: "Give it a name.", description: "Add a description.", id: "It needs an id.", classId: "Choose which class it is for.",
                        school: "Choose a school of magic.", castingTime: "Say how long it takes to cast.", range: "Say its range.", duration: "Say how long it lasts.",
                        source: "Say where it comes from." }
        if (words[field] !== undefined) return (m[1].length > 0 ? m[1] + ": " : "") + words[field]
        const spaced = field.replace(/([A-Z])/g, " $1").toLowerCase()
        return (m[1].length > 0 ? m[1] + ": " : "") + "Fill in the " + spaced + "."
    }

    // the draft being edited: kind ("feat" | "spell" | "item" | ...), the saved record it came from (empty for a new one), the fields
    property bool editing: false
    property string editType: ""
    property string editId: ""
    property var draft: ({})
    // the game facts of the record being edited (its ruleset; none yet: the default ruleset)
    readonly property var abilities: Rulesets.abilities(draft.rulesetId || "")
    readonly property int maxLevel: Rulesets.maxLevel(draft.rulesetId || "")
    property string saveProblem: ""   // why the last "Save to homebrew" was refused, shown under the editor's heading until the next try
    // "create and return" (C05/C06/C07/C08/C09): another page (BuilderPage) asked for a new record of this type from
    // its own picker; a save or a discard hands control back to it via createdFor, instead of just returning to the
    // library hub the way an ordinary "Save to homebrew" does
    property var returnRequest: null   // {type, where} -- null when authoring for this page's own hub, not for another page; `where` says what it returns to
    signal createdFor(string type, string id)   // id is "" when the person discarded rather than saved
    // the same for a pack asked for by the character builder: it goes back there when the import is done or given up. A file that cannot
    // be read leaves the person here with the reason; leaving the page ends the promise.
    property bool importReturns: false
    signal importEnded()
    function importAndReturn() {
        askFirst(() => {
            importReturns = true
            importDialog.open()
        })
    }
    function endImport() {
        if (!importReturns) return
        importReturns = false
        importEnded()
    }
    onReviewingChanged: if (!reviewing) endImport()
    onVisibleChanged: if (!visible) importReturns = false
    // a pack file read and shown for review: nothing is saved until it is confirmed (see HomebrewViewModel::reviewPackage)
    readonly property var review: homebrew.importReview
    readonly property bool reviewing: !!review.open

    // Content of a category the person defined as data (not one of the built-in builders): a form drawn from the category's own
    // schema (SchemaForm / GenericRecordEditor), the same for every category. `notice` is what the last such step has to say.
    GenericFormModel { id: genericForm; objectName: "genericForm" }
    readonly property bool genericOpen: genericForm.open
    property string notice: ""
    function openGeneric(type, id) {
        const r = id.length > 0 ? genericForm.openRecord(type, id) : genericForm.startNew(type)
        notice = r.ok ? "" : r.error
    }
    // a row of "your homebrew": a defined category's record opens its generic form, a category definition opens its editor,
    // and everything else opens the builder it always did
    function editRow(row) {
        if (row.generic) openGeneric(row.type, row.id)
        else if (row.definition) categoryDialog.openFor(row.id)
        else startEdit(row.type, row.id)
    }

    // Was a `readonly property var` bound directly to `homebrew.preview(...)`: a full synchronous compile+validate of
    // the whole draft, re-run on every single keystroke anywhere in the form (since `draft` is reassigned wholesale
    // by setField/setTrait/etc.). On a small draft that finishes inside one frame; on a larger one (a multi-level
    // subclass, an item's rider) it measurably doesn't -- slow enough to race a user's typing and, combined with
    // FieldText's own `text:` binding, corrupt the exact field being edited down to one surviving character. Fixed
    // by debouncing the recompute instead of running it synchronously on every change (see previewTimer below);
    // `recomputePreview()` is still called immediately on open() so the very first display isn't delayed.
    property var preview: ({ errors: [], warnings: [], effects: [] })
    function recomputePreview() {
        preview = editing ? homebrew.preview(editType, draft, editId) : ({ errors: [], warnings: [], effects: [] })
    }
    Timer { id: previewTimer; interval: 200; onTriggered: page.recomputePreview() }
    readonly property string kindLabel: ({ feat: "feat", feature: "feature", spell: "spell", item: "item", "class": "class", subclass: "subclass", race: "species", background: "background", condition: "condition", spellList: "spell list", monster: "monster", subrace: "subrace", "dnd5e.infusion": "infusion", "dnd5e.option": "class option" })[editType] || editType

    // an infusion, or an option for a class's list
    readonly property bool ownOption: editType === "dnd5e.infusion" || editType === "dnd5e.option"

    // looks a spell up for a spell grant, in the ruleset the thing is for
    function spellSearch(query, wanted) { return homebrew.findSpells(query, page.draft.rulesetId || "", wanted) }

    function open(type, id) {
        editType = type
        editId = id
        pendingFields = ({})   // a leftover pending edit from whatever was open before must not bleed into this draft
        saveProblem = ""
        imageProblem = ""      // nor a refused picture's message
        draft = id.length > 0 ? homebrew.draftFor(type, id) : homebrew.blankDraft(type)
        rulesetGameId = page.gameIdForRuleset(draft.rulesetId) || "dnd"
        returnRequest = null
        testLevel = firstTestLevel()
        editing = true
        activeStep = 0
        visitedSteps = ({ "0": true })
        Qt.callLater(() => { if (formFlick) formFlick.contentY = 0 })
        recomputePreview()   // immediate, not debounced: the first display of a freshly-opened draft shouldn't wait
        refreshTest()
        openedDraft = JSON.stringify(draft)
    }
    // what the draft was when it opened, so closing the window can ask before a changed one is lost (Main.qml)
    property string openedDraft: ""
    readonly property bool unsaved: editing && (Object.keys(pendingFields).length > 0 || JSON.stringify(draft) !== openedDraft)
    property string imageProblem: ""
    // a picture on every kind of record (photos plan): shown at once where a picture matters most, behind a Photo section elsewhere
    readonly property bool prominentPicture: ["race", "class", "monster", "item"].indexOf(editType) >= 0
    // a changed draft is not put aside unasked (audit of 2026-12-07, finding 15): the step runs at once, or after "Discard"
    AskDialog { id: discardAsk }
    function askFirst(step) {
        if (!unsaved) return step()
        discardAsk.openFor("“" + (draft.name || "This homebrew") + "” is not saved. Discard it and open another?", "Discard", step)
    }
    function startNew(type) { askFirst(() => open(type, "")) }
    function startEdit(type, id) { askFirst(() => open(type, id)) }
    // another page asked for a brand-new record of this type, prefilled (e.g. a subrace's parent species already
    // chosen); a save or a discard below hands control back to it via createdFor rather than just closing the wizard
    function createAndReturn(type, prefill, where) {
        askFirst(() => {
            open(type, "")
            if (prefill) draft = Object.assign({}, draft, prefill)
            // made for one choice (its id): offered wherever that choice's list is
            const asked = prefill && prefill.lists ? homebrew.optionLists().find(l => l.ids.indexOf(prefill.lists[0]) >= 0) : null
            if (asked) draft = Object.assign({}, draft, { lists: asked.ids })
            returnRequest = { type: type, where: where || "the character builder" }
        })
    }
    // "Start a homebrew copy of this" (Phase 5): a brand-new, prefilled draft like createAndReturn above, but with
    // no promise to return anywhere -- the Library is not mid-wizard, it's just handing off a starting point
    function createFromCopy(type, prefill) {
        askFirst(() => {
            open(type, "")
            if (prefill) draft = Object.assign({}, draft, prefill)
        })
    }
    // Same root cause and fix as LevelFeatures.qml/ChoiceList.qml/TraitAdvanced.qml: many of this page's own list
    // editors (skill picks, resource-upgrade tiers, weapon damage dice, subraces and their nested traits,
    // background features, ...) sit in a `Repeater` over a plain array read straight off `draft[key]`, and used to
    // call `setField` synchronously on every keystroke -- reassigning `draft` wholesale, which (since Repeater has
    // no per-item identity for a plain-array model) destroys and recreates every delegate in that list, including
    // whichever field currently has focus. Debounced the same way, with the same pending-aware read helper
    // (`currentField`) so two quick edits to the SAME key (e.g. two different rows of the same list) compose
    // instead of the second silently overwriting the first before it flushes.
    property var pendingFields: ({})
    function setField(key, value) {
        pendingFields = Object.assign({}, pendingFields, { [key]: value })
        setFieldTimer.restart()
    }
    // What `draft[key]` will be once any pending edit for it flushes -- read this, not `page.draft[key]` directly,
    // anywhere a list is read in order to compute its NEXT value (append/remove/replace an item); plain display
    // reads (showing the current value, not computing a new one from it) can keep reading `page.draft[key]`.
    function currentField(key) {
        return pendingFields.hasOwnProperty(key) ? pendingFields[key] : draft[key]
    }
    function flushPendingFields() {
        if (Object.keys(pendingFields).length === 0) return
        const next = Object.assign({}, draft, pendingFields)
        pendingFields = ({})
        draft = next
    }
    Timer { id: setFieldTimer; interval: 200; onTriggered: page.flushPendingFields() }
    // Source/Source link (H01): every builder but feat/feature (which already have their own flat source/sourceLink
    // strings) keeps this as a nested {name, link} object, the exact shape compileXFields already reads via
    // cleanOrigin(draft.origin.name, draft.origin.link) -- confirmed read at every one of those compile functions
    function setOrigin(key, value) {
        const o = Object.assign({}, page.draft.origin || {})
        o[key] = value
        page.setField("origin", o)
    }
    function toggleIn(key, id) {
        const current = (currentField(key) || []).slice()
        const i = current.indexOf(id)
        if (i >= 0) current.splice(i, 1)
        else current.push(id)
        setField(key, current)
    }
    function setAbi(ability, value) {
        const d = Object.assign({}, draft)
        d.abiBonuses = Object.assign({}, draft.abiBonuses || {})
        d.abiBonuses[ability] = value
        draft = d
    }
    // a species, subrace or background from a pack holds more than the form shows
    function keptNote(names) { return (names || []).length > 0 ? "Kept as they are: " + names.join(", ") + "." : "" }
    // a monster's traits and hit dice
    function setMonsterTraits(next) {
        const d = Object.assign({}, draft)
        d.traits = next
        d.keepOriginalMechanics = false
        draft = d
    }
    function setStat(ability, value) {
        const d = Object.assign({}, draft)
        d.stats = Object.assign({}, draft.stats || {})
        d.stats[ability] = value
        draft = d
    }
    // the effects of a condition: changing them replaces the mechanics a record imported from the phone app carried
    function setConditionTraits(next) {
        const d = Object.assign({}, draft)
        d.traits = next
        d.keepOriginalMechanics = false
        draft = d
    }
    function setTrait(next) {
        // changing the effect replaces the mechanics a record imported from the phone app carried
        const d = Object.assign({}, draft)
        d.trait = next
        d.keepOriginalMechanics = false
        draft = d
    }
    function save() {
        flushPendingFields()   // a not-yet-debounced edit must land before this reads `draft`, or it's silently lost
        const r = homebrew.save(editType, draft, editId)
        saveProblem = r.ok ? "" : ((r.errors || []).join(" ") || "Could not save.")
        if (r.ok) {
            editing = false
            const req = page.returnRequest
            page.returnRequest = null
            if (req) page.createdFor(req.type, r.id)
        }
    }

    // ── the live preview: the draft on a throwaway character of the chosen level ─────────────────────────────────────────
    property var testResult: ({ ok: false, rows: [], notes: [], errors: [], warnings: [] })
    property int testLevel: 1
    readonly property bool testable: editing && editType !== "spell" && editType !== "spellList" && editType !== "dnd5e.infusion"
    // a subclass starts at the first level it has features for; everything else at 1
    function firstTestLevel() {
        if (editType !== "subclass") return 1
        let lowest = 0
        for (const f of (draft.levelFeatures || [])) {
            const n = parseInt(f.level)
            if (n >= 1 && n <= page.maxLevel && (lowest === 0 || n < lowest)) lowest = n
        }
        return lowest > 0 ? lowest : 1
    }
    function refreshTest() {
        testResult = testable ? homebrew.test(editType, draft, editId, testLevel)
                              : ({ ok: false, rows: [], notes: [], errors: [], warnings: [] })
    }
    function setTestLevel(n) {
        testLevel = Math.max(1, Math.min(page.maxLevel, n))
        refreshTest()
    }
    // One handler for both debounced recomputes that react to `draft` changing -- QML does not allow two separate
    // `onDraftChanged:` signal handlers on the same object, so `previewTimer` (declared up with the `preview`
    // property) is restarted from here too, not from a second handler.
    onDraftChanged: { if (editing) refreshTimer.restart(); previewTimer.restart() }
    Timer { id: refreshTimer; interval: 160; onTriggered: page.refreshTest() }

    // "Armor Class: 10 → 12", "Resistance: fire", "New feature: Hardy" as the name, the value before and the value after
    function splitRow(text) {
        const arrow = text.indexOf(" → ")
        if (arrow >= 0) {
            const head = text.substring(0, arrow)
            const colon = head.lastIndexOf(": ")
            if (colon >= 0) return { name: head.substring(0, colon), before: head.substring(colon + 2), after: text.substring(arrow + 3), changed: true }
            return { name: head, before: "", after: text.substring(arrow + 3), changed: true }
        }
        const colon2 = text.indexOf(": ")
        if (colon2 >= 0) return { name: text.substring(0, colon2), before: "", after: text.substring(colon2 + 2), changed: false }
        return { name: text, before: "", after: "", changed: false }
    }

    // ── the steps on the left: each jumps to a part of the form ──────────────────────────────────────────────────────────
    property int activeStep: 0
    // a section that only exists for some drafts (cantrip upgrades for a cantrip, weapon and armor details for those categories)
    function appliesTo(item) {
        if (item === builder.spellUpgrades) return draft.level === 0
        if (item === builder.itemWeapon) return draft.category === "weapon"
        if (item === builder.itemArmor) return draft.category === "armor"
        return true
    }
    function stepList() {
        const s = [{ label: "Basics", item: builder.basicsAnchor }]
        if (editType === "feat") s.push({ label: "Effect", item: builder.featEffect }, { label: "Player choices", item: builder.featChoices })
        else if (editType === "feature") s.push({ label: "Effect", item: builder.featureEffect })
        else if (editType === "spell") s.push({ label: "Casting", item: builder.spellCasting }, { label: "Description", item: builder.spellDescription }, { label: "Cantrip upgrades", item: builder.spellUpgrades })
        else if (editType === "item") s.push({ label: "Description", item: builder.itemDescription }, { label: "Weapon", item: builder.itemWeapon }, { label: "Armor", item: builder.itemArmor }, { label: "Effect", item: builder.itemEffect })
        else if (editType === "class") s.push({ label: "Proficiencies", item: builder.classProfs }, { label: "As a second class", item: builder.classSecond }, { label: "Spellcasting", item: builder.classCasting }, { label: "Progression", item: builder.classProgression },
                                              { label: "Features by level", item: builder.classFeatures }, { label: "Player choices", item: builder.classChoices })
        else if (editType === "subclass") s.push({ label: "Features by level", item: builder.subFeatures }, { label: "Player choices", item: builder.subChoices })
        else if (editType === "race") s.push({ label: "Scores and senses", item: builder.raceScores }, { label: "Traits", item: builder.raceTraits }, { label: "Subraces", item: builder.raceSubraces },
                                             { label: "Player choices", item: builder.raceChoices })
        else if (editType === "subrace") s.push({ label: "Species", item: builder.srParent }, { label: "Scores", item: builder.srScores }, { label: "Traits", item: builder.srTraits }, { label: "Player choices", item: builder.srChoices })
        else if (editType === "monster") s.push({ label: "Stat block", item: builder.monStats }, { label: "Defenses", item: builder.monDefenses }, { label: "Traits and abilities", item: builder.monTraits })
        else if (editType === "spellList") s.push({ label: "About", item: builder.slAbout }, { label: "Spells", item: builder.slSpells })
        else if (ownOption) s.push({ label: editType === "dnd5e.infusion" ? "Details" : "Its list", item: builder.optOffered }, { label: "Effect", item: builder.optEffect })
        else if (editType === "condition") s.push({ label: "Description", item: builder.condDescription }, { label: "Effects", item: builder.condEffects })
        else if (editType === "background") s.push({ label: "Proficiencies", item: builder.bgSkills }, { label: "Features", item: builder.bgFeatures }, { label: "Player choices", item: builder.bgChoices })
        return s.filter(x => x.item && page.appliesTo(x.item))
    }
    readonly property var steps: editing ? stepList() : []
    readonly property Flickable formFlick: builder.formScroll.contentItem
    // the step shown: the form is one part at a time, so the person sees only what this step asks
    readonly property var currentStepItem: steps.length > 0 ? steps[Math.min(activeStep, steps.length - 1)].item : null
    readonly property bool lastStep: steps.length === 0 || activeStep >= steps.length - 1
    // ── what each step says about itself: visited and fine (a tick), something to fix (a red mark), or not looked at yet (its number) ──
    property var visitedSteps: ({})
    function markVisited(i) {
        if (visitedSteps[i]) return
        const next = Object.assign({}, visitedSteps)
        next[i] = true
        visitedSteps = next
    }
    onActiveStepChanged: if (editing) markVisited(activeStep)
    // which step a problem belongs to, from the words it uses; one that names nothing in particular belongs to the basics
    function errorItem(message) {
        // "name: required string" names its field before the colon: only that is matched, so a word inside the sentence ("string" holds "str") does
        // not send it to another step (found 2026-11-16); a message without a field is matched whole
        const whole = String(message).toLowerCase()
        const colon = whole.indexOf(":")
        const m = colon > 0 ? whole.substring(0, colon) : whole
        const has = re => re.test(m)
        switch (editType) {
        case "feat":
            if (has(/choice|pool|pick/)) return builder.featChoices
            if (has(/feature|effect|resource|grant|trait|spell/)) return builder.featEffect
            break
        case "feature":
            if (has(/feature|effect|resource|grant|trait|spell/)) return builder.featureEffect
            break
        case "spell":
            if (has(/casting|range|duration|component|school/)) return builder.spellCasting
            if (has(/upcast|higher|description/)) return builder.spellDescription
            if (has(/cantrip|upgrade/)) return builder.spellUpgrades
            break
        case "item":
            if (has(/weapon|damage|versatile|reach|range/)) return builder.itemWeapon
            if (has(/armor|ac\b|dexterity cap|strength/)) return builder.itemArmor
            if (has(/feature|effect|resource|grant|trait|spell/)) return builder.itemEffect
            if (has(/description/)) return builder.itemDescription
            break
        case "class":
            if (has(/saving|armor|weapon|proficien|skill/)) return builder.classProfs
            if (has(/multiclass|second class/)) return builder.classSecond
            if (has(/spellcast|caster|slot|cantrip|spell/)) return builder.classCasting
            if (has(/improvement|progression|asi|hit point/)) return builder.classProgression
            if (has(/choice|pool|pick/)) return builder.classChoices
            if (has(/feature|level|entries/)) return builder.classFeatures
            break
        case "subclass":
            if (has(/choice|pool|pick/)) return builder.subChoices
            if (has(/feature|level|entries/)) return builder.subFeatures
            break
        case "race":
            if (has(/ability|score|sense|speed|size/)) return builder.raceScores
            if (has(/subrace/)) return builder.raceSubraces
            if (has(/choice|pool|pick/)) return builder.raceChoices
            if (has(/trait|feature/)) return builder.raceTraits
            break
        case "subrace":
            if (has(/parent|species|race id/)) return builder.srParent
            if (has(/ability|score/)) return builder.srScores
            if (has(/choice|pool|pick/)) return builder.srChoices
            if (has(/trait|feature/)) return builder.srTraits
            break
        case "monster":
            if (has(/hit point|hp|armor|speed|ac\b/)) return builder.monDefenses
            if (has(/trait|action|feature|ability|attack/)) return builder.monTraits
            if (has(/\b(str|dex|con|int|wis|cha)\b|stat|score|\bcr\b|challenge|size|type/)) return builder.monStats
            break
        case "spellList":
            if (has(/spell/)) return builder.slSpells
            break
        case "condition":
            if (has(/effect|feature|resource|grant|trait/)) return builder.condEffects
            break
        case "dnd5e.infusion":
        case "dnd5e.option":
            if (/list|minimum level/i.test(message)) return builder.optOffered
            if (/limited-use|use counter/i.test(message)) return builder.optEffect
            break
        case "background":
            if (has(/skill|tool|language|proficien/)) return builder.bgSkills
            if (has(/choice|pool|pick/)) return builder.bgChoices
            if (has(/feature|trait/)) return builder.bgFeatures
            break
        }
        return builder.basicsAnchor
    }
    // how many problems each step holds, in the order of the steps
    readonly property var stepProblems: {
        const counts = steps.map(() => 0)
        const errors = (editing && preview.errors) ? preview.errors : []
        for (const message of errors) {
            const item = errorItem(message)
            let i = -1
            for (let k = 0; k < steps.length; ++k) if (steps[k].item === item) { i = k; break }
            counts[i < 0 ? 0 : i] += 1
        }
        return counts
    }
    function stepState(i) {
        if ((stepProblems[i] || 0) > 0) return "problem"
        return visitedSteps[i] ? "done" : "todo"
    }
    readonly property string currentStepLabel: steps.length > 0 ? steps[Math.min(activeStep, steps.length - 1)].label : ""
    function goStep(i) {
        activeStep = Math.max(0, Math.min(steps.length - 1, i))
        Qt.callLater(() => { if (formFlick) formFlick.contentY = 0 })
    }
    function scrollTo(item) {
        const y = item.mapToItem(builder.formColumn, 0, 0).y
        scrollAnim.stop()
        scrollAnim.to = Math.max(0, Math.min(y - 8, Math.max(0, formFlick.contentHeight - formFlick.height)))
        scrollAnim.start()
    }
    function updateActive() {
        let a = 0
        const line = formFlick.contentY + 40
        for (let i = 0; i < steps.length; ++i) {
            const y = steps[i].item.mapToItem(builder.formColumn, 0, 0).y
            if (y <= line) a = i
        }
        activeStep = a
    }
    NumberAnimation { id: scrollAnim; target: page.formFlick; property: "contentY"; duration: Theme.durationScroll; easing.type: Easing.OutCubic }

    Component.onCompleted: {
        if (debugNew.length > 0) startNew(debugNew)
        // screenshots: GRIMOIRE_DEBUG_OPEN=hbstep:<n> shows the n-th step (from 0) of the new thing
        if (debugOpen.indexOf("hbstep:") === 0) Qt.callLater(() => { goStep(parseInt(debugOpen.substring(7))) })
        // screenshots: GRIMOIRE_DEBUG_OPEN=effect opens the effect editor of a feat or an item
        if (debugOpen === "effect") { if (builder.featEffect.visible) builder.featEffect.open = true; else if (builder.itemEffect.visible) builder.itemEffect.open = true }
        if (debugPool) poolShot.start()
        if (debugImage.length > 0) imageShot.start()
        if (debugImport.length > 0) importShot.start()
    }
    Timer {
        id: importShot
        interval: 400
        onTriggered: {
            const parts = debugImport.split(";")
            if (parts.length > 1) {
                homebrew.reviewPackage("file:///" + parts[0])
                homebrew.confirmImport()
            }
            homebrew.reviewPackage("file:///" + parts[parts.length - 1])
        }
    }
    Timer {
        id: imageShot
        interval: 400
        onTriggered: {
            const picked = homebrew.pictureFrom("file:///" + debugImage)
            if (picked.ok) { page.setField("imageUri", picked.iconUri); page.setField("imageDetailUri", picked.detailUri) }
            else page.imageProblem = picked.error
            formFlick.contentY = 300
        }
    }
    Timer {
        id: poolShot
        interval: 400
        onTriggered: {
            const pool = homebrew.blankChoice("feature_pool")
            const tr = (name, desc, extra) => Object.assign(homebrew.blankTrait(name), { description: desc }, extra)
            pool.prompt = "Pick a combat style."
            pool.replaceTiming = "level_up"
            pool.options = [
                { trait: tr("Iron Skin", "Your skin hardens.", { effectKind: "ac_bonus", acBonusAmount: "1" }), minLevel: "" },
                { trait: tr("Keen Eyes", "You see in the dark.", { effectKind: "sense", senseType: "darkvision", senseRange: "60" }), minLevel: "5" },
                { trait: tr("Second Wind", "A quick breath.", { limitedUse: true, uses: "1" }), minLevel: "" }
            ]
            page.setField("pendingChoices", [pool])
            builder.poolList.openOption = "0:1"
            formFlick.contentY = Math.max(0, builder.poolList.mapToItem(builder.formColumn, 0, 0).y - 60)
        }
    }

    FileDialog {
        id: importDialog
        objectName: "importPackDialog"
        title: "Import homebrew from the phone app"
        nameFilters: ["Grimoire pack (*.grimoire-pack *.json)", "All files (*)"]
        onAccepted: homebrew.reviewPackage(selectedFile)
        onRejected: page.endImport()
    }
    ImportMonstersDialog {
        id: importMonstersDialog
        onDone: ids => {
            if (ids.length === 1) page.startEdit("monster", ids[0])   // one opens in the builder, to be looked over and changed
            else page.notice = "Added " + ids.length + " monsters."
        }
    }
    PackageBuilderDialog { id: packageBuilder; objectName: "packageBuilder"; homebrew: homebrew }
    CategoryDialog { id: categoryDialog; homebrew: homebrew; onDefined: id => page.notice = "Defined the category " + id + "." }
    InstalledPackagesDialog { id: installedPackagesDialog; homebrew: homebrew }
    PackDownloadDialog { id: packDownloadDialog; homebrew: homebrew }
    VersionHistoryDialog { id: versionHistoryDialog; objectName: "versionHistoryDialog"; homebrew: homebrew }

    // ═══ the hub: make something, and what was made ═════════════════════════════════════════════════════════════════════════
    // what each builder is for, grouped the way a person thinks of it
    readonly property var makeGroups: [
        { title: "For characters", items: [
            { t: "race", i: "\ud83e\udddd", l: "Species", d: "A playable species with its traits and bonuses." },
            { t: "subrace", i: "\ud83e\uddec", l: "Subrace", d: "A variant of a species with extra traits." },
            { t: "class", i: "\ud83c\udf93", l: "Class", d: "Hit die, proficiencies and the features of every level." },
            { t: "subclass", i: "\ud83c\udfad", l: "Subclass", d: "A specialisation a class picks at a set level." },
            { t: "background", i: "\ud83d\udcdc", l: "Background", d: "Skills, tools and a feature from the character's past." },
            { t: "feat", i: "\ud83c\udf1f", l: "Feat", d: "A talent to take in place of an ability score improvement." },
            { t: "feature", i: "\ud83c\udf40", l: "Feature", d: "Taken like a feat, with no prerequisite or choice." },
            { t: "dnd5e.option", i: "\ud83c\udfaf", l: "Class option", d: "One more maneuver, invocation or style in a class's own list." } ] },
        { title: "Spells and gear", items: [
            { t: "spell", i: "\u2728", l: "Spell", d: "A new spell with its casting details and text." },
            { t: "spellList", i: "\ud83d\udcd7", l: "Spell list", d: "The spells a class or a feature can draw from." },
            { t: "item", i: "\ud83e\uddf0", l: "Item", d: "Weapons, armor, wondrous items and gear, with their effects." },
            { t: "dnd5e.infusion", i: "\ud83d\udd27", l: "Infusion", d: "What a class that infuses items can put on one." } ] },
        { title: "For the table", items: [
            { t: "condition", i: "\ud83e\ude79", l: "Condition", d: "A status with its own effects, like poisoned." },
            { t: "monster", i: "\ud83d\udc09", l: "Monster", d: "A stat block you can add to a fight." },
            { t: "monster", i: "\ud83d\udccb", title: "Import monsters", d: "From a PDF, another tool's file or a pasted stat block." } ] },
        { title: "Campaign rules", items: [
            { t: "ruleProfile", i: "\ud83d\udcd0", l: "Rule Profile", d: "A saved set of house rules a character can follow." } ] }
    ]
    readonly property var typeIcons: ({ "race": "\ud83e\udddd", "subrace": "\ud83e\uddec", "class": "\ud83c\udf93", "subclass": "\ud83c\udfad", "background": "\ud83d\udcdc", "feat": "\ud83c\udf1f", "feature": "\ud83c\udf40", "dnd5e.option": "\ud83c\udfaf", "dnd5e.infusion": "\ud83d\udd27", "spell": "\u2728", "spellList": "\ud83d\udcd7", "item": "\ud83e\uddf0", "condition": "\ud83e\ude79", "monster": "\ud83d\udc09" })
    // common 5e tool/kit proficiencies (H07): a starting point for the tool-pick chips -- it stays free text, this
    // is a tap-to-fill suggestion list, not a closed catalog, matching src/content/traitCompiler.ts's own comment
    readonly property var commonTools: ["Thieves' Tools", "Herbalism Kit", "Alchemist's Supplies", "Smith's Tools",
        "Carpenter's Tools", "Mason's Tools", "Weaver's Tools", "Woodcarver's Tools", "Cook's Utensils", "Brewer's Supplies",
        "Calligrapher's Supplies", "Painter's Supplies", "Potter's Tools", "Leatherworker's Tools", "Navigator's Tools",
        "Cartographer's Tools", "Disguise Kit", "Forgery Kit", "Poisoner's Kit", "Vehicles (land)", "Vehicles (water)"]

    // the Game/Ruleset registry (H02): a REGISTRY of known rulesets, not an engine generalization -- ported directly
    // from src/content/rulesets.ts. Only dnd5e-2014/dnd5e-2024 have any real native content or engine support; the
    // rest exist purely so a homebrew record can be TAGGED with the ruleset it's written for (a metadata claim the
    // person is making, e.g. "this subclass is for Pathfinder 2e"), the same way mobile's own registry is described
    // as authoring breadth, not proof this app executes those systems.
    readonly property var games: Rulesets.games()
    readonly property var rulesets: Rulesets.all()
    function gameIdForRuleset(id) {
        for (const r of page.rulesets) if (r.id === id) return r.gameId
        return undefined
    }
    function rulesetKnown(id) {
        if (!id) return true
        for (const r of page.rulesets) if (r.id === id) return true
        return false
    }
    // which Game's ruleset chips are showing -- a UI-only starting point, reset whenever a draft is opened/created,
    // defaulting to D&D (every native builder's real content is D&D today, so there is no per-screen context to
    // infer a different default from, unlike mobile's defaultGameId prop)
    property string rulesetGameId: "dnd"
    function pickGame(gameId) {
        page.rulesetGameId = gameId
        // a ruleset picked under the old Game almost certainly doesn't belong to the new one -- reset to untagged
        // rather than leaving a stale, inconsistent pairing (mobile's own GameRulesetPicker does the same)
        page.setField("rulesetId", "")
    }
    property string deleteType: ""
    property string deleteId: ""
    property string deleteName: ""
    property var deleteAffected: []   // [{kind, name, items}]: who could no longer find it (CONTENT-REMOVE-001)

    DeleteHomebrewDialog { id: deletePopup; homebrew: homebrew; page: page }

    HomebrewHub {
        anchors.fill: parent
        categoryDialog: categoryDialog
        deletePopup: deletePopup
        homebrew: homebrew
        importDialog: importDialog
        importMonstersDialog: importMonstersDialog
        installedPackagesDialog: installedPackagesDialog
        packDownloadDialog: packDownloadDialog
        packageBuilder: packageBuilder
        page: page
        standaloneRuleProfiles: standaloneRuleProfiles
        versionHistoryDialog: versionHistoryDialog
    }

    // ═══ a record of a defined category: the form its schema describes ═════════════════════════════════════════════════════
    GenericRecordEditor {
        visible: page.genericOpen
        anchors.fill: parent
        form: genericForm
        onClosed: text => page.notice = text
    }

    // ═══ import review: what a pack holds, what it clashes with, and what to do about each ══════════════════════════════════
    HomebrewImportReview {
        anchors.fill: parent
        homebrew: homebrew
        page: page
    }

    // ═══ the builder: steps, form, live preview ════════════════════════════════════════════════════════════════════════════
    HomebrewBuilder {
        id: builder
        anchors.fill: parent
        homebrew: homebrew
        page: page
    }
}
