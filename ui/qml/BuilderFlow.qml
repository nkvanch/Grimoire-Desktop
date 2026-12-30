import QtQuick
import Grimoire

// What the character builder knows and does, apart from how it looks: the character as it is being made, the steps and how far each has got,
// the draft the choices are made on, and the state kept beside it between sessions. BuilderPage holds one and shows it; its steps and dialogs
// read and change it through their `builder`.
QtObject {
    id: builder
    property var character                  // CharacterViewModel that makes and opens the new character
    signal created()
    // the name fields keep what is typed; told when the flow sets the names itself (a start, a resumed character) so that they show them
    signal namesReset()
    // an ability score improvement or a feat is chosen in a dialog the page keeps (an ordinary choice opens in its step)
    signal choiceDialogWanted(var choice)
    // "create and return" (C05/C06/C07/C08/C09): asks HomebrewPage to author a brand-new record of this type,
    // prefilled (e.g. a subrace's parent species already chosen); the page passes it on, Main.qml wires it through to HomebrewPage
    // and routes its createdFor(type, id) back into receiveCreated below
    signal requestHomebrewCreate(string type, var prefill)
    signal requestPackImport()   // a pack file, imported on the Homebrew page; refreshContent() runs when that is done or given up
    // id === "": the person discarded rather than saved, nothing to select
    // a ChoiceDialog mid-pick create-and-return trip (C20/C23): {kind, state} captured by the dialog's onCreateRequested,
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
        ancestryId: ancestryId, speciesAbilities: speciesRaise.abilities, backgroundAbilities: backgroundRaise.abilities,
        ruleProfileId: ruleProfileId, scoreMethod: method, extraClasses: extraClasses, hpRolls: rollsHitPoints && rollsComplete ? hpRolls : []
    })
    // what each level gave, from the levels as the core takes them (the plan is empty while the character cannot yet be made)
    readonly property var levelPlan: baseDone && totalLevels > 1 ? character.creation.creationLevels(specValues) : []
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
        for (const c of character.progression.pendingChoices) if (c.id === id) return c
        return null
    }
    function receiveCreated(type, id) {
        if (builder.pendingChoiceResume && builder.pendingChoiceResume.kind === type) {
            const resume = builder.pendingChoiceResume
            builder.pendingChoiceResume = null
            if (pendingChoice(resume.state.choiceId)) {
                builder.inlineResume = resume
                builder.openChoiceId = resume.state.choiceId
                return
            }
            return   // the choice no longer exists (resolved some other way while we were away) -- nothing to resume into
        }
        refreshContent()
        if (id.length === 0) return
        if (type === "race") pickRace(id)
        else if (type === "subrace") subraceId = id
        else if (type === "class") pickClass(id)
        else if (type === "subclass") subclassId = id
        else if (type === "background") backgroundId = id
    }
    // what there is to pick from, read again after the library changed; what was picked stays
    function refreshContent() {
        options = character.creation.creationOptions(rulesetId)
        subraces = raceId.length > 0 ? character.creation.subracesFor(raceId) : []
        subclasses = classId.length > 0 ? character.creation.subclassesFor(classId) : []
    }

    readonly property var abilities: Rulesets.abilities(rulesetId)
    readonly property var abilityNames: ({ str: "Strength", dex: "Dexterity", con: "Constitution", int: "Intelligence", wis: "Wisdom", cha: "Charisma" })
    readonly property var standardArray: Rulesets.standardArray(rulesetId)
    readonly property int maxLevel: Rulesets.maxLevel(rulesetId)

    // the steps: the first five say who the character is; the rest are what it has to decide, in groups
    // the stages are the ruleset's to declare (MIG-019): their order, their labels and their words
    readonly property var stageList: Rulesets.creationStages(rulesetId)
    readonly property var baseSteps: stageList.filter(s => s.group.length === 0).map(s => ({ id: s.id, label: s.label, when: s.when }))
    // the conditions a declared stage can name (the ruleset says "when", the builder says whether it holds); a stage that names one the builder does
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

    // the campaign the character is made for, if any (CRE-07): one that exists, or the name of a new one (the builder asks CampaignViewModel to do it once the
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
    // what the species (with its subrace) and the background ask the player to pick, from core, and what was picked; another species, subrace or
    // background asks anew
    readonly property var noRaise: ({ way: 0, abilities: [] })
    readonly property var speciesAsks: (options, character.creation.speciesAsks(raceId, subraceId))
    readonly property var backgroundAsks: (options, character.creation.backgroundAsks(backgroundId))
    property string ancestryId: ""
    property var speciesRaise: noRaise
    property var backgroundRaise: noRaise
    function forgetSpeciesPicks() { ancestryId = ""; speciesRaise = noRaise }
    onRaceIdChanged: forgetSpeciesPicks()
    onSubraceIdChanged: forgetSpeciesPicks()
    onBackgroundIdChanged: backgroundRaise = noRaise
    function raiseDone(asked, answer) { return !asked || answer.abilities.length === asked.ways[answer.way].length }
    readonly property bool speciesDone: raceId.length > 0 && (!speciesAsks.ancestry || ancestryId.length > 0) && raiseDone(speciesAsks.raises, speciesRaise)
    readonly property bool backgroundDone: backgroundId.length > 0 && raiseDone(backgroundAsks.raises, backgroundRaise)
    // what a step still asks before the character can be made; empty when nothing
    function stillAsked(id) {
        if (id === "species" && raceId.length > 0 && !speciesDone)
            return "Finish the choices of your " + speciesWord.toLowerCase() + ": " + (speciesAsks.ancestry && ancestryId.length === 0 ? speciesAsks.ancestry.prompt : speciesAsks.raises.prompt)
        if (id === "background" && backgroundId.length > 0 && !backgroundDone) return "Finish the choices of your background: " + backgroundAsks.raises.prompt
        return ""
    }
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
    property string sizeFilter: ""              // species
    property var movementFilter: []             // species: "fly" | "swim" | "climb" | "burrow"
    property var givesFilter: []                // species: "resistances" | "proficiencies" | "spells"
    property var armorFilter: []                // class: armor it may wear
    property var weaponFilter: []               // class: weapons it may use
    property var toolFilter: []                 // background: tools it trains
    property var raisesFilter: []               // background: abilities it raises (2024)
    property var addsFilter: []                 // subclass: what it adds (Dnd5e's subclassAdditions)
    // the subraces under the species list are narrowed by filters of their own
    property string subraceSource: ""
    property var subraceTraits: []
    readonly property var shownSubraces: subraces.filter(s => s.id === subraceId || (fromSource(subraceSource, s) && anyOf(subraceTraits, s.gives)))
    readonly property var traitWords: ({ asi: "Ability scores", movement: "Movement", senses: "Senses", defensive: "Defenses", proficiency: "Proficiencies",
        spellcasting: "Spells", size_override: "Size" })
    readonly property var addWords: ({ spellcasting: "Spellcasting", expands_spell_list: "Wider spell list", armor_prof: "Armor", weapon_prof: "Weapons",
        skill_prof: "Skills", tool_prof: "Tools" })
    property string casterFilter: ""            // class: Full Caster | Half Caster | Pact Magic | Martial
    property int dieFilter: 0                   // class: 6 | 8 | 10 | 12
    property var saveFilter: []                 // class: saving throws
    property var skillFilter: []                // background: skills it trains
    property bool promptShown: false
    property var savedDraft: ({ exists: false })
    // the specKey and name as they were when the builder was made blank: anything else means there is something to keep
    property string pristineKey: ""

    readonly property string speciesWord: Rulesets.term(rulesetId, "origin", "Origin")
    readonly property string speciesWords: Rulesets.term(rulesetId, "origins", "origins")
    readonly property color classTint: classId.length > 0 ? Theme.classColor(classId) : Theme.gold
    readonly property var chosenClass: {
        for (let i = 0; i < options.classes.length; ++i) if (options.classes[i].id === classId) return options.classes[i]
        return null
    }
    readonly property bool offersSubclass: chosenClass !== null && subclasses.length > 0 && chosenClass.subclassLevel > 0 && level >= chosenClass.subclassLevel
    // the point buy rules are core's: what a spread costs and whether the table allows it come from there, never from the builder.
    // (pointBuy.budget is read first so that a changed table asks again.)
    readonly property var pointBuyState: method === "pointbuy"
        ? (pointBuy.budget, character.creation.pointBuyStatus(scores, ruleProfileId, rulesetId))
        : ({ valid: true, spent: 0, remaining: 0, reason: "" })
    readonly property int pointsSpent: pointBuyState.spent
    // a buy is finished when the points are spent, or when what is left buys no further step (core says whether a step can be taken)
    readonly property bool pointsUnspent: method === "pointbuy" && pointBuyState.remaining > 0
        && abilities.some(a => character.creation.pointBuyStep(scores, a, 1, ruleProfileId, rulesetId)[a] !== scores[a])
    readonly property bool scoresValid: method === "roll" ? (rolled.length === 6 && character.creation.rollSetValid(scores, rolled)) : pointBuyState.valid && !pointsUnspent
    // everything that goes into the character, as one key: when it changes the draft is no longer this character
    readonly property string specKey: JSON.stringify([rulesetId, ruleProfileId, raceId, subraceId, ancestryId, speciesRaise, backgroundRaise, classId, offersSubclass ? subclassId : "", level, backgroundId, scores, extraClasses, hpRolls])
    // the same without the scores: a change to the scores alone keeps the draft and what was chosen on it (found 2026-11-19: changing a score
    // threw the skill and proficiency picks away)
    // a function, not a binding: the change handler below runs before a second binding on the same properties is brought up to date, and would read
    // the old value (a class change then looked like a change to the scores alone)
    function identityKey() { return JSON.stringify([rulesetId, ruleProfileId, raceId, subraceId, ancestryId, speciesRaise, backgroundRaise, classId, offersSubclass ? subclassId : "", level, backgroundId, extraClasses, hpRolls]) }
    property string draftIdentityKey: ""
    property var draftScores: ({})   // the scores the draft has now

    // a list narrowed by the search and put in the order picked
    function anyOf(wanted, have) {
        if (wanted.length === 0) return true
        for (const w of wanted) if ((have || []).indexOf(w) >= 0) return true
        return false
    }
    function fromSource(wanted, o) {
        const src = o.source || ""
        return wanted.length === 0 || (wanted === "SRD" ? src.indexOf("SRD ") === 0 : src === wanted)
    }
    function passes(o) {
        if (!fromSource(sourceFilter, o)) return false
        if (stepId === "species") {
            if (!anyOf(abilityFilter, o.bonusAbilities)) return false
            if (subracesOnly && !o.hasSubraces) return false
            if (darkvisionOnly && !o.darkvision) return false
            if (sizeFilter.length > 0 && o.size !== sizeFilter) return false
            if (!anyOf(movementFilter, o.movement) || !anyOf(givesFilter, o.gives)) return false
        } else if (stepId === "class") {
            if (casterFilter.length > 0 && o.casterType !== casterFilter) return false
            if (dieFilter > 0 && o.hitDie !== dieFilter) return false
            if (!anyOf(saveFilter, o.saves) || !anyOf(armorFilter, o.armor) || !anyOf(weaponFilter, o.weapons)) return false
        } else if (stepId === "background") {
            if (!anyOf(skillFilter, o.skills) || !anyOf(toolFilter, o.tools) || !anyOf(raisesFilter, o.bonusAbilities)) return false
        } else if (stepId === "subclass") {
            if (!anyOf(addsFilter, o.adds)) return false
        }
        return true
    }
    readonly property int activeFilterCount: {
        let n = sourceFilter.length > 0 ? 1 : 0
        if (stepId === "species") n += abilityFilter.length + (subracesOnly ? 1 : 0) + (darkvisionOnly ? 1 : 0) + (sizeFilter.length > 0 ? 1 : 0) + movementFilter.length + givesFilter.length
        else if (stepId === "class") n += (casterFilter.length > 0 ? 1 : 0) + (dieFilter > 0 ? 1 : 0) + saveFilter.length + armorFilter.length + weaponFilter.length
        else if (stepId === "background") n += skillFilter.length + toolFilter.length + raisesFilter.length
        else if (stepId === "subclass") n += addsFilter.length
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
        sizeFilter = ""
        movementFilter = []
        givesFilter = []
        armorFilter = []
        weaponFilter = []
        toolFilter = []
        raisesFilter = []
        addsFilter = []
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
        return Object.keys(seen).sort().map(k => ({ id: k, label: Rulesets.skillLabel(k) }))
    }
    function capitalized(id) {
        const text = String(id).replace(/_/g, " ")
        return text.charAt(0).toUpperCase() + text.slice(1)
    }
    // what the options of a list have of a kind, each once, for a filter that offers only what is there
    function valuesOf(list, key) {
        const seen = {}
        for (const o of list) for (const v of [].concat(o[key] || [])) seen[v] = true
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
    function modOf(score) { return character.creation.abilityModifierOf(score) }
    function modText(score) { const m = modOf(score); return (m >= 0 ? "+" : "−") + Math.abs(m) }
    function groupTotal(group) { return progress[group] ? progress[group].total : 0 }
    function groupDone(group) { return progress[group] ? progress[group].done : 0 }

    readonly property bool baseDone: speciesDone && classId.length > 0 && backgroundDone && scoresValid
    readonly property bool ready: charName.trim().length > 0 && baseDone
    readonly property bool hasDraft: character.drafting
    // the scores with everything the character already has on top of them: what the species and the background raise, and what was chosen on the draft
    readonly property var totalScores: {
        if (hasDraft) { const out = {}; for (const a of character.abilities) out[a.abbr.toLowerCase()] = a.score; return out }
        return baseDone ? character.creation.scoresWithOrigin(specValues) : scores
    }
    // the steps as shown: a group with nothing to decide is left out once the draft is there to say so -- except
    // equipment, always offered (an extra item is a standing table allowance, not a required pick), and spells, kept whenever
    // the character can cast at all (an extra spell needs somewhere to put it). Feats are offered when the table gives a free feat
    // at creation, or when there are improvements and feats to decide: the draft says so, and before it exists core does
    readonly property bool improvementsAhead: !hasDraft && classId.length > 0 && character.creation.improvementsAhead(classId, level, ruleProfileId, rulesetId) > 0
    readonly property var steps: {
        const out = builder.baseSteps.filter(s => !s.when || builder.stageConditions[s.when] === true)
        for (const s of builder.choiceSteps) {
            if (s.group === "feats") { if (freeFeat || (hasDraft ? groupTotal(s.group) > 0 : improvementsAhead)) out.push(s); continue }
            if (!hasDraft) { out.push(s); continue }
            if (s.group === "equipment") { out.push(s); continue }
            if (s.group === "spells" && character.spells.canCast) { out.push(s); continue }
            if (groupTotal(s.group) > 0) out.push(s)
        }
        if (hasDraft && character.play.weaponMastery.capacity > 0) out.push(builder.masteryStep)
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
        return character.creation.hitPointEstimate(chosenClass.hitDie, level, totalScores.con, ruleProfileId, rulesetId)
    }

    function summaryOf(id) {
        switch (id) {
        case "basics": return charName.trim().length > 0 ? charName.trim() : "Not named yet"
        case "species": return stillAsked(id).length > 0 ? nameIn(options.species, raceId) + ", still to choose" : raceId.length > 0 ? nameIn(options.species, raceId) + (subraceId.length > 0 ? " (" + nameIn(subraces, subraceId) + ")" : "") : "Not chosen"
        case "class": {
            if (classId.length === 0) return "Not chosen"
            let text = nameIn(options.classes, classId) + ", level " + level
            for (const e of extraClasses) text += " / " + nameIn(options.classes, e.classId) + " " + e.level
            return text
        }
        case "levels": return totalLevels + " levels, " + (rollsHitPoints && !rollsComplete ? "hit points not rolled yet" : "about " + hpEstimate + " hit points")
        case "subclass": return subclassId.length > 0 ? nameIn(subclasses, subclassId) : "Choose later"
        case "background": return stillAsked(id).length > 0 ? nameIn(options.backgrounds, backgroundId) + ", still to choose" : backgroundId.length > 0 ? nameIn(options.backgrounds, backgroundId) : "Not chosen"
        case "scores": return method === "pointbuy" ? pointsSpent + " of " + pointBuy.budget + " points" : method === "standard" ? "Standard array" : method === "roll" ? (rolled.length === 6 ? "Rolled" : "Not rolled yet") : "Set by hand"
        case "mastery": return character.play.weaponMastery.mastered.length + " of " + character.play.weaponMastery.capacity + " chosen"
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
        case "species": return speciesDone
        case "class": return classId.length > 0
        case "subclass": return subclassId.length > 0
        case "levels": return !rollsHitPoints || rollsComplete
        case "background": return backgroundDone
        case "scores": return scoresValid
        case "mastery": return character.play.weaponMastery.mastered.length >= character.play.weaponMastery.capacity
        }
        for (const s of choiceSteps) {
            if (s.id === id) return hasDraft && groupTotal(s.group) > 0 && groupDone(s.group) === groupTotal(s.group)
        }
        return false
    }

    // the builder's own state, as it is kept in the file beside the draft document
    readonly property string stateJson: JSON.stringify({
        name: charName, rulesetId: rulesetId, ruleProfileId: ruleProfileId, raceId: raceId, subraceId: subraceId, classId: classId, subclassId: subclassId,
        ancestryId: ancestryId, speciesRaise: speciesRaise, backgroundRaise: backgroundRaise, level: level, backgroundId: backgroundId, method: method, scores: scores, rolled: rolled, rollOrder: rollOrder, scoreMemory: scoreMemory, extraClasses: extraClasses, hpRolls: hpRolls, stepId: stepId,
        campaignId: campaignId, newCampaignMode: newCampaignMode, newCampaignName: newCampaignName
    })
    readonly property bool touched: charName.trim().length > 0 || specKey !== pristineKey || hasDraft
    function saveNow() { if (touched) character.creation.saveBuilderDraft(stateJson) }
    property Timer saveTimer: Timer { interval: 600; onTriggered: builder.saveNow() }
    onStateJsonChanged: saveTimer.restart()
    // asked once, the first time the builder is shown: whether an unfinished character is there to offer back
    function offerSavedOnce() {
        if (promptShown) return false
        promptShown = true
        savedDraft = character.creation.savedBuilderDraft()
        return savedDraft.exists && !touched
    }
    function applyState(st) {
        rulesets = character.creation.creationRulesets()
        rulesetId = st.rulesetId || rulesetId
        ruleProfileId = st.ruleProfileId || ""
        options = character.creation.creationOptions(rulesetId)
        charName = st.name || ""
        raceId = st.raceId || ""
        subraces = raceId.length > 0 ? character.creation.subracesFor(raceId) : []
        subraceId = st.subraceId || ""
        classId = st.classId || ""
        subclasses = classId.length > 0 ? character.creation.subclassesFor(classId) : []
        subclassId = st.subclassId || ""
        level = st.level || 1
        backgroundId = st.backgroundId || ""
        ancestryId = st.ancestryId || ""
        speciesRaise = st.speciesRaise || noRaise
        backgroundRaise = st.backgroundRaise || noRaise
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
        namesReset()
        refreshRules()
        pristineKey = ""
    }
    // the saved house rules that fit these rules, and the point buy the chosen set allows; a set deleted since is let go
    function refreshRules() {
        profiles = character.creation.creationProfiles(rulesetId)
        if (ruleProfileId.length > 0 && !profiles.some(p => p.id === ruleProfileId)) ruleProfileId = ""
        pointBuy = character.creation.pointBuyFor(ruleProfileId, rulesetId)
        tableRules = character.creation.creationRules(ruleProfileId, rulesetId)
        // a table of single-class characters: any further class chosen under another table is let go
        if (tableRules.allowMulticlass === false && extraClasses.length > 0) extraClasses = []
        // scores bought on another table may not be buyable on this one (or may cost more than it allows): start the buy again
        if (method === "pointbuy" && !character.creation.pointBuyStatus(scores, ruleProfileId, rulesetId).valid) startMethod("pointbuy")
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
        const hadDocument = savedDraft.hasDocument && character.creation.restoreSavedDraftDocument()
        if (hadDocument) {   // the draft that comes back was made from the builder's state as it was kept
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
        progress = character.progression.choiceProgress()
        const s = currentStep
        rows = (s && s.group && character.drafting) ? character.progression.choicesOf(s.group) : []
        extras = character.drafting ? character.bag.additionalEquipment() : []
    }
    onStepIdChanged: {
        openChoiceId = ""   // a choice open in the step stays with that step
        if (stepId === "basics" || stepId === "scores") refreshRules()   // a set may have been made or changed on the Characters page since
        search = ""
        sortBy = "name"
        filtersOpen = false
        reloadChoices()
    }
    property Connections characterChanges: Connections {
        target: builder.character
        function onChanged() { builder.reloadChoices() }
    }

    // the draft: made when the first five steps are done and a choice step is asked for
    function ensureDraft() {
        if (!baseDone) return false
        if (character.drafting) return true
        const why = character.creation.beginDraft(specValues)
        if (why.length > 0) {
            error = why
            return false
        }
        error = ""
        draftIdentityKey = identityKey()
        draftScores = Object.assign({}, scores)
        character.creation.setCreationCampaign(newCampaignMode ? "" : campaignId)   // its choices keep to that campaign's package rules
        reloadChoices()
        return true
    }
    // a change to who the character is: the draft, and what was chosen on it, is gone
    // the skills and tools added by hand go with a draft that is started again; the page says so instead of letting them vanish
    property bool extrasCleared: false
    onSpecKeyChanged: {
        error = ""   // it was about the character as it was
        if (!character.drafting) return
        if (identityKey() === draftIdentityKey) {
            // only the scores: the draft takes them once they are a finished set (a point buy half spent waits), and keeps its picks
            if (!scoresValid || JSON.stringify(scores) === JSON.stringify(draftScores)) return
            const why = character.creation.setDraftScores(specValues, draftScores)
            if (why.length === 0) {
                draftScores = Object.assign({}, scores)
                error = ""
                reloadChoices()
                return
            }
        }
        if (character.edits.customFeatures.length > 0) extrasCleared = true
        character.creation.discardDraft()
        reloadChoices()
    }
    onCampaignIdChanged: if (character.drafting) { character.creation.setCreationCampaign(newCampaignMode ? "" : campaignId); reloadChoices() }
    onCharNameChanged: if (character.drafting) character.creation.setDraftName(charName.trim().length > 0 ? charName.trim() : "New character")

    function goTo(id) {
        for (const s of choiceSteps) {
            if (s.id === id) {
                if (!ensureDraft()) {
                    // what is still missing before there is a character to decide for
                    stepId = !speciesDone ? "species" : classId.length === 0 ? "class" : !backgroundDone ? "background" : "scores"
                    if (stillAsked(stepId).length > 0) error = stillAsked(stepId)
                    return
                }
                break
            }
        }
        stepId = id
    }
    function next() {
        error = stillAsked(stepId)
        if (error.length === 0 && stepIndex < steps.length - 1) goTo(steps[stepIndex + 1].id)
    }
    function back() { if (stepIndex > 0) goTo(steps[stepIndex - 1].id) }

    function start() {
        error = ""
        if (character.drafting) character.creation.discardDraft()
        stepId = "basics"
        charName = ""
        campaignId = ""
        newCampaignMode = false
        newCampaignName = ""
        namesReset()
        extraClasses = []
        hpRolls = []
        rulesets = character.creation.creationRulesets()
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
        character.creation.clearSavedBuilderDraft()
        start()
    }
    function loadRuleset(id) {
        clearFilters()
        rulesetId = id
        refreshRules()
        options = character.creation.creationOptions(id)
        raceId = options.species.length > 0 ? options.species[0].id : ""
        classId = options.classes.length > 0 ? options.classes[0].id : ""
        backgroundId = options.backgrounds.length > 0 ? options.backgrounds[0].id : ""
        subclassId = ""
        subclasses = classId.length > 0 ? character.creation.subclassesFor(classId) : []
        subraceId = ""
        subraces = raceId.length > 0 ? character.creation.subracesFor(raceId) : []
    }
    function pickRace(id) {
        raceId = id
        subraceId = ""
        subraceSource = ""
        subraceTraits = []
        subraces = character.creation.subracesFor(id)
    }
    function pickClass(id) {
        classId = id
        subclassId = ""
        subclasses = character.creation.subclassesFor(id)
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
    function rollHitPointsFor(n) { setHpRoll(n, character.creation.rollHitDie(dieOf(classOfLevel(n)))) }
    function rollAllHitPoints() {
        const next = []
        for (let n = 2; n <= totalLevels; ++n) next.push(character.creation.rollHitDie(dieOf(classOfLevel(n))))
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
        if (!kept || (m === "pointbuy" && !character.creation.pointBuyStatus(kept.scores, ruleProfileId, rulesetId).valid)) { startMethod(m); return }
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
        else if (m === "pointbuy") scores = character.creation.pointBuyStart(ruleProfileId, rulesetId)
        else scores = { str: 10, dex: 10, con: 10, int: 10, wis: 10, cha: 10 }
    }
    // rolled scores: core rolls six, which are given out in the order rolled; the player moves them by picking a result and then an ability
    function rollScores() {
        rolled = character.creation.rollAbilityScores()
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
            scores = character.creation.pointBuyStep(scores, ability, delta, ruleProfileId, rulesetId)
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
        if (c.mode === "asi") { choiceDialogWanted(c); return }
        openChoiceId = openChoiceId === id ? "" : id
    }
    function create() {
        if (!ready) return
        if (!ensureDraft()) return
        character.creation.setDraftName(charName.trim())
        const why = character.creation.commitDraft()
        if (why.length > 0) {
            error = why
            return
        }
        error = ""
        character.creation.clearSavedBuilderDraft()
        // the character is kept: into the party of the campaign it was made for, or of a new one
        if (campaigns) campaigns.joinOrCreate(character.currentId(), campaignId, newCampaignMode ? newCampaignName : "")
        created()
        start()
    }

    // the spells a class that prepares has ready (CRE-05), chosen from its list or its spellbook
    readonly property bool preparing: character.play.spellCards.length >= 0 && character.spells.preparedClasses().length > 0
    // what the classes taken so far lack in abilities for each other (CRE-01): told here, held to when a level is taken in a new class later
    readonly property var multiclassNeeds: baseDone && extraClasses.length > 0 ? character.creation.multiclassLacksFor(specValues) : []
    readonly property string preparedLine: character.play.spellCards.length >= 0 ? character.spells.preparedSummary().line : ""

    // the spells the character has: not offered again by the extra spell search, and listed on the spells step (asked 2026-11-19)
    readonly property var takenSpellIds: (character.play.spellCards, character.spells.spellsTaken(""))
    readonly property var chosenSpells: (character.play.spellCards, character.spells.spellsChosen())
    property string extraSpellAdded: ""   // the name of the spell just added, said under the search
    property string extraSpellError: ""
    // one call from the row: a spell added leaves the list, which takes the row (and what its handler would do next) away with it
    function addExtraSpell(id, name) {
        extraSpellError = character.spells.addSpell(id)
        extraSpellAdded = extraSpellError.length === 0 ? name : ""
    }

    // another skill or tool (D9): a feature added by hand, as on the sheet; the view model refuses it while the table locks free editing
    property string extraError: ""
    function addExtra(trait) {
        const why = character.edits.addCustomFeature(trait)
        extraError = why
        if (why.length === 0) extrasCleared = false
        return why.length === 0
    }
}
