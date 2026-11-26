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
    signal created()
    // "create and return" (C05/C06/C07/C08/C09): asks HomebrewPage to author a brand-new record of this type,
    // prefilled (e.g. a subrace's parent species already chosen); Main.qml wires this through to HomebrewPage and
    // routes its createdFor(type, id) back into receiveCreated below
    signal requestHomebrewCreate(string type, var prefill)
    // id === "": the person discarded rather than saved, nothing to select
    // a ChoiceDialog mid-pick create-and-return trip (C20/C23): {kind, state} captured by onCreateRequested below,
    // consumed by receiveCreated the moment we're back -- null when no such trip is in progress
    property var pendingChoiceResume: null
    // the choice being made in the step itself (CRE-04): at most one is open; its panel is built under its row. `inlineResume` is what a create-and-return
    // trip left for that panel to pick up when it opens
    property string openChoiceId: ""
    // more than one class, and rolled hit points (CRE-01): the classes taken after the first, each {classId, level}; the die result of each level after the very first
    // for a table that rolls (0 for one not yet rolled), in the order the levels are taken
    property var extraClasses: []
    property var hpRolls: []
    readonly property int extraLevels: { let n = 0; for (const e of extraClasses) n += e.level; return n }
    readonly property int totalLevels: level + extraLevels
    readonly property bool rollsHitPoints: tableRules.rollsHitPoints === true
    readonly property bool rollsComplete: hpRolls.length === totalLevels - 1 && hpRolls.every(r => r > 0)
    // everything that goes into the character, as the core takes it; a table that rolls gets its rolls only once every level has one
    readonly property var specValues: ({
        name: charName.trim().length > 0 ? charName.trim() : "New character", rulesetId: rulesetId, classId: classId, raceId: raceId,
        backgroundId: backgroundId, level: level, subclassId: offersSubclass ? subclassId : "", subraceId: subraceId, stats: scores,
        ruleProfileId: ruleProfileId, scoreMethod: method, extraClasses: extraClasses, hpRolls: rollsHitPoints && rollsComplete ? hpRolls : []
    })
    // what each level gave, from the levels as the core takes them (the plan is empty while the character cannot yet be made)
    readonly property var levelPlan: baseDone && totalLevels > 1 ? character.creationLevels(specValues) : []
    readonly property var levelNumbers: { const out = []; for (let n = 1; n <= totalLevels; ++n) out.push(n); return out }
    // the classes that can still be taken, as chips
    readonly property var addableClasses: {
        const taken = [classId]
        for (const e of extraClasses) taken.push(e.classId)
        return options.classes.filter(c => taken.indexOf(c.id) < 0).map(c => ({ id: c.id, label: c.name }))
    }
    // the extra gear taken on top of what the class gives, listed under the equipment (CRE-10)
    property var extras: []
    property var inlineResume: null
    function pendingChoice(id) {
        for (const c of character.pendingChoices) if (c.id === id) return c
        return null
    }
    function receiveCreated(type, id) {
        if (page.pendingChoiceResume && page.pendingChoiceResume.kind === type) {
            const resume = page.pendingChoiceResume
            page.pendingChoiceResume = null
            if (pendingChoice(resume.state.choiceId)) {
                page.inlineResume = resume
                page.openChoiceId = resume.state.choiceId
                return
            }
            return   // the choice no longer exists (resolved some other way while we were away) -- nothing to resume into
        }
        if (type === "race") {
            options = character.creationOptions(rulesetId)
            if (id.length > 0) pickRace(id)
        } else if (type === "subrace") {
            subraces = character.subracesFor(raceId)
            if (id.length > 0) subraceId = id
        } else if (type === "class") {
            options = character.creationOptions(rulesetId)
            if (id.length > 0) pickClass(id)
        } else if (type === "subclass") {
            subclasses = character.subclassesFor(classId)
            if (id.length > 0) subclassId = id
        } else if (type === "background") {
            options = character.creationOptions(rulesetId)
            if (id.length > 0) backgroundId = id
        }
    }

    readonly property var abilities: Rulesets.abilities(rulesetId)
    readonly property var abilityNames: ({ str: "Strength", dex: "Dexterity", con: "Constitution", int: "Intelligence", wis: "Wisdom", cha: "Charisma" })
    readonly property var standardArray: Rulesets.standardArray(rulesetId)
    readonly property int maxLevel: Rulesets.maxLevel(rulesetId)

    // the steps: the first five say who the character is; the rest are what it has to decide, in groups
    // the stages are the ruleset's to declare (MIG-019): their order, their labels and their words
    readonly property var stageList: Rulesets.creationStages(rulesetId)
    readonly property var baseSteps: stageList.filter(s => s.group.length === 0).map(s => ({ id: s.id, label: s.label, when: s.when }))
    // the conditions a declared stage can name (the ruleset says "when", the page says whether it holds); a stage that names one the page does
    // not know is left out
    readonly property var stageConditions: ({ subclassUnlocked: offersSubclass, levelsAhead: totalLevels > 1 })
    readonly property var choiceSteps: stageList.filter(s => s.group.length > 0).map(s => ({
        id: s.id, label: s.label, group: s.group, tint: Theme.accent(s.accent), title: s.title,
        intro: (freeFeat && s.introWhen.freeFeat) ? s.introWhen.freeFeat : s.intro }))
    // 2024 (5.5e) only, and only once the class's own Weapon Mastery feature is on the draft -- not a choice-group
    // step (no entity["choices"] entry behind it; entity["weaponMastery"]["picks"] is tracked state, same as a
    // loadout), so it carries no `group` and is appended to `steps` on its own, not folded into choiceSteps above
    readonly property var masteryStep: ({ id: "mastery", label: "Weapon Mastery", tint: Theme.items, title: "Choose mastered weapons",
        intro: "Your class trains you to use the mastery property of a limited number of weapon kinds. Pick them now; the rules let you swap one after each Long Rest." })

    // the campaign the character is made for, if any (CRE-07): one that exists, or the name of a new one (the page asks CampaignViewModel to do it once the
    // character is kept)
    property var campaigns                    // CampaignViewModel
    property string campaignId: ""
    property bool newCampaignMode: false
    property string newCampaignName: ""
    readonly property var campaignOptions: [{ id: "", label: "None" }]
        .concat(campaigns ? campaigns.campaigns.map(c => ({ id: c.id, label: c.name })) : [])
        .concat([{ id: "__new", label: "New campaign" }])

    property string stepId: "basics"
    property string charName: ""
    property string rulesetId: Rulesets.defaultId()
    property var rulesets: []
    property var options: ({ species: [], classes: [], backgrounds: [] })
    property string raceId: ""
    property string subraceId: ""
    property var subraces: []
    property string classId: ""
    property string subclassId: ""
    property var subclasses: []
    property string backgroundId: ""
    property int level: 1
    property string method: "standard"
    // the table's own rules: the saved house rules the character may be built under (none: as written), and the point buy they allow
    property string ruleProfileId: ""
    property var profiles: []
    readonly property var customProfiles: profiles.filter(p => !p.preset)   // the built-in "as written" sets are the same as choosing none
    property var tableRules: ({ featAtCreation: false, featsEnabled: true, freeFeat: false })   // what the chosen set says about a feat while the character is made
    readonly property bool freeFeat: tableRules.freeFeat === true
    // the highest a typed-in score may go: the table's cap, 20 as written; a table with no cap still needs some top for the + button
    readonly property int scoreCap: tableRules.maxAbilityScore === undefined ? 20 : (tableRules.maxAbilityScore === null ? 99 : tableRules.maxAbilityScore)
    property var pointBuy: ({ budget: 27, minimum: 8, maximum: 15, costs: { "8": 0, "9": 1, "10": 2, "11": 3, "12": 4, "13": 5, "14": 7, "15": 9 } })
    property var scores: ({ str: 15, dex: 14, con: 13, int: 12, wis: 10, cha: 8 })
    // rolled scores (CRE-09): the six results core rolled, which result each ability holds (an index into `rolled`), and the result picked to be given out
    property var rolled: []
    property var rollOrder: ({})
    property int rollPick: -1
    // what each way of making the scores was left at ({scores, rolled, rollOrder} by method), so that a look at another way loses nothing
    property var scoreMemory: ({})
    property string error: ""
    // what the draft's choices are, refreshed whenever the character changes
    property var progress: ({})
    property var rows: []
    // the lists of species, classes and backgrounds: what is typed to narrow them, and how they are ordered
    property string search: ""
    property string sortBy: "name"
    // the filters of the three lists (as the phone app's Filters panel): where it comes from, and what each kind of thing has
    property bool filtersOpen: false
    property string sourceFilter: ""            // "SRD" | "Non-SRD" | "Homebrew" | ""
    property var abilityFilter: []              // species: abilities it raises
    property bool subracesOnly: false           // species
    property bool darkvisionOnly: false         // species
    property string casterFilter: ""            // class: Full Caster | Half Caster | Martial
    property int dieFilter: 0                   // class: 6 | 8 | 10 | 12
    property var saveFilter: []                 // class: saving throws
    property var skillFilter: []                // background: skills it trains
    property bool promptShown: false
    property var savedDraft: ({ exists: false })
    // the specKey and name as they were when the page was made blank: anything else means there is something to keep
    property string pristineKey: ""

    readonly property string speciesWord: Rulesets.term(rulesetId, "origin", "Origin")
    readonly property string speciesWords: Rulesets.term(rulesetId, "origins", "origins")
    readonly property color classTint: classId.length > 0 ? Theme.classColor(classId) : Theme.gold
    readonly property var chosenClass: {
        for (let i = 0; i < options.classes.length; ++i) if (options.classes[i].id === classId) return options.classes[i]
        return null
    }
    readonly property bool offersSubclass: chosenClass !== null && subclasses.length > 0 && chosenClass.subclassLevel > 0 && level >= chosenClass.subclassLevel
    // the point buy rules are core's: what a spread costs and whether the table allows it come from there, never from this page.
    // (pointBuy.budget is read first so that a changed table asks again.)
    readonly property var pointBuyState: method === "pointbuy"
        ? (pointBuy.budget, character.pointBuyStatus(scores, ruleProfileId, rulesetId))
        : ({ valid: true, spent: 0, remaining: 0, reason: "" })
    readonly property int pointsSpent: pointBuyState.spent
    // a buy is finished when the points are spent, or when what is left buys no further step (core says whether a step can be taken)
    readonly property bool pointsUnspent: method === "pointbuy" && pointBuyState.remaining > 0
        && abilities.some(a => character.pointBuyStep(scores, a, 1, ruleProfileId, rulesetId)[a] !== scores[a])
    readonly property bool scoresValid: method === "roll" ? (rolled.length === 6 && character.rollSetValid(scores, rolled)) : pointBuyState.valid && !pointsUnspent
    // everything that goes into the character, as one key: when it changes the draft is no longer this character
    readonly property string specKey: JSON.stringify([rulesetId, ruleProfileId, raceId, subraceId, classId, offersSubclass ? subclassId : "", level, backgroundId, scores, extraClasses, hpRolls])
    // the same without the scores: a change to the scores alone keeps the draft and what was chosen on it (found 2026-11-19: changing a score
    // threw the skill and proficiency picks away)
    // a function, not a binding: the change handler below runs before a second binding on the same properties is brought up to date, and would read
    // the old value (a class change then looked like a change to the scores alone)
    function identityKey() { return JSON.stringify([rulesetId, ruleProfileId, raceId, subraceId, classId, offersSubclass ? subclassId : "", level, backgroundId, extraClasses, hpRolls]) }
    property string draftIdentityKey: ""
    property var draftScores: ({})   // the scores the draft has now

    // a list narrowed by the search and put in the order picked
    function anyOf(wanted, have) {
        if (wanted.length === 0) return true
        for (const w of wanted) if ((have || []).indexOf(w) >= 0) return true
        return false
    }
    function passes(o) {
        const src = o.source || ""
        if (sourceFilter === "SRD" && src.indexOf("SRD ") !== 0) return false
        if (sourceFilter !== "SRD" && sourceFilter.length > 0 && src !== sourceFilter) return false
        if (stepId === "species") {
            if (!anyOf(abilityFilter, o.bonusAbilities)) return false
            if (subracesOnly && !o.hasSubraces) return false
            if (darkvisionOnly && !(o.traits || []).some(t => t.toLowerCase().indexOf("darkvision") >= 0)) return false
        } else if (stepId === "class") {
            if (casterFilter.length > 0 && o.casterType !== casterFilter) return false
            if (dieFilter > 0 && o.hitDie !== dieFilter) return false
            if (!anyOf(saveFilter, o.saves)) return false
        } else if (stepId === "background") {
            if (!anyOf(skillFilter, o.skills)) return false
        }
        return true
    }
    readonly property int activeFilterCount: {
        let n = sourceFilter.length > 0 ? 1 : 0
        if (stepId === "species") n += abilityFilter.length + (subracesOnly ? 1 : 0) + (darkvisionOnly ? 1 : 0)
        else if (stepId === "class") n += (casterFilter.length > 0 ? 1 : 0) + (dieFilter > 0 ? 1 : 0) + saveFilter.length
        else if (stepId === "background") n += skillFilter.length
        return n
    }
    function clearFilters() {
        sourceFilter = ""
        abilityFilter = []
        subracesOnly = false
        darkvisionOnly = false
        casterFilter = ""
        dieFilter = 0
        saveFilter = []
        skillFilter = []
    }
    function toggled(list, id) {
        const next = list.slice()
        const i = next.indexOf(id)
        if (i >= 0) next.splice(i, 1)
        else next.push(id)
        return next
    }
    // every skill the backgrounds train, for the filter
    readonly property var allSkills: {
        const seen = {}
        for (const b of options.backgrounds) for (const k of (b.skills || [])) seen[k] = true
        return Object.keys(seen).sort()
    }
    readonly property var allDice: {
        const seen = {}
        for (const c of options.classes) if (c.hitDie > 0) seen[c.hitDie] = true
        return Object.keys(seen).map(d => parseInt(d)).sort((a, b) => a - b)
    }
    function view(list) {
        const q = search.trim().toLowerCase()
        const out = (list || []).filter(o => (q.length === 0 || o.name.toLowerCase().indexOf(q) >= 0 || (o.summary || "").toLowerCase().indexOf(q) >= 0) && passes(o))
        out.sort((a, b) => {
            if (sortBy === "die" && (b.hitDie || 0) !== (a.hitDie || 0)) return (b.hitDie || 0) - (a.hitDie || 0)
            if (sortBy === "caster" && (a.casterType || "") !== (b.casterType || "")) return (a.casterType || "").localeCompare(b.casterType || "")
            if (sortBy === "source" && (a.source || "") !== (b.source || "")) return (a.source || "").localeCompare(b.source || "")
            return a.name.localeCompare(b.name)
        })
        return out
    }
    function nameIn(list, id) {
        for (const o of list) if (o.id === id) return o.name
        return ""
    }
    function modOf(score) { return character.abilityModifierOf(score) }
    function modText(score) { const m = modOf(score); return (m >= 0 ? "+" : "−") + Math.abs(m) }
    function groupTotal(group) { return progress[group] ? progress[group].total : 0 }
    function groupDone(group) { return progress[group] ? progress[group].done : 0 }

    readonly property bool baseDone: raceId.length > 0 && classId.length > 0 && backgroundId.length > 0 && scoresValid
    readonly property bool ready: charName.trim().length > 0 && baseDone
    readonly property bool hasDraft: character.drafting
    // the steps as shown: a group with nothing to decide is left out once the draft is there to say so -- except
    // equipment, always offered (an extra item is a standing table allowance, not a required pick), and spells, kept whenever
    // the character can cast at all (an extra spell needs somewhere to put it). Feats are offered when the table gives a free feat
    // at creation, or when there are improvements and feats to decide: the draft says so, and before it exists core does
    readonly property bool improvementsAhead: !hasDraft && classId.length > 0 && character.improvementsAhead(classId, level, ruleProfileId, rulesetId) > 0
    readonly property var steps: {
        const out = page.baseSteps.filter(s => !s.when || page.stageConditions[s.when] === true)
        for (const s of page.choiceSteps) {
            if (s.group === "feats") { if (freeFeat || (hasDraft ? groupTotal(s.group) > 0 : improvementsAhead)) out.push(s); continue }
            if (!hasDraft) { out.push(s); continue }
            if (s.group === "equipment") { out.push(s); continue }
            if (s.group === "spells" && character.canCast) { out.push(s); continue }
            if (groupTotal(s.group) > 0) out.push(s)
        }
        if (hasDraft && character.weaponMastery.capacity > 0) out.push(page.masteryStep)
        return out
    }
    readonly property var currentStep: {
        for (const s of steps) if (s.id === stepId) return s
        return steps[0]
    }
    readonly property int stepIndex: {
        for (let i = 0; i < steps.length; ++i) if (steps[i].id === stepId) return i
        return 0
    }
    readonly property bool isChoiceStep: !!currentStep.group
    readonly property int choicesLeft: {
        let n = 0
        for (const s of choiceSteps) n += groupTotal(s.group) - groupDone(s.group)
        return n
    }
    readonly property int choicesMade: {
        let n = 0
        for (const s of choiceSteps) n += groupDone(s.group)
        return n
    }
    // first level takes the whole die; each later one the average, as the character is made
    readonly property int hpEstimate: {
        if (levelPlan.length > 0) { let total = 0; for (const row of levelPlan) total += row.hitPoints; return total }
        if (!chosenClass || chosenClass.hitDie <= 0) return 0
        return character.hitPointEstimate(chosenClass.hitDie, level, scores.con, ruleProfileId, rulesetId)
    }

    function summaryOf(id) {
        switch (id) {
        case "basics": return charName.trim().length > 0 ? charName.trim() : "Not named yet"
        case "species": return raceId.length > 0 ? nameIn(options.species, raceId) + (subraceId.length > 0 ? " (" + nameIn(subraces, subraceId) + ")" : "") : "Not chosen"
        case "class": {
            if (classId.length === 0) return "Not chosen"
            let text = nameIn(options.classes, classId) + ", level " + level
            for (const e of extraClasses) text += " / " + nameIn(options.classes, e.classId) + " " + e.level
            return text
        }
        case "levels": return totalLevels + " levels, " + (rollsHitPoints && !rollsComplete ? "hit points not rolled yet" : "about " + hpEstimate + " hit points")
        case "subclass": return subclassId.length > 0 ? nameIn(subclasses, subclassId) : "Choose later"
        case "background": return backgroundId.length > 0 ? nameIn(options.backgrounds, backgroundId) : "Not chosen"
        case "scores": return method === "pointbuy" ? pointsSpent + " of " + pointBuy.budget + " points" : method === "standard" ? "Standard array" : method === "roll" ? (rolled.length === 6 ? "Rolled" : "Not rolled yet") : "Set by hand"
        case "mastery": return character.weaponMastery.mastered.length + " of " + character.weaponMastery.capacity + " chosen"
        }
        for (const s of choiceSteps) {
            if (s.id !== id) continue
            if (!hasDraft) return "After the steps above"
            const total = groupTotal(s.group), done = groupDone(s.group)
            return total === 0 ? "Nothing required" : done === total ? "All " + total + " chosen" : done + " of " + total + " chosen"
        }
        return ""
    }
    function completeOf(id) {
        switch (id) {
        case "basics": return charName.trim().length > 0
        case "species": return raceId.length > 0
        case "class": return classId.length > 0
        case "subclass": return subclassId.length > 0
        case "levels": return !rollsHitPoints || rollsComplete
        case "background": return backgroundId.length > 0
        case "scores": return scoresValid
        case "mastery": return character.weaponMastery.mastered.length >= character.weaponMastery.capacity
        }
        for (const s of choiceSteps) {
            if (s.id === id) return hasDraft && groupTotal(s.group) > 0 && groupDone(s.group) === groupTotal(s.group)
        }
        return false
    }

    // the page's own state, as it is kept in the file beside the draft document
    readonly property string stateJson: JSON.stringify({
        name: charName, rulesetId: rulesetId, ruleProfileId: ruleProfileId, raceId: raceId, subraceId: subraceId, classId: classId, subclassId: subclassId,
        level: level, backgroundId: backgroundId, method: method, scores: scores, rolled: rolled, rollOrder: rollOrder, scoreMemory: scoreMemory, extraClasses: extraClasses, hpRolls: hpRolls, stepId: stepId,
        campaignId: campaignId, newCampaignMode: newCampaignMode, newCampaignName: newCampaignName
    })
    readonly property bool touched: charName.trim().length > 0 || specKey !== pristineKey || hasDraft
    function saveNow() { if (touched) character.saveBuilderDraft(stateJson) }
    Timer { id: saveTimer; interval: 600; onTriggered: page.saveNow() }
    onStateJsonChanged: saveTimer.restart()
    onVisibleChanged: {
        // asked once, the first time the page is shown: an unfinished character is offered back
        if (visible && !promptShown) {
            promptShown = true
            savedDraft = character.savedBuilderDraft()
            if (savedDraft.exists && !touched) resumePopup.open()
        }
    }
    function applyState(st) {
        rulesets = character.creationRulesets()
        rulesetId = st.rulesetId || rulesetId
        ruleProfileId = st.ruleProfileId || ""
        options = character.creationOptions(rulesetId)
        charName = st.name || ""
        nameField.text = charName
        raceId = st.raceId || ""
        subraces = raceId.length > 0 ? character.subracesFor(raceId) : []
        subraceId = st.subraceId || ""
        classId = st.classId || ""
        subclasses = classId.length > 0 ? character.subclassesFor(classId) : []
        subclassId = st.subclassId || ""
        level = st.level || 1
        backgroundId = st.backgroundId || ""
        method = st.method || "standard"
        scores = st.scores || scores
        rolled = st.rolled || []
        rollOrder = st.rollOrder || ({})
        scoreMemory = st.scoreMemory || ({})
        extraClasses = st.extraClasses || []
        hpRolls = st.hpRolls || []
        rollPick = -1
        campaignId = st.campaignId || ""
        newCampaignMode = st.newCampaignMode === true
        newCampaignName = st.newCampaignName || ""
        campaignNameField.text = newCampaignName
        refreshRules()
        pristineKey = ""
    }
    // the saved house rules that fit these rules, and the point buy the chosen set allows; a set deleted since is let go
    function refreshRules() {
        profiles = character.creationProfiles(rulesetId)
        if (ruleProfileId.length > 0 && !profiles.some(p => p.id === ruleProfileId)) ruleProfileId = ""
        pointBuy = character.pointBuyFor(ruleProfileId, rulesetId)
        tableRules = character.creationRules(ruleProfileId, rulesetId)
        // a table of single-class characters: any further class chosen under another table is let go
        if (tableRules.allowMulticlass === false && extraClasses.length > 0) extraClasses = []
        // scores bought on another table may not be buyable on this one (or may cost more than it allows): start the buy again
        if (method === "pointbuy" && !character.pointBuyStatus(scores, ruleProfileId, rulesetId).valid) startMethod("pointbuy")
    }
    // a table that is chosen names how its characters' scores are made, and the step starts on that way (the player can still take another, as the phone
    // app lets them); leaving the tables for the book's own rules leaves the way the player had taken
    onRuleProfileIdChanged: {
        refreshRules()
        if (ruleProfileId.length > 0) setMethod(tableRules.abilityMode || "standard")
    }
    function resume() {
        let st = ({})
        try { st = JSON.parse(savedDraft.state) } catch (e) { st = ({}) }
        applyState(st)
        // the document goes back last: changing a property above would have ended a draft that was already there
        const hadDocument = savedDraft.hasDocument && character.restoreSavedDraftDocument()
        if (hadDocument) {   // the draft that comes back was made from the page's state as it was kept
            draftIdentityKey = identityKey()
            draftScores = Object.assign({}, scores)
        }
        reloadChoices()
        let wanted = st.stepId || "basics"
        let isChoice = false
        for (const c of choiceSteps) if (c.id === wanted) isChoice = true
        stepId = (isChoice && !hadDocument) ? "scores" : wanted
    }

    function reloadChoices() {
        progress = character.choiceProgress()
        const s = currentStep
        rows = (s && s.group && character.drafting) ? character.choicesOf(s.group) : []
        extras = character.drafting ? character.additionalEquipment() : []
    }
    onStepIdChanged: {
        openChoiceId = ""   // a choice open in the step stays with that step
        if (stepId === "basics" || stepId === "scores") refreshRules()   // a set may have been made or changed on the Characters page since
        search = ""
        sortBy = "name"
        filtersOpen = false
        reloadChoices()
    }
    Connections {
        target: page.character
        function onChanged() { page.reloadChoices() }
    }

    // the draft: made when the first five steps are done and a choice step is asked for
    function ensureDraft() {
        if (!baseDone) return false
        if (character.drafting) return true
        const why = character.beginDraft(specValues)
        if (why.length > 0) {
            error = why
            return false
        }
        error = ""
        draftIdentityKey = identityKey()
        draftScores = Object.assign({}, scores)
        character.setCreationCampaign(newCampaignMode ? "" : campaignId)   // its choices keep to that campaign's package rules
        reloadChoices()
        return true
    }
    // a change to who the character is: the draft, and what was chosen on it, is gone
    // the skills and tools added by hand go with a draft that is started again; the page says so instead of letting them vanish
    property bool extrasCleared: false
    onSpecKeyChanged: {
        if (!character.drafting) return
        if (identityKey() === draftIdentityKey) {
            // only the scores: the draft takes them once they are a finished set (a point buy half spent waits), and keeps its picks
            if (!scoresValid || JSON.stringify(scores) === JSON.stringify(draftScores)) return
            const why = character.setDraftScores(specValues, draftScores)
            if (why.length === 0) {
                draftScores = Object.assign({}, scores)
                error = ""
                reloadChoices()
                return
            }
        }
        if (character.customFeatures.length > 0) extrasCleared = true
        character.discardDraft()
        reloadChoices()
    }
    onCampaignIdChanged: if (character.drafting) { character.setCreationCampaign(newCampaignMode ? "" : campaignId); reloadChoices() }
    onCharNameChanged: if (character.drafting) character.setDraftName(charName.trim().length > 0 ? charName.trim() : "New character")

    function goTo(id) {
        for (const s of choiceSteps) {
            if (s.id === id) {
                if (!ensureDraft()) {
                    // what is still missing before there is a character to decide for
                    stepId = raceId.length === 0 ? "species" : classId.length === 0 ? "class" : backgroundId.length === 0 ? "background" : "scores"
                    return
                }
                break
            }
        }
        stepId = id
    }
    function next() { if (stepIndex < steps.length - 1) goTo(steps[stepIndex + 1].id) }
    function back() { if (stepIndex > 0) goTo(steps[stepIndex - 1].id) }

    function start() {
        error = ""
        if (character.drafting) character.discardDraft()
        stepId = "basics"
        charName = ""
        nameField.text = ""
        campaignId = ""
        newCampaignMode = false
        newCampaignName = ""
        campaignNameField.text = ""
        extraClasses = []
        hpRolls = []
        rulesets = character.creationRulesets()
        if (rulesets.length === 0) return
        if (!rulesets.some(r => r.id === rulesetId)) rulesetId = rulesets[0].id
        ruleProfileId = ""
        loadRuleset(rulesetId)
        level = 1
        scoreMemory = ({})
        startMethod("standard")
        reloadChoices()
        pristineKey = specKey
    }
    // throws away what was in progress and starts again from nothing
    function startOver() {
        character.clearSavedBuilderDraft()
        start()
    }
    function loadRuleset(id) {
        clearFilters()
        rulesetId = id
        refreshRules()
        options = character.creationOptions(id)
        raceId = options.species.length > 0 ? options.species[0].id : ""
        classId = options.classes.length > 0 ? options.classes[0].id : ""
        backgroundId = options.backgrounds.length > 0 ? options.backgrounds[0].id : ""
        subclassId = ""
        subclasses = classId.length > 0 ? character.subclassesFor(classId) : []
        subraceId = ""
        subraces = raceId.length > 0 ? character.subracesFor(raceId) : []
    }
    function pickRace(id) {
        raceId = id
        subraceId = ""
        subraces = character.subracesFor(id)
    }
    function pickClass(id) {
        classId = id
        subclassId = ""
        subclasses = character.subclassesFor(id)
        clearRolls()
        // the class just chosen cannot also be an extra one
        extraClasses = extraClasses.filter(e => e.classId !== id)
    }
    // ── more than one class, and the rolls (CRE-01) ──
    function dieOf(id) {
        for (const c of options.classes) if (c.id === id) return c.hitDie
        return 0
    }
    // the class of a character level (1 = the very first), in the order the levels are taken
    function classOfLevel(n) {
        if (n <= level) return classId
        let left = n - level
        for (const e of extraClasses) {
            if (left <= e.level) return e.classId
            left -= e.level
        }
        return ""
    }
    function clearRolls() { if (hpRolls.length > 0) hpRolls = [] }
    onTotalLevelsChanged: clearRolls()
    function addExtraClass(id) {
        if (id.length === 0 || totalLevels >= maxLevel || id === classId || extraClasses.some(e => e.classId === id)) return
        extraClasses = extraClasses.concat([{ classId: id, level: 1 }])
    }
    function setExtraLevel(id, value) {
        extraClasses = extraClasses.map((e) => {
            if (e.classId !== id) return e
            const next = Math.max(1, Math.min(value, e.level + maxLevel - totalLevels))
            // a subclass belongs to the levels that unlock it: with fewer levels there is none to keep
            const keep = e.subclassId && next >= classUnlockLevel(id) ? e.subclassId : ""
            return { classId: e.classId, level: next, subclassId: keep }
        })
    }
    // the level a class chooses its subclass at (0: it has none to choose)
    function classUnlockLevel(id) {
        for (const c of options.classes) if (c.id === id) return c.subclassLevel
        return 0
    }
    function setExtraSubclass(id, subclassId) {
        extraClasses = extraClasses.map(e => e.classId !== id ? e : { classId: e.classId, level: e.level, subclassId: subclassId })
    }
    function removeExtraClass(id) { extraClasses = extraClasses.filter(e => e.classId !== id) }
    // a roll for a character level after the first: whole numbers on the level's die, nothing else
    function setHpRoll(n, value) {
        const v = parseInt(value, 10)
        const die = dieOf(classOfLevel(n))
        if (n < 2 || n > totalLevels || isNaN(v) || v < 1 || v > die) return
        const next = hpRolls.length === totalLevels - 1 ? hpRolls.slice() : new Array(totalLevels - 1).fill(0)
        next[n - 2] = v
        hpRolls = next
    }
    function hpRollText(n) { return hpRolls.length === totalLevels - 1 && hpRolls[n - 2] > 0 ? String(hpRolls[n - 2]) : "" }
    function rollHitPointsFor(n) { setHpRoll(n, character.rollHitDie(dieOf(classOfLevel(n)))) }
    function rollAllHitPoints() {
        const next = []
        for (let n = 2; n <= totalLevels; ++n) next.push(character.rollHitDie(dieOf(classOfLevel(n))))
        hpRolls = next
    }
    // another way of making the scores: the way being left keeps what was set in it, and the way taken comes back as it was left
    function setMethod(m) {
        if (m === method) return
        const memory = Object.assign({}, scoreMemory)
        memory[method] = { scores: scores, rolled: rolled, rollOrder: rollOrder }
        scoreMemory = memory
        const kept = memory[m]
        // a buy kept from another table may not be buyable on this one: that one starts again
        if (!kept || (m === "pointbuy" && !character.pointBuyStatus(kept.scores, ruleProfileId, rulesetId).valid)) { startMethod(m); return }
        method = m
        rolled = kept.rolled
        rollOrder = kept.rollOrder
        rollPick = -1
        scores = kept.scores
    }
    // a way of making the scores from its beginning
    function startMethod(m) {
        method = m
        rolled = []
        rollOrder = ({})
        rollPick = -1
        if (m === "standard") scores = { str: 15, dex: 14, con: 13, int: 12, wis: 10, cha: 8 }
        else if (m === "pointbuy") scores = character.pointBuyStart(ruleProfileId, rulesetId)
        else scores = { str: 10, dex: 10, con: 10, int: 10, wis: 10, cha: 10 }
    }
    // rolled scores: core rolls six, which are given out in the order rolled; the player moves them by picking a result and then an ability
    function rollScores() {
        rolled = character.rollAbilityScores()
        const order = {}
        for (let i = 0; i < abilities.length; ++i) order[abilities[i]] = i
        rollOrder = order
        rollPick = -1
        scoresFromRolls()
    }
    function scoresFromRolls() {
        const next = {}
        for (const a of abilities) next[a] = rolled[rollOrder[a]]
        scores = next
    }
    function pickRolled(index) { rollPick = rollPick === index ? -1 : index }
    // the picked result goes to this ability, and the result the ability had goes to whoever held the picked one: nothing is lost, nothing made twice
    function giveRoll(ability) {
        if (method !== "roll" || rollPick < 0 || rolled.length !== 6) return
        const order = Object.assign({}, rollOrder)
        const own = order[ability]
        for (const a of abilities) if (a !== ability && order[a] === rollPick) order[a] = own
        order[ability] = rollPick
        rollOrder = order
        rollPick = -1
        scoresFromRolls()
    }
    // standard array: giving an ability a value takes it from whoever had it
    function giveValue(ability, value) {
        const next = Object.assign({}, scores)
        for (const a of abilities) if (a !== ability && next[a] === value) next[a] = next[ability]
        next[ability] = value
        scores = next
    }
    // a score typed in Manual: kept to 3 and the table's cap, as - and + keep it; what is not a number leaves the score as it was
    function setScore(ability, value) {
        if (isNaN(value)) { scores = Object.assign({}, scores); return }   // a reassignment puts the field back to the score
        const next = Object.assign({}, scores)
        next[ability] = Math.max(3, Math.min(scoreCap, value))
        scores = next
    }
    function bump(ability, delta) {
        if (method === "pointbuy") {
            // core takes the step, or refuses it (a score the table does not sell, or points that cannot pay for it)
            scores = character.pointBuyStep(scores, ability, delta, ruleProfileId, rulesetId)
            return
        }
        const next = Object.assign({}, scores)
        next[ability] = Math.max(3, Math.min(scoreCap, next[ability] + delta))
        scores = next
    }
    // an ordinary choice is made in the step, under its row; an ability score improvement or a feat is the rare kind that keeps a dialog
    function openChoice(id) {
        const c = pendingChoice(id)
        if (!c) return
        if (c.mode === "asi") { choiceDialog.openFor(c); return }
        openChoiceId = openChoiceId === id ? "" : id
    }
    function create() {
        if (!ready) return
        if (!ensureDraft()) return
        character.setDraftName(charName.trim())
        const why = character.commitDraft()
        if (why.length > 0) {
            error = why
            return
        }
        error = ""
        character.clearSavedBuilderDraft()
        // the character is kept: into the party of the campaign it was made for, or of a new one
        if (campaigns) campaigns.joinOrCreate(character.currentId(), campaignId, newCampaignMode ? newCampaignName : "")
        created()
        start()
    }

    Component.onCompleted: {
        start()
        // screenshots: GRIMOIRE_DEBUG_OPEN=step:<id> shows that step, with a name filled in (the choice steps need a draft)
        if (typeof debugOpen === "string" && debugOpen.indexOf("step:") === 0) {
            charName = "Mira Ashgrove"
            nameField.text = charName
            let id = debugOpen.substring(5)
            // "class+filters": the filters panel open as well
            const withFilters = id.indexOf("+filters") >= 0
            if (withFilters) id = id.replace("+filters", "")
            Qt.callLater(() => { filtersOpen = withFilters })
            if (id === "wizard") {
                pickClass("wizard")
                level = 3
                goTo("skills")
            } else {
                goTo(id)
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
            Text { text: "Resume character creation?"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
            Label {
                Layout.fillWidth: true
                text: "You have an unfinished character" + (page.savedDraft.name ? " (\u201C" + page.savedDraft.name + "\u201D)" : "") + ". Continue where you left off, or start a new one."
                color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                Item { Layout.fillWidth: true }
                PushButton { objectName: "resumeStartNew"; text: "Start new"; onClicked: { page.startOver(); resumePopup.close() } }
                PushButton { objectName: "resumeContinue"; text: "Resume"; primary: true; onClicked: { page.resume(); resumePopup.close() } }
            }
        }
    }

    ChoiceDialog {
        id: choiceDialog
        character: page.character
        // C20/C23: jump to Homebrew to author the missing item/spell, then come straight back to this exact pick
        onCreateRequested: (kind, state) => {
            page.pendingChoiceResume = { kind: kind, state: state }
            choiceDialog.close()
            page.requestHomebrewCreate(kind, { rulesetId: page.rulesetId })
        }
    }

    property string extraSpellError: ""

    // "+ Add an extra item" (C16): one combined browse list, since findItems() already merges the person's own
    // homebrew in with the packs -- mobile's separate Library/Homebrew buttons collapse to one list here
    C.Popup {
        id: extraItemDialog
        modal: true
        focus: true
        parent: C.Overlay.overlay
        anchors.centerIn: parent
        width: 460
        height: 520
        padding: Theme.space10
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space6
            Text { text: "Add an extra item"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
            FieldInput {
                id: extraItemSearch
                objectName: "extraItemSearch"
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                leftPadding: Theme.space6
                placeholderText: "Search by name"
                placeholderTextColor: Theme.dim
                color: Theme.text
                font.pixelSize: Theme.fontEmphasis
                font.family: Theme.fontUi
                background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: extraItemSearch.activeFocus ? Theme.gold : Theme.border }
                onTextEdited: extraItemResults.model = page.character.findItems(text)
            }
            ListView {
                id: extraItemResults
                objectName: "extraItemResults"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 0
                C.ScrollBar.vertical: C.ScrollBar {}
                delegate: Rectangle {
                    id: itemRow
                    required property var modelData
                    width: ListView.view.width
                    height: 40
                    color: hover.containsMouse ? Theme.surface : "transparent"
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.space4
                        anchors.rightMargin: Theme.space4
                        spacing: Theme.space5
                        Label { text: itemRow.modelData.name; Layout.fillWidth: true; elide: Text.ElideRight }
                        Label { text: itemRow.modelData.kind; color: Theme.dim; font.pixelSize: Theme.fontBody }
                        Label { text: itemRow.modelData.cost; color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.preferredWidth: 60; horizontalAlignment: Text.AlignRight }
                    }
                    Tappable {
                        id: hover
                        anchors.fill: parent
                        hoverEnabled: true
                        name: "Add " + itemRow.modelData.name
                        onClicked: { page.character.addAdditionalEquipment(itemRow.modelData.id); extraItemDialog.close() }
                    }
                }
            }
            PushButton { Layout.alignment: Qt.AlignHCenter; text: "Close"; onClicked: extraItemDialog.close() }
        }
    }

    // "+ Make a simple custom item" (CRE-10; the phone's "Create Simple Custom Item"): a name, properties and a description; made once in the person's library
    // and taken as extra gear
    C.Popup {
        id: customItemDialog
        property string itemName: ""
        property string itemProperties: ""
        property string itemDescription: ""
        modal: true
        focus: true
        parent: C.Overlay.overlay
        anchors.centerIn: parent
        width: 460
        padding: Theme.space10
        closePolicy: C.Popup.CloseOnEscape
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space6
            Text { text: "Make a simple custom item"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
            FieldText { id: customItemNameField; objectName: "customItemName"; Layout.fillWidth: true; label: "Name"; placeholder: "What is it called?"; onEdited: v => customItemDialog.itemName = v }
            FieldText { id: customItemPropertiesField; objectName: "customItemProperties"; Layout.fillWidth: true; label: "Properties (optional, comma-separated)"; placeholder: "e.g. fragile, magical"; onEdited: v => customItemDialog.itemProperties = v }
            FieldText { id: customItemDescriptionField; objectName: "customItemDescription"; Layout.fillWidth: true; label: "Description (optional)"; multiline: true; onEdited: v => customItemDialog.itemDescription = v }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { text: "Cancel"; Layout.fillWidth: true; onClicked: customItemDialog.close() }
                PushButton {
                    objectName: "customItemCreate"
                    text: "Create and add"
                    primary: true
                    Layout.fillWidth: true
                    enabled: customItemDialog.itemName.trim().length > 0
                    onClicked: {
                        const id = page.character.createSimpleItem(customItemDialog.itemName, customItemDialog.itemProperties, customItemDialog.itemDescription)
                        if (id.length > 0) {
                            page.character.addAdditionalEquipment(id)
                            customItemDialog.close()
                        }
                    }
                }
            }
        }
    }

    // the spells a class that prepares has ready (CRE-05), chosen from its list or its spellbook
    readonly property bool preparing: page.character.spellCards.length >= 0 && page.character.preparedClasses().length > 0
    // what the classes taken so far lack in abilities for each other (CRE-01): told here, held to when a level is taken in a new class later
    readonly property var multiclassNeeds: baseDone && extraClasses.length > 0 ? page.character.multiclassLacksFor(specValues) : []
    readonly property string preparedLine: page.character.spellCards.length >= 0 ? page.character.preparedSummary().line : ""
    PrepareSpellsDialog { id: builderPrepareDialog; objectName: "builderPrepareDialog"; character: page.character }

    // the spells the character has: not offered again by the extra spell search, and listed on the spells step (asked 2026-11-19)
    readonly property var takenSpellIds: (page.character.spellCards, page.character.spellsTaken(""))
    readonly property var chosenSpells: (page.character.spellCards, page.character.spellsChosen())
    property string extraSpellAdded: ""   // the name of the spell just added, said under the search
    // one call from the row: a spell added leaves the list, which takes the row (and what its handler would do next) away with it
    function addExtraSpell(id, name) {
        extraSpellError = character.addSpell(id)
        extraSpellAdded = extraSpellError.length === 0 ? name : ""
    }
    // "+ Add an extra spell" (C21): kept open after a pick so a refusal (e.g. "already known") is visible, not silent
    C.Popup {
        id: extraSpellDialog
        property var rows: []   // what the search found
        modal: true
        focus: true
        parent: C.Overlay.overlay
        anchors.centerIn: parent
        width: 460
        height: 700
        padding: Theme.space10
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space6
            Text { text: "Add an extra spell"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
            FieldInput {
                id: extraSpellSearch
                objectName: "extraSpellSearch"
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                leftPadding: Theme.space6
                placeholderText: "Search by name"
                placeholderTextColor: Theme.dim
                color: Theme.text
                font.pixelSize: Theme.fontEmphasis
                font.family: Theme.fontUi
                background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: extraSpellSearch.activeFocus ? Theme.gold : Theme.border }
                onTextEdited: extraSpellDialog.rows = page.character.findSpells(text)
            }
            SpellFilterBar {
                id: extraSpellBar
                objectName: "extraSpellFilters"
                Layout.fillWidth: true
                showSearch: false
                character: page.character
                spellIds: extraSpellDialog.rows.map(r => r.id)
            }
            SpellDetailDrawer { id: extraSpellDrawer; character: page.character }
            Label { visible: page.extraSpellError.length > 0; text: page.extraSpellError; color: Theme.red; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
            Label {
                objectName: "extraSpellAdded"
                visible: page.extraSpellAdded.length > 0 && page.extraSpellError.length === 0
                text: "\u2713 " + page.extraSpellAdded + " added. " + page.chosenSpells.length + " spell" + (page.chosenSpells.length === 1 ? "" : "s") + " in all."
                color: Theme.green; font.pixelSize: Theme.fontBodyLarge; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
            ListView {
                id: extraSpellResults
                objectName: "extraSpellResults"
                model: extraSpellDialog.rows.filter(r => extraSpellBar.allows(r.id) && page.takenSpellIds.indexOf(r.id) < 0)
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 0
                C.ScrollBar.vertical: C.ScrollBar {}
                delegate: Rectangle {
                    id: spellRow
                    required property var modelData
                    width: ListView.view.width
                    height: 40
                    color: hover.containsMouse ? Theme.surface : "transparent"
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.space4
                        anchors.rightMargin: Theme.space4
                        spacing: Theme.space5
                        Label { text: spellRow.modelData.name; Layout.fillWidth: true; elide: Text.ElideRight }
                        Label { text: spellRow.modelData.level === 0 ? "Cantrip" : "Level " + spellRow.modelData.level; color: Theme.dim; font.pixelSize: Theme.fontBody }
                        PushButton {
                            objectName: "extraSpellDetails_" + spellRow.modelData.id
                            implicitHeight: 24
                            text: "Details"
                            onClicked: extraSpellDrawer.openFor(spellRow.modelData.id)
                        }
                    }
                    Tappable {
                        id: hover
                        anchors.fill: parent
                        z: -1
                        hoverEnabled: true
                        name: "Add " + spellRow.modelData.name
                        onClicked: page.addExtraSpell(spellRow.modelData.id, spellRow.modelData.name)
                    }
                }
            }
            PushButton { Layout.alignment: Qt.AlignHCenter; text: "Close"; onClicked: extraSpellDialog.close() }
        }
    }

    // a homebrew ruleset made from the first step: saved like any rule profile, then chosen for this character
    RuleProfileDialog {
        id: builderRules
        objectName: "builderRules"
        character: page.character
        onSaved: id => { page.refreshRules(); page.ruleProfileId = id; page.refreshRules(); close() }
    }

    // another skill or tool (D9): a feature added by hand, as on the sheet; the view model refuses it while the table locks free editing
    property string extraError: ""
    function addExtra(trait) {
        const why = page.character.addCustomFeature(trait)
        page.extraError = why
        if (why.length === 0) page.extrasCleared = false
        return why.length === 0
    }
    C.Popup {
        id: extraSkillDialog
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 560
        padding: Theme.space11
        property string skill: ""
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space6
            Text { text: "Add another skill"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
            Chips {
                objectName: "extraSkillChoice"
                Layout.fillWidth: true; pills: true
                options: page.character.skills.filter(s => !s.trained).map(s => ({ id: s.id, label: s.name }))
                value: extraSkillDialog.skill
                onPicked: id => extraSkillDialog.skill = id
            }
            Label { visible: page.extraError.length > 0; Layout.fillWidth: true; text: page.extraError; textFormat: Text.PlainText; color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: extraSkillDialog.close() }
                PushButton {
                    objectName: "extraSkillSave"
                    Layout.fillWidth: true; primary: true; text: "Add"
                    enabled: extraSkillDialog.skill.length > 0
                    onClicked: {
                        const row = page.character.skills.find(s => s.id === extraSkillDialog.skill)
                        const t = page.character.newCustomTrait()
                        t.name = "Extra skill: " + (row ? row.name : extraSkillDialog.skill)
                        t.effectKind = "skill_proficiency"
                        t.skillTarget = extraSkillDialog.skill
                        if (page.addExtra(t)) extraSkillDialog.close()
                    }
                }
            }
        }
    }
    C.Popup {
        id: extraLanguageDialog
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 560
        padding: Theme.space11
        property string language: ""
        property var choices: []
        function openDialog() {
            language = ""
            page.extraError = ""
            choices = page.character.languagesToAdd().map(l => ({ id: l.id, label: l.name }))   // read once: the list does not change while it is open
            open()
        }
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space6
            Text { text: "Add another language"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
            Label { visible: extraLanguageDialog.choices.length === 0; text: "The character speaks every language there is to pick."; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge }
            Chips {
                objectName: "extraLanguageChoice"
                Layout.fillWidth: true; pills: true
                options: extraLanguageDialog.choices
                value: extraLanguageDialog.language
                onPicked: id => extraLanguageDialog.language = id
            }
            Label { visible: page.extraError.length > 0; Layout.fillWidth: true; text: page.extraError; textFormat: Text.PlainText; color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: extraLanguageDialog.close() }
                PushButton {
                    objectName: "extraLanguageSave"
                    Layout.fillWidth: true; primary: true; text: "Add"
                    enabled: extraLanguageDialog.language.length > 0
                    onClicked: {
                        page.extraError = page.character.addExtraLanguage(extraLanguageDialog.language)
                        if (page.extraError.length === 0) { page.extrasCleared = false; extraLanguageDialog.close() }
                    }
                }
            }
        }
    }
    C.Popup {
        id: extraToolDialog
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 420
        padding: Theme.space11
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space6
            Text { text: "Add another tool"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
            FieldInput {
                id: extraToolField
                objectName: "extraToolName"
                Layout.fillWidth: true
                implicitHeight: 36
                leftPadding: Theme.space5
                placeholderText: "e.g. Thieves' tools"
                placeholderTextColor: Theme.dim
                color: Theme.text
                font.pixelSize: Theme.fontEmphasis; font.family: Theme.fontUi
                background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: extraToolField.activeFocus ? Theme.gold : Theme.border }
                onAccepted: extraToolSave.clicked()
            }
            Label { visible: page.extraError.length > 0; Layout.fillWidth: true; text: page.extraError; textFormat: Text.PlainText; color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: extraToolDialog.close() }
                PushButton {
                    id: extraToolSave
                    objectName: "extraToolSave"
                    Layout.fillWidth: true; primary: true; text: "Add"
                    // a tool already added by hand is not added again (the skill list leaves out skills the character has)
                    readonly property bool alreadyThere: page.character.customFeatures.some(f => f.name.toLowerCase() === ("Extra tool: " + extraToolField.text.trim()).toLowerCase())
                    enabled: extraToolField.text.trim().length > 0 && !alreadyThere
                    onClicked: {
                        const name = extraToolField.text.trim()
                        const t = page.character.newCustomTrait()
                        t.name = "Extra tool: " + name
                        t.effectKind = "tool_proficiency"
                        t.toolName = name
                        if (page.addExtra(t)) extraToolDialog.close()
                    }
                }
            }
        }
    }

    CreationDetailDialog {
        id: detailDialog
        objectName: "creationDetailDialog"
        character: page.character
        onChoose: {
            if (kind === "species") page.pickRace(recordId)
            else if (kind === "class") page.pickClass(recordId)
            else if (kind === "background") page.backgroundId = recordId
        }
    }

    // a choice as a card: what it is called, a line about it, a colour of its own; picked ones are lit
    component ChoiceCard: Rectangle {
        id: cc
        property string title: ""
        property string detail: ""
        property string badge: ""          // a short mark beside the name (a class's hit die)
        property color badgeTint: Theme.muted
        property string note: ""           // a line of its own under the name (what a species adds to the scores)
        property string source: ""         // where it comes from: SRD 5.1, Non-SRD, Homebrew
        property color tint: Theme.gold
        property bool on: false
        property bool hasDetails: false
        property string iconUri: ""        // the record's picture, as a small icon beside the name (photos plan)
        signal picked()
        signal detailsRequested()
        implicitHeight: note.length > 0 ? 116 : 96
        radius: Theme.radius2xl
        color: Qt.rgba(tint.r, tint.g, tint.b, on ? 0.22 : (ccArea.containsMouse ? 0.12 : 0.06))
        border.color: on ? tint : Qt.rgba(tint.r, tint.g, tint.b, 0.35)
        border.width: on ? 2 : 1
        Rectangle { x: 0; y: 12; width: 4; height: parent.height - 24; radius: Theme.radiusFull; color: cc.tint; opacity: cc.on ? 1 : 0.5 }
        Tappable { id: ccArea; anchors.fill: parent; hoverEnabled: true; name: cc.title; checkable: true; checked: cc.on; ringRadius: 12; onClicked: cc.picked() }
        ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.space8
            anchors.rightMargin: Theme.space6
            anchors.topMargin: Theme.space5
            anchors.bottomMargin: Theme.space4
            spacing: Theme.space1
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                Image {
                    objectName: "cardPicture"
                    visible: cc.iconUri.length > 0
                    source: cc.iconUri
                    Layout.preferredWidth: 28; Layout.preferredHeight: 28
                    sourceSize.width: 56; sourceSize.height: 56
                    fillMode: Image.PreserveAspectCrop
                    Accessible.ignored: true   // the card is named after its title
                }
                Text { Layout.fillWidth: true; text: cc.title; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.DemiBold; elide: Text.ElideRight }
                Rectangle {
                    visible: cc.badge.length > 0
                    Layout.preferredHeight: 20; Layout.preferredWidth: badgeText.implicitWidth + 14; radius: Theme.radiusFull
                    color: Qt.rgba(cc.badgeTint.r, cc.badgeTint.g, cc.badgeTint.b, 0.25)
                    border.color: cc.badgeTint
                    Text { id: badgeText; anchors.centerIn: parent; text: cc.badge; color: cc.badgeTint; font.family: Theme.fontMono; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold }
                }
                Text { visible: cc.on; text: "✓"; color: cc.tint; font.pixelSize: Theme.fontTitleSmall; font.weight: Font.Bold }
            }
            Rectangle {
                visible: cc.note.length > 0
                Layout.preferredHeight: 20
                Layout.preferredWidth: Math.min(noteText.implicitWidth + 16, cc.width - 36)
                radius: Theme.radiusFull
                color: Qt.rgba(cc.tint.r, cc.tint.g, cc.tint.b, 0.22)
                Text { id: noteText; anchors.centerIn: parent; width: parent.width - 12; text: cc.note; color: Theme.text; elide: Text.ElideRight; font.family: Theme.fontMono; font.pixelSize: Theme.fontLabel; horizontalAlignment: Text.AlignHCenter }
            }
            Label { Layout.fillWidth: true; Layout.fillHeight: true; text: cc.detail; color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideRight; maximumLineCount: 2 }
            RowLayout {
                visible: cc.hasDetails || cc.source.length > 0
                Layout.fillWidth: true
                Rectangle {
                    visible: cc.source.length > 0
                    Layout.preferredHeight: 18; Layout.preferredWidth: sourceText.implicitWidth + 12; radius: Theme.radiusFull
                    color: cc.source === "Homebrew" ? Qt.rgba(Theme.homebrew.r, Theme.homebrew.g, Theme.homebrew.b, 0.2)
                           : (cc.source === "Non-SRD" ? Qt.rgba(Theme.red.r, Theme.red.g, Theme.red.b, 0.18) : Theme.surfaceHigh)
                    border.color: cc.source === "Homebrew" ? Theme.homebrew : (cc.source === "Non-SRD" ? Theme.red : Theme.border)
                    Text {
                        id: sourceText; anchors.centerIn: parent; text: cc.source
                        color: cc.source === "Homebrew" ? Theme.homebrew : (cc.source === "Non-SRD" ? Theme.red : Theme.muted)
                        font.family: Theme.fontUi; font.pixelSize: Theme.fontFine
                    }
                }
                Item { Layout.fillWidth: true }
                Text {
                    visible: cc.hasDetails
                    text: "Details \u203A"
                    color: cc.tint
                    font.family: Theme.fontUi; font.pixelSize: Theme.fontBody; font.weight: Font.Medium
                    Tappable { anchors.fill: parent; anchors.margins: -Theme.space3; name: "Details of " + cc.title; onClicked: cc.detailsRequested() }
                }
            }
        }
    }

    // search and order, above a list of species, classes or backgrounds
    component ListBar: RowLayout {
        property string what: ""
        property var sorts: [{ id: "name", label: "A\u2013Z" }]
        spacing: Theme.space5
        FieldInput {
            id: searchField
            Layout.fillWidth: true
            Layout.maximumWidth: 360
            Layout.preferredHeight: 34
            leftPadding: Theme.space6
            text: page.search
            placeholderText: "Search " + parent.what
            placeholderTextColor: Theme.dim
            color: Theme.text
            font.pixelSize: Theme.fontBodyLarge
            font.family: Theme.fontUi
            selectByMouse: true
            background: Rectangle { color: Theme.surface; radius: Theme.radiusLg; border.color: searchField.activeFocus ? Theme.gold : Theme.border }
            onTextEdited: page.search = text
        }
        Label { text: "SORT"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
        Chips {
            options: parent.sorts
            value: page.sortBy
            onPicked: (id) => { page.sortBy = id }
        }
        Item { Layout.fillWidth: true }
        PushButton {
            text: "Filters" + (page.activeFilterCount > 0 ? " (" + page.activeFilterCount + ")" : "")
            primary: page.activeFilterCount > 0
            onClicked: page.filtersOpen = !page.filtersOpen
        }
    }

    // the panel under the bar: a row of choices for each thing a list can be narrowed by
    component FilterPanel: Rectangle {
        id: panel
        default property alias rows: column.data
        visible: page.filtersOpen
        Layout.fillWidth: true
        implicitHeight: column.implicitHeight + 28
        radius: Theme.radius2xl
        color: Theme.surface
        border.color: Theme.border
        ColumnLayout {
            id: column
            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
            anchors.margins: Theme.space7
            spacing: Theme.space6
        }
    }
    // one titled row inside it
    component FilterRow: ColumnLayout {
        property string title: ""
        default property alias content: holder.data
        Layout.fillWidth: true
        spacing: Theme.space3
        Label { text: parent.title.toUpperCase(); color: Theme.dim; font.pixelSize: Theme.fontFine; font.letterSpacing: 1.1 }
        ColumnLayout { id: holder; Layout.fillWidth: true; spacing: Theme.space3 }
    }
    // what is narrowing the list, each one a chip that takes it off
    component ActiveFilters: Flow {
        visible: page.activeFilterCount > 0
        Layout.fillWidth: true
        spacing: Theme.space3
        Repeater {
            model: {
                const out = []
                if (page.sourceFilter.length > 0) out.push({ label: page.sourceFilter, clear: "source" })
                if (page.stepId === "species") {
                    for (const a of page.abilityFilter) out.push({ label: "+" + a.toUpperCase(), clear: "ability:" + a })
                    if (page.subracesOnly) out.push({ label: "Has subraces", clear: "subraces" })
                    if (page.darkvisionOnly) out.push({ label: "Darkvision", clear: "darkvision" })
                } else if (page.stepId === "class") {
                    if (page.casterFilter.length > 0) out.push({ label: page.casterFilter, clear: "caster" })
                    if (page.dieFilter > 0) out.push({ label: "d" + page.dieFilter, clear: "die" })
                    for (const s of page.saveFilter) out.push({ label: "Save " + s.toUpperCase(), clear: "save:" + s })
                } else if (page.stepId === "background") {
                    for (const k of page.skillFilter) out.push({ label: k, clear: "skill:" + k })
                }
                return out
            }
            delegate: Rectangle {
                required property var modelData
                width: afLabel.implicitWidth + 36; height: 26; radius: Theme.radiusFull
                color: Qt.rgba(Theme.gold.r, Theme.gold.g, Theme.gold.b, 0.14)
                border.color: Theme.goldDim
                Text { id: afLabel; x: 12; anchors.verticalCenter: parent.verticalCenter; text: parent.modelData.label; color: Theme.gold; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                Text { anchors.right: parent.right; anchors.rightMargin: Theme.space4; anchors.verticalCenter: parent.verticalCenter; text: "\u00d7"; color: Theme.gold; font.pixelSize: Theme.fontEmphasis }
                Tappable {
                    anchors.fill: parent
                    name: "Clear the filter " + parent.modelData.label
                    onClicked: {
                        const c = parent.modelData.clear
                        if (c === "source") page.sourceFilter = ""
                        else if (c === "subraces") page.subracesOnly = false
                        else if (c === "darkvision") page.darkvisionOnly = false
                        else if (c === "caster") page.casterFilter = ""
                        else if (c === "die") page.dieFilter = 0
                        else if (c.indexOf("ability:") === 0) page.abilityFilter = page.toggled(page.abilityFilter, c.substring(8))
                        else if (c.indexOf("save:") === 0) page.saveFilter = page.toggled(page.saveFilter, c.substring(5))
                        else if (c.indexOf("skill:") === 0) page.skillFilter = page.toggled(page.skillFilter, c.substring(6))
                    }
                }
            }
        }
        PushButton { text: "Clear all"; implicitHeight: 26; onClicked: page.clearFilters() }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ── the steps ────────────────────────────────────────────────────────────────────────────────────────────────────
        Rectangle {
            Layout.preferredWidth: 224
            Layout.fillHeight: true
            color: Theme.chrome
            Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.border }
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.space7
                spacing: Theme.space1
                Text { text: "Builder"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadline; font.weight: Font.DemiBold }
                Label { text: "Nothing is kept until you press Create."; color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone; Layout.fillWidth: true; Layout.bottomMargin: Theme.space4 }
                C.ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: availableWidth
                    clip: true
                    C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff
                    ColumnLayout {
                        width: parent.width
                        spacing: Theme.space1
                        Repeater {
                            model: page.steps
                            delegate: Rectangle {
                                id: stepRow
                                required property var modelData
                                required property int index
                                readonly property bool on: page.stepId === modelData.id
                                readonly property bool complete: page.completeOf(modelData.id)
                                readonly property bool isChoice: !!modelData.group
                                readonly property color tint: isChoice ? modelData.tint : page.classTint
                                Layout.fillWidth: true
                                implicitHeight: 52
                                radius: Theme.radiusXl
                                color: on ? Qt.rgba(tint.r, tint.g, tint.b, 0.14) : (rowArea.containsMouse ? Qt.rgba(1, 1, 1, 0.03) : "transparent")
                                border.color: on ? tint : "transparent"
                                // a group of choices is set apart from the steps that say who the character is
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: Theme.space4
                                    anchors.rightMargin: Theme.space3
                                    spacing: Theme.space4
                                    Rectangle {
                                        width: 26; height: 26; radius: Theme.radiusFull
                                        color: stepRow.complete ? Theme.green : "transparent"
                                        border.color: stepRow.complete ? Theme.green : (stepRow.on ? stepRow.tint : Theme.borderStrong)
                                        Text {
                                            anchors.centerIn: parent
                                            text: stepRow.complete ? "✓" : String(stepRow.index + 1)
                                            color: stepRow.complete ? Theme.greenInk : (stepRow.on ? stepRow.tint : Theme.muted)
                                            font.family: Theme.fontUi; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold
                                        }
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 0
                                        Text { Layout.fillWidth: true; text: stepRow.modelData.label; color: stepRow.on ? Theme.text : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.Medium; elide: Text.ElideRight }
                                        Label { Layout.fillWidth: true; text: page.summaryOf(stepRow.modelData.id); color: Theme.dim; font.pixelSize: Theme.fontLabel; elide: Text.ElideRight }
                                    }
                                }
                                Tappable { id: rowArea; objectName: "stepTap_" + stepRow.modelData.id; anchors.fill: parent; hoverEnabled: true; name: stepRow.modelData.label; role: Accessible.PageTab; checkable: true; checked: stepRow.on; onClicked: page.goTo(stepRow.modelData.id) }
                            }
                        }
                    }
                }
                PushButton { Layout.fillWidth: true; text: "Start over"; visible: page.touched; onClicked: page.startOver() }
            }
        }

        // ── the step ─────────────────────────────────────────────────────────────────────────────────────────────────────
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: Theme.space12
            spacing: Theme.space5

            Label {
                text: "STEP " + (page.stepIndex + 1) + " OF " + page.steps.length
                color: page.isChoiceStep ? page.currentStep.tint : page.classTint
                font.pixelSize: Theme.fontLabel; font.letterSpacing: 1.2; font.weight: Font.DemiBold
            }
            Text {
                text: page.stepId === "species" ? "Choose a " + page.speciesWord.toLowerCase()
                      : page.stepId === "basics" ? "Name your character"
                      : page.stepId === "class" ? "Choose a class"
                      : page.stepId === "subclass" ? "Choose a subclass"
                      : page.stepId === "levels" ? "Your levels"
                      : page.stepId === "background" ? "Choose a background"
                      : page.stepId === "scores" ? "Set the ability scores"
                      : page.currentStep.title
                color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontDisplaySmall; font.weight: Font.DemiBold
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap; elide: Text.ElideNone
                color: Theme.muted; font.pixelSize: Theme.fontBodyLarge
                text: page.stepId === "basics" ? "The rules decide which species, classes and backgrounds you can pick from."
                      : page.stepId === "species" ? "Your " + page.speciesWord.toLowerCase() + " gives traits and bonuses. Open Details on a card to read all of it."
                      : page.stepId === "class" ? "Your class decides hit points, proficiencies and what you can do. Open Details to see every level."
                      : page.stepId === "subclass" ? "At level " + (page.chosenClass ? page.chosenClass.subclassLevel : 1) + " your class offers a subclass, and a character who starts at level " + page.level + " takes one now. You can also choose later; it then waits among the class features."
                      : page.stepId === "levels" ? (page.rollsHitPoints ? "Your table rolls hit points: roll each level's die, or type what was rolled."
                                                                          : "Every level a new character starts with is taken now, in order. Here is what each one gives.")
                      : page.stepId === "background" ? "Your background adds skills, tools and a feature from before the adventuring."
                      : page.stepId === "scores" ? "Bonuses from your " + page.speciesWord.toLowerCase() + " or background are added on the sheet, so enter the base scores."
                      : page.currentStep.intro
            }
            Label {
                objectName: "extrasClearedNote"
                visible: page.extrasCleared
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.gold; font.pixelSize: Theme.fontBodyLarge
                text: "Changing the class, species, background or scores started the character again, so the skills and tools added by hand were cleared. Add them again on the Skills step."
            }
            Label {
                visible: !page.isChoiceStep && page.choicesMade > 0
                Layout.fillWidth: true
                text: "You have already made " + page.choicesMade + " choice" + (page.choicesMade === 1 ? "" : "s") + " for the steps further on. Changing anything here starts them again."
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
                    ColumnLayout {
                        visible: page.stepId === "basics"
                        Layout.fillWidth: true
                        spacing: Theme.space9
                        FieldText {
                            id: nameField
                            Layout.fillWidth: true
                            Layout.maximumWidth: 560
                            label: "Name"
                            placeholder: "What is the character called?"
                            onEdited: (value) => { page.charName = value }
                        }
                        // the level the character starts at, where it is easy to find (it is the same level the Class step shows)
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space5
                            Label { text: "STARTING LEVEL"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            PushButton { objectName: "basicsLevelMinus"; text: "−"; implicitWidth: 32; implicitHeight: 28; onClicked: page.level = Math.max(1, page.level - 1) }
                            Text { objectName: "basicsLevel"; text: page.level; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontTitleSmall; Layout.preferredWidth: 26; horizontalAlignment: Text.AlignHCenter }
                            PushButton { objectName: "basicsLevelPlus"; text: "+"; implicitWidth: 32; implicitHeight: 28; onClicked: page.level = Math.min(20 - page.extraLevels, page.level + 1) }
                            Label { text: page.level > 1 ? "A character who starts above the first level takes every level now." : "A new character starts at the first level."; color: Theme.dim; font.pixelSize: Theme.fontBody }
                        }
                        // the campaign this character is for, if it is for one: it joins that party when it is made
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space4
                            Label { text: "CAMPAIGN (OPTIONAL)"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            Chips {
                                objectName: "campaignChips"
                                Layout.fillWidth: true
                                pills: true
                                options: page.campaignOptions
                                value: page.newCampaignMode ? "__new" : page.campaignId
                                onPicked: (id) => {
                                    page.newCampaignMode = id === "__new"
                                    page.campaignId = id === "__new" ? "" : id
                                    if (id !== "__new") { page.newCampaignName = ""; campaignNameField.text = "" }
                                }
                            }
                            FieldText {
                                id: campaignNameField
                                objectName: "newCampaignField"
                                visible: page.newCampaignMode
                                Layout.fillWidth: true
                                Layout.maximumWidth: 560
                                label: "Campaign name"
                                placeholder: "What is the campaign called?"
                                onEdited: (value) => { page.newCampaignName = value }
                            }
                        }
                        ColumnLayout {
                            visible: page.rulesets.length > 0
                            Layout.fillWidth: true
                            spacing: Theme.space4
                            Label { text: "RULES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                columnSpacing: Theme.space6
                                rowSpacing: Theme.space6
                                Repeater {
                                    model: page.rulesets
                                    delegate: ChoiceCard {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        title: modelData.label
                                        detail: modelData.description
                                        tint: Theme.accent(modelData.accent)
                                        on: page.rulesetId === modelData.id
                                        onPicked: page.loadRuleset(modelData.id)
                                    }
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                text: "Changing the rules starts the species, class and background choices again."
                                color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                            }
                        }
                    }

                    // the table's house rules, when any are saved: the character is built under them (point buy, hit points, ability score rules)
                    ColumnLayout {
                        visible: page.stepId === "basics"
                        Layout.fillWidth: true
                        spacing: Theme.space4
                        RowLayout {
                            Layout.fillWidth: true
                            Label { text: "HOUSE RULES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; Layout.fillWidth: true }
                            PushButton {
                                objectName: "createRuleset"
                                text: "Create homebrew ruleset"
                                implicitHeight: 28
                                onClicked: { builderRules.open(); builderRules.openNew(page.rulesetId) }
                            }
                        }
                        // each set as a card that says what it changes, so the choice can be made without opening the editor
                        GridLayout {
                            objectName: "ruleProfileChips"
                            visible: page.customProfiles.length > 0
                            Layout.fillWidth: true
                            columns: 2
                            columnSpacing: Theme.space6
                            rowSpacing: Theme.space6
                            Repeater {
                                model: [{ id: "", name: "As written", summary: "The rules as the book has them" }].concat(page.customProfiles)
                                delegate: ChoiceCard {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    title: modelData.name
                                    detail: modelData.summary
                                    tint: Theme.rules
                                    on: page.ruleProfileId === modelData.id
                                    onPicked: page.ruleProfileId = modelData.id
                                }
                            }
                        }
                        Label {
                            Layout.fillWidth: true
                            text: "A saved set of house rules decides the point buy budget, how hit points are taken and what an ability score improvement offers."
                            color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                        }
                    }

                    // 2: species
                    ColumnLayout {
                        visible: page.stepId === "species"
                        Layout.fillWidth: true
                        spacing: Theme.space8
                        ListBar { what: page.speciesWords; sorts: [{ id: "name", label: "A\u2013Z" }, { id: "source", label: "Source" }] }
                        FilterPanel {
                            FilterRow {
                                title: "Source"
                                Chips {
                                    Layout.fillWidth: true; pills: true
                                    options: ["SRD", "Non-SRD", "Homebrew"]
                                    value: page.sourceFilter
                                    onPicked: (id) => { page.sourceFilter = page.sourceFilter === id ? "" : id }
                                }
                            }
                            FilterRow {
                                title: "Raises"
                                Chips {
                                    Layout.fillWidth: true; pills: true; multi: true
                                    options: page.abilities.map(a => ({ id: a, label: a.toUpperCase(), color: Theme.abilityColor(a) }))
                                    value: page.abilityFilter
                                    onPicked: (id) => { page.abilityFilter = page.toggled(page.abilityFilter, id) }
                                }
                            }
                            RowLayout {
                                spacing: Theme.space4
                                Chips {
                                    pills: true; multi: true
                                    options: [{ id: "subraces", label: "Has subraces" }, { id: "darkvision", label: "Darkvision" }]
                                    value: (page.subracesOnly ? ["subraces"] : []).concat(page.darkvisionOnly ? ["darkvision"] : [])
                                    onPicked: (id) => { if (id === "subraces") page.subracesOnly = !page.subracesOnly; else page.darkvisionOnly = !page.darkvisionOnly }
                                }
                            }
                        }
                        ActiveFilters { }
                        Label { visible: speciesFlow.visible && page.view(page.options.species).length === 0; text: "Nothing matches."; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge }
                        Flow {
                            id: speciesFlow
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            readonly property int columns: Math.max(1, Math.floor((width + spacing) / (240 + spacing)))
                            readonly property real cardWidth: (width - (columns - 1) * spacing) / columns
                            Repeater {
                                model: page.view(page.options.species)
                                delegate: ChoiceCard {
                                    required property var modelData
                                    objectName: "speciesCard"
                                    width: speciesFlow.cardWidth
                                    iconUri: modelData.imageUri || ""
                                    title: modelData.name
                                    detail: modelData.summary || ""
                                    note: modelData.bonus || ""
                                    source: modelData.source || ""
                                    tint: Theme.speciesColor(modelData.id)
                                    on: page.raceId === modelData.id
                                    hasDetails: true
                                    onPicked: page.pickRace(modelData.id)
                                    onDetailsRequested: detailDialog.openFor("species", modelData.id, Theme.speciesColor(modelData.id), page.raceId === modelData.id)
                                }
                            }
                        }
                        PushButton {
                            text: "+ Create a new homebrew " + page.speciesWord.toLowerCase()
                            onClicked: page.requestHomebrewCreate("race", { rulesetId: page.rulesetId })
                        }
                        ColumnLayout {
                            visible: page.subraces.length > 0
                            Layout.fillWidth: true
                            spacing: Theme.space3
                            Label { text: "SUBRACE"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            Chips {
                                Layout.fillWidth: true
                                pills: true
                                options: [{ id: "", label: "None" }].concat(page.subraces.map(s => ({ id: s.id, label: s.name, color: Theme.typeColor("subrace") })))
                                value: page.subraceId
                                onPicked: (id) => { page.subraceId = id }
                            }
                            // what the picked subrace gives, so it can be judged without opening the species details
                            ColumnLayout {
                                id: subraceDetail
                                objectName: "subraceDetail"
                                readonly property var picked: page.subraces.find(s => s.id === page.subraceId)
                                visible: !!picked
                                Layout.fillWidth: true
                                Layout.topMargin: Theme.space2
                                spacing: Theme.space4
                                Label {
                                    visible: text.length > 0
                                    text: subraceDetail.picked ? (subraceDetail.picked.bonus || "") : ""
                                    color: Theme.gold
                                    font.family: Theme.fontMono
                                }
                                Repeater {
                                    model: subraceDetail.picked ? subraceDetail.picked.traits : []
                                    delegate: ColumnLayout {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        spacing: Theme.space1
                                        Label { text: modelData.name; color: Theme.text; font.weight: Font.DemiBold }
                                        Label { visible: text.length > 0; Layout.fillWidth: true; text: modelData.text; color: Theme.muted; wrapMode: Text.Wrap; elide: Text.ElideNone }
                                    }
                                }
                            }
                        }
                        PushButton {
                            visible: page.raceId.length > 0
                            text: "+ Create a new homebrew subrace"
                            onClicked: page.requestHomebrewCreate("subrace", { parentId: page.raceId, rulesetId: page.rulesetId })
                        }
                    }

                    // 3: class: each card carries its hit die in a colour that says how tough it is
                    ColumnLayout {
                        visible: page.stepId === "class"
                        Layout.fillWidth: true
                        spacing: Theme.space8
                        RowLayout {
                            spacing: Theme.space7
                            Label { text: "HIT DIE"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            Repeater {
                                model: [6, 8, 10, 12]
                                delegate: RowLayout {
                                    required property int modelData
                                    spacing: Theme.space2
                                    Rectangle { Layout.preferredWidth: 10; Layout.preferredHeight: 10; radius: Theme.radiusFull; color: Theme.hitDieColor(modelData) }
                                    Text { text: "d" + modelData; color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: Theme.fontBody }
                                }
                            }
                            Label { text: "the bigger the die, the more hit points"; color: Theme.dim; font.pixelSize: Theme.fontBody }
                        }
                        ListBar { what: "classes"; sorts: [{ id: "name", label: "A\u2013Z" }, { id: "die", label: "Hit die" }, { id: "caster", label: "Caster type" }, { id: "source", label: "Source" }] }
                        FilterPanel {
                            FilterRow {
                                title: "Caster type"
                                Chips {
                                    Layout.fillWidth: true; pills: true
                                    options: ["Full Caster", "Half Caster", "Martial"]
                                    value: page.casterFilter
                                    onPicked: (id) => { page.casterFilter = page.casterFilter === id ? "" : id }
                                }
                            }
                            FilterRow {
                                title: "Hit die"
                                Chips {
                                    Layout.fillWidth: true; pills: true
                                    options: page.allDice.map(d => ({ id: String(d), label: "d" + d, color: Theme.hitDieColor(d) }))
                                    value: page.dieFilter > 0 ? String(page.dieFilter) : ""
                                    onPicked: (id) => { page.dieFilter = page.dieFilter === parseInt(id) ? 0 : parseInt(id) }
                                }
                            }
                            FilterRow {
                                title: "Saving throw"
                                Chips {
                                    Layout.fillWidth: true; pills: true; multi: true
                                    options: page.abilities.map(a => ({ id: a, label: a.toUpperCase(), color: Theme.abilityColor(a) }))
                                    value: page.saveFilter
                                    onPicked: (id) => { page.saveFilter = page.toggled(page.saveFilter, id) }
                                }
                            }
                            FilterRow {
                                title: "Source"
                                Chips {
                                    Layout.fillWidth: true; pills: true
                                    options: ["SRD", "Non-SRD", "Homebrew"]
                                    value: page.sourceFilter
                                    onPicked: (id) => { page.sourceFilter = page.sourceFilter === id ? "" : id }
                                }
                            }
                        }
                        ActiveFilters { }
                        Flow {
                            id: classFlow
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            readonly property int columns: Math.max(1, Math.floor((width + spacing) / (220 + spacing)))
                            readonly property real cardWidth: (width - (columns - 1) * spacing) / columns
                            Repeater {
                                model: page.view(page.options.classes)
                                delegate: ChoiceCard {
                                    required property var modelData
                                    width: classFlow.cardWidth
                                    iconUri: modelData.imageUri || ""
                                    title: modelData.name
                                    detail: modelData.summary || ""
                                    badge: modelData.hitDie > 0 ? "d" + modelData.hitDie : ""
                                    badgeTint: Theme.hitDieColor(modelData.hitDie)
                                    source: modelData.source || ""
                                    tint: Theme.classColor(modelData.id)
                                    on: page.classId === modelData.id
                                    hasDetails: true
                                    onPicked: page.pickClass(modelData.id)
                                    onDetailsRequested: detailDialog.openFor("class", modelData.id, Theme.classColor(modelData.id), page.classId === modelData.id)
                                }
                            }
                        }
                        PushButton {
                            text: "+ Create a new homebrew class"
                            onClicked: page.requestHomebrewCreate("class", { rulesetId: page.rulesetId })
                        }
                        RowLayout {
                            spacing: Theme.space5
                            Label { text: "STARTING LEVEL"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            PushButton { objectName: "classLevelMinus"; text: "−"; implicitWidth: 32; implicitHeight: 28; onClicked: page.level = Math.max(1, page.level - 1) }
                            Text { objectName: "classLevel"; text: page.level; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontTitleSmall; Layout.preferredWidth: 26; horizontalAlignment: Text.AlignHCenter }
                            PushButton { objectName: "classLevelPlus"; text: "+"; implicitWidth: 32; implicitHeight: 28; onClicked: page.level = Math.min(20 - page.extraLevels, page.level + 1) }
                            Label { text: page.level > 1 ? (page.rollsHitPoints ? "Hit points are rolled: roll them in the Levels step." : "Hit points use the average of the die.") : "Level 1: the whole hit die."; color: Theme.dim; font.pixelSize: Theme.fontBody }
                        }
                        // a second class, taken now with its levels (CRE-01): the character's levels are the first class's and these, twenty at most
                        ColumnLayout {
                            visible: page.classId.length > 0 && page.tableRules.allowMulticlass !== false
                            Layout.fillWidth: true
                            spacing: Theme.space4
                            Label { text: "ADDITIONAL CLASSES"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            Repeater {
                                model: page.extraClasses
                                delegate: Rectangle {
                                    id: extraRow
                                    required property var modelData
                                    // the subclasses this class offers, and whether the levels taken reach the one that unlocks them
                                    readonly property var schools: page.character.subclassesFor(modelData.classId)
                                    readonly property bool offersSchool: schools.length > 0 && page.classUnlockLevel(modelData.classId) > 0 && modelData.level >= page.classUnlockLevel(modelData.classId)
                                    objectName: "extraClass_" + modelData.classId
                                    Layout.fillWidth: true
                                    implicitHeight: extraBody.implicitHeight + 12
                                    radius: Theme.radiusLg
                                    color: Theme.surface
                                    border.color: Theme.border
                                    ColumnLayout {
                                        id: extraBody
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.leftMargin: Theme.space6
                                        anchors.rightMargin: Theme.space4
                                        anchors.topMargin: Theme.space3
                                        spacing: Theme.space3
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Theme.space4
                                        Label { Layout.fillWidth: true; text: page.nameIn(page.options.classes, extraRow.modelData.classId); font.weight: Font.Medium; elide: Text.ElideRight }
                                        PushButton { objectName: "extraClassMinus_" + extraRow.modelData.classId; text: "−"; implicitWidth: 32; implicitHeight: 28; onClicked: page.setExtraLevel(extraRow.modelData.classId, extraRow.modelData.level - 1) }
                                        Text { text: extraRow.modelData.level; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontTitleSmall; Layout.preferredWidth: 26; horizontalAlignment: Text.AlignHCenter }
                                        PushButton { objectName: "extraClassPlus_" + extraRow.modelData.classId; text: "+"; implicitWidth: 32; implicitHeight: 28; onClicked: page.setExtraLevel(extraRow.modelData.classId, extraRow.modelData.level + 1) }
                                        PushButton { objectName: "extraClassRemove_" + extraRow.modelData.classId; text: "Remove"; implicitHeight: 28; onClicked: page.removeExtraClass(extraRow.modelData.classId) }
                                    }
                                    // its subclass, taken now or left among the class features to choose later
                                    Chips {
                                        objectName: "extraSubclass_" + extraRow.modelData.classId
                                        visible: extraRow.offersSchool
                                        Layout.fillWidth: true
                                        pills: true
                                        options: extraRow.schools.map(c => ({ id: c.id, label: c.name }))
                                        value: extraRow.modelData.subclassId || ""
                                        onPicked: (id) => { page.setExtraSubclass(extraRow.modelData.classId, id) }
                                    }
                                    }
                                }
                            }
                            Chips {
                                objectName: "addClassChips"
                                visible: page.totalLevels < page.maxLevel && page.addableClasses.length > 0
                                Layout.fillWidth: true
                                pills: true
                                options: page.addableClasses
                                value: ""
                                onPicked: (id) => { page.addExtraClass(id) }
                            }
                            Label {
                                objectName: "multiclassNeeds"
                                visible: page.multiclassNeeds.length > 0
                                Layout.fillWidth: true
                                text: "Short on abilities: " + page.multiclassNeeds.map(n => n.text).join("; ") + ". The character is made as asked; a table that holds to this asks for it when a level is taken in a new class."
                                color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                            }
                            Label {
                                Layout.fillWidth: true
                                text: page.extraClasses.length > 0 ? "A class taken after the first brings no starting proficiencies of its own beyond those a multiclass character gets. " + page.totalLevels + " levels in all."
                                                                   : "Pick a class above to take it as well: a character who starts with more than one class."
                                color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                            }
                        }
                    }

                    // 3b: the subclass, once the starting level unlocks one (CRE-08): the class's subclasses as cards, and "choose later"
                    ColumnLayout {
                        visible: page.stepId === "subclass"
                        Layout.fillWidth: true
                        spacing: Theme.space8
                        Flow {
                            id: subclassFlow
                            objectName: "subclassCards"
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            readonly property int columns: Math.max(1, Math.floor((width + spacing) / (220 + spacing)))
                            readonly property real cardWidth: (width - (columns - 1) * spacing) / columns
                            Repeater {
                                model: page.subclasses
                                delegate: ChoiceCard {
                                    required property var modelData
                                    objectName: "subclassCard_" + modelData.id
                                    width: subclassFlow.cardWidth
                                    title: modelData.name
                                    detail: modelData.summary || ""
                                    tint: Theme.typeColor("subclass")
                                    on: page.subclassId === modelData.id
                                    onPicked: page.subclassId = modelData.id
                                }
                            }
                            ChoiceCard {
                                objectName: "subclassCard_later"
                                width: subclassFlow.cardWidth
                                title: "Choose later"
                                detail: "Start without one. The choice waits among the class features."
                                tint: Theme.muted
                                on: page.subclassId === ""
                                onPicked: page.subclassId = ""
                            }
                        }
                        PushButton {
                            text: "+ Create a new homebrew subclass"
                            onClicked: page.requestHomebrewCreate("subclass", { classId: page.classId, rulesetId: page.rulesetId })
                        }
                    }

                    // 3c: what each level gave, and the rolls for a table that rolls its hit points (CRE-01)
                    ColumnLayout {
                        visible: page.stepId === "levels"
                        Layout.fillWidth: true
                        spacing: Theme.space5
                        RowLayout {
                            visible: page.rollsHitPoints
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            PushButton { objectName: "rollAllHitPoints"; text: page.rollsComplete ? "Roll again" : "Roll every level"; primary: !page.rollsComplete; onClicked: page.rollAllHitPoints() }
                            Label {
                                Layout.fillWidth: true
                                text: page.rollsComplete ? "Rolled. Change a number to use what you really rolled." : "Until every level has a roll, the character is made with the average."
                                color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                            }
                        }
                        Repeater {
                            model: page.levelNumbers
                            delegate: Rectangle {
                                id: levelRow
                                required property int modelData
                                readonly property var info: page.levelPlan.length >= modelData ? page.levelPlan[modelData - 1] : null
                                objectName: "levelRow_" + modelData
                                Layout.fillWidth: true
                                implicitHeight: levelColumn.implicitHeight + 20
                                radius: Theme.radiusXl
                                color: Theme.surface
                                border.color: Theme.border
                                ColumnLayout {
                                    id: levelColumn
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: Theme.space6
                                    spacing: Theme.space2
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Theme.space5
                                        Text { text: "Level " + levelRow.modelData; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontEmphasis; font.weight: Font.DemiBold }
                                        Label {
                                            Layout.fillWidth: true
                                            text: levelRow.info ? page.nameIn(page.options.classes, levelRow.info.classId) + " " + levelRow.info.classLevel : ""
                                            color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight
                                        }
                                        Label {
                                            text: levelRow.info ? "+" + levelRow.info.hitPoints + " hit points" + (levelRow.modelData === 1 ? " (the whole die)" : "") : ""
                                            color: Theme.green; font.pixelSize: Theme.fontBodyLarge
                                        }
                                    }
                                    Label {
                                        visible: levelRow.info !== null && levelRow.info.features.length > 0
                                        Layout.fillWidth: true
                                        text: levelRow.info ? levelRow.info.features.join(", ") : ""
                                        color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                    }
                                    Label {
                                        visible: levelRow.info !== null && levelRow.info.choices.length > 0
                                        Layout.fillWidth: true
                                        text: levelRow.info ? "To choose: " + levelRow.info.choices.join("   •   ") : ""
                                        color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                    }
                                    // a table that rolls: the die of this level, rolled for the person or typed in (a number on the die; the first level has none)
                                    RowLayout {
                                        visible: page.rollsHitPoints && levelRow.modelData > 1
                                        spacing: Theme.space4
                                        Label { text: "Rolled (d" + page.dieOf(page.classOfLevel(levelRow.modelData)) + ")"; color: Theme.dim; font.pixelSize: Theme.fontBody }
                                        FieldInput {
                                            objectName: "hpRoll_" + levelRow.modelData
                                            Layout.preferredWidth: 64
                                            implicitHeight: 30
                                            horizontalAlignment: TextInput.AlignHCenter
                                            color: Theme.text
                                            font.pixelSize: Theme.fontEmphasis
                                            inputMethodHints: Qt.ImhDigitsOnly
                                            validator: IntValidator { bottom: 1; top: 99 }
                                            text: page.hpRollText(levelRow.modelData)
                                            background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radiusMd; border.color: parent.activeFocus ? Theme.gold : Theme.border }
                                            onEditingFinished: { page.setHpRoll(levelRow.modelData, text); text = page.hpRollText(levelRow.modelData) }   // what was not taken is not left showing
                                        }
                                        PushButton { text: "Roll"; implicitHeight: 28; onClicked: page.rollHitPointsFor(levelRow.modelData) }
                                    }
                                }
                            }
                        }
                    }

                    // 4: background
                    ListBar { visible: page.stepId === "background"; what: "backgrounds"; sorts: [{ id: "name", label: "A\u2013Z" }, { id: "source", label: "Source" }] }
                    FilterPanel {
                        visible: page.stepId === "background" && page.filtersOpen
                        FilterRow {
                            title: "Skill proficiency"
                            Chips {
                                Layout.fillWidth: true; pills: true; multi: true
                                options: page.allSkills
                                value: page.skillFilter
                                onPicked: (id) => { page.skillFilter = page.toggled(page.skillFilter, id) }
                            }
                        }
                        FilterRow {
                            title: "Source"
                            Chips {
                                Layout.fillWidth: true; pills: true
                                options: ["SRD", "Non-SRD", "Homebrew"]
                                value: page.sourceFilter
                                onPicked: (id) => { page.sourceFilter = page.sourceFilter === id ? "" : id }
                            }
                        }
                    }
                    ActiveFilters { visible: page.stepId === "background" && page.activeFilterCount > 0 }
                    Flow {
                        id: backgroundFlow
                        visible: page.stepId === "background"
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        readonly property int columns: Math.max(1, Math.floor((width + spacing) / (260 + spacing)))
                        readonly property real cardWidth: (width - (columns - 1) * spacing) / columns
                        Repeater {
                            model: page.view(page.options.backgrounds)
                            delegate: ChoiceCard {
                                required property var modelData
                                width: backgroundFlow.cardWidth
                                iconUri: modelData.imageUri || ""
                                title: modelData.name
                                detail: modelData.summary || ""
                                source: modelData.source || ""
                                tint: Theme.typeColor("background")
                                on: page.backgroundId === modelData.id
                                hasDetails: true
                                onPicked: page.backgroundId = modelData.id
                                onDetailsRequested: detailDialog.openFor("background", modelData.id, Theme.typeColor("background"), page.backgroundId === modelData.id)
                            }
                        }
                    }
                    PushButton {
                        visible: page.stepId === "background"
                        text: "+ Create a new homebrew background"
                        onClicked: page.requestHomebrewCreate("background", { rulesetId: page.rulesetId })
                    }

                    // 5: ability scores, six tiles
                    ColumnLayout {
                        visible: page.stepId === "scores"
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        RowLayout {
                            Layout.fillWidth: true
                            Chips {
                                objectName: "scoreMethodChips"
                                options: [{ id: "standard", label: "Standard array" }, { id: "pointbuy", label: "Point buy" }, { id: "manual", label: "Manual" }, { id: "roll", label: "Roll (4d6)" }]
                                value: page.method
                                onPicked: (id) => { page.setMethod(id) }
                            }
                            Item { Layout.fillWidth: true }
                            Label {
                                visible: page.pointsUnspent
                                objectName: "pointBuyLeft"
                                text: page.pointBuyState.remaining + " points left to spend"
                                color: Theme.gold
                                font.pixelSize: Theme.fontBodyLarge
                            }
                            Label {
                                visible: page.method === "pointbuy"
                                objectName: "pointBuyBudget"
                                text: page.pointsSpent + " / " + page.pointBuy.budget + " points"
                                color: page.pointBuyState.remaining < 0 ? Theme.red : Theme.muted
                                font.pixelSize: Theme.fontBodyLarge
                            }
                        }
                        // rolling: four six-sided dice, the lowest dropped, six times; a result is picked and then the ability that gets it
                        ColumnLayout {
                            visible: page.method === "roll"
                            Layout.fillWidth: true
                            spacing: Theme.space4
                            RowLayout {
                                spacing: Theme.space6
                                PushButton { objectName: "rollScores"; text: page.rolled.length === 6 ? "Roll again" : "Roll scores"; primary: page.rolled.length !== 6; onClicked: page.rollScores() }
                                Label {
                                    Layout.fillWidth: true
                                    text: page.rolled.length === 6 ? "Pick a result, then the ability that gets it. Rolling again throws these away." : "Four dice, the lowest dropped, six times."
                                    color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                                }
                            }
                            Flow {
                                visible: page.rolled.length === 6
                                Layout.fillWidth: true
                                spacing: Theme.space4
                                Repeater {
                                    model: page.rolled
                                    delegate: Rectangle {
                                        id: result
                                        required property int modelData
                                        required property int index
                                        objectName: "rolledResult_" + index
                                        readonly property bool picked: page.rollPick === index
                                        width: 56; height: 50; radius: Theme.radiusLg
                                        color: picked ? Qt.rgba(0.84, 0.65, 0.31, 0.25) : Theme.surface
                                        border.color: picked ? Theme.gold : Theme.border
                                        border.width: picked ? 2 : 1
                                        Column {
                                            anchors.centerIn: parent
                                            spacing: Theme.hairline
                                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: result.modelData; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontTitleLarge }
                                            // which ability holds it now
                                            Text {
                                                anchors.horizontalCenter: parent.horizontalCenter
                                                color: Theme.dim; font.pixelSize: Theme.fontFine; font.letterSpacing: 1
                                                text: { for (const a of page.abilities) if (page.rollOrder[a] === result.index) return a.toUpperCase(); return "" }
                                            }
                                        }
                                        Tappable { anchors.fill: parent; name: "Roll " + (result.index + 1) + ": " + result.modelData; onClicked: page.pickRolled(result.index) }
                                    }
                                }
                            }
                        }
                        GridLayout {
                            Layout.fillWidth: true
                            columns: width > 640 ? 3 : 2
                            columnSpacing: Theme.space6
                            rowSpacing: Theme.space6
                            Repeater {
                                model: page.abilities
                                delegate: Rectangle {
                                    id: tile
                                    required property string modelData
                                    objectName: "scoreTile_" + modelData
                                    readonly property color tint: Theme.abilityColor(modelData)
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: page.method === "standard" ? 150 : 132
                                    radius: Theme.radius2xl
                                    color: Qt.rgba(tint.r, tint.g, tint.b, 0.10)
                                    border.color: page.method === "roll" && page.rollPick >= 0 ? tint : Qt.rgba(tint.r, tint.g, tint.b, 0.5)
                                    // rolling: with a result picked, this ability takes it
                                    Tappable { anchors.fill: parent; enabled: page.method === "roll"; name: "Give the picked roll to " + page.abilityNames[tile.modelData]; ringRadius: 12; cursorShape: page.rollPick >= 0 ? Qt.PointingHandCursor : Qt.ArrowCursor; onClicked: page.giveRoll(tile.modelData) }
                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.margins: Theme.space6
                                        spacing: Theme.space2
                                        Label { Layout.alignment: Qt.AlignHCenter; text: page.abilityNames[tile.modelData].toUpperCase(); color: tile.tint; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1.2; font.weight: Font.DemiBold }
                                        RowLayout {
                                            Layout.alignment: Qt.AlignHCenter
                                            spacing: Theme.space5
                                            Text { visible: page.method !== "manual"; text: page.scores[tile.modelData]; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontHero }
                                            // Manual: the score can be typed as well as stepped (asked 2026-11-19); kept to 3 and the table's cap when the typing ends
                                            FieldInput {
                                                id: scoreField
                                                objectName: "scoreField_" + tile.modelData
                                                visible: page.method === "manual"
                                                Layout.preferredWidth: 64
                                                Layout.preferredHeight: 48
                                                text: String(page.scores[tile.modelData])
                                                color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontDisplay
                                                horizontalAlignment: Text.AlignHCenter
                                                selectByMouse: true
                                                validator: IntValidator { bottom: 0; top: 99 }
                                                background: Rectangle { color: Theme.surface; radius: Theme.radiusLg; border.color: scoreField.activeFocus ? tile.tint : Theme.border }
                                                Accessible.name: page.abilityNames[tile.modelData] + " score"
                                                onEditingFinished: page.setScore(tile.modelData, parseInt(text))
                                            }
                                            Text { text: page.modText(page.scores[tile.modelData]); color: tile.tint; font.family: Theme.fontMono; font.pixelSize: Theme.fontTitle; Layout.alignment: Qt.AlignVCenter }
                                        }
                                        Flow {
                                            visible: page.method === "standard"
                                            Layout.alignment: Qt.AlignHCenter
                                            Layout.fillWidth: true
                                            spacing: Theme.space2
                                            Repeater {
                                                model: page.standardArray
                                                delegate: Rectangle {
                                                    required property int modelData
                                                    readonly property bool on: page.scores[tile.modelData] === modelData
                                                    width: 34; height: 26; radius: Theme.radiusMd
                                                    color: on ? Qt.rgba(tile.tint.r, tile.tint.g, tile.tint.b, 0.3) : Theme.surface
                                                    border.color: on ? tile.tint : Theme.border
                                                    Text { anchors.centerIn: parent; text: parent.modelData; color: parent.on ? Theme.text : Theme.muted; font.family: Theme.fontMono; font.pixelSize: Theme.fontBody }
                                                    Tappable { anchors.fill: parent; name: "Give " + parent.modelData + " to " + page.abilityNames[tile.modelData]; checkable: true; checked: parent.on; ringRadius: 6; onClicked: page.giveValue(tile.modelData, parent.modelData) }
                                                }
                                            }
                                        }
                                        RowLayout {
                                            visible: page.method !== "standard" && page.method !== "roll"
                                            Layout.alignment: Qt.AlignHCenter
                                            spacing: Theme.space5
                                            PushButton { text: "−"; implicitWidth: 36; implicitHeight: 30; onClicked: page.bump(tile.modelData, -1) }
                                            PushButton { text: "+"; implicitWidth: 36; implicitHeight: 30; onClicked: page.bump(tile.modelData, 1) }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // 2024 (5.5e) only: Weapon Mastery, the same panel the sheet uses afterwards
                    ColumnLayout {
                        visible: page.stepId === "mastery"
                        Layout.fillWidth: true
                        WeaponMasteryPanel { character: page.character }
                    }

                    // 6 to 10: what the character decides, by group
                    ColumnLayout {
                        visible: page.isChoiceStep
                        Layout.fillWidth: true
                        spacing: Theme.space5

                        // how far this group is
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space6
                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 8; radius: Theme.radiusFull; color: Theme.surfaceHigh
                                Rectangle {
                                    height: parent.height; radius: Theme.radiusSm
                                    color: page.isChoiceStep ? page.currentStep.tint : Theme.gold
                                    width: page.isChoiceStep && page.groupTotal(page.currentStep.group) > 0
                                           ? parent.width * page.groupDone(page.currentStep.group) / page.groupTotal(page.currentStep.group) : 0
                                    Behavior on width { NumberAnimation { duration: Theme.durationQuick } }
                                }
                            }
                            Label {
                                text: page.isChoiceStep ? page.groupDone(page.currentStep.group) + " of " + page.groupTotal(page.currentStep.group) + " chosen" : ""
                                color: Theme.muted; font.pixelSize: Theme.fontBodyLarge
                            }
                        }

                        Label {
                            visible: page.rows.length === 0
                            Layout.fillWidth: true
                            text: "Nothing to choose here for this character."
                            color: Theme.dim; font.pixelSize: Theme.fontBodyLarge
                        }

                        Repeater {
                            model: page.rows
                            delegate: Rectangle {
                                id: choiceRow
                                required property var modelData
                                objectName: "choiceRow_" + modelData.id
                                readonly property color tint: page.isChoiceStep ? page.currentStep.tint : Theme.gold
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
                                        Text { anchors.centerIn: parent; text: choiceRow.modelData.resolved ? "✓" : "?"; color: choiceRow.modelData.resolved ? Theme.greenInk : choiceRow.tint; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.Bold }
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
                                        text: page.openChoiceId === choiceRow.modelData.id ? "Close" : "Choose…"
                                        primary: page.openChoiceId !== choiceRow.modelData.id
                                        onClicked: page.openChoice(choiceRow.modelData.id)
                                    }
                                    // equipment can be given up ("no item") and, once made or given up, taken back to be chosen again
                                    PushButton {
                                        objectName: "equipSkip_" + choiceRow.modelData.id
                                        visible: !choiceRow.modelData.resolved && choiceRow.modelData.kind === "equipment"
                                        text: "Skip"
                                        onClicked: { page.openChoiceId = ""; character.skipEquipment(choiceRow.modelData.id) }
                                    }
                                    PushButton {
                                        objectName: "equipChange_" + choiceRow.modelData.id
                                        visible: choiceRow.modelData.resolved && choiceRow.modelData.canReopen === true
                                        text: "Change"
                                        onClicked: character.reopenEquipment(choiceRow.modelData.id)
                                    }
                                    PushButton {
                                        // only a feat taken through "+ Add a Feat" below carries this id prefix -- a real
                                        // ASI-driven feat or ability pick never grows a Remove button here
                                        visible: choiceRow.modelData.resolved && choiceRow.modelData.id.indexOf("extra_feat_") === 0
                                        text: "Remove"
                                        onClicked: character.removeFeat(choiceRow.modelData.id)
                                    }
                                }
                                // the choice itself, made here: its options, what is left to choose, and Confirm
                                Loader {
                                    Layout.fillWidth: true
                                    active: page.openChoiceId === choiceRow.modelData.id && !choiceRow.modelData.resolved && page.pendingChoice(choiceRow.modelData.id) !== null
                                    visible: active
                                    sourceComponent: ChoicePanel {
                                        character: page.character
                                        showPrompt: false
                                        // an equipment pick has Change here (every shipped one: none grants more than items)
                                        settleOnPick: true
                                        Component.onCompleted: {
                                            const c = page.pendingChoice(choiceRow.modelData.id)
                                            const back = page.inlineResume
                                            if (back && back.state.choiceId === c.id) { page.inlineResume = null; resumeFor(c, back.state, back.kind) }
                                            else openFor(c)
                                        }
                                        onFinished: page.openChoiceId = ""
                                        // C20/C23: jump to Homebrew to author the missing item/spell, then come straight back to this exact pick
                                        onCreateRequested: (kind, state) => {
                                            page.pendingChoiceResume = { kind: kind, state: state }
                                            page.openChoiceId = ""
                                            page.requestHomebrewCreate(kind, { rulesetId: page.rulesetId })
                                        }
                                    }
                                }
                                }
                            }
                        }

                        PushButton {
                            objectName: "equipSkipRemaining"
                            visible: page.currentStep.id === "equipment" && page.rows.some(r => !r.resolved)
                            text: "Skip remaining equipment"
                            onClicked: { page.openChoiceId = ""; character.skipRemainingEquipmentChoices() }
                        }
                        // the extra gear taken so far, each taken back by its own row
                        ColumnLayout {
                            objectName: "additionalEquipment"
                            visible: page.currentStep.id === "equipment" && page.extras.length > 0
                            Layout.fillWidth: true
                            spacing: Theme.space3
                            Label { text: "ADDITIONAL EQUIPMENT"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                            Repeater {
                                model: page.extras
                                delegate: Rectangle {
                                    id: extraRow
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: 42
                                    radius: Theme.radiusLg
                                    color: Theme.surface
                                    border.color: Theme.border
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: Theme.space6
                                        anchors.rightMargin: Theme.space4
                                        Label { Layout.fillWidth: true; text: extraRow.modelData.name; elide: Text.ElideRight }
                                        PushButton { text: "Remove"; implicitHeight: 28; onClicked: character.removeAdditionalEquipment(extraRow.modelData.instanceId) }
                                    }
                                }
                            }
                        }
                        // another skill or tool, outside what the class and background give (D9): kept as features added by hand, removable
                        ColumnLayout {
                            objectName: "extraProficiencies"
                            readonly property string names: page.character.customFeatures.map(f => f.name).join(", ")   // for tests
                            visible: page.currentStep.id === "skills"
                            Layout.fillWidth: true
                            spacing: Theme.space3
                            Label {
                                visible: page.character.customFeatures.length > 0
                                text: "ADDED BY HAND"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1
                            }
                            Repeater {
                                model: page.currentStep.id === "skills" ? page.character.customFeatures : []
                                delegate: Rectangle {
                                    id: handRow
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: 42
                                    radius: Theme.radiusLg
                                    color: Theme.surface
                                    border.color: Theme.border
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: Theme.space6
                                        anchors.rightMargin: Theme.space4
                                        Label { Layout.fillWidth: true; text: handRow.modelData.name; textFormat: Text.PlainText; elide: Text.ElideRight }
                                        PushButton { objectName: "removeExtraProficiency"; text: "Remove"; implicitHeight: 28; onClicked: page.extraError = page.character.removeCustomFeature(handRow.modelData.id) }
                                    }
                                }
                            }
                            Label { visible: page.extraError.length > 0; Layout.fillWidth: true; text: page.extraError; textFormat: Text.PlainText; color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap }
                            RowLayout {
                                spacing: Theme.space4
                                PushButton { objectName: "addExtraSkill"; text: "+ Add another skill"; onClicked: { extraSkillDialog.skill = ""; page.extraError = ""; extraSkillDialog.open() } }
                                PushButton { objectName: "addExtraTool"; text: "+ Add another tool"; onClicked: { extraToolField.text = ""; page.extraError = ""; extraToolDialog.open() } }
                                PushButton { objectName: "addExtraLanguage"; text: "+ Add another language"; onClicked: { extraLanguageDialog.openDialog() } }
                            }
                        }
                        // "+ add extra" (C16, C21, C24): reachable independently of the required picks above
                        PushButton {
                            objectName: "equipAddExtra"
                            visible: page.currentStep.id === "equipment"
                            text: "+ Add an extra item"
                            onClicked: { extraItemDialog.open(); extraItemSearch.text = ""; extraItemResults.model = character.findItems("") }
                        }
                        PushButton {
                            objectName: "equipCustomItem"
                            visible: page.currentStep.id === "equipment"
                            text: "+ Make a simple custom item"
                            onClicked: { customItemNameField.text = ""; customItemPropertiesField.text = ""; customItemDescriptionField.text = ""; customItemDialog.itemName = ""; customItemDialog.open() }
                        }
                        PushButton {
                            objectName: "builderPrepare"
                            visible: page.currentStep.id === "spells" && page.preparing
                            text: "Prepare spells…"
                            onClicked: builderPrepareDialog.openDialog()
                        }
                        PushButton {
                            visible: page.currentStep.id === "spells" && character.canCast
                            text: "+ Add an extra spell"
                            onClicked: { extraSpellDialog.open(); extraSpellSearch.text = ""; extraSpellDialog.rows = character.findSpells(""); extraSpellError = ""; extraSpellAdded = "" }
                        }
                        PushButton {
                            visible: page.currentStep.id === "feats" && page.character.featsEnabled && page.freeFeat
                            text: "+ Add a Feat"
                            onClicked: choiceDialog.openForExtraFeat()
                        }
                    }
                }
            }

            // what "known" and "prepared" mean for this character's classes (CRE-05)
            Label {
                objectName: "spellsExplanation"
                visible: page.currentStep.id === "spells" && page.character.canCast
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                color: Theme.dim
                font.pixelSize: Theme.fontBody
                text: page.preparing
                      ? "Some of your classes prepare their spells: they keep a whole list (or a spellbook) and choose which to have ready, and may change the choice after a long rest. "
                        + page.preparedLine + ". A class that knows its spells keeps the same ones until it levels up."
                      : "Your class knows its spells: the ones you choose stay with you, and you change them only when you level up."
            }

            ColumnLayout {
                objectName: "chosenSpells"
                visible: page.currentStep.id === "spells" && page.character.canCast
                Layout.fillWidth: true
                spacing: Theme.space3
                Label { text: "SPELLS CHOSEN (" + page.chosenSpells.length + ")"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                Label {
                    visible: page.chosenSpells.length === 0
                    text: "None yet: the picks above, or + Add an extra spell, put them here."
                    color: Theme.dim; font.pixelSize: Theme.fontBody
                }
                // its own small filter (a name and a level), apart from the remembered filters of the lists spells are picked from
                RowLayout {
                    visible: page.chosenSpells.length > 0
                    Layout.fillWidth: true
                    spacing: Theme.space5
                    FieldInput {
                        id: chosenSpellSearch
                        objectName: "chosenSpellSearch"
                        Layout.preferredWidth: 220
                        Layout.preferredHeight: 32
                        leftPadding: Theme.space5
                        placeholderText: "Search the chosen spells"
                        placeholderTextColor: Theme.dim
                        color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontUi
                        background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: chosenSpellSearch.activeFocus ? Theme.gold : Theme.border }
                    }
                    Chips {
                        id: chosenSpellLevel
                        objectName: "chosenSpellLevel"
                        Layout.fillWidth: true
                        pills: true
                        value: "all"
                        options: [{ id: "all", label: "All" }].concat([...new Set(page.chosenSpells.map(s => s.level))].sort((a, b) => a - b)
                                                                      .map(l => ({ id: String(l), label: l === 0 ? "Cantrips" : "Level " + l })))
                        onPicked: id => value = id
                    }
                }
                SpellDetailDrawer { id: chosenSpellDrawer; character: page.character }
                Flow {
                    Layout.fillWidth: true
                    spacing: Theme.space3
                    Repeater {
                        model: page.chosenSpells.filter(s => (chosenSpellLevel.value === "all" || String(s.level) === chosenSpellLevel.value)
                                                             && s.name.toLowerCase().indexOf(chosenSpellSearch.text.trim().toLowerCase()) >= 0)
                        delegate: Rectangle {
                            id: chosenChip
                            required property var modelData
                            objectName: "chosenSpell_" + modelData.id
                            width: chosenText.implicitWidth + 20
                            height: 28
                            radius: Theme.radiusFull
                            color: Theme.surface
                            border.color: Theme.border
                            Text {
                                id: chosenText
                                anchors.centerIn: parent
                                text: (chosenChip.modelData.level === 0 ? "C" : String(chosenChip.modelData.level)) + "  " + chosenChip.modelData.name
                                color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge
                            }
                            Tappable { anchors.fill: parent; name: "Read " + chosenChip.modelData.name; ringRadius: 14; onClicked: chosenSpellDrawer.openFor(chosenChip.modelData.id) }
                        }
                    }
                }
            }

            Label { visible: page.error.length > 0; Layout.fillWidth: true; text: page.error; color: Theme.red; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone }

            // ── back / next ──────────────────────────────────────────────────────────────────────────────────────────────
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { text: "Back"; enabled: page.stepIndex > 0; onClicked: page.back() }
                Item { Layout.fillWidth: true }
                PushButton {
                    visible: page.stepIndex < page.steps.length - 1
                    text: "Next: " + (page.stepIndex < page.steps.length - 1 ? page.steps[page.stepIndex + 1].label : "")
                    primary: true
                    onClicked: page.next()
                }
            }
        }

        // ── the character as it stands ───────────────────────────────────────────────────────────────────────────────────
        Rectangle {
            Layout.preferredWidth: 310
            Layout.fillHeight: true
            color: Qt.rgba(page.classTint.r, page.classTint.g, page.classTint.b, 0.05)
            Rectangle { anchors.left: parent.left; width: 1; height: parent.height; color: Theme.border }
            Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 4; color: page.classTint }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.space9
                anchors.topMargin: Theme.space11
                spacing: Theme.space6

                Label { text: "YOUR CHARACTER"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1.4; font.weight: Font.DemiBold }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space6
                    Avatar { size: 54; label: page.charName.trim().length > 0 ? page.charName : "?"; tint: page.classTint }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Theme.space1
                        Text {
                            Layout.fillWidth: true
                            text: page.charName.trim().length > 0 ? page.charName.trim() : "Unnamed"
                            color: page.charName.trim().length > 0 ? Theme.text : Theme.dim
                            font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Label {
                            Layout.fillWidth: true
                            text: (page.raceId.length > 0 ? page.nameIn(page.options.species, page.raceId) : "?") + " "
                                  + (page.classId.length > 0 ? page.nameIn(page.options.classes, page.classId) : "?") + " " + page.level
                            color: page.classTint; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight
                        }
                        Label {
                            Layout.fillWidth: true
                            text: page.backgroundId.length > 0 ? page.nameIn(page.options.backgrounds, page.backgroundId) + " background" : ""
                            color: Theme.muted; font.pixelSize: Theme.fontBody; elide: Text.ElideRight
                        }
                    }
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: 3
                    columnSpacing: Theme.space4
                    rowSpacing: Theme.space4
                    Repeater {
                        model: page.abilities
                        delegate: Rectangle {
                            id: mini
                            required property string modelData
                            readonly property color tint: Theme.abilityColor(modelData)
                            Layout.fillWidth: true
                            Layout.preferredHeight: 58
                            radius: Theme.radiusXl
                            color: Qt.rgba(tint.r, tint.g, tint.b, 0.12)
                            border.color: Qt.rgba(tint.r, tint.g, tint.b, 0.45)
                            Column {
                                anchors.centerIn: parent
                                spacing: 0
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: mini.modelData.toUpperCase(); color: mini.tint; font.family: Theme.fontUi; font.pixelSize: Theme.fontFine; font.letterSpacing: 1 }
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: page.scores[mini.modelData]; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontTitle }
                                Text { anchors.horizontalCenter: parent.horizontalCenter; text: page.modText(page.scores[mini.modelData]); color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: Theme.fontLabel }
                            }
                        }
                    }
                }

                // what follows from it: hit points and the die, in the die's colour
                Rectangle {
                    id: dieBox
                    readonly property color dieTint: Theme.hitDieColor(page.chosenClass ? page.chosenClass.hitDie : 0)
                    Layout.fillWidth: true
                    Layout.preferredHeight: 64
                    radius: Theme.radiusXl
                    color: Qt.rgba(dieTint.r, dieTint.g, dieTint.b, 0.12)
                    border.color: Qt.rgba(dieTint.r, dieTint.g, dieTint.b, 0.5)
                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.space6
                        spacing: Theme.space8
                        ColumnLayout {
                            spacing: 0
                            Label { text: "HIT POINTS (ABOUT)"; color: dieBox.dieTint; font.pixelSize: Theme.fontFine; font.letterSpacing: 1 }
                            Text { text: page.hpEstimate > 0 ? page.hpEstimate : "—"; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontHeadline }
                        }
                        ColumnLayout {
                            spacing: 0
                            Label { text: "HIT DIE"; color: dieBox.dieTint; font.pixelSize: Theme.fontFine; font.letterSpacing: 1 }
                            Text { text: page.chosenClass && page.chosenClass.hitDie > 0 ? "d" + page.chosenClass.hitDie : "—"; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontHeadline }
                        }
                        Item { Layout.fillWidth: true }
                    }
                }

                // the decisions, by group
                ColumnLayout {
                    visible: page.hasDraft
                    Layout.fillWidth: true
                    spacing: Theme.space2
                    Label { text: "DECISIONS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1.2; font.weight: Font.DemiBold }
                    Repeater {
                        model: page.choiceSteps
                        delegate: Rectangle {
                            id: dec
                            required property var modelData
                            readonly property int total: page.groupTotal(modelData.group)
                            readonly property int done: page.groupDone(modelData.group)
                            visible: total > 0
                            Layout.fillWidth: true
                            implicitHeight: 30
                            radius: Theme.radiusLg
                            color: Qt.rgba(modelData.tint.r, modelData.tint.g, modelData.tint.b, decArea.containsMouse ? 0.2 : 0.1)
                            border.color: Qt.rgba(modelData.tint.r, modelData.tint.g, modelData.tint.b, 0.4)
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Theme.space5
                                anchors.rightMargin: Theme.space5
                                Text { Layout.fillWidth: true; text: dec.modelData.label; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                                Text { text: dec.done === dec.total ? "✓" : dec.done + "/" + dec.total; color: dec.done === dec.total ? Theme.green : dec.modelData.tint; font.family: Theme.fontMono; font.pixelSize: Theme.fontBody }
                            }
                            Tappable { id: decArea; anchors.fill: parent; hoverEnabled: true; name: dec.modelData.label; onClicked: page.goTo(dec.modelData.id) }
                        }
                    }
                }

                Item { Layout.fillHeight: true }

                Label {
                    visible: !page.ready
                    Layout.fillWidth: true
                    text: page.charName.trim().length === 0 ? "Give the character a name to create it." : "Finish species, class, background and scores to create it."
                    color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
                Label {
                    visible: page.ready && page.hasDraft && page.choicesLeft > 0
                    Layout.fillWidth: true
                    text: page.choicesLeft + " choice" + (page.choicesLeft === 1 ? "" : "s") + " left. You can create now and finish them on the sheet."
                    color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
                PushButton {
                    Layout.fillWidth: true
                    implicitHeight: 46
                    text: "Create character"
                    enabled: page.ready
                    background: Rectangle { radius: Theme.radiusXl; color: page.classTint; opacity: parent.enabled ? 1 : 0.35 }
                    contentItem: Text { text: parent.text; color: Theme.inkOnAccent; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.DemiBold; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: page.create()
                }
            }
        }
    }
}
