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
    readonly property string kindLabel: ({ feat: "feat", feature: "feature", spell: "spell", item: "item", "class": "class", subclass: "subclass", race: "species", background: "background", condition: "condition", spellList: "spell list", monster: "monster", subrace: "subrace" })[editType] || editType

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
    component DraftPicture: PictureField {
        objectName: "pictureField"
        Layout.fillWidth: true
        source: homebrew
        iconUri: page.draft.imageUri || ""
        recordName: page.draft.name || ""
        problem: page.imageProblem
        onFailed: error => page.imageProblem = error
        onPicked: (icon, detail) => { page.imageProblem = ""; page.setField("imageUri", icon); page.setField("imageDetailUri", detail) }
        onRemoved: { page.imageProblem = ""; page.setField("imageUri", ""); page.setField("imageDetailUri", "") }
    }
    function startNew(type) { open(type, "") }
    function startEdit(type, id) { open(type, id) }
    // another page asked for a brand-new record of this type, prefilled (e.g. a subrace's parent species already
    // chosen); a save or a discard below hands control back to it via createdFor rather than just closing the wizard
    function createAndReturn(type, prefill, where) {
        open(type, "")
        if (prefill) draft = Object.assign({}, draft, prefill)
        returnRequest = { type: type, where: where || "the character builder" }
    }
    // "Start a homebrew copy of this" (Phase 5): a brand-new, prefilled draft like createAndReturn above, but with
    // no promise to return anywhere -- the Library is not mid-wizard, it's just handing off a starting point
    function createFromCopy(type, prefill) {
        open(type, "")
        if (prefill) draft = Object.assign({}, draft, prefill)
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
    // a subrace's traits: changing them replaces the mechanics a record imported from the phone app carried
    function setSubraceTraits(next) {
        const d = Object.assign({}, draft)
        d.traits = next
        d.keepOriginalMechanics = false
        draft = d
    }
    function setAbi(ability, value) {
        const d = Object.assign({}, draft)
        d.abiBonuses = Object.assign({}, draft.abiBonuses || {})
        d.abiBonuses[ability] = value
        d.keepOriginalMechanics = false
        draft = d
    }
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
    readonly property bool testable: editing && editType !== "spell" && editType !== "spellList"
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
        if (item === spellUpgrades) return draft.level === 0
        if (item === itemWeapon) return draft.category === "weapon"
        if (item === itemArmor) return draft.category === "armor"
        return true
    }
    function stepList() {
        const s = [{ label: "Basics", item: basicsAnchor }]
        if (editType === "feat") s.push({ label: "Effect", item: featEffect }, { label: "Player choices", item: featChoices })
        else if (editType === "feature") s.push({ label: "Effect", item: featureEffect })
        else if (editType === "spell") s.push({ label: "Casting", item: spellCasting }, { label: "Description", item: spellDescription }, { label: "Cantrip upgrades", item: spellUpgrades })
        else if (editType === "item") s.push({ label: "Description", item: itemDescription }, { label: "Weapon", item: itemWeapon }, { label: "Armor", item: itemArmor }, { label: "Effect", item: itemEffect })
        else if (editType === "class") s.push({ label: "Proficiencies", item: classProfs }, { label: "As a second class", item: classSecond }, { label: "Spellcasting", item: classCasting }, { label: "Progression", item: classProgression },
                                              { label: "Features by level", item: classFeatures }, { label: "Player choices", item: classChoices })
        else if (editType === "subclass") s.push({ label: "Features by level", item: subFeatures }, { label: "Player choices", item: subChoices })
        else if (editType === "race") s.push({ label: "Scores and senses", item: raceScores }, { label: "Traits", item: raceTraits }, { label: "Subraces", item: raceSubraces },
                                             { label: "Player choices", item: raceChoices })
        else if (editType === "subrace") s.push({ label: "Species", item: srParent }, { label: "Scores", item: srScores }, { label: "Traits", item: srTraits }, { label: "Player choices", item: srChoices })
        else if (editType === "monster") s.push({ label: "Stat block", item: monStats }, { label: "Defenses", item: monDefenses }, { label: "Traits and abilities", item: monTraits })
        else if (editType === "spellList") s.push({ label: "About", item: slAbout }, { label: "Spells", item: slSpells })
        else if (editType === "condition") s.push({ label: "Description", item: condDescription }, { label: "Effects", item: condEffects })
        else if (editType === "background") s.push({ label: "Proficiencies", item: bgSkills }, { label: "Features", item: bgFeatures }, { label: "Player choices", item: bgChoices })
        return s.filter(x => x.item && page.appliesTo(x.item))
    }
    readonly property var steps: editing ? stepList() : []
    readonly property Flickable formFlick: formScroll.contentItem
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
            if (has(/choice|pool|pick/)) return featChoices
            if (has(/feature|effect|resource|grant|trait|spell/)) return featEffect
            break
        case "feature":
            if (has(/feature|effect|resource|grant|trait|spell/)) return featureEffect
            break
        case "spell":
            if (has(/casting|range|duration|component|school/)) return spellCasting
            if (has(/upcast|higher|description/)) return spellDescription
            if (has(/cantrip|upgrade/)) return spellUpgrades
            break
        case "item":
            if (has(/weapon|damage|versatile|reach|range/)) return itemWeapon
            if (has(/armor|ac\b|dexterity cap|strength/)) return itemArmor
            if (has(/feature|effect|resource|grant|trait|spell/)) return itemEffect
            if (has(/description/)) return itemDescription
            break
        case "class":
            if (has(/saving|armor|weapon|proficien|skill/)) return classProfs
            if (has(/multiclass|second class/)) return classSecond
            if (has(/spellcast|caster|slot|cantrip|spell/)) return classCasting
            if (has(/improvement|progression|asi|hit point/)) return classProgression
            if (has(/choice|pool|pick/)) return classChoices
            if (has(/feature|level|entries/)) return classFeatures
            break
        case "subclass":
            if (has(/choice|pool|pick/)) return subChoices
            if (has(/feature|level|entries/)) return subFeatures
            break
        case "race":
            if (has(/ability|score|sense|speed|size/)) return raceScores
            if (has(/subrace/)) return raceSubraces
            if (has(/choice|pool|pick/)) return raceChoices
            if (has(/trait|feature/)) return raceTraits
            break
        case "subrace":
            if (has(/parent|species|race id/)) return srParent
            if (has(/ability|score/)) return srScores
            if (has(/choice|pool|pick/)) return srChoices
            if (has(/trait|feature/)) return srTraits
            break
        case "monster":
            if (has(/hit point|hp|armor|speed|ac\b/)) return monDefenses
            if (has(/trait|action|feature|ability|attack/)) return monTraits
            if (has(/\b(str|dex|con|int|wis|cha)\b|stat|score|\bcr\b|challenge|size|type/)) return monStats
            break
        case "spellList":
            if (has(/spell/)) return slSpells
            break
        case "condition":
            if (has(/effect|feature|resource|grant|trait/)) return condEffects
            break
        case "background":
            if (has(/skill|tool|language|proficien/)) return bgSkills
            if (has(/choice|pool|pick/)) return bgChoices
            if (has(/feature|trait/)) return bgFeatures
            break
        }
        return basicsAnchor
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
        const y = item.mapToItem(formColumn, 0, 0).y
        scrollAnim.stop()
        scrollAnim.to = Math.max(0, Math.min(y - 8, Math.max(0, formFlick.contentHeight - formFlick.height)))
        scrollAnim.start()
    }
    function updateActive() {
        let a = 0
        const line = formFlick.contentY + 40
        for (let i = 0; i < steps.length; ++i) {
            const y = steps[i].item.mapToItem(formColumn, 0, 0).y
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
        if (debugOpen === "effect") { if (featEffect.visible) featEffect.open = true; else if (itemEffect.visible) itemEffect.open = true }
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
            poolList.openOption = "0:1"
            formFlick.contentY = Math.max(0, poolList.mapToItem(formColumn, 0, 0).y - 60)
        }
    }

    FileDialog {
        id: importDialog
        title: "Import homebrew from the phone app"
        nameFilters: ["Grimoire pack (*.grimoire-pack *.json)", "All files (*)"]
        onAccepted: homebrew.reviewPackage(selectedFile)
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
            { t: "feature", i: "\ud83c\udf40", l: "Feature", d: "A bare feature a player takes the same way as a feat, with no prerequisite or choice." } ] },
        { title: "Spells and gear", items: [
            { t: "spell", i: "\u2728", l: "Spell", d: "A new spell with its casting details and text." },
            { t: "spellList", i: "\ud83d\udcd7", l: "Spell list", d: "The spells a class or a feature can draw from." },
            { t: "item", i: "\ud83e\uddf0", l: "Item", d: "Weapons, armor, wondrous items and gear, with their effects." } ] },
        { title: "For the table", items: [
            { t: "condition", i: "\ud83e\ude79", l: "Condition", d: "A status with its own effects, like poisoned." },
            { t: "monster", i: "\ud83d\udc09", l: "Monster", d: "A stat block you can add to a fight." } ] },
        { title: "Campaign rules", items: [
            { t: "ruleProfile", i: "\ud83d\udcd0", l: "Rule Profile", d: "A saved set of house rules a character can follow." } ] }
    ]
    readonly property var typeIcons: ({ "race": "\ud83e\udddd", "subrace": "\ud83e\uddec", "class": "\ud83c\udf93", "subclass": "\ud83c\udfad", "background": "\ud83d\udcdc", "feat": "\ud83c\udf1f", "feature": "\ud83c\udf40", "spell": "\u2728", "spellList": "\ud83d\udcd7", "item": "\ud83e\uddf0", "condition": "\ud83e\ude79", "monster": "\ud83d\udc09" })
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

    C.Popup {
        id: deletePopup
        modal: true
        focus: true
        parent: C.Overlay.overlay
        anchors.centerIn: parent
        width: 440
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space6
            Text { Layout.fillWidth: true; text: "Delete " + page.deleteName + "?"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold; wrapMode: Text.Wrap }
            Label {
                Layout.fillWidth: true
                text: "It is removed from your homebrew. A character that already uses it keeps what it took, but it will not be offered again. Export a pack first if you want to keep a copy."
                color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
            Label {
                objectName: "deleteAffected"
                Layout.fillWidth: true
                visible: page.deleteAffected.length > 0
                text: {
                    const lines = []
                    for (let i = 0; i < page.deleteAffected.length; i++)
                        lines.push(page.deleteAffected[i].name + " (" + page.deleteAffected[i].kind + ") can no longer find: " + page.deleteAffected[i].items.join(", "))
                    return lines.join("\n")
                }
                color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                Item { Layout.fillWidth: true }
                PushButton { text: "Cancel"; onClicked: deletePopup.close() }
                PushButton {
                    text: "Delete"
                    background: Rectangle { radius: Theme.radiusLg; color: Theme.red }
                    contentItem: Text { text: parent.text; color: "white"; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.Medium; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: { homebrew.remove(page.deleteType, page.deleteId); deletePopup.close() }
                }
            }
        }
    }

    ColumnLayout {
        objectName: "homebrewHub"
        visible: !page.editing && !page.reviewing && !page.genericOpen
        anchors.fill: parent
        spacing: 0

        // title, and the two things done with whole packs
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 88
            color: "transparent"
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.space14
                anchors.rightMargin: Theme.space14
                spacing: Theme.space4
                ColumnLayout {
                    spacing: Theme.space2
                    Text { text: "Homebrew"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontDisplaySmall; font.weight: Font.DemiBold }
                    Label { text: "Make your own species, classes, spells, items and monsters. They sit alongside the official content."; color: Theme.muted; font.pixelSize: Theme.fontBodyLarge }
                }
                Item { Layout.fillWidth: true }
                PushButton { objectName: "defineCategory"; text: "Define a category…"; onClicked: categoryDialog.openNew() }
                PushButton { text: "Installed packages…"; onClicked: installedPackagesDialog.openDialog() }
                PushButton { objectName: "importPack"; text: "Import a pack…"; onClicked: importDialog.open() }
                PushButton { objectName: "getPack"; text: "Get a pack…"; onClicked: packDownloadDialog.openDialog() }
                PushButton { objectName: "exportPacks"; text: "Export…"; enabled: homebrew.total > 0; onClicked: packageBuilder.openDialog() }
            }
        }

        C.ScrollView {
            id: hubScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true
            C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

            ColumnLayout {
                x: Math.max(28, (hubScroll.availableWidth - width) / 2)
                width: Math.min(hubScroll.availableWidth - 56, 1120)
                spacing: Theme.space7

                Item { Layout.preferredHeight: 6 }

                Label {
                    visible: homebrew.message.length > 0
                    Layout.fillWidth: true
                    text: homebrew.message
                    color: Theme.gold; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
                Label {
                    objectName: "homebrewNotice"
                    visible: page.notice.length > 0
                    Layout.fillWidth: true
                    text: page.notice
                    color: Theme.gold; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
                Repeater {
                    model: homebrew.problems
                    delegate: Label {
                        required property string modelData
                        Layout.fillWidth: true
                        text: modelData
                        color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                }

                // what to make
                Repeater {
                    model: page.makeGroups
                    delegate: ColumnLayout {
                        id: group
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Theme.space4
                        Label { text: group.modelData.title.toUpperCase(); color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.topMargin: Theme.space3 }
                        Flow {
                            id: cards
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            readonly property int columns: Math.max(1, Math.floor((width + spacing) / (250 + spacing)))
                            readonly property real cardWidth: (width - (columns - 1) * spacing) / columns
                            Repeater {
                                model: group.modelData.items
                                delegate: Rectangle {
                                    id: card
                                    required property var modelData
                                    readonly property color accent: Theme.typeColor(modelData.t)
                                    readonly property int made: homebrew.counts[modelData.t] || 0
                                    width: cards.cardWidth
                                    height: 104
                                    radius: Theme.radius3xl
                                    color: Qt.rgba(card.accent.r, card.accent.g, card.accent.b, cardArea.containsMouse ? 0.22 : 0.11)
                                    border.color: Qt.rgba(card.accent.r, card.accent.g, card.accent.b, cardArea.containsMouse ? 0.95 : 0.5)
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.margins: Theme.space7
                                        spacing: Theme.space7
                                        Rectangle {
                                            Layout.preferredWidth: 52; Layout.preferredHeight: 52; radius: Theme.radius3xl
                                            color: Qt.rgba(card.accent.r, card.accent.g, card.accent.b, 0.28)
                                            Text { anchors.centerIn: parent; text: card.modelData.i; font.pixelSize: Theme.fontHeadlineLarge }
                                        }
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: Theme.space1
                                            RowLayout {
                                                Layout.fillWidth: true
                                                Text { Layout.fillWidth: true; text: "New " + card.modelData.l.toLowerCase(); color: card.accent; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitleSmall; font.weight: Font.DemiBold; elide: Text.ElideRight }
                                                Rectangle {
                                                    visible: card.made > 0
                                                    Layout.preferredHeight: 20; Layout.preferredWidth: madeText.implicitWidth + 14; radius: Theme.radiusFull
                                                    color: Qt.rgba(card.accent.r, card.accent.g, card.accent.b, 0.25)
                                                    Text { id: madeText; anchors.centerIn: parent; text: card.made; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold }
                                                }
                                            }
                                            Label { Layout.fillWidth: true; text: card.modelData.d; color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone; maximumLineCount: 2 }
                                        }
                                    }
                                    Tappable {
                                        id: cardArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        name: "New " + card.modelData.l.toLowerCase()
                                        description: card.modelData.d
                                        ringRadius: 14
                                        // a rule profile has its own complete dialog already (G03); it is not authored through this page's wizard
                                        onClicked: card.modelData.t === "ruleProfile" ? standaloneRuleProfiles.openDialog() : page.startNew(card.modelData.t)
                                    }
                                }
                            }
                        }
                    }
                }

                // kinds of content the person defined as data: one card each, all drawn the same way
                ColumnLayout {
                    visible: homebrew.categories.length > 0
                    Layout.fillWidth: true
                    spacing: Theme.space4
                    Label { text: "YOUR CATEGORIES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.topMargin: Theme.space3 }
                    Flow {
                        id: categoryCards
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        readonly property int columns: Math.max(1, Math.floor((width + spacing) / (250 + spacing)))
                        readonly property real cardWidth: (width - (columns - 1) * spacing) / columns
                        Repeater {
                            model: homebrew.categories
                            delegate: Rectangle {
                                id: categoryCard
                                required property var modelData
                                objectName: "newCategory:" + modelData.id
                                readonly property color accent: Theme.homebrew
                                width: categoryCards.cardWidth
                                height: 84
                                radius: Theme.radius3xl
                                color: Qt.rgba(accent.r, accent.g, accent.b, categoryArea.containsMouse ? 0.22 : 0.11)
                                border.color: Qt.rgba(accent.r, accent.g, accent.b, categoryArea.containsMouse ? 0.95 : 0.5)
                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: Theme.space7
                                    spacing: Theme.space1
                                    RowLayout {
                                        Layout.fillWidth: true
                                        Text { Layout.fillWidth: true; text: "New " + categoryCard.modelData.label.toLowerCase(); color: categoryCard.accent; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitleSmall; font.weight: Font.DemiBold; elide: Text.ElideRight }
                                        Rectangle {
                                            visible: categoryCard.modelData.count > 0
                                            Layout.preferredHeight: 20; Layout.preferredWidth: categoryCount.implicitWidth + 14; radius: Theme.radiusFull
                                            color: Qt.rgba(categoryCard.accent.r, categoryCard.accent.g, categoryCard.accent.b, 0.25)
                                            Text { id: categoryCount; anchors.centerIn: parent; text: categoryCard.modelData.count; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold }
                                        }
                                    }
                                    Label { Layout.fillWidth: true; text: categoryCard.modelData.id + " · " + categoryCard.modelData.fieldCount + " fields"; color: Theme.muted; font.pixelSize: Theme.fontBody }
                                }
                                Tappable {
                                    id: categoryArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    name: "New " + categoryCard.modelData.label.toLowerCase()
                                    ringRadius: 14
                                    onClicked: page.openGeneric(categoryCard.modelData.id, "")
                                }
                            }
                        }
                    }
                }

                // what was made
                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: Theme.space7
                    Label { text: "YOUR HOMEBREW"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Label { text: homebrew.total === 0 ? "" : String(homebrew.total); color: Theme.muted; font.pixelSize: Theme.fontLabel }
                    Item { Layout.fillWidth: true }
                }
                Chips {
                    visible: homebrew.total > 0
                    Layout.fillWidth: true
                    pills: true
                    options: {
                        const all = [{ id: "", label: "All (" + homebrew.total + ")" }]
                        const order = ["race", "subrace", "class", "subclass", "background", "feat", "feature", "spell", "spellList", "item", "condition", "monster"]
                        const names = { race: "Species", subrace: "Subraces", "class": "Classes", subclass: "Subclasses", background: "Backgrounds", feat: "Feats", feature: "Features",
                                        spell: "Spells", spellList: "Spell lists", item: "Items", condition: "Conditions", monster: "Monsters" }
                        for (const t of order) if ((homebrew.counts[t] || 0) > 0) all.push({ id: t, label: names[t] + " (" + homebrew.counts[t] + ")", color: Theme.typeColor(t) })
                        // categories the person defined, and the definitions themselves
                        for (const c of homebrew.categories) if (c.count > 0) all.push({ id: c.id, label: c.label + " (" + c.count + ")", color: Theme.homebrew })
                        if ((homebrew.counts["schema"] || 0) > 0) all.push({ id: "schema", label: "Category definitions (" + homebrew.counts["schema"] + ")", color: Theme.homebrew })
                        return all
                    }
                    value: homebrew.filter
                    onPicked: id => homebrew.filter = id
                }
                Rectangle {
                    visible: homebrew.total === 0
                    Layout.fillWidth: true
                    implicitHeight: 90
                    radius: Theme.radius2xl
                    color: "transparent"
                    border.color: Theme.border
                    Label {
                        anchors.fill: parent
                        anchors.margins: Theme.space9
                        verticalAlignment: Text.AlignVCenter
                        wrapMode: Text.Wrap; elide: Text.ElideNone
                        color: Theme.muted
                        text: "Nothing made yet. Pick one of the cards above to start, or import a pack someone shared with you."
                    }
                }

                Repeater {
                    model: homebrew.records
                    delegate: Rectangle {
                        id: row
                        required property var modelData
                        readonly property color accent: Theme.typeColor(modelData.type)
                        Layout.fillWidth: true
                        implicitHeight: 58
                        radius: Theme.radius2xl
                        color: Qt.rgba(row.accent.r, row.accent.g, row.accent.b, rowArea.containsMouse ? 0.14 : 0.07)
                        border.color: Qt.rgba(row.accent.r, row.accent.g, row.accent.b, 0.4)
                        objectName: "record:" + modelData.type + ":" + modelData.id
                        MouseArea { id: rowArea; objectName: "pointerOnly"; anchors.fill: parent; hoverEnabled: true; onDoubleClicked: if (row.modelData.editable) page.editRow(row.modelData) }   // a double-click shortcut; the row's Edit button is the keyboard's way
                        Rectangle { x: 0; y: 10; width: 4; height: parent.height - 20; radius: Theme.radiusFull; color: row.accent }
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.space10
                            anchors.rightMargin: Theme.space6
                            spacing: Theme.space7
                            Rectangle {
                                Layout.preferredWidth: 122
                                Layout.preferredHeight: 28
                                radius: Theme.radiusFull
                                color: Qt.rgba(row.accent.r, row.accent.g, row.accent.b, 0.18)
                                border.color: row.accent
                                Text { anchors.centerIn: parent; text: (page.typeIcons[row.modelData.type] || "") + "  " + row.modelData.typeLabel; color: row.accent; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                            }
                            Label { text: row.modelData.name; font.weight: Font.Medium; Layout.preferredWidth: 260 }
                            Label { text: row.modelData.summary; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge; Layout.fillWidth: true }
                            Rectangle {
                                Layout.preferredHeight: 24
                                Layout.preferredWidth: rulesetText.implicitWidth + 20
                                radius: Theme.radiusFull
                                color: Theme.surfaceHigh
                                border.color: Theme.border
                                Text { id: rulesetText; anchors.centerIn: parent; text: row.modelData.ruleset; color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                            }
                            PushButton { objectName: "edit:" + row.modelData.type + ":" + row.modelData.id; visible: row.modelData.editable; text: "Edit"; implicitHeight: 30; onClicked: page.editRow(row.modelData) }
                            PushButton {
                                text: "History…"; implicitHeight: 30
                                onClicked: versionHistoryDialog.openFor(row.modelData.type, row.modelData.id, row.modelData.name)
                            }
                            PushButton {
                                text: "Delete"; implicitHeight: 30
                                onClicked: {
                                    page.deleteType = row.modelData.type
                                    page.deleteId = row.modelData.id
                                    page.deleteName = row.modelData.name
                                    page.deleteAffected = homebrew.removalPreview(row.modelData.type, row.modelData.id).affected
                                    deletePopup.open()
                                }
                            }
                        }
                    }
                }

                Item { Layout.preferredHeight: 20 }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 28
            color: Theme.chrome
            Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.border }
            Label { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: Theme.space8
                    text: "Your homebrew is kept on this computer. Export it as a pack to share it or use it in the phone app."; color: Theme.dim; font.pixelSize: Theme.fontBody }
        }
    }

    // ═══ a record of a defined category: the form its schema describes ═════════════════════════════════════════════════════
    GenericRecordEditor {
        visible: page.genericOpen
        anchors.fill: parent
        form: genericForm
        onClosed: text => page.notice = text
    }

    // ═══ import review: what a pack holds, what it clashes with, and what to do about each ══════════════════════════════════
    ColumnLayout {
        objectName: "importReview"
        visible: page.reviewing
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 72
            color: "transparent"
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.space14
                anchors.rightMargin: Theme.space14
                spacing: Theme.space6
                ColumnLayout {
                    spacing: 0
                    Text { text: "Import homebrew"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineLarge; font.weight: Font.DemiBold }
                    Label { textFormat: Text.PlainText; text: "Nothing is saved until you confirm. " + (page.review.fileName || ""); color: Theme.dim; font.pixelSize: Theme.fontBody }
                }
                Item { Layout.fillWidth: true }
                PushButton { objectName: "importCancel"; text: "Cancel"; onClicked: homebrew.cancelImport() }
                PushButton {
                    visible: (page.review.blocking || []).length === 0 && !!page.review.needsAcknowledgement
                    text: "Replace what is in use"
                    onClicked: homebrew.acknowledgeImportInUse(true)
                }
                PushButton {
                    objectName: "importConfirm"
                    visible: (page.review.blocking || []).length === 0
                    primary: true
                    text: page.review.toSave > 0 ? "Import " + page.review.toSave + (page.review.toSave === 1 ? " item" : " items") : "Nothing to import"
                    enabled: page.review.toSave > 0 && !page.review.needsAcknowledgement
                    onClicked: homebrew.confirmImport()
                }
            }
        }

        C.ScrollView {
            id: reviewScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true
            C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

            ColumnLayout {
                width: Math.min(reviewScroll.availableWidth, 900)
                x: 0
                spacing: Theme.space8

                Item { Layout.preferredHeight: 2 }

                // what the last confirmation said when it did not commit (the library changed underneath, a save failed, ...)
                Label {
                    visible: (page.review.note || "").length > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space14
                    Layout.rightMargin: Theme.space14
                    textFormat: Text.PlainText; text: page.review.note || ""
                    color: Theme.gold; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                }

                // a pack of this id is installed already: update it, or keep both
                ColumnLayout {
                    objectName: "updateChoice"
                    visible: (page.review.blocking || []).length === 0 && !!(page.review.update && page.review.update.available)
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space14
                    Layout.rightMargin: Theme.space14
                    spacing: Theme.space3
                    Label {
                        Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone; textFormat: Text.PlainText; color: Theme.gold; font.pixelSize: Theme.fontBodyLarge
                        text: !page.review.update ? "" : "This pack is installed already (version " + page.review.update.installedVersion + "); this file is version " + page.review.update.incomingVersion
                              + (page.review.update.newer ? ", which is newer." : ".")
                    }
                    Label {
                        visible: !!page.review.update && (page.review.update.dropped || []).length > 0
                        Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone; textFormat: Text.PlainText; color: Theme.dim; font.pixelSize: Theme.fontBody
                        text: !page.review.update ? "" : "The installed version also has " + (page.review.update.dropped || []).join(", ") + ", which this one does not: they stay where they are."
                    }
                    Label {
                        objectName: "updateAuthorWarning"
                        visible: !!page.review.update && page.review.update.sameAuthor === false
                        Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone; textFormat: Text.PlainText; color: Theme.red; font.pixelSize: Theme.fontBody
                        text: !page.review.update ? "" : "The installed pack is by \u201c" + page.review.update.installedAuthor + "\u201d and this file says it is by \u201c" + page.review.update.incomingAuthor + "\u201d. Only update it if it is the same publisher's."
                    }
                    RowLayout {
                        spacing: Theme.space4
                        PushButton { objectName: "updatePack"; text: "Update it"; primary: !page.review.update || page.review.update.sameAuthor !== false; onClicked: homebrew.chooseUpdate("update") }
                        PushButton { objectName: "keepBothPacks"; text: "Keep both"; onClicked: homebrew.chooseUpdate("copy") }
                    }
                    Label { Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Theme.dim; font.pixelSize: Theme.fontBody; text: "Update replaces the records this pack owns; your own and other packs' stay. Keep both adds this one as copies. Nothing is saved until you import." }
                }

                // the file cannot be imported at all
                ColumnLayout {
                    visible: (page.review.blocking || []).length > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space14
                    Layout.rightMargin: Theme.space14
                    spacing: Theme.space3
                    Label { text: "THIS FILE CAN'T BE IMPORTED"; color: Theme.red; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Repeater {
                        model: page.review.blocking || []
                        delegate: Label {
                            required property string modelData
                            Layout.fillWidth: true
                            textFormat: Text.PlainText; text: modelData
                            color: Theme.text; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        text: "Nothing was changed. Fix the file, or export it again from the app that made it."
                        color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                }

                // the package itself
                ColumnLayout {
                    visible: (page.review.blocking || []).length === 0
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space14
                    Layout.rightMargin: Theme.space14
                    spacing: Theme.space2
                    Text { textFormat: Text.PlainText; text: page.review.name || ""; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold; Layout.fillWidth: true; elide: Text.ElideRight }
                    Label { visible: (page.review.version || "").length > 0; textFormat: Text.PlainText; text: "Version " + page.review.version; color: Theme.dim; font.pixelSize: Theme.fontBody }
                    Label { visible: (page.review.author || "").length > 0; textFormat: Text.PlainText; text: "By " + page.review.author; color: Theme.dim; font.pixelSize: Theme.fontBody }
                    Label {
                        visible: (page.review.description || "").length > 0
                        Layout.fillWidth: true; textFormat: Text.PlainText; text: page.review.description
                        color: Theme.text; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                    Label { visible: (page.review.rulesets || []).length > 0; text: "Rulesets: " + (page.review.rulesets || []).join(", "); color: Theme.dim; font.pixelSize: Theme.fontBody }
                    Label {
                        visible: page.review.charactersInFile > 0
                        Layout.fillWidth: true
                        text: "This file also holds " + page.review.charactersInFile + " character" + (page.review.charactersInFile === 1 ? "" : "s")
                              + ". They are not imported here; use Characters to open them."
                        color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                    Label {
                        objectName: "reviewPictureWarning"
                        visible: (page.review.pictureWarning || "").length > 0
                        Layout.fillWidth: true
                        text: page.review.pictureWarning || ""
                        textFormat: Text.PlainText
                        color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                }

                // warnings: they do not stop the import
                ColumnLayout {
                    visible: (page.review.blocking || []).length === 0 && (page.review.issues || []).length > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space14
                    Layout.rightMargin: Theme.space14
                    spacing: Theme.space3
                    Label { text: "WORTH KNOWING"; color: Theme.gold; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Repeater {
                        model: page.review.issues || []
                        delegate: Label {
                            required property string modelData
                            Layout.fillWidth: true
                            textFormat: Text.PlainText; text: modelData
                            color: Theme.text; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                        }
                    }
                }

                // what is in it
                ColumnLayout {
                    visible: (page.review.blocking || []).length === 0
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space14
                    Layout.rightMargin: Theme.space14
                    spacing: Theme.space3
                    Label { text: "CONTENT (" + (page.review.total || 0) + ")"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Repeater {
                        model: page.review.content || []
                        delegate: ColumnLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: Theme.space1
                            Label { text: modelData.label; font.weight: Font.Medium }
                            Label {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText; text: modelData.names.join(", ")
                                color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                            }
                        }
                    }
                    Label { visible: (page.review.dependencies || []).length > 0; text: "INCLUDED AUTOMATICALLY, BECAUSE SOMETHING ABOVE NEEDS IT"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.topMargin: Theme.space3 }
                    Repeater {
                        model: page.review.dependencies || []
                        delegate: ColumnLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: Theme.space1
                            Label { text: modelData.label; font.weight: Font.Medium }
                            Label {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText; text: modelData.names.join(", ")
                                color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                            }
                        }
                    }
                }

                // already here, no different: skipped without a choice
                ColumnLayout {
                    visible: (page.review.blocking || []).length === 0 && (page.review.identical || []).length > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space14
                    Layout.rightMargin: Theme.space14
                    spacing: Theme.space2
                    Label { text: "ALREADY HERE, IDENTICAL (" + (page.review.identical || []).length + ")"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Label {
                        Layout.fillWidth: true
                        text: "These are on this computer with no differences, so they are skipped. No choice needed."
                        color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                    Repeater {
                        model: page.review.identical || []
                        delegate: Label { required property var modelData; textFormat: Text.PlainText; text: modelData.name + "  \u00b7  " + modelData.typeLabel; font.pixelSize: Theme.fontBodyLarge }
                    }
                }

                // already here, and different: the person decides
                ColumnLayout {
                    visible: (page.review.blocking || []).length === 0 && (page.review.conflicts || []).length > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space14
                    Layout.rightMargin: Theme.space14
                    spacing: Theme.space4
                    Label { text: "ALREADY HERE, AND DIFFERENT (" + (page.review.conflicts || []).length + ")"; color: Theme.gold; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Label {
                        Layout.fillWidth: true
                        text: "Each of these is on this computer already. Nothing is overwritten unless you choose Replace. A copy is saved under a new name and everything in this file that refers to it follows the copy."
                        color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                    RowLayout {
                        spacing: Theme.space4
                        Label { text: "Do this for all:"; color: Theme.dim; font.pixelSize: Theme.fontBody }
                        PushButton { text: "Keep mine"; implicitHeight: 28; onClicked: homebrew.setImportChoiceForAll("keep_local") }
                        PushButton { text: "Replace"; implicitHeight: 28; onClicked: homebrew.setImportChoiceForAll("replace") }
                        PushButton { text: "Import as copies"; implicitHeight: 28; onClicked: homebrew.setImportChoiceForAll("copy") }
                    }
                    Repeater {
                        model: page.review.conflicts || []
                        delegate: Rectangle {
                            id: conflictCard
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: conflictColumn.implicitHeight + 24
                            radius: Theme.radiusXl
                            color: Theme.surfaceHigh
                            border.color: Theme.border
                            ColumnLayout {
                                id: conflictColumn
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: Theme.space6
                                spacing: Theme.space3
                                Label { text: conflictCard.modelData.id + "  \u00b7  " + conflictCard.modelData.typeLabel; font.weight: Font.Medium }
                                Label {
                                    Layout.fillWidth: true
                                    textFormat: Text.PlainText; text: "On this computer: \u201c" + conflictCard.modelData.localName + "\u201d.  In the file: \u201c" + conflictCard.modelData.incomingName + "\u201d."
                                    color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                                Chips {
                                    options: [{ id: "keep_local", label: "Keep mine" }, { id: "replace", label: "Replace with the file's" }, { id: "copy", label: "Import as a copy" }]
                                    value: conflictCard.modelData.choice
                                    onPicked: id => homebrew.setImportChoice(conflictCard.modelData.key, id)
                                }
                                Label {
                                    visible: (conflictCard.modelData.usedBy || []).length > 0
                                    Layout.fillWidth: true
                                    text: "In use by " + (conflictCard.modelData.usedBy || []).join(", ") + ". They keep what they already have; what they gain from here on comes from the replacement."
                                    color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                            }
                        }
                    }
                }

                Item { Layout.preferredHeight: 24 }
            }
        }
    }

    // ═══ the builder: steps, form, live preview ════════════════════════════════════════════════════════════════════════════
    ColumnLayout {
        visible: page.editing
        anchors.fill: parent
        spacing: 0

        // title, what is wrong, save
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 72
            color: "transparent"
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.space14
                anchors.rightMargin: Theme.space14
                spacing: Theme.space6
                Rectangle {
                    Layout.preferredWidth: kindBadge.implicitWidth + 22
                    Layout.preferredHeight: 26
                    radius: Theme.radiusFull
                    color: Qt.rgba(Theme.typeColor(page.editType).r, Theme.typeColor(page.editType).g, Theme.typeColor(page.editType).b, 0.16)
                    border.color: Theme.typeColor(page.editType)
                    Text { id: kindBadge; anchors.centerIn: parent; text: (page.typeIcons[page.editType] || "") + "  " + page.kindLabel; color: Theme.typeColor(page.editType); font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                }
                ColumnLayout {
                    spacing: Theme.space2
                    Text {
                        text: (page.draft.name || "").trim().length > 0 ? page.draft.name.trim() : "New " + page.kindLabel
                        color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineLarge; font.weight: Font.DemiBold
                    }
                    Label { text: page.describeKind(page.editType); color: Theme.muted; font.pixelSize: Theme.fontBodyLarge }
                }
                Item { Layout.fillWidth: true }
                Rectangle {
                    id: statusChip
                    readonly property int problems: page.preview.errors.length
                    Layout.preferredHeight: 30
                    Layout.preferredWidth: statusRow.implicitWidth + 24
                    radius: Theme.radiusFull
                    color: Theme.surfaceHigh
                    border.color: Theme.border
                    RowLayout {
                        id: statusRow
                        anchors.centerIn: parent
                        spacing: Theme.space4
                        Rectangle { Layout.preferredWidth: 8; Layout.preferredHeight: 8; radius: Theme.radiusFull; color: statusChip.problems === 0 ? Theme.green : Theme.red }
                        Text {
                            text: statusChip.problems === 0 ? "No problems found" : statusChip.problems + (statusChip.problems === 1 ? " problem to fix" : " problems to fix")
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
                    Label { text: "STEPS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.leftMargin: Theme.space5; Layout.bottomMargin: Theme.space4 }
                    Repeater {
                        model: page.steps
                        delegate: Rectangle {
                            id: stepRow
                            required property var modelData
                            required property int index
                            readonly property bool on: index === page.activeStep
                            readonly property string state: page.stepState(index)
                            Layout.fillWidth: true
                            Layout.preferredHeight: 34
                            radius: Theme.radiusLg
                            color: on ? Theme.surfaceHigh : (stepArea.containsMouse ? Qt.rgba(1, 1, 1, 0.03) : "transparent")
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
                                        anchors.centerIn: parent
                                        text: stepRow.state === "done" ? "\u2713" : (stepRow.state === "problem" ? "!" : stepRow.index + 1)
                                        color: stepRow.state === "done" ? Theme.greenInk : (stepRow.state === "problem" ? Theme.redInk : (stepRow.on ? Theme.gold : Theme.dim))
                                        font.family: Theme.fontUi; font.weight: Font.Bold; font.pixelSize: Theme.fontLabel
                                    }
                                }
                                Text { text: stepRow.modelData.label; color: stepRow.on ? Theme.text : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; Layout.fillWidth: true; elide: Text.ElideRight }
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

                        ColumnLayout {
                            visible: page.currentStepItem === basicsAnchor
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space10
                            FieldText { id: basicsAnchor; Layout.fillWidth: true; label: "Name *"; text: page.draft.name || ""; onEdited: v => page.setField("name", v) }
                        }
                        DraftPicture { visible: page.prominentPicture }
                        // the Game/Ruleset registry picker (H02): a homebrew record's ruleset is a metadata TAG, not
                        // an engine claim -- see the `rulesets`/`games` property comments above
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space3
                            Label {
                                visible: !page.rulesetKnown(page.draft.rulesetId)
                                Layout.fillWidth: true
                                text: "This content's ruleset (\"" + page.draft.rulesetId + "\") isn't in the registry — preserved as-is. Pick a new one below to replace it, or leave it alone to keep editing in degraded mode."
                                color: Theme.gold; font.pixelSize: Theme.fontLabel; font.italic: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                            }
                            Label { text: "GAME"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            Chips {
                                Layout.fillWidth: true
                                pills: true
                                options: page.games
                                value: page.rulesetGameId
                                onPicked: id => page.pickGame(id)
                            }
                            Label { text: "RULESET"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            Chips {
                                Layout.fillWidth: true
                                pills: true
                                options: [{ id: "", label: "Generic / Untagged" }].concat(page.rulesets.filter(r => r.gameId === page.rulesetGameId))
                                value: page.draft.rulesetId || ""
                                onPicked: id => page.setField("rulesetId", id)
                            }
                        }
                        ColumnLayout {
                            id: photoBlock
                            visible: !page.prominentPicture
                            Layout.fillWidth: true
                            spacing: Theme.space4
                            property bool open: false
                            readonly property string chosenText: (page.draft.imageUri || "").indexOf("data:image/") === 0 ? " (one chosen)" : " (optional)"
                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 36
                                radius: Theme.radiusLg
                                color: Theme.surface
                                border.color: photoBlock.open ? Theme.gold : Theme.border
                                Label {
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.left: parent.left
                                    anchors.leftMargin: Theme.space6
                                    text: (photoBlock.open ? "\u25BE " : "\u25B8 ") + "Photo" + photoBlock.chosenText
                                    color: photoBlock.open ? Theme.gold : Theme.muted
                                }
                                Tappable { objectName: "photoSection"; anchors.fill: parent; name: "Photo" + photoBlock.chosenText; checkable: true; checked: photoBlock.open; onClicked: photoBlock.open = !photoBlock.open }
                            }
                            DraftPicture { visible: photoBlock.open }
                        }
                        }

                    // ── feat ────────────────────────────────────────────────────────────────────────────────────────────
                    ColumnLayout {
                        visible: page.editType === "feat"
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        ColumnLayout {
                            visible: page.currentStepItem === basicsAnchor
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        FieldText { Layout.fillWidth: true; label: "Prerequisite (optional)"; placeholder: "Strength 13 or higher"; text: page.draft.prerequisite || ""; onEdited: v => page.setField("prerequisite", v) }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            FieldText { Layout.fillWidth: true; label: "Source"; text: page.draft.source || ""; onEdited: v => page.setField("source", v) }
                            FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: page.draft.sourceLink || ""; onEdited: v => page.setField("sourceLink", v) }
                        }
                        FieldText { Layout.fillWidth: true; multiline: true; label: "Description *"; text: page.draft.description || ""; onEdited: v => page.setField("description", v) }
                        Label { visible: !!page.draft.keepOriginalMechanics; text: "This feat's mechanics came from a saved record and are kept unless you change the effect below."
                                color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === featEffect
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        EffectCard {
                            id: featEffect
                            open: true
                            hint: "Always on, for the character who takes the feat."
                            summary: page.effectSentence
                            tint: Theme.feats
                            TraitEditor { Layout.fillWidth: true; showHeading: false; rulesetId: page.draft.rulesetId || ""; trait: page.draft.trait || ({}); allowLeveledGrants: false; searchSpells: page.spellSearch; onEdited: next => page.setTrait(next) }
                        }
                        }

                        ColumnLayout {
                            visible: page.currentStepItem === featChoices
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        // an ability the player chooses
                        Label { id: featChoices; text: "ABILITY SCORE CHOICE"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips {
                            options: [{ id: "off", label: "None" }, { id: "on", label: "Raises one ability the player picks" }]
                            value: page.draft.abilityChoice ? "on" : "off"
                            onPicked: id => page.setField("abilityChoice", id === "on" ? { options: ["str"], amount: "1", grantsSaveProficiency: false } : null)
                        }
                        ColumnLayout {
                            visible: !!page.draft.abilityChoice
                            Layout.fillWidth: true
                            spacing: Theme.space4
                            Chips {
                                Layout.fillWidth: true
                                multi: true
                                options: page.abilities
                                value: page.draft.abilityChoice ? page.draft.abilityChoice.options : []
                                onPicked: id => {
                                    const a = Object.assign({}, page.draft.abilityChoice)
                                    const list = (a.options || []).slice()
                                    const i = list.indexOf(id)
                                    if (i >= 0) list.splice(i, 1)
                                    else list.push(id)
                                    a.options = list
                                    page.setField("abilityChoice", a)
                                }
                            }
                            RowLayout {
                                spacing: Theme.space6
                                FieldText {
                                    Layout.preferredWidth: 100; label: "Amount"
                                    text: page.draft.abilityChoice ? page.draft.abilityChoice.amount : ""
                                    onEdited: v => { const a = Object.assign({}, page.draft.abilityChoice); a.amount = v; page.setField("abilityChoice", a) }
                                }
                                Chips {
                                    options: [{ id: "no", label: "Saves unchanged" }, { id: "yes", label: "Also grants that saving throw" }]
                                    value: page.draft.abilityChoice && page.draft.abilityChoice.grantsSaveProficiency ? "yes" : "no"
                                    onPicked: id => { const a = Object.assign({}, page.draft.abilityChoice); a.grantsSaveProficiency = id === "yes"; page.setField("abilityChoice", a) }
                                }
                            }
                        }

                        // skills the player chooses
                        Label { text: "SKILL PICKS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Repeater {
                            model: page.currentField("skillPicks") || []
                            delegate: RowLayout {
                                id: pickRow
                                required property var modelData
                                required property int index
                                Layout.fillWidth: true
                                spacing: Theme.space5
                                Chips {
                                    options: [{ id: "proficiency", label: "Proficiency" }, { id: "expertise", label: "Expertise" }]
                                    value: pickRow.modelData.mode
                                    onPicked: id => { const l = (page.currentField("skillPicks") || []).slice(); l[pickRow.index] = Object.assign({}, l[pickRow.index], { mode: id }); page.setField("skillPicks", l) }
                                }
                                Chips {
                                    options: [{ id: "any", label: "Any skill" }, { id: "proficient", label: "One you have" }]
                                    value: pickRow.modelData.from
                                    onPicked: id => { const l = (page.currentField("skillPicks") || []).slice(); l[pickRow.index] = Object.assign({}, l[pickRow.index], { from: id }); page.setField("skillPicks", l) }
                                }
                                Item { Layout.fillWidth: true }
                                PushButton { text: "Remove"; implicitHeight: 28; onClicked: { const l = (page.currentField("skillPicks") || []).slice(); l.splice(pickRow.index, 1); page.setField("skillPicks", l) } }
                            }
                        }
                        PushButton {
                            text: "Add a skill pick"
                            onClicked: {
                                const l = (page.currentField("skillPicks") || []).slice()
                                l.push({ id: "pick_" + (l.length + 1), label: "Choose a skill", mode: "proficiency", from: "any" })
                                page.setField("skillPicks", l)
                            }
                        }

                        Label { text: "CHOICES THE PLAYER MAKES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        ChoiceList {
                            maxLevel: page.maxLevel
                            id: poolList
                            Layout.fillWidth: true
                            withLevel: false
                            choices: page.draft.pendingChoices || []
                            blankChoice: (kind) => { return homebrew.blankChoice(kind) }
                            errorsFor: (d) => { return homebrew.choiceErrors(d) }
                            optionsFor: (kind) => { return homebrew.choiceOptions(kind) }
                            categoriesFor: (kind) => { return homebrew.choiceCategories(kind) }
                            blankTrait: (name) => { return homebrew.blankTrait(name) }
                            onEdited: next => page.setField("pendingChoices", next)
                        }
                        }
                    }

                    // ── feature (G19): a standalone Feature, a bare custom feat with no prerequisite/ability/skill choice ──
                    ColumnLayout {
                        visible: page.editType === "feature"
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        ColumnLayout {
                            visible: page.currentStepItem === basicsAnchor
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            FieldText { Layout.fillWidth: true; label: "Source"; text: page.draft.source || ""; onEdited: v => page.setField("source", v) }
                            FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: page.draft.sourceLink || ""; onEdited: v => page.setField("sourceLink", v) }
                        }
                        FieldText { Layout.fillWidth: true; multiline: true; label: "Description *"; text: page.draft.description || ""; onEdited: v => page.setField("description", v) }
                        Label { text: "A player chooses this the same way as a real feat, when they take an ability score improvement."
                                color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === featureEffect
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        EffectCard {
                            id: featureEffect
                            open: true
                            hint: "Always on, for the character who takes this feature."
                            summary: page.effectSentence
                            tint: Theme.feats
                            TraitEditor { Layout.fillWidth: true; showHeading: false; rulesetId: page.draft.rulesetId || ""; trait: page.draft.trait || ({}); allowLeveledGrants: false; searchSpells: page.spellSearch; onEdited: next => page.setTrait(next) }
                        }
                        }
                    }

                    // ── spell ───────────────────────────────────────────────────────────────────────────────────────────
                    ColumnLayout {
                        visible: page.editType === "spell"
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        ColumnLayout {
                            visible: page.currentStepItem === basicsAnchor
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { text: "LEVEL"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips {
                            Layout.fillWidth: true
                            options: [{ id: "0", label: "Cantrip" }, { id: "1", label: "1" }, { id: "2", label: "2" }, { id: "3", label: "3" }, { id: "4", label: "4" },
                                      { id: "5", label: "5" }, { id: "6", label: "6" }, { id: "7", label: "7" }, { id: "8", label: "8" }, { id: "9", label: "9" }]
                            value: String(page.draft.level === undefined ? 0 : page.draft.level)
                            onPicked: id => page.setField("level", parseInt(id))
                        }
                        Label { text: "SCHOOL"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips {
                            Layout.fillWidth: true
                            options: ["Abjuration", "Conjuration", "Divination", "Enchantment", "Evocation", "Illusion", "Necromancy", "Transmutation"]
                            value: page.draft.school || ""
                            onPicked: id => page.setField("school", id)
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            FieldText { Layout.fillWidth: true; label: "Source"; text: (page.draft.origin && page.draft.origin.name) || ""; onEdited: v => page.setOrigin("name", v) }
                            FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: (page.draft.origin && page.draft.origin.link) || ""; onEdited: v => page.setOrigin("link", v) }
                        }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === spellCasting
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            FieldText { id: spellCasting; Layout.fillWidth: true; label: "Casting time *"; text: page.draft.castingTime || ""; onEdited: v => page.setField("castingTime", v) }
                            FieldText { Layout.fillWidth: true; label: "Range *"; text: page.draft.range || ""; onEdited: v => page.setField("range", v) }
                            FieldText { Layout.fillWidth: true; label: "Duration *"; text: page.draft.duration || ""; onEdited: v => page.setField("duration", v) }
                        }
                        Label { text: "COMPONENTS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips {
                            multi: true
                            options: [{ id: "V", label: "Verbal" }, { id: "S", label: "Somatic" }, { id: "M", label: "Material" }]
                            value: page.draft.components || []
                            onPicked: id => page.toggleIn("components", id)
                        }
                        Chips {
                            multi: true
                            options: [{ id: "concentration", label: "Concentration" }, { id: "ritual", label: "Ritual" }]
                            value: [page.draft.concentration ? "concentration" : "", page.draft.ritual ? "ritual" : ""]
                            onPicked: id => page.setField(id, !page.draft[id])
                        }
                        Label { text: "KIND"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips {
                            Layout.fillWidth: true
                            multi: true
                            options: ["Damage", "Buff", "Debuff", "Healing", "Control", "Utility", "Summoning"]
                            value: page.draft.spellTypes || []
                            onPicked: id => page.toggleIn("spellTypes", id)
                        }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === spellDescription
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        FieldText { id: spellDescription; Layout.fillWidth: true; multiline: true; label: "Description *"; text: page.draft.description || ""; onEdited: v => page.setField("description", v) }
                        FieldText { Layout.fillWidth: true; multiline: true; label: "At higher levels (optional)"; text: page.draft.upcast || ""; onEdited: v => page.setField("upcast", v) }
                        }

                        ColumnLayout {
                            visible: page.currentStepItem === spellUpgrades
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        ColumnLayout {
                            visible: page.draft.level === 0
                            Layout.fillWidth: true
                            spacing: Theme.space4
                            Label { id: spellUpgrades; text: "CANTRIP UPGRADES BY CHARACTER LEVEL"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            Repeater {
                                model: page.currentField("tiers") || []
                                delegate: RowLayout {
                                    id: tierRow
                                    required property var modelData
                                    required property int index
                                    Layout.fillWidth: true
                                    spacing: Theme.space5
                                    FieldText { Layout.preferredWidth: 90; label: "Level"; text: tierRow.modelData.level; onEdited: v => { const l = (page.currentField("tiers") || []).slice(); l[tierRow.index] = Object.assign({}, l[tierRow.index], { level: v }); page.setField("tiers", l) } }
                                    FieldText { Layout.preferredWidth: 140; label: "Dice"; placeholder: "2d10"; text: tierRow.modelData.dice; onEdited: v => { const l = (page.currentField("tiers") || []).slice(); l[tierRow.index] = Object.assign({}, l[tierRow.index], { dice: v }); page.setField("tiers", l) } }
                                    FieldText { Layout.preferredWidth: 90; label: "Beams"; text: tierRow.modelData.count; onEdited: v => { const l = (page.currentField("tiers") || []).slice(); l[tierRow.index] = Object.assign({}, l[tierRow.index], { count: v }); page.setField("tiers", l) } }
                                    Item { Layout.fillWidth: true }
                                    PushButton { text: "Remove"; implicitHeight: 28; onClicked: { const l = (page.currentField("tiers") || []).slice(); l.splice(tierRow.index, 1); page.setField("tiers", l) } }
                                }
                            }
                            PushButton {
                                text: "Add an upgrade"
                                onClicked: { const l = (page.currentField("tiers") || []).slice(); l.push({ level: "5", dice: "", count: "" }); page.setField("tiers", l) }
                            }
                        }
                        }
                    }

                    // ── item ────────────────────────────────────────────────────────────────────────────────────────────
                    ColumnLayout {
                        visible: page.editType === "item"
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        ColumnLayout {
                            visible: page.currentStepItem === basicsAnchor
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { text: "CATEGORY"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips {
                            Layout.fillWidth: true
                            options: [{ id: "weapon", label: "Weapon" }, { id: "armor", label: "Armor" }, { id: "wondrous", label: "Wondrous item" }, { id: "potion", label: "Potion" },
                                      { id: "scroll", label: "Scroll" }, { id: "ring", label: "Ring" }, { id: "wand", label: "Wand" }, { id: "staff", label: "Staff" },
                                      { id: "rod", label: "Rod" }, { id: "tool", label: "Tool" }, { id: "gear", label: "Adventuring gear" }, { id: "other", label: "Other" }]
                            value: page.draft.category || "gear"
                            onPicked: id => page.setField("category", id)
                        }
                        Label { text: "RARITY"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips {
                            Layout.fillWidth: true
                            options: [{ id: "", label: "Mundane" }, "common", "uncommon", "rare", "very rare", "legendary", "artifact"]
                            value: page.draft.rarity || ""
                            onPicked: id => page.setField("rarity", id.length > 0 ? id : null)
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            FieldText { Layout.fillWidth: true; label: "Cost"; placeholder: "25 gp"; text: page.draft.cost || ""; onEdited: v => page.setField("cost", v) }
                            FieldText { Layout.fillWidth: true; label: "Weight (lb)"; text: page.draft.weight || ""; onEdited: v => page.setField("weight", v) }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            FieldText { Layout.fillWidth: true; label: "Source"; text: (page.draft.origin && page.draft.origin.name) || ""; onEdited: v => page.setOrigin("name", v) }
                            FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: (page.draft.origin && page.draft.origin.link) || ""; onEdited: v => page.setOrigin("link", v) }
                        }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === itemDescription
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        FieldText { id: itemDescription; Layout.fillWidth: true; multiline: true; label: "Description"; text: page.draft.description || ""; onEdited: v => page.setField("description", v) }

                        }

                        ColumnLayout {
                            visible: page.currentStepItem === itemWeapon
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        ColumnLayout {
                            visible: page.draft.category === "weapon"
                            Layout.fillWidth: true
                            spacing: Theme.space4
                            Label { id: itemWeapon; text: "WEAPON"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            Chips {
                                Layout.fillWidth: true
                                options: [{ id: "", label: "Class: by name" }, { id: "simple", label: "Simple" }, { id: "martial", label: "Martial" }]
                                value: page.draft.weaponClass || ""
                                onPicked: id => page.setField("weaponClass", id.length > 0 ? id : null)
                            }
                            Chips {
                                options: [{ id: "", label: "Range: by name" }, { id: "melee", label: "Melee" }, { id: "ranged", label: "Ranged" }]
                                value: page.draft.weaponRangeSel || ""
                                onPicked: id => page.setField("weaponRangeSel", id.length > 0 ? id : null)
                            }
                            Chips {
                                Layout.fillWidth: true
                                multi: true
                                options: ["finesse", "light", "heavy", "two-handed", "versatile", "thrown", "reach", "ammunition", "loading", "special"]
                                value: page.draft.weaponProps || []
                                onPicked: id => page.toggleIn("weaponProps", id)
                            }
                            // not every weapon property a sourcebook has ever printed is on this list (e.g.
                            // "returning," "vicious") -- weaponProps is a plain string array engine-side, nothing
                            // validates it against these 10, so a free-text add is a real escape hatch, not cosmetic
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.space5
                                FieldText {
                                    id: customWeaponProp
                                    Layout.fillWidth: true; label: "Other property"; placeholder: "returning, vicious, ..."
                                    text: ""; onEdited: v => customWeaponProp.pendingText = v
                                    property string pendingText: ""
                                }
                                PushButton {
                                    Layout.alignment: Qt.AlignBottom; text: "Add"; implicitHeight: 28
                                    enabled: customWeaponProp.pendingText.trim().length > 0
                                    onClicked: {
                                        page.toggleIn("weaponProps", customWeaponProp.pendingText.trim().toLowerCase())
                                        customWeaponProp.pendingText = ""
                                        customWeaponProp.text = ""
                                    }
                                }
                            }
                            Repeater {
                                model: page.currentField("weaponDamage") || []
                                delegate: RowLayout {
                                    id: damageRow
                                    required property var modelData
                                    required property int index
                                    Layout.fillWidth: true
                                    spacing: Theme.space5
                                    FieldText { Layout.preferredWidth: 120; label: "Damage"; placeholder: "1d8"; text: damageRow.modelData.dice
                                                onEdited: v => { const l = (page.currentField("weaponDamage") || []).slice(); l[damageRow.index] = Object.assign({}, l[damageRow.index], { dice: v }); page.setField("weaponDamage", l) } }
                                    FieldText { Layout.preferredWidth: 160; label: "Type"; placeholder: "slashing"; text: damageRow.modelData.damageType
                                                onEdited: v => { const l = (page.currentField("weaponDamage") || []).slice(); l[damageRow.index] = Object.assign({}, l[damageRow.index], { damageType: v }); page.setField("weaponDamage", l) } }
                                    Item { Layout.fillWidth: true }
                                    PushButton { visible: (page.currentField("weaponDamage") || []).length > 1; text: "Remove"; implicitHeight: 28
                                                 onClicked: { const l = (page.currentField("weaponDamage") || []).slice(); l.splice(damageRow.index, 1); page.setField("weaponDamage", l) } }
                                }
                            }
                            PushButton {
                                text: "Add a damage type"
                                onClicked: { const l = (page.currentField("weaponDamage") || []).slice(); l.push({ dice: "1d6", damageType: "fire" }); page.setField("weaponDamage", l) }
                            }
                        }
                        }

                        ColumnLayout {
                            visible: page.currentStepItem === itemArmor
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        ColumnLayout {
                            visible: page.draft.category === "armor"
                            Layout.fillWidth: true
                            spacing: Theme.space4
                            Label { id: itemArmor; text: "ARMOR"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            Chips {
                                options: ["light armor", "medium armor", "heavy armor", "shield"]
                                value: page.draft.armorCategory || "light armor"
                                onPicked: id => page.setField("armorCategory", id)
                            }
                            RowLayout {
                                spacing: Theme.space6
                                FieldText { Layout.preferredWidth: 140; label: "Armor class"; text: page.draft.acValue || ""; onEdited: v => page.setField("acValue", v) }
                                Chips {
                                    options: [{ id: "no", label: "Flat" }, { id: "yes", label: "Adds Dexterity" }]
                                    value: page.draft.acAddsDex ? "yes" : "no"
                                    onPicked: id => page.setField("acAddsDex", id === "yes")
                                }
                            }
                        }

                        FieldText { Layout.fillWidth: true; label: "Other properties (comma separated)"; text: page.draft.extraProps || ""; onEdited: v => page.setField("extraProps", v) }
                        Label { visible: !!page.draft.keepOriginalMechanics; text: "This item's mechanics came from a saved record and are kept unless you change the effect below."
                                color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === itemEffect
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        EffectCard {
                            id: itemEffect
                            open: true
                            title: "ADDITIONAL EFFECT (OPTIONAL)"
                            hint: "Layers on top of the weapon damage or armor class above, with the same effects a feat uses. Granted while the item is equipped."
                            summary: page.effectSentence
                            tint: Theme.items
                            TraitEditor { Layout.fillWidth: true; showHeading: false; rulesetId: page.draft.rulesetId || ""; trait: page.draft.trait || ({}); allowLeveledGrants: false; searchSpells: page.spellSearch; onEdited: next => page.setTrait(next) }
                        }
                        }
                    }

                    // ── class ───────────────────────────────────────────────────────────────────────────────────────────
                    ColumnLayout {
                        visible: page.editType === "class"
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        ColumnLayout {
                            visible: page.currentStepItem === basicsAnchor
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { text: "HIT DIE"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips {
                            options: [{ id: "4", label: "d4" }, { id: "6", label: "d6" }, { id: "8", label: "d8" }, { id: "10", label: "d10" }, { id: "12", label: "d12" }]
                            value: String(page.draft.hitDie === undefined ? 8 : page.draft.hitDie)
                            onPicked: id => page.setField("hitDie", parseInt(id))
                        }
                        Label { text: "HIT POINTS USE THE MODIFIER OF"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips { options: page.abilities; value: page.draft.hpAbility || "con"; onPicked: id => page.setField("hpAbility", id) }
                        FieldText { Layout.fillWidth: true; multiline: true; label: "Description"; text: page.draft.description || ""; onEdited: v => page.setField("description", v) }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            FieldText { Layout.fillWidth: true; label: "Source"; text: (page.draft.origin && page.draft.origin.name) || ""; onEdited: v => page.setOrigin("name", v) }
                            FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: (page.draft.origin && page.draft.origin.link) || ""; onEdited: v => page.setOrigin("link", v) }
                        }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === classProfs
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: classProfs; text: "SAVING THROWS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips { multi: true; options: page.abilities; value: page.draft.savingThrows || []; onPicked: id => page.toggleIn("savingThrows", id) }
                        Label { text: "ARMOR AND WEAPONS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips { multi: true; options: [{ id: "light", label: "Light armor" }, { id: "medium", label: "Medium armor" }, { id: "heavy", label: "Heavy armor" }, { id: "shield", label: "Shields" }]
                                value: page.draft.armorProfs || []; onPicked: id => page.toggleIn("armorProfs", id) }
                        Chips { multi: true; options: [{ id: "simple", label: "Simple weapons" }, { id: "martial", label: "Martial weapons" }]
                                value: page.draft.weaponProfs || []; onPicked: id => page.toggleIn("weaponProfs", id) }
                        ColumnLayout {
                            id: classToolSection
                            Layout.fillWidth: true
                            spacing: Theme.space3
                            property string newTool: ""
                            Label { text: "TOOL PROFICIENCIES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            Label { text: "Tap to add a common tool, or type your own below."; color: Theme.dim; font.pixelSize: Theme.fontLabel }
                            Chips {
                                Layout.fillWidth: true; multi: true; pills: true
                                options: page.commonTools
                                value: page.draft.toolProfs || []
                                onPicked: id => page.toggleIn("toolProfs", id)
                            }
                            Chips {
                                Layout.fillWidth: true; multi: true; pills: true
                                readonly property var extra: (page.draft.toolProfs || []).filter(t => page.commonTools.indexOf(t) < 0)
                                visible: extra.length > 0
                                options: extra
                                value: extra
                                onPicked: id => page.toggleIn("toolProfs", id)
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.space4
                                FieldText {
                                    Layout.fillWidth: true; placeholder: "Something not listed above"
                                    text: classToolSection.newTool
                                    onEdited: v => classToolSection.newTool = v
                                }
                                PushButton {
                                    text: "Add"
                                    onClicked: {
                                        const v = classToolSection.newTool.trim()
                                        if (v.length > 0 && (page.draft.toolProfs || []).indexOf(v) < 0) page.toggleIn("toolProfs", v)
                                        classToolSection.newTool = ""
                                    }
                                }
                            }
                        }
                        FieldText {
                            Layout.fillWidth: true; label: "Starting equipment (item ids, comma separated)"; placeholder: "dagger, backpack"
                            text: (page.draft.startingEquipment || []).join(", ")
                            onEdited: v => page.setField("startingEquipment", v.split(",").map(x => x.trim()).filter(x => x.length > 0))
                        }
                        FieldText { Layout.fillWidth: true; label: "Other starting gear (notes)"; text: page.draft.equipmentNotes || ""; onEdited: v => page.setField("equipmentNotes", v) }
                        }

                        ColumnLayout {
                            visible: page.currentStepItem === classSecond
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: classSecond; text: "WHEN TAKEN AS A SECOND CLASS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Label {
                            Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                            text: "What a character who already has another class gains from this one: the multiclassing rules give a reduced set. Leave it empty to grant nothing."
                            color: Theme.dim; font.pixelSize: Theme.fontBody
                        }
                        Chips { multi: true; options: [{ id: "light", label: "Light armor" }, { id: "medium", label: "Medium armor" }, { id: "heavy", label: "Heavy armor" }, { id: "shield", label: "Shields" }]
                                value: page.draft.multiclassArmor || []; onPicked: id => page.toggleIn("multiclassArmor", id) }
                        Chips { multi: true; options: [{ id: "simple", label: "Simple weapons" }, { id: "martial", label: "Martial weapons" }]
                                value: page.draft.multiclassWeapons || []; onPicked: id => page.toggleIn("multiclassWeapons", id) }
                        FieldText {
                            Layout.fillWidth: true; label: "Tools (comma separated)"; placeholder: "Thieves' Tools"
                            text: (page.draft.multiclassTools || []).join(", ")
                            onEdited: v => page.setField("multiclassTools", v.split(",").map(x => x.trim()).filter(x => x.length > 0))
                        }
                        Label { text: "ABILITIES NEEDED"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Label {
                            Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                            text: "A character needs these scores to take this class, and to leave it for another. The book asks for 13 in the class's key ability. Leave it empty to ask for nothing. A table can turn the requirement off, and a player can overrule it."
                            color: Theme.dim; font.pixelSize: Theme.fontBody
                        }
                        Chips {
                            objectName: "multiclassNeedsChips"
                            multi: true
                            options: [{ id: "str", label: "Strength" }, { id: "dex", label: "Dexterity" }, { id: "con", label: "Constitution" }, { id: "int", label: "Intelligence" }, { id: "wis", label: "Wisdom" }, { id: "cha", label: "Charisma" }]
                            value: page.draft.multiclassNeeds || []
                            onPicked: id => page.toggleIn("multiclassNeeds", id)
                        }
                        RowLayout {
                            visible: (page.draft.multiclassNeeds || []).length > 0
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            FieldText {
                                Layout.preferredWidth: 140; label: "At least"
                                text: String(page.draft.multiclassNeedsMinimum === undefined ? 13 : page.draft.multiclassNeedsMinimum)
                                onEdited: v => { const n = parseInt(v, 10); page.setField("multiclassNeedsMinimum", isNaN(n) ? 13 : n) }
                            }
                            Toggle {
                                objectName: "multiclassNeedsAny"
                                visible: (page.draft.multiclassNeeds || []).length > 1
                                text: "Any one is enough"
                                checked: page.draft.multiclassNeedsAny === true
                                onToggled: page.setField("multiclassNeedsAny", !(page.draft.multiclassNeedsAny === true))
                            }
                        }
                        }

                        ColumnLayout {
                            visible: page.currentStepItem === classCasting
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: classCasting; text: "SPELLCASTING"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips {
                            options: [{ id: "no", label: "Not a spellcaster" }, { id: "yes", label: "Casts spells" }]
                            value: page.draft.isCaster ? "yes" : "no"
                            onPicked: id => page.setField("isCaster", id === "yes")
                        }
                        ColumnLayout {
                            visible: !!page.draft.isCaster
                            Layout.fillWidth: true
                            spacing: Theme.space4
                            Label { text: "CASTING ABILITY (PICK SEVERAL TO LET THE PLAYER CHOOSE)"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            Chips {
                                multi: true; options: page.abilities; value: page.draft.spellAbilities || []
                                onPicked: id => {
                                    const list = (page.draft.spellAbilities || []).slice()
                                    const i = list.indexOf(id)
                                    if (i >= 0) { if (list.length > 1) list.splice(i, 1) } else list.push(id)
                                    page.setField("spellAbilities", list)
                                }
                            }
                            Label { text: "SPELL SLOTS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            Chips {
                                options: [{ id: "full", label: "Full caster" }, { id: "half", label: "Half caster" }, { id: "pact", label: "Pact magic" }]
                                value: page.draft.spellStyle || "full"; onPicked: id => page.setField("spellStyle", id)
                            }
                            Label { text: "SPELLS ARE"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            Chips {
                                options: [{ id: "known", label: "Known (fixed list)" }, { id: "spellbook_prepared", label: "Spellbook, prepared daily" }, { id: "full_list_prepared", label: "Prepared from the whole list" }]
                                value: page.draft.spellPrepPolicy || "known"; onPicked: id => page.setField("spellPrepPolicy", id)
                            }
                            FieldText { Layout.preferredWidth: 160; label: "First level with spells"; text: page.draft.spellStartLevel || "1"; onEdited: v => page.setField("spellStartLevel", v) }
                            Label { text: "SPELLS COME FROM"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            Chips {
                                readonly property string current: page.draft.spellSource || "own"
                                options: [{ id: "own", label: "Its own tagged spells" }, { id: "class", label: "Another class's list" }, { id: "list", label: "A spell list I made" }]
                                value: current.indexOf("class:") === 0 ? "class" : current.indexOf("list:") === 0 ? "list" : "own"
                                onPicked: id => {
                                    if (id === "own") page.setField("spellSource", "own")
                                    else if (id === "class") { const c = homebrew.parentClasses(); page.setField("spellSource", "class:" + (c.length > 0 ? c[0].id : "")) }
                                    else { const l = homebrew.spellLists(page.draft.rulesetId || ""); page.setField("spellSource", "list:" + (l.length > 0 ? l[0].id : "")) }
                                }
                            }
                            Chips {
                                visible: (page.draft.spellSource || "").indexOf("class:") === 0
                                Layout.fillWidth: true
                                pills: true
                                options: homebrew.parentClasses()
                                value: (page.draft.spellSource || "").substring(6)
                                onPicked: id => page.setField("spellSource", "class:" + id)
                            }
                            Chips {
                                visible: (page.draft.spellSource || "").indexOf("list:") === 0
                                Layout.fillWidth: true
                                pills: true
                                options: homebrew.spellLists(page.draft.rulesetId || "")
                                value: (page.draft.spellSource || "").substring(5)
                                onPicked: id => page.setField("spellSource", "list:" + id)
                            }
                            Label {
                                visible: (page.draft.spellSource || "").indexOf("list:") === 0 && homebrew.spellLists(page.draft.rulesetId || "").length === 0
                                text: "No spell list yet. Make one under Homebrew, then pick it here."
                                color: Theme.dim; font.pixelSize: Theme.fontBody
                            }
                        }
                        }

                        ColumnLayout {
                            visible: page.currentStepItem === classProgression
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: classProgression; text: "ABILITY SCORE IMPROVEMENTS AT LEVELS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips {
                            Layout.fillWidth: true
                            multi: true
                            options: ["1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17", "18", "19", "20"]
                            value: (page.draft.asiLevels || []).map(n => String(n))
                            onPicked: id => {
                                const n = parseInt(id)
                                const list = (page.draft.asiLevels || []).slice()
                                const i = list.indexOf(n)
                                if (i >= 0) list.splice(i, 1)
                                else list.push(n)
                                list.sort((a, b) => a - b)
                                page.setField("asiLevels", list)
                            }
                        }
                        FieldText {
                            Layout.preferredWidth: 260; label: "Subclass is chosen at level (blank for none)"
                            text: page.draft.subclassLevel || ""
                            onEdited: v => page.setField("subclassLevel", v)
                        }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === classFeatures
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: classFeatures; text: "FEATURES BY LEVEL"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        LevelFeatures {
                            maxLevel: page.maxLevel
                            Layout.fillWidth: true
                            features: page.draft.levelFeatures || []
                            blankTrait: (name) => { return homebrew.blankTrait(name) }
                            allowRaise: true
                            searchSpells: page.spellSearch
                            onEdited: next => page.setField("levelFeatures", next)
                        }
                        }

                        ColumnLayout {
                            visible: page.currentStepItem === classChoices
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: classChoices; text: "CHOICES THE PLAYER MAKES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        ChoiceList {
                            maxLevel: page.maxLevel
                            Layout.fillWidth: true
                            withLevel: true
                            choices: page.draft.levelChoices || []
                            blankChoice: (kind) => { return homebrew.blankChoice(kind) }
                            errorsFor: (d) => { return homebrew.choiceErrors(d) }
                            optionsFor: (kind) => { return homebrew.choiceOptions(kind) }
                            categoriesFor: (kind) => { return homebrew.choiceCategories(kind) }
                            blankTrait: (name) => { return homebrew.blankTrait(name) }
                            onEdited: next => page.setField("levelChoices", next)
                        }
                        }
                    }

                    // ── subclass ────────────────────────────────────────────────────────────────────────────────────────
                    ColumnLayout {
                        visible: page.editType === "subclass"
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        ColumnLayout {
                            visible: page.currentStepItem === basicsAnchor
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { text: "A SUBCLASS OF"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips {
                            Layout.fillWidth: true
                            options: page.editType === "subclass" ? homebrew.parentClasses() : []
                            value: page.draft.classId || ""
                            onPicked: id => page.setField("classId", id)
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            FieldText { Layout.fillWidth: true; label: "Source"; text: (page.draft.origin && page.draft.origin.name) || ""; onEdited: v => page.setOrigin("name", v) }
                            FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: (page.draft.origin && page.draft.origin.link) || ""; onEdited: v => page.setOrigin("link", v) }
                        }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === subFeatures
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: subFeatures; text: "FEATURES BY LEVEL"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        LevelFeatures {
                            maxLevel: page.maxLevel
                            Layout.fillWidth: true
                            newLevel: 3
                            features: page.draft.levelFeatures || []
                            blankTrait: (name) => { return homebrew.blankTrait(name) }
                            allowRaise: true
                            searchSpells: page.spellSearch
                            classResources: homebrew.classResourceChoices(page.draft.classId || "")
                            onEdited: next => page.setField("levelFeatures", next)
                        }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === subChoices
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: subChoices; text: "CHOICES THE PLAYER MAKES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        ChoiceList {
                            maxLevel: page.maxLevel
                            Layout.fillWidth: true
                            withLevel: true
                            choices: page.draft.levelChoices || []
                            blankChoice: (kind) => { return homebrew.blankChoice(kind) }
                            errorsFor: (d) => { return homebrew.choiceErrors(d) }
                            optionsFor: (kind) => { return homebrew.choiceOptions(kind) }
                            categoriesFor: (kind) => { return homebrew.choiceCategories(kind) }
                            blankTrait: (name) => { return homebrew.blankTrait(name) }
                            onEdited: next => page.setField("levelChoices", next)
                        }
                        }
                    }

                    // ── species ─────────────────────────────────────────────────────────────────────────────────────────
                    ColumnLayout {
                        visible: page.editType === "race"
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        ColumnLayout {
                            visible: page.currentStepItem === basicsAnchor
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        FieldText { Layout.fillWidth: true; multiline: true; label: "Description"; text: page.draft.description || ""; onEdited: v => page.setField("description", v) }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            FieldText { Layout.fillWidth: true; label: "Age"; placeholder: "Up to 100 years"; text: page.draft.age || ""; onEdited: v => page.setField("age", v) }
                            FieldText { Layout.preferredWidth: 110; label: "Speed (ft)"; text: page.draft.speed || ""; onEdited: v => page.setField("speed", v) }
                            FieldText { Layout.fillWidth: true; label: "Languages"; text: page.draft.languages || ""; onEdited: v => page.setField("languages", v) }
                        }
                        Label { text: "SIZE"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        // was missing Huge/Gargantuan entirely (Phase 0 audit) -- a real homebrew species can be
                        // any of the 6 SRD sizes, not just the 4 most player races happen to use. Capitalized to
                        // match how every official SRD race's own "size" field is actually cased (the monster
                        // builder's size picker below uses lowercase instead, matching ITS own records' casing --
                        // these are two genuinely different, already-established conventions, not one bug to unify)
                        Chips { options: ["Tiny", "Small", "Medium", "Large", "Huge", "Gargantuan"]; value: page.draft.size || "Medium"; onPicked: id => page.setField("size", id) }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            FieldText { Layout.fillWidth: true; label: "Source"; text: (page.draft.origin && page.draft.origin.name) || ""; onEdited: v => page.setOrigin("name", v) }
                            FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: (page.draft.origin && page.draft.origin.link) || ""; onEdited: v => page.setOrigin("link", v) }
                        }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === raceScores
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: raceScores; text: "ABILITY SCORE BONUSES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space4
                            Repeater {
                                model: page.abilities
                                delegate: FieldText {
                                    required property string modelData
                                    Layout.fillWidth: true
                                    label: modelData
                                    text: page.draft.abiBonuses ? (page.draft.abiBonuses[modelData] || "") : ""
                                    onEdited: v => { const b = Object.assign({}, page.draft.abiBonuses); b[modelData] = v; page.setField("abiBonuses", b) }
                                }
                            }
                        }
                        Label { text: "SENSES (FEET, BLANK FOR NONE)"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space4
                            Repeater {
                                model: ["darkvision", "blindsight", "tremorsense", "truesight"]
                                delegate: FieldText {
                                    id: senseField
                                    required property string modelData
                                    Layout.fillWidth: true
                                    label: modelData
                                    text: {
                                        const list = page.draft.senses || []
                                        for (let i = 0; i < list.length; ++i) if (list[i].type === modelData) return String(list[i].range)
                                        return ""
                                    }
                                    onEdited: v => {
                                        const list = (page.draft.senses || []).filter(s => s.type !== modelData)
                                        const n = parseInt(v)
                                        if (n > 0) list.push({ type: modelData, range: n })
                                        page.setField("senses", list)
                                    }
                                }
                            }
                        }
                        Label { text: "OTHER MOVEMENT (FEET, BLANK FOR NONE)"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space4
                            Repeater {
                                model: ["fly", "swim", "climb", "burrow"]
                                delegate: FieldText {
                                    required property string modelData
                                    Layout.fillWidth: true
                                    label: modelData
                                    text: page.draft.movement && page.draft.movement[modelData] ? String(page.draft.movement[modelData]) : ""
                                    onEdited: v => {
                                        const m = Object.assign({}, page.draft.movement)
                                        const n = parseInt(v)
                                        if (n > 0) m[modelData] = n
                                        else delete m[modelData]
                                        page.setField("movement", m)
                                    }
                                }
                            }
                        }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === raceTraits
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: raceTraits; text: "TRAITS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        LevelFeatures {
                            maxLevel: page.maxLevel
                            Layout.fillWidth: true
                            withLevel: false
                            features: page.draft.traits || []
                            blankTrait: (name) => { return homebrew.blankTrait(name) }
                            searchSpells: page.spellSearch
                            onEdited: next => page.setField("traits", next)
                        }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === raceSubraces
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: raceSubraces; text: "SUBRACES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Repeater {
                            model: page.currentField("subraces") || []
                            delegate: Rectangle {
                                id: srRow
                                required property var modelData
                                required property int index
                                Layout.fillWidth: true
                                implicitHeight: srColumn.implicitHeight + 24
                                radius: Theme.radiusXl
                                color: Theme.surfaceHigh
                                border.color: Theme.border
                                ColumnLayout {
                                    id: srColumn
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: Theme.space6
                                    spacing: Theme.space5
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Theme.space6
                                        FieldText {
                                            Layout.fillWidth: true; label: "Subrace name"; text: srRow.modelData.name
                                            onEdited: v => { const l = (page.currentField("subraces") || []).slice(); l[srRow.index] = Object.assign({}, l[srRow.index], { name: v }); page.setField("subraces", l) }
                                        }
                                        PushButton {
                                            Layout.alignment: Qt.AlignBottom; text: "Remove"; implicitHeight: 28
                                            onClicked: { const l = (page.currentField("subraces") || []).slice(); l.splice(srRow.index, 1); page.setField("subraces", l) }
                                        }
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Theme.space4
                                        Repeater {
                                            model: page.abilities
                                            delegate: FieldText {
                                                required property string modelData
                                                Layout.fillWidth: true
                                                label: modelData
                                                text: srRow.modelData.abiBonuses ? (srRow.modelData.abiBonuses[modelData] || "") : ""
                                                onEdited: v => {
                                                    const l = (page.currentField("subraces") || []).slice()
                                                    const b = Object.assign({}, l[srRow.index].abiBonuses)
                                                    b[modelData] = v
                                                    l[srRow.index] = Object.assign({}, l[srRow.index], { abiBonuses: b })
                                                    page.setField("subraces", l)
                                                }
                                            }
                                        }
                                    }
                                    LevelFeatures {
                                        maxLevel: page.maxLevel
                                        objectName: "subraceTraits_" + srRow.index
                                        Layout.fillWidth: true
                                        withLevel: false
                                        features: srRow.modelData.traits || []
                                        blankTrait: (name) => { return homebrew.blankTrait(name) }
                                        searchSpells: page.spellSearch   // as the species' own traits: a spell-granting trait names its spells (found 2026-11-19)
                                        onEdited: next => { const l = (page.currentField("subraces") || []).slice(); l[srRow.index] = Object.assign({}, l[srRow.index], { traits: next }); page.setField("subraces", l) }
                                    }
                                }
                            }
                        }
                        PushButton {
                            text: "Add a subrace"
                            onClicked: {
                                const l = (page.currentField("subraces") || []).slice()
                                l.push({ localId: "sr_" + Date.now().toString(36) + l.length, name: "New subrace",
                                         abiBonuses: { str: "", dex: "", con: "", int: "", wis: "", cha: "" }, traits: [] })
                                page.setField("subraces", l)
                            }
                        }
                        }

                        ColumnLayout {
                            visible: page.currentStepItem === raceChoices
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: raceChoices; text: "CHOICES THE PLAYER MAKES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        ChoiceList {
                            maxLevel: page.maxLevel
                            Layout.fillWidth: true
                            withLevel: false
                            choices: page.draft.pendingChoices || []
                            blankChoice: (kind) => { return homebrew.blankChoice(kind) }
                            errorsFor: (d) => { return homebrew.choiceErrors(d) }
                            optionsFor: (kind) => { return homebrew.choiceOptions(kind) }
                            categoriesFor: (kind) => { return homebrew.choiceCategories(kind) }
                            blankTrait: (name) => { return homebrew.blankTrait(name) }
                            onEdited: next => page.setField("pendingChoices", next)
                        }
                        }
                    }

                    // ── subrace ─────────────────────────────────────────────────────────────────────────────────────────
                    ColumnLayout {
                        visible: page.editType === "subrace"
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        ColumnLayout {
                            visible: page.currentStepItem === srParent
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: srParent; text: "THE SPECIES THIS SUBRACE BELONGS TO"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips {
                            Layout.fillWidth: true
                            pills: true
                            options: homebrew.speciesFor(page.draft.rulesetId || "")
                            value: page.draft.parentId || ""
                            onPicked: id => page.setField("parentId", id)
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            FieldText { Layout.fillWidth: true; label: "Source"; text: (page.draft.origin && page.draft.origin.name) || ""; onEdited: v => page.setOrigin("name", v) }
                            FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: (page.draft.origin && page.draft.origin.link) || ""; onEdited: v => page.setOrigin("link", v) }
                        }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === srScores
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: srScores; text: "ABILITY SCORE INCREASES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space4
                            Repeater {
                                model: page.abilities
                                delegate: FieldText {
                                    required property string modelData
                                    Layout.fillWidth: true
                                    label: modelData.toUpperCase()
                                    placeholder: "+"
                                    text: (page.draft.abiBonuses || {})[modelData] || ""
                                    onEdited: v => page.setAbi(modelData, v)
                                }
                            }
                        }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === srTraits
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: srTraits; text: "TRAITS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Label {
                            visible: !!page.draft.keepOriginalMechanics
                            Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                            text: "This subrace came from a saved record: its traits are kept as they are unless you change the scores or the traits below."
                            color: Theme.dim; font.pixelSize: Theme.fontBody
                        }
                        LevelFeatures {
                            maxLevel: page.maxLevel
                            Layout.fillWidth: true
                            withLevel: false
                            features: page.draft.traits || []
                            blankTrait: (name) => { return homebrew.blankTrait(name) }
                            searchSpells: page.spellSearch
                            onEdited: next => page.setSubraceTraits(next)
                        }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === srChoices
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: srChoices; text: "CHOICES THE PLAYER MAKES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        ChoiceList {
                            maxLevel: page.maxLevel
                            Layout.fillWidth: true
                            withLevel: false
                            choices: page.draft.pendingChoices || []
                            blankChoice: (kind) => { return homebrew.blankChoice(kind) }
                            errorsFor: (d) => { return homebrew.choiceErrors(d) }
                            optionsFor: (kind) => { return homebrew.choiceOptions(kind) }
                            categoriesFor: (kind) => { return homebrew.choiceCategories(kind) }
                            blankTrait: (name) => { return homebrew.blankTrait(name) }
                            onEdited: next => page.setField("pendingChoices", next)
                        }
                        }
                    }

                    // ── monster ─────────────────────────────────────────────────────────────────────────────────────────
                    ColumnLayout {
                        visible: page.editType === "monster"
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        ColumnLayout {
                            visible: page.currentStepItem === monStats
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: monStats; text: "STAT BLOCK"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Label { text: "CHALLENGE RATING"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips {
                            Layout.fillWidth: true
                            pills: true
                            options: [{ id: "0", label: "0" }, { id: "0.125", label: "1/8" }, { id: "0.25", label: "1/4" }, { id: "0.5", label: "1/2" },
                                      { id: "1", label: "1" }, { id: "2", label: "2" }, { id: "3", label: "3" }, { id: "4", label: "4" }, { id: "5", label: "5" },
                                      { id: "6", label: "6" }, { id: "7", label: "7" }, { id: "8", label: "8" }, { id: "9", label: "9" }, { id: "10", label: "10" },
                                      { id: "12", label: "12" }, { id: "15", label: "15" }, { id: "17", label: "17" }, { id: "20", label: "20" }, { id: "24", label: "24" }, { id: "30", label: "30" }]
                            value: String(page.draft.cr === undefined ? 1 : page.draft.cr)
                            onPicked: id => page.setField("cr", parseFloat(id))
                        }
                        Label { text: "SIZE"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips {
                            Layout.fillWidth: true
                            options: ["tiny", "small", "medium", "large", "huge", "gargantuan"]
                            value: page.draft.size || "medium"
                            onPicked: id => page.setField("size", id)
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            FieldText { Layout.fillWidth: true; label: "Type"; placeholder: "humanoid, beast, undead..."; text: page.draft.type || ""; onEdited: v => page.setField("type", v) }
                            FieldText { Layout.fillWidth: true; label: "Alignment"; placeholder: "chaotic evil, any non-lawful"; text: page.draft.alignment || ""; onEdited: v => page.setField("alignment", v) }
                        }
                        Label { text: "ABILITY SCORES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space4
                            Repeater {
                                model: page.abilities
                                delegate: FieldText {
                                    required property string modelData
                                    Layout.fillWidth: true
                                    label: modelData.toUpperCase()
                                    text: (page.draft.stats || {})[modelData] || ""
                                    onEdited: v => page.setStat(modelData, v)
                                }
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            FieldText { Layout.fillWidth: true; label: "Source"; text: (page.draft.origin && page.draft.origin.name) || ""; onEdited: v => page.setOrigin("name", v) }
                            FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: (page.draft.origin && page.draft.origin.link) || ""; onEdited: v => page.setOrigin("link", v) }
                        }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === monDefenses
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: monDefenses; text: "HIT POINTS, ARMOR AND SPEED"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            FieldText {
                                Layout.fillWidth: true; label: "Hit dice"; placeholder: "2d8+2"; text: page.draft.hpDice || ""
                                onEdited: v => {
                                    const d = Object.assign({}, page.draft)
                                    d.hpDice = v
                                    const avg = homebrew.diceAverage(v)   // the engine's dice reader: spaces and capitals too
                                    if (avg >= 0) d.hpAverage = String(avg)
                                    page.draft = d
                                }
                            }
                            FieldText { Layout.fillWidth: true; label: "Average hit points"; text: page.draft.hpAverage || ""; onEdited: v => page.setField("hpAverage", v) }
                            FieldText { Layout.preferredWidth: 100; label: "Speed (ft)"; text: page.draft.speed || ""; onEdited: v => page.setField("speed", v) }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            FieldText { Layout.preferredWidth: 120; label: "Armor class"; text: page.draft.acValue || ""; onEdited: v => page.setField("acValue", v) }
                            FieldText { Layout.fillWidth: true; label: "Armor from"; placeholder: "natural armor, chain mail"; text: page.draft.acSource || ""; onEdited: v => page.setField("acSource", v) }
                        }
                        Label { text: "SAVING THROW PROFICIENCIES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips {
                            Layout.fillWidth: true
                            multi: true
                            options: page.abilities
                            value: page.draft.savingThrows || []
                            onPicked: id => page.toggleIn("savingThrows", id)
                        }
                        FieldText { Layout.fillWidth: true; label: "Senses (comma separated)"; placeholder: "darkvision 60 ft, passive Perception 12"; text: page.draft.senses || ""; onEdited: v => page.setField("senses", v) }
                        FieldText { Layout.fillWidth: true; label: "Languages (comma separated)"; placeholder: "Common, Goblin"; text: page.draft.languages || ""; onEdited: v => page.setField("languages", v) }
                        FieldText { Layout.preferredWidth: 260; label: "Legendary actions per round (optional)"; text: page.draft.legendaryActions || ""; onEdited: v => page.setField("legendaryActions", v) }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === monTraits
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: monTraits; text: "TRAITS AND ABILITIES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Label {
                            Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                            text: !!page.draft.keepOriginalMechanics ? "This monster's traits came from a saved record and are kept unless you change them below."
                                  : "Passive traits and limited-use abilities. Attacks are written out in the description (for example: Bite. Melee Weapon Attack: +4 to hit, reach 5 ft. Hit: 5 (1d6+2) piercing)."
                            color: Theme.dim; font.pixelSize: Theme.fontBody
                        }
                        LevelFeatures {
                            maxLevel: page.maxLevel
                            Layout.fillWidth: true
                            withLevel: false
                            features: page.draft.traits || []
                            blankTrait: (name) => { return homebrew.blankTrait(name) }
                            searchSpells: page.spellSearch
                            onEdited: next => page.setMonsterTraits(next)
                        }
                        }
                    }

                    // ── spell list ──────────────────────────────────────────────────────────────────────────────────────
                    ColumnLayout {
                        id: spellListForm
                        visible: page.editType === "spellList"
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        property string search: ""
                        readonly property var chosenInfo: homebrew.spellInfo(page.draft.spellIds || [], page.draft.rulesetId || "")
                        readonly property var found: homebrew.findAnySpells(search, page.draft.rulesetId || "")
                        ColumnLayout {
                            visible: page.currentStepItem === slAbout
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: slAbout; text: "ABOUT THIS LIST"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        FieldText { Layout.fillWidth: true; multiline: true; label: "Description"; text: page.draft.description || ""; onEdited: v => page.setField("description", v) }
                        Label { text: "SUGGESTED FOR THIS CLASS (OPTIONAL)"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips {
                            Layout.fillWidth: true
                            pills: true
                            options: [{ id: "", label: "No class" }].concat(homebrew.parentClasses())
                            value: page.draft.classId || ""
                            onPicked: id => page.setField("classId", id === "" ? null : id)
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            FieldText { Layout.fillWidth: true; label: "Source"; text: (page.draft.origin && page.draft.origin.name) || ""; onEdited: v => page.setOrigin("name", v) }
                            FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: (page.draft.origin && page.draft.origin.link) || ""; onEdited: v => page.setOrigin("link", v) }
                        }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === slSpells
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: slSpells; text: "SPELLS ON THE LIST (" + (page.draft.spellIds || []).length + ")"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Label {
                            visible: (page.draft.spellIds || []).length === 0
                            text: "Nothing yet. Search below and add spells."
                            color: Theme.dim; font.pixelSize: Theme.fontBodyLarge
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: Theme.space3
                            Repeater {
                                model: spellListForm.chosenInfo
                                delegate: Rectangle {
                                    id: chosenChip
                                    required property var modelData
                                    height: 28
                                    width: chosenRow.implicitWidth + 18
                                    radius: Theme.radiusFull
                                    color: Qt.rgba(0.84, 0.65, 0.31, 0.12)
                                    border.color: modelData.known ? Theme.goldDim : Theme.red
                                    Row {
                                        id: chosenRow
                                        anchors.centerIn: parent
                                        spacing: Theme.space4
                                        Text { text: chosenChip.modelData.name + (chosenChip.modelData.known ? "  " + (chosenChip.modelData.level === 0 ? "C" : chosenChip.modelData.level) : "  (not installed)"); color: Theme.gold; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
                                        Text { text: "✕"; color: Theme.muted; font.pixelSize: Theme.fontBody
                                               Tappable { anchors.fill: parent; anchors.margins: -Theme.space3; name: "Remove " + chosenChip.modelData.name; onClicked: page.toggleIn("spellIds", chosenChip.modelData.id) } }
                                    }
                                }
                            }
                        }
                        FieldText { Layout.fillWidth: true; label: "Find spells to add"; placeholder: "Search the installed spells by name"; text: spellListForm.search; onEdited: v => spellListForm.search = v }
                        Repeater {
                            model: spellListForm.found
                            delegate: Rectangle {
                                id: foundRow
                                required property var modelData
                                readonly property bool on: (page.draft.spellIds || []).indexOf(modelData.id) >= 0
                                Layout.fillWidth: true
                                implicitHeight: 36
                                radius: Theme.radiusLg
                                color: on ? Qt.rgba(0.84, 0.65, 0.31, 0.10) : Theme.surface
                                border.color: on ? Theme.goldDim : Theme.border
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: Theme.space6
                                    anchors.rightMargin: Theme.space6
                                    spacing: Theme.space6
                                    Label { text: foundRow.modelData.name; Layout.fillWidth: true; elide: Text.ElideRight }
                                    Label { text: foundRow.modelData.school; color: Theme.dim; font.pixelSize: Theme.fontBody }
                                    Label { text: foundRow.modelData.level === 0 ? "Cantrip" : "Level " + foundRow.modelData.level; color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.preferredWidth: 60 }
                                    Label { text: foundRow.on ? "On the list" : "Add"; color: foundRow.on ? Theme.gold : Theme.muted; font.pixelSize: Theme.fontBody; Layout.preferredWidth: 70; horizontalAlignment: Text.AlignRight }
                                }
                                Tappable { anchors.fill: parent; name: foundRow.modelData.name; checkable: true; checked: foundRow.on; onClicked: page.toggleIn("spellIds", foundRow.modelData.id) }
                            }
                        }
                        }
                    }

                    // ── condition ───────────────────────────────────────────────────────────────────────────────────────
                    ColumnLayout {
                        visible: page.editType === "condition"
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        ColumnLayout {
                            visible: page.currentStepItem === condDescription
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: condDescription; text: "WHAT IT DOES TO THE CREATURE"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        FieldText { Layout.fillWidth: true; multiline: true; label: "Description"; text: page.draft.description || ""; onEdited: v => page.setField("description", v) }
                        Label {
                            visible: !!page.draft.keepOriginalMechanics
                            text: "This condition's effects came from a saved record and are kept unless you change the effects below."
                            color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            FieldText { Layout.fillWidth: true; label: "Source"; text: (page.draft.origin && page.draft.origin.name) || ""; onEdited: v => page.setOrigin("name", v) }
                            FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: (page.draft.origin && page.draft.origin.link) || ""; onEdited: v => page.setOrigin("link", v) }
                        }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === condEffects
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: condEffects; text: "EFFECTS WHILE IT IS ON"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        LevelFeatures {
                            maxLevel: page.maxLevel
                            Layout.fillWidth: true
                            withLevel: false
                            excludeKinds: ["resource_ability", "spell_grant"]
                            features: page.draft.traits || []
                            blankTrait: (name) => { return homebrew.blankTrait(name) }
                            searchSpells: page.spellSearch
                            onEdited: next => page.setConditionTraits(next)
                        }
                        }
                    }

                    // ── background ──────────────────────────────────────────────────────────────────────────────────────
                    ColumnLayout {
                        visible: page.editType === "background"
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        ColumnLayout {
                            visible: page.currentStepItem === bgSkills
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: bgSkills; text: "SKILL PROFICIENCIES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Chips {
                            Layout.fillWidth: true
                            multi: true
                            options: ["athletics", "acrobatics", "sleight_of_hand", "stealth", "arcana", "history", "investigation", "nature", "religion",
                                      "animal_handling", "insight", "medicine", "perception", "survival", "deception", "intimidation", "performance", "persuasion"]
                            value: page.draft.skills || []
                            onPicked: id => page.toggleIn("skills", id)
                        }
                        ColumnLayout {
                            id: bgToolSection
                            Layout.fillWidth: true
                            spacing: Theme.space3
                            property string newTool: ""
                            Label { text: "TOOL PROFICIENCIES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            Label { text: "Tap to add a common tool, or type your own below."; color: Theme.dim; font.pixelSize: Theme.fontLabel }
                            Chips {
                                Layout.fillWidth: true; multi: true; pills: true
                                options: page.commonTools
                                value: page.draft.toolProfs || []
                                onPicked: id => page.toggleIn("toolProfs", id)
                            }
                            Chips {
                                Layout.fillWidth: true; multi: true; pills: true
                                readonly property var extra: (page.draft.toolProfs || []).filter(t => page.commonTools.indexOf(t) < 0)
                                visible: extra.length > 0
                                options: extra
                                value: extra
                                onPicked: id => page.toggleIn("toolProfs", id)
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.space4
                                FieldText {
                                    Layout.fillWidth: true; placeholder: "Something not listed above"
                                    text: bgToolSection.newTool
                                    onEdited: v => bgToolSection.newTool = v
                                }
                                PushButton {
                                    text: "Add"
                                    onClicked: {
                                        const v = bgToolSection.newTool.trim()
                                        if (v.length > 0 && (page.draft.toolProfs || []).indexOf(v) < 0) page.toggleIn("toolProfs", v)
                                        bgToolSection.newTool = ""
                                    }
                                }
                            }
                        }
                        FieldText { Layout.fillWidth: true; label: "Languages"; text: page.draft.languages || ""; onEdited: v => page.setField("languages", v) }
                        FieldText { Layout.fillWidth: true; multiline: true; label: "Equipment"; text: page.draft.equipmentNote || ""; onEdited: v => page.setField("equipmentNote", v) }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            FieldText { Layout.fillWidth: true; label: "Source"; text: (page.draft.origin && page.draft.origin.name) || ""; onEdited: v => page.setOrigin("name", v) }
                            FieldText { Layout.fillWidth: true; label: "Source link (optional)"; text: (page.draft.origin && page.draft.origin.link) || ""; onEdited: v => page.setOrigin("link", v) }
                        }
                        }
                        ColumnLayout {
                            visible: page.currentStepItem === bgFeatures
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: bgFeatures; text: "FEATURES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Repeater {
                            model: page.currentField("features") || []
                            delegate: ColumnLayout {
                                id: bgFeature
                                required property var modelData
                                required property int index
                                Layout.fillWidth: true
                                spacing: Theme.space3
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.space6
                                    FieldText {
                                        Layout.fillWidth: true; label: "Name"; text: bgFeature.modelData.name
                                        onEdited: v => { const l = (page.currentField("features") || []).slice(); l[bgFeature.index] = Object.assign({}, l[bgFeature.index], { name: v }); page.setField("features", l) }
                                    }
                                    PushButton {
                                        Layout.alignment: Qt.AlignBottom; text: "Remove"; implicitHeight: 28
                                        onClicked: { const l = (page.currentField("features") || []).slice(); l.splice(bgFeature.index, 1); page.setField("features", l) }
                                    }
                                }
                                FieldText {
                                    Layout.fillWidth: true; multiline: true; label: "Description"; text: bgFeature.modelData.description || ""
                                    onEdited: v => { const l = (page.currentField("features") || []).slice(); l[bgFeature.index] = Object.assign({}, l[bgFeature.index], { description: v }); page.setField("features", l) }
                                }
                            }
                        }
                        PushButton {
                            text: "Add a feature"
                            onClicked: {
                                const l = (page.currentField("features") || []).slice()
                                l.push({ localId: "f_" + Date.now().toString(36) + l.length, name: "New feature", description: "" })
                                page.setField("features", l)
                            }
                        }
                        }

                        ColumnLayout {
                            visible: page.currentStepItem === bgChoices
                            Layout.fillWidth: true
                            spacing: Theme.space6
                        Label { id: bgChoices; text: "CHOICES THE PLAYER MAKES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        ChoiceList {
                            maxLevel: page.maxLevel
                            Layout.fillWidth: true
                            withLevel: false
                            choices: page.draft.pendingChoices || []
                            blankChoice: (kind) => { return homebrew.blankChoice(kind) }
                            errorsFor: (d) => { return homebrew.choiceErrors(d) }
                            optionsFor: (kind) => { return homebrew.choiceOptions(kind) }
                            categoriesFor: (kind) => { return homebrew.choiceCategories(kind) }
                            blankTrait: (name) => { return homebrew.blankTrait(name) }
                            onEdited: next => page.setField("pendingChoices", next)
                        }
                        }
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
                    Item { Layout.fillWidth: true }
                    Label {
                        text: "Step " + (page.activeStep + 1) + " of " + page.steps.length + (page.currentStepLabel.length > 0 ? " \u00b7 " + page.currentStepLabel : "")
                        color: Theme.muted; font.pixelSize: Theme.fontBodyLarge
                    }
                    Item { Layout.fillWidth: true }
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
            Rectangle {
                visible: page.showPreview
                Layout.preferredWidth: page.tight ? 270 : page.narrow ? 330 : 400
                Layout.fillHeight: true
                color: Theme.rail
                Rectangle { anchors.left: parent.left; width: 1; height: parent.height; color: Theme.border }

                C.ScrollView {
                    id: previewScroll
                    anchors.fill: parent
                    anchors.leftMargin: Theme.hairline
                    contentWidth: availableWidth
                    clip: true
                    C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

                    ColumnLayout {
                        width: previewScroll.availableWidth
                        spacing: Theme.space8

                        Item { Layout.preferredHeight: 6 }

                        // who it is tried on
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: Theme.space12
                            Layout.rightMargin: Theme.space12
                            Label { text: "TEST CHARACTER"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.fillWidth: true }
                            Rectangle {
                                Layout.preferredHeight: 24
                                Layout.preferredWidth: scoresText.implicitWidth + 20
                                radius: Theme.radiusFull
                                color: Theme.surfaceHigh
                                border.color: Theme.border
                                Text { id: scoresText; anchors.centerIn: parent; text: "Every score 10"; color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                            }
                        }

                        // level to test: the number is typed above the slider (a condition or a monster does not depend on it)
                        Rectangle {
                            visible: page.testable && page.editType !== "condition" && page.editType !== "monster"
                            Layout.fillWidth: true
                            Layout.leftMargin: Theme.space12
                            Layout.rightMargin: Theme.space12
                            Layout.preferredHeight: levelColumn.implicitHeight + 28
                            radius: Theme.radiusXl
                            color: Theme.surface
                            border.color: Theme.border
                            ColumnLayout {
                                id: levelColumn
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: Theme.space7
                                spacing: Theme.space4
                                RowLayout {
                                    Layout.fillWidth: true
                                    Label { text: "LEVEL TO TEST"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.fillWidth: true }
                                    FieldInput {
                                        id: levelField
                                        Layout.preferredWidth: 64
                                        Layout.preferredHeight: 34
                                        horizontalAlignment: Text.AlignHCenter
                                        text: String(page.testLevel)
                                        color: Theme.gold
                                        font.pixelSize: Theme.fontTitleSmall
                                        font.weight: Font.DemiBold
                                        font.family: Theme.fontMono
                                        selectByMouse: true
                                        inputMethodHints: Qt.ImhDigitsOnly
                                        validator: IntValidator { bottom: 1; top: 20 }
                                        background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: levelField.activeFocus ? Theme.gold : Theme.border }
                                        onTextEdited: { const n = parseInt(text); if (n >= 1 && n <= page.maxLevel) page.setTestLevel(n) }
                                        onEditingFinished: text = String(page.testLevel)
                                    }
                                }
                                C.Slider {
                                    id: levelSlider
                                    Layout.fillWidth: true
                                    from: 1; to: page.maxLevel; stepSize: 1; snapMode: C.Slider.SnapAlways
                                    value: page.testLevel
                                    onMoved: page.setTestLevel(Math.round(value))
                                    background: Rectangle {
                                        x: levelSlider.leftPadding
                                        y: levelSlider.topPadding + levelSlider.availableHeight / 2 - height / 2
                                        width: levelSlider.availableWidth; height: 4; radius: Theme.radiusFull
                                        color: Theme.surfaceHigh
                                        Rectangle { width: levelSlider.visualPosition * parent.width; height: parent.height; radius: Theme.radiusXs; color: Theme.gold }
                                    }
                                    handle: Rectangle {
                                        x: levelSlider.leftPadding + levelSlider.visualPosition * (levelSlider.availableWidth - width)
                                        y: levelSlider.topPadding + levelSlider.availableHeight / 2 - height / 2
                                        width: 16; height: 16; radius: Theme.radiusFull
                                        color: Theme.gold
                                    }
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    Label { text: "1"; color: Theme.dim; font.pixelSize: Theme.fontLabel; Layout.fillWidth: true }
                                    Text { text: "Level " + page.testLevel; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontBody }
                                    Label { text: "20"; color: Theme.dim; font.pixelSize: Theme.fontLabel; Layout.fillWidth: true; horizontalAlignment: Text.AlignRight }
                                }
                            }
                        }

                        // the card
                        Label { text: "CARD AS IT WILL APPEAR"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.leftMargin: Theme.space12 }
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: Theme.space12
                            Layout.rightMargin: Theme.space12
                            Layout.preferredHeight: cardColumn.implicitHeight + 32
                            radius: Theme.radiusXl
                            color: Theme.goldWashDim
                            border.color: Theme.goldDim
                            ColumnLayout {
                                id: cardColumn
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: Theme.space8
                                spacing: Theme.space4
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.space5
                                    Text {
                                        Layout.fillWidth: true
                                        text: (page.draft.name || "").trim().length > 0 ? page.draft.name.trim() : "Untitled " + page.kindLabel
                                        color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                    }
                                    Rectangle {
                                        Layout.preferredHeight: 24
                                        Layout.preferredWidth: kindChipText.implicitWidth + 20
                                        radius: Theme.radiusFull
                                        color: Theme.surfaceHigh
                                        border.color: Theme.border
                                        Text { id: kindChipText; anchors.centerIn: parent; text: page.kindLabel.charAt(0).toUpperCase() + page.kindLabel.slice(1); color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                                    }
                                }
                                Label {
                                    visible: (page.draft.description || "").trim().length > 0
                                    Layout.fillWidth: true
                                    text: (page.draft.description || "").trim()
                                    color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                                    maximumLineCount: 8
                                }
                                Repeater {
                                    model: page.preview.effects
                                    delegate: Label {
                                        required property string modelData
                                        Layout.fillWidth: true
                                        text: modelData
                                        color: Theme.gold; font.pixelSize: Theme.fontBody; font.family: Theme.fontMono; wrapMode: Text.Wrap; elide: Text.ElideNone
                                    }
                                }
                                Label {
                                    visible: (page.draft.description || "").trim().length === 0 && page.preview.effects.length === 0
                                    text: "Nothing to show yet."
                                    color: Theme.dim; font.pixelSize: Theme.fontBodyLarge
                                }
                            }
                        }

                        // what it changes
                        Label { visible: page.testable; text: "WHAT CHANGES ON THAT CHARACTER"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.leftMargin: Theme.space12 }
                        Rectangle {
                            visible: page.testable
                            Layout.fillWidth: true
                            Layout.leftMargin: Theme.space12
                            Layout.rightMargin: Theme.space12
                            Layout.preferredHeight: changesColumn.implicitHeight + 8
                            radius: Theme.radiusXl
                            color: Theme.surface
                            border.color: Theme.border
                            ColumnLayout {
                                id: changesColumn
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.topMargin: Theme.space2
                                spacing: 0
                                Label {
                                    visible: page.testResult.rows.length === 0
                                    Layout.fillWidth: true
                                    Layout.margins: Theme.space8
                                    text: page.testResult.ok ? "No mechanical change. What it says is in its description." : "Fix what is marked on the left to see what it changes."
                                    color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                                Repeater {
                                    model: page.testResult.rows
                                    delegate: Item {
                                        id: changeRow
                                        required property string modelData
                                        required property int index
                                        readonly property var parts: page.splitRow(modelData)
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 40
                                        Rectangle { visible: changeRow.index > 0; anchors.top: parent.top; width: parent.width; height: 1; color: Theme.border }
                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: Theme.space8
                                            anchors.rightMargin: Theme.space8
                                            spacing: Theme.space4
                                            Text { Layout.fillWidth: true; text: changeRow.parts.name; color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight }
                                            Text { visible: changeRow.parts.changed && changeRow.parts.before.length > 0; text: changeRow.parts.before; color: Theme.dim; font.family: Theme.fontMono; font.pixelSize: Theme.fontBodyLarge }
                                            Text { visible: changeRow.parts.changed && changeRow.parts.before.length > 0; text: "→"; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge }
                                            Text {
                                                text: changeRow.parts.after
                                                color: changeRow.parts.changed || changeRow.parts.name.indexOf("New ") === 0 ? Theme.green : Theme.text
                                                font.family: Theme.fontMono; font.pixelSize: Theme.fontBodyLarge
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        Repeater {
                            model: page.testResult.notes
                            delegate: Label {
                                required property string modelData
                                Layout.fillWidth: true
                                Layout.leftMargin: Theme.space12
                                Layout.rightMargin: Theme.space12
                                text: modelData
                                color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                            }
                        }
                        Label {
                            visible: page.editing && !page.testable
                            Layout.fillWidth: true
                            Layout.leftMargin: Theme.space12
                            Layout.rightMargin: Theme.space12
                            text: "A spell does not change a character's numbers, so there is nothing to test. Check the card above."
                            color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                        }

                        Item { Layout.preferredHeight: 20 }
                    }
                }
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
}
