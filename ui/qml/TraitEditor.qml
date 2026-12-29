import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Edits one draft trait (the phone app's "Edit Effect"): what it does for the character. `trait` is the draft; every change is
// handed back as a whole new trait through `edited`.
ColumnLayout {
    id: root
    objectName: "traitEditor"
    property var trait: ({})
    signal edited(var next)
    spacing: Theme.space5

    // what the surrounding list knows: pools other traits make (to spend from or raise), whether this is a class or subclass
    // feature (a pool can be raised at its own level), and how to look a spell up
    property var siblings: []                      // [{id: "local:<localId>", label: "<trait name>"}]
    property bool allowRaise: false
    property var excludeKinds: []                  // kinds this thing cannot have (a condition has no resource pools)
    property bool allowLeveledGrants: true         // a feat or an item keeps only the cantrip of a spell grant
    property bool showHeading: true                // false when a card already says what this is
    property bool allowOwnPool: true               // false: an option of a feature pool cannot keep a use counter of its own
    property bool onItem: false                    // an infusion: its bonus can be the item's own
    property bool inPointBudget: false             // an entry of a point-budget choice: its formulas may say `points`
    property var searchSpells: (query, wanted) => { return [] }   // wanted: "cantrip" | "leveled"
    property string spellQuery: ""
    property string cantripQuery: ""

    function set(key, value) {
        const next = Object.assign({}, root.trait)
        next[key] = value
        root.edited(next)
    }
    // Anything not one of the engine-recognised cadences (including a trait saved under the old "monthly"/"yearly"/
    // "other" values, back when they were three separate choices instead of one "manual" one) shows the free-text
    // field -- recharge has always been a free string, never validated against the Chips list, so this is also how
    // older content stays editable without a migration.
    function isManualRecharge(v, fallback) {
        const s = v || fallback || "short_rest"
        return s !== "short_rest" && s !== "long_rest" && s !== "dawn" && s.indexOf("dawn:") !== 0 && s !== "turn" && s.indexOf("turn:") !== 0
    }
    // the Chips widget's own highlighted value: a dice-suffixed "dawn:2d4" or "turn:5" still highlights its base chip.
    // `fallback` preserves each call site's own blank-state default (a standalone ability defaults to "short_rest",
    // a spell grant's own resource to "long_rest" -- unchanged from before this simplification).
    function rechargeChip(v, fallback) {
        const s = v || fallback || "short_rest"
        if (s === "dawn" || s.indexOf("dawn:") === 0) return "dawn"
        if (s === "turn" || s.indexOf("turn:") === 0) return "turn"
        return root.isManualRecharge(s) ? "manual" : s
    }
    function rechargeDawnDice(v) { return (v || "").indexOf("dawn:") === 0 ? v.substring(5) : "" }
    function rechargeTurnThreshold(v) {
        const s = v || ""
        if (s.indexOf("turn:") !== 0) return ""
        const spec = s.substring(5)
        const dash = spec.indexOf("-")
        return dash >= 0 ? spec.substring(0, dash) : spec
    }
    function toggleIn(key, id) {
        const current = (root.trait[key] || []).slice()
        const i = current.indexOf(id)
        if (i >= 0) current.splice(i, 1)
        else current.push(id)
        root.set(key, current)
    }

    readonly property string kind: trait.effectKind || "none"
    property string kept: ""   // what the record does already, while no other effect is picked
    property string rulesetId: ""   // the ruleset of the record being edited; empty reads the default ruleset's
    readonly property var abilities: Rulesets.abilities(rulesetId)
    readonly property var kinds: [
        { id: "none", label: "Flavor only" },
        { id: "ability_score", label: "Ability score bonus" },
        { id: "ac_bonus", label: "AC bonus (+N, stacks)" },
        { id: "unarmored_defense", label: "Unarmored Defense (AC formula)" },
        { id: "skill_proficiency", label: "Skill proficiency" },
        { id: "tool_proficiency", label: "Tool/kit proficiency" },
        { id: "gear_proficiency", label: "Weapon/armor proficiency" },
        { id: "advantage_disadvantage", label: "Advantage/Disadvantage" },
        { id: "sense", label: "Grants a sense" },
        { id: "movement", label: "Grants movement" },
        { id: "movement_condition", label: "Movement conditions" },
        { id: "damage_resistance", label: "Resistance" },
        { id: "damage_immunity", label: "Immunity" },
        { id: "damage_vulnerability", label: "Vulnerability" },
        { id: "condition_immunity", label: "Condition immunity" },
        { id: "stat_bonus", label: "Speed, initiative, saves & more" },
        { id: "resource_ability", label: "Limited-use ability" },
        { id: "spell_grant", label: "Grants spells" },
        { id: "modify_record", label: "Changes a spell or weapon" },
        { id: "companion", label: "Summons a creature" },
        { id: "transformation", label: "Lets you change shape" }
    ]
    readonly property var skills: Rulesets.skills()
    readonly property var damageTypes: GameVocab.damageTypes
    readonly property var conditions: ["blinded", "charmed", "deafened", "frightened", "grappled", "incapacitated", "invisible", "paralyzed", "petrified", "poisoned",
                                       "prone", "restrained", "stunned", "unconscious"]
    // "custom_slot" is new (Phase 8): the action economy used to recognise only these 3 named slots in the whole
    // engine (core/ruleset/dnd5e/rules/Cards.cpp), with "Other" compiling to an untracked "free" action and no way at all for a
    // homebrew trait to claim its own once-per-turn slot -- Ainz's Staff acting on its own alongside his real
    // action, a legendary-action-style ability, a super-tier spell with its own limit. Picking it reveals a
    // free-text field (actionTypeCustomSlot) naming the slot; core/ruleset/dnd5e/homebrew/Homebrew.cpp compiles that name
    // (slugified) into the real tracked actionType instead of the literal "free" bypass.
    readonly property var actionTypes: [{ id: "action", label: "Action" }, { id: "bonus_action", label: "Bonus action" },
                                        { id: "reaction", label: "Reaction" }, { id: "other", label: "Other" },
                                        { id: "custom_slot", label: "Its own economy slot" }]
    // "monthly"/"yearly"/"other" were three separate hardcoded choices that all meant the same thing -- a cadence
    // with no engine automation, described in the author's own words via the free-text field below. Collapsed into
    // one "manual" kind; a trait saved under the old "monthly"/"yearly" values still has its original string (recharge
    // is a free-form field, never validated against this list) and just won't highlight one of these Chips until
    // re-saved. "turn" is new: the classic "Recharge 5-6" convention, rolled once per declared turn (CharacterViewModel::
    // endTurn -> core/ruleset/dnd5e/rules/Rest.cpp's tickTurnRecharge), parsed the same tolerant way "dawn:2d4" already is.
    readonly property var recharges: [{ id: "short_rest", label: "Short rest" }, { id: "long_rest", label: "Long rest" }, { id: "dawn", label: "Dawn" },
                                      { id: "turn", label: "Each turn (roll)" }, { id: "manual", label: "Manual (by hand)" }]
    readonly property var statTargets: [
        { id: "speed", label: "Walking speed" }, { id: "initiative", label: "Initiative" }, { id: "extra_attack", label: "Extra attacks" },
        { id: "spell_save_dc", label: "Spell save DC" }, { id: "spell_attack_bonus", label: "Spell attack bonus" },
        { id: "passive_perception", label: "Passive Perception" }, { id: "passive_investigation", label: "Passive Investigation" },
        { id: "passive_insight", label: "Passive Insight" }, { id: "saving_throw", label: "Saving throws" }
    ].concat(onItem ? [{ id: "this_weapon", label: "This weapon's attack and damage" }] : [])
    readonly property bool ownsResource: kind === "resource_ability" || kind === "spell_grant"

    // the kinds, by what they are for: so a person looks for "a defense" and finds the four of them together
    readonly property var kindGroups: [
        { title: "Stats & combat", tint: Theme.feats, ids: ["ability_score", "unarmored_defense", "ac_bonus", "stat_bonus"] },
        { title: "Proficiencies", tint: Theme.rules, ids: ["skill_proficiency", "tool_proficiency", "gear_proficiency"] },
        { title: "Senses & movement", tint: Theme.homebrew, ids: ["sense", "movement", "movement_condition"] },
        { title: "Damage response", tint: Theme.monsters, ids: ["damage_resistance", "damage_immunity", "damage_vulnerability", "condition_immunity"] },
        { title: "Advantage/Reminders", tint: Theme.items, ids: ["advantage_disadvantage"] },
        { title: "Limited use & spells", tint: Theme.spells, ids: ["resource_ability", "spell_grant", "modify_record", "companion", "transformation"] },
        { title: "Flavor only", tint: Theme.muted, ids: ["none"] }
    ]
    readonly property var kindHelp: ({
        none: "Only words: it changes no numbers on the sheet.",
        ability_score: "Raises an ability score.",
        ac_bonus: "Adds to Armor Class.",
        unarmored_defense: "Sets Armor Class from ability modifiers when no armor is worn.",
        stat_bonus: "Changes a number on the sheet: speed, initiative, spell save DC and the like.",
        skill_proficiency: "Trained in a skill, or expert in it.",
        tool_proficiency: "Proficiency with a tool.",
        gear_proficiency: "Proficiency with armor or weapons.",
        advantage_disadvantage: "Advantage or disadvantage on a kind of roll.",
        sense: "A special sense with a range, such as darkvision.",
        movement: "A way of moving: flying, swimming, climbing, burrowing.",
        movement_condition: "Changes how movement works, such as ignoring difficult terrain.",
        damage_resistance: "Takes half damage of a type.",
        damage_immunity: "Takes no damage of a type.",
        damage_vulnerability: "Takes double damage of a type.",
        condition_immunity: "Cannot be given a condition.",
        resource_ability: "Something with limited uses that comes back on a rest.",
        spell_grant: "Grants spells the character can cast.",
        modify_record: "Changes an existing spell or weapon while the character has this: its range, components, damage dice and the like.",
        companion: "A creature the character can summon: its stats and attacks, and how many can be here at once.",
        transformation: "Lets the character take a creature's form (any monster, yours included): which forms, what it costs, how long it lasts."
    })
    function kindLabelOf(id) {
        for (const k of kinds) if (k.id === id) return k.label
        return id
    }
    readonly property color kindTint: {
        for (const g of kindGroups) if (g.ids.indexOf(kind) >= 0) return g.tint
        return Theme.muted
    }

    Label { visible: root.showHeading; text: "What it does"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    Repeater {
        model: root.kindGroups
        delegate: ColumnLayout {
            id: group
            required property var modelData
            readonly property var shown: modelData.ids.filter(id => root.excludeKinds.indexOf(id) < 0 || id === root.kind)
            visible: shown.length > 0
            Layout.fillWidth: true
            spacing: Theme.space2
            RowLayout {
                spacing: Theme.space4
                Rectangle { Layout.preferredWidth: 3; Layout.preferredHeight: 12; radius: Theme.radiusMd; color: group.modelData.tint }
                Label { text: group.modelData.title; color: group.modelData.tint; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
            }
            Chips {
                Layout.fillWidth: true
                pills: true
                options: group.shown.map(id => ({ id: id, label: root.kindLabelOf(id), color: group.modelData.tint }))
                value: group.modelData.ids.indexOf(root.kind) >= 0 ? root.kind : ""
                onPicked: id => root.set("effectKind", id)
            }
        }
    }
    Label {
        Layout.fillWidth: true
        text: (root.kind === "none" && root.kept) || root.kindHelp[root.kind] || ""
        color: root.kindTint
        font.pixelSize: Theme.fontBody
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }

    // ── per kind ────────────────────────────────────────────────────────────────────────────────────────────────────────
    ColumnLayout {
        visible: root.kind === "ability_score"
        Layout.fillWidth: true
        spacing: Theme.space4
        Chips { Layout.fillWidth: true; options: root.abilities; value: root.trait.abilityTarget || "str"; onPicked: id => root.set("abilityTarget", id) }
        FieldText { Layout.preferredWidth: 140; label: "Amount"; text: root.trait.abilityAmount || ""; onEdited: v => root.set("abilityAmount", v) }
    }
    FieldText {
        visible: root.kind === "ac_bonus"
        Layout.preferredWidth: 140
        label: "AC bonus"
        text: root.trait.acBonusAmount || ""
        onEdited: v => root.set("acBonusAmount", v)
    }
    ColumnLayout {
        visible: root.kind === "unarmored_defense"
        Layout.fillWidth: true
        spacing: Theme.space4
        FieldText { Layout.preferredWidth: 140; label: "Base"; text: root.trait.unarmoredBase || ""; onEdited: v => root.set("unarmoredBase", v) }
        Label { text: "Plus the modifier of"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips { Layout.fillWidth: true; multi: true; options: root.abilities; value: root.trait.unarmoredAbilities || []; onPicked: id => root.toggleIn("unarmoredAbilities", id) }
        // a selected modifier's own cap (blank: uncapped) -- e.g. Barbarian's Unarmored Defense is 10 + DEX + CON, both uncapped
        Repeater {
            model: root.trait.unarmoredAbilities || []
            delegate: FieldText {
                required property string modelData
                Layout.preferredWidth: 140
                label: modelData.toUpperCase() + " cap (optional)"
                placeholder: "uncapped"
                text: (root.trait.unarmoredCaps && root.trait.unarmoredCaps[modelData]) || ""
                onEdited: v => {
                    const caps = Object.assign({}, root.trait.unarmoredCaps || {})
                    caps[modelData] = v
                    root.set("unarmoredCaps", caps)
                }
            }
        }
    }
    ColumnLayout {
        visible: root.kind === "skill_proficiency"
        Layout.fillWidth: true
        spacing: Theme.space4
        Chips { Layout.fillWidth: true; options: root.skills; value: root.trait.skillTarget || "history"; onPicked: id => root.set("skillTarget", id) }
        Chips { options: [{ id: "prof", label: "Proficiency" }, { id: "expert", label: "Expertise" }]; value: root.trait.skillExpertise ? "expert" : "prof"
                onPicked: id => root.set("skillExpertise", id === "expert") }
    }
    FieldText {
        visible: root.kind === "tool_proficiency"
        Layout.fillWidth: true
        label: "Tool"
        placeholder: "Thieves' Tools"
        text: root.trait.toolName || ""
        onEdited: v => root.set("toolName", v)
    }
    ColumnLayout {
        visible: root.kind === "gear_proficiency"
        Layout.fillWidth: true
        spacing: Theme.space4
        Chips { options: [{ id: "armor", label: "Armor" }, { id: "weapon", label: "Weapons" }]; value: root.trait.gearKind || "armor"; onPicked: id => root.set("gearKind", id) }
        Chips {
            Layout.fillWidth: true
            options: (root.trait.gearKind === "weapon") ? ["simple", "martial"] : ["light", "medium", "heavy", "shields"]
            value: (root.trait.gearName || "").toLowerCase()
            onPicked: id => root.set("gearName", id)
        }
        FieldText { Layout.fillWidth: true; label: "Or a name"; text: root.trait.gearName || ""; onEdited: v => root.set("gearName", v) }
    }
    ColumnLayout {
        visible: root.kind === "advantage_disadvantage"
        Layout.fillWidth: true
        spacing: Theme.space4
        Chips { options: [{ id: "advantage", label: "Advantage" }, { id: "disadvantage", label: "Disadvantage" }]; value: root.trait.advDirection || "advantage"
                onPicked: id => root.set("advDirection", id) }
        FieldText { Layout.fillWidth: true; label: "On"; placeholder: "saving throws against being charmed"; text: root.trait.advTarget || ""; onEdited: v => root.set("advTarget", v) }
    }
    ColumnLayout {
        visible: root.kind === "sense"
        Layout.fillWidth: true
        spacing: Theme.space4
        Chips { options: ["darkvision", "blindsight", "tremorsense", "truesight"]; value: root.trait.senseType || "darkvision"; onPicked: id => root.set("senseType", id) }
        FieldText { Layout.preferredWidth: 140; label: "Range (feet)"; text: root.trait.senseRange || ""; onEdited: v => root.set("senseRange", v) }
    }
    ColumnLayout {
        visible: root.kind === "movement"
        Layout.fillWidth: true
        spacing: Theme.space4
        Chips { options: ["fly", "swim", "climb", "burrow"]; value: root.trait.moveType || "fly"; onPicked: id => root.set("moveType", id) }
        FieldText { Layout.preferredWidth: 140; label: "Speed (feet)"; text: root.trait.moveRange || ""; onEdited: v => root.set("moveRange", v) }
    }
    ColumnLayout {
        visible: root.kind === "movement_condition"
        Layout.fillWidth: true
        spacing: Theme.space4
        Label { text: "Speed is not lost to"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips { Layout.fillWidth: true; multi: true; options: ["grappled", "restrained", "paralyzed", "petrified", "stunned", "unconscious"]
                value: root.trait.moveCondTargets || []; onPicked: id => root.toggleIn("moveCondTargets", id) }
        FieldText { Layout.fillWidth: true; label: "Note"; text: root.trait.moveCondFlavor || ""; onEdited: v => root.set("moveCondFlavor", v) }
    }
    ColumnLayout {
        visible: root.kind === "damage_resistance" || root.kind === "damage_immunity" || root.kind === "damage_vulnerability"
        Layout.fillWidth: true
        spacing: Theme.space4
        Chips {
            Layout.fillWidth: true
            // "other" is a Chips option like any of the 13 standard types, not a special case outside the list --
            // picking it clears damageType to "", which isn't one of root.damageTypes, which is what reveals the
            // free-text field below. Without an explicit chip for this, a brand-new trait could never reach the
            // free-text field at all: damageType always starts as "fire" (newDraftTrait's own default), already a
            // known type, so the field's old visibility condition (not one of the 13) never had anything to react
            // to until an out-of-list VALUE already existed somehow -- a dead end for anyone authoring fresh.
            options: root.damageTypes.concat(["other"])
            value: root.damageTypes.includes((root.trait.damageType || "").toLowerCase()) ? (root.trait.damageType || "").toLowerCase() : "other"
            onPicked: id => root.set("damageType", id === "other" ? "" : id)
        }
        // free text, not just the 13 standard types: a homebrew damage type (this app's own "Marked for the
        // Reaping" condition's damage, or any other author-defined one) is a plain string engine-side, with
        // nothing validating it against this list
        FieldText {
            visible: !root.damageTypes.includes((root.trait.damageType || "").toLowerCase())
            Layout.fillWidth: true; label: "Type your own"
            text: root.trait.damageType || ""; onEdited: v => root.set("damageType", v)
        }
    }
    ColumnLayout {
        visible: root.kind === "condition_immunity"
        Layout.fillWidth: true
        spacing: Theme.space4
        Chips {
            Layout.fillWidth: true
            // same "other" chip, same reason, as the damage-type Chips just above
            options: root.conditions.concat(["other"])
            value: root.conditions.includes((root.trait.conditionImmunityTarget || "").toLowerCase()) ? (root.trait.conditionImmunityTarget || "").toLowerCase() : "other"
            onPicked: id => root.set("conditionImmunityTarget", id === "other" ? "" : id)
        }
        // same reasoning as the damage-type free text just above: a homebrew condition's own id is never one of
        // the 14 standard ones, and nothing engine-side restricts this field to them
        FieldText {
            visible: !root.conditions.includes((root.trait.conditionImmunityTarget || "").toLowerCase())
            Layout.fillWidth: true; label: "Type your own"
            text: root.trait.conditionImmunityTarget || ""; onEdited: v => root.set("conditionImmunityTarget", v)
        }
    }
    ColumnLayout {
        visible: root.kind === "stat_bonus"
        Layout.fillWidth: true
        spacing: Theme.space4
        Chips { Layout.fillWidth: true; options: root.statTargets; value: root.trait.statTarget || "speed"; onPicked: id => root.set("statTarget", id) }
        Chips {
            options: [{ id: "add", label: "Bonus (+N)" }, { id: "set", label: "Set to N" }, { id: "scale", label: "Multiply" }]
            value: root.trait.statOperation || "add"
            onPicked: id => root.set("statOperation", id)
        }
        Chips {
            visible: root.trait.statTarget === "saving_throw"
            Layout.fillWidth: true
            options: ["all"].concat(root.abilities)
            value: root.trait.statSaveAbility || "all"
            onPicked: id => root.set("statSaveAbility", id)
        }
        FieldText { Layout.preferredWidth: 140; label: "Amount"; text: root.trait.statAmount || ""; onEdited: v => root.set("statAmount", v) }
    }
    // ── changing shape (core/ruleset/dnd5e/rules/Transformation) ───────────────────────────────────────────────────────────────────────────
    ColumnLayout {
        objectName: "transformSection"
        visible: root.kind === "transformation"
        Layout.fillWidth: true
        spacing: Theme.space4
        FieldText { Layout.fillWidth: true; label: "What it is called"; placeholder: "Beast Shape"; text: root.trait.transformName || ""; onEdited: v => root.set("transformName", v) }
        FieldText {
            objectName: "transformForms"
            Layout.fillWidth: true; label: "These forms (names, with commas)"; placeholder: "Wolf, Brown Bear, or your own monsters"
            text: root.trait.transformForms || ""; onEdited: v => root.set("transformForms", v)
        }
        Label { text: "Or any creature of a kind"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space6
            FieldText { Layout.fillWidth: true; label: "Creature type"; placeholder: "beast"; text: root.trait.transformType || ""; onEdited: v => root.set("transformType", v) }
            FieldText { Layout.preferredWidth: 200; label: "Highest challenge rating"; placeholder: "1, or level / 4"; text: root.trait.transformMaxCr || ""; onEdited: v => root.set("transformMaxCr", v) }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space6
            FieldText { Layout.fillWidth: true; label: "Spends from (a pool's id)"; placeholder: "leave empty for free"; text: root.trait.transformCostPool || ""; onEdited: v => root.set("transformCostPool", v) }
            FieldText { Layout.preferredWidth: 90; label: "How many"; placeholder: "1"; text: root.trait.transformCostAmount || ""; onEdited: v => root.set("transformCostAmount", v) }
            FieldText { Layout.preferredWidth: 150; label: "Lasts (hours)"; placeholder: "1, or level / 2"; text: root.trait.transformHours || ""; onEdited: v => root.set("transformHours", v) }
        }
        Toggle { text: "Takes a bonus action"; checked: !!root.trait.transformBonusAction; onToggled: root.set("transformBonusAction", !root.trait.transformBonusAction) }
    }

    // ── a creature to summon (core/ruleset/dnd5e/rules/Summons) ───────────────────────────────────────────────────────────────────────────
    ColumnLayout {
        id: summonSection
        objectName: "summonSection"
        visible: root.kind === "companion"
        Layout.fillWidth: true
        spacing: Theme.space4
        readonly property var attacks: root.trait.companionAttacks || []
        function setAttack(i, next) {
            const list = attacks.slice()
            list[i] = Object.assign({}, list[i], next)
            root.set("companionAttacks", list)
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space6
            FieldText { Layout.fillWidth: true; label: "Creature"; placeholder: "Skeleton"; text: root.trait.companionName || ""; onEdited: v => root.set("companionName", v) }
            FieldText { Layout.preferredWidth: 80; label: "AC"; text: root.trait.companionAc || ""; onEdited: v => root.set("companionAc", v) }
            FieldText { Layout.preferredWidth: 90; label: "Speed"; text: root.trait.companionSpeed || ""; onEdited: v => root.set("companionSpeed", v) }
        }
        FieldText {
            objectName: "companionHp"
            Layout.fillWidth: true; label: "Hit points (a number or a formula)"; placeholder: "5 + level * 2"
            text: root.trait.companionHp || ""; onEdited: v => root.set("companionHp", v)
        }
        Label {
            readonly property string problem: /^[0-9]*$/.test((root.trait.companionHp || "").trim()) ? "" : FormulaCheck.problem(root.trait.companionHp || "", false)
            visible: problem.length > 0
            Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; text: problem; color: Theme.red; font.pixelSize: Theme.fontBody
        }
        FieldText { Layout.fillWidth: true; label: "Immune to (damage types, with commas)"; placeholder: "poison, necrotic"; text: root.trait.companionImmunities || ""; onEdited: v => root.set("companionImmunities", v) }
        Label { text: "Attacks"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Repeater {
            model: summonSection.attacks.length   // a count: typing in a field must not rebuild the rows under it
            delegate: RowLayout {
                id: attackRow
                required property int index
                readonly property var modelData: summonSection.attacks[index] || ({})
                Layout.fillWidth: true
                spacing: Theme.space4
                FieldText { Layout.fillWidth: true; label: "Name"; text: attackRow.modelData.name || ""; onEdited: v => summonSection.setAttack(attackRow.index, { name: v }) }
                FieldText { Layout.preferredWidth: 90; label: "Dice"; placeholder: "1d6"; text: attackRow.modelData.damageDice || ""; onEdited: v => summonSection.setAttack(attackRow.index, { damageDice: v }) }
                FieldText { Layout.preferredWidth: 120; label: "Type"; placeholder: "slashing"; text: attackRow.modelData.damageType || ""; onEdited: v => summonSection.setAttack(attackRow.index, { damageType: v }) }
                PushButton {
                    Layout.alignment: Qt.AlignBottom
                    text: "Remove"; implicitHeight: 28
                    Accessible.name: "Remove attack " + (attackRow.index + 1)
                    onClicked: { const list = summonSection.attacks.slice(); list.splice(attackRow.index, 1); root.set("companionAttacks", list) }
                }
            }
        }
        PushButton { text: "Add an attack"; onClicked: { const list = summonSection.attacks.slice(); list.push({ name: "", damageDice: "", damageType: "" }); root.set("companionAttacks", list) } }
        Label { text: "How many at once"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space6
            FieldText { Layout.fillWidth: true; label: "Shared limit (a name)"; placeholder: "Undead servants"; text: root.trait.capacityName || ""; onEdited: v => root.set("capacityName", v) }
            FieldText {
                objectName: "capacityMax"
                Layout.preferredWidth: 170; label: "At most"; placeholder: "4, level, or unlimited"; text: root.trait.capacityMax || ""; onEdited: v => root.set("capacityMax", v)
            }
            FieldText { Layout.preferredWidth: 110; label: "Room it takes"; placeholder: "1"; text: root.trait.summonWeight || ""; onEdited: v => root.set("summonWeight", v) }
        }
        Label {
            Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; color: Theme.dim; font.pixelSize: Theme.fontBody
            text: "Summons with the same limit name share it. With no limit given, one at a time. \"unlimited\" never stops the player."
        }
    }

    // ── changing an existing spell or weapon (core/ruleset/dnd5e/rules/RecordOverlay) ─────────────────────────────────────────────────────
    ColumnLayout {
        id: recordSection
        objectName: "recordChangeSection"
        visible: root.kind === "modify_record"
        Layout.fillWidth: true
        spacing: Theme.space4
        readonly property string type: root.trait.recordType === "weapon" ? "weapon" : "spell"
        readonly property var match: root.trait.recordMatch || ({})
        readonly property string matchKind: match.all ? "all" : (match.school !== undefined ? "school" : (match.property !== undefined ? "property" : "id"))
        readonly property var changes: root.trait.recordChanges || []
        readonly property var vocabulary: FormulaCheck.recordProperties(type)
        function setChange(i, next) {
            const list = changes.slice()
            list[i] = Object.assign({}, list[i], next)
            root.set("recordChanges", list)
        }
        Chips {
            label: "What it changes"
            options: [{ id: "spell", label: "A spell" }, { id: "weapon", label: "A weapon" }]
            value: recordSection.type
            onPicked: id => { const next = Object.assign({}, root.trait, { recordType: id, recordMatch: ({ id: "" }), recordChanges: [] }); root.edited(next) }
        }
        Chips {
            label: "Which"
            options: recordSection.type === "spell"
                ? [{ id: "id", label: "One spell" }, { id: "school", label: "Every spell of a school" }, { id: "all", label: "Every spell" }]
                : [{ id: "id", label: "One weapon" }, { id: "property", label: "Every weapon with a property" }, { id: "all", label: "Every weapon" }]
            value: recordSection.matchKind
            onPicked: id => root.set("recordMatch", id === "all" ? ({ all: true }) : ({ [id]: "" }))
        }
        FieldText {
            objectName: "recordMatchValue"
            visible: recordSection.matchKind !== "all"
            Layout.fillWidth: true
            label: recordSection.matchKind === "school" ? "School" : recordSection.matchKind === "property" ? "Property" : (recordSection.type === "spell" ? "Spell (its name)" : "Weapon (its name)")
            placeholder: recordSection.matchKind === "school" ? "Evocation" : recordSection.matchKind === "property" ? "finesse" : (recordSection.type === "spell" ? "Fire Bolt" : "Longsword")
            text: recordSection.match[recordSection.matchKind] || ""
            onEdited: v => root.set("recordMatch", ({ [recordSection.matchKind]: v }))
        }
        Repeater {
            // a count, not the list: a new list on each key would rebuild every row and take the focus from the field being typed in
            model: recordSection.changes.length
            delegate: ColumnLayout {
                id: changeRow
                required property int index
                readonly property var modelData: recordSection.changes[index] || ({})
                Layout.fillWidth: true
                spacing: Theme.space2
                readonly property var rule: { for (const v of recordSection.vocabulary) if (v.id === modelData.property) return v; return null }
                readonly property string problem: FormulaCheck.recordChangeProblem(modelData, recordSection.type)
                Chips {
                    label: "Change " + (changeRow.index + 1)
                    options: recordSection.vocabulary.map(v => ({ id: v.id, label: v.label }))
                    value: changeRow.modelData.property || ""
                    onPicked: id => { let op = "set"; for (const v of recordSection.vocabulary) if (v.id === id) op = v.ops[0]; recordSection.setChange(changeRow.index, { property: id, op: op, value: "" }) }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space4
                    Chips {
                        visible: changeRow.rule !== null && changeRow.rule.ops.length > 1
                        options: changeRow.rule ? changeRow.rule.ops.map(o => ({ id: o, label: o === "add" ? "Add" : o === "remove" ? "Remove" : "Set to" })) : []
                        value: changeRow.modelData.op || ""
                        onPicked: id => recordSection.setChange(changeRow.index, { op: id })
                    }
                    FieldText {
                        Layout.fillWidth: true
                        label: changeRow.modelData.op === "add" ? (changeRow.modelData.property === "attackBonus" ? "Add" : "Add") : changeRow.modelData.op === "remove" ? "Remove" : "Becomes"
                        text: changeRow.modelData.value || ""
                        onEdited: v => recordSection.setChange(changeRow.index, { value: v })
                    }
                    PushButton {
                        Layout.alignment: Qt.AlignBottom
                        text: "Remove"; implicitHeight: 28
                        Accessible.name: "Remove change " + (changeRow.index + 1)
                        onClicked: { const list = recordSection.changes.slice(); list.splice(changeRow.index, 1); root.set("recordChanges", list) }
                    }
                }
                Label {
                    objectName: "recordChangeProblem"
                    visible: changeRow.problem.length > 0 && (changeRow.modelData.property || "").length > 0
                    Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText
                    text: changeRow.problem; color: Theme.red; font.pixelSize: Theme.fontBody
                }
            }
        }
        PushButton {
            objectName: "addRecordChange"
            text: "Add a change"
            onClicked: { const list = recordSection.changes.slice(); list.push({ property: "", op: "set", value: "" }); root.set("recordChanges", list) }
        }
    }

    ColumnLayout {
        visible: root.kind === "spell_grant"
        Layout.fillWidth: true
        spacing: Theme.space5
        Label { text: "An at-will cantrip"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Label { visible: (root.trait.spellGrantCantripId || "").length > 0; text: "Granted: " + root.trait.spellGrantCantripId; color: Theme.gold; font.pixelSize: Theme.fontBodyLarge }
        PushButton {
            visible: (root.trait.spellGrantCantripId || "").length > 0
            text: "Remove the cantrip"; implicitHeight: 28
            onClicked: root.set("spellGrantCantripId", "")
        }
        // every cantrip, in a window that scrolls; the search box below narrows it
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 200
            radius: Theme.radiusLg
            color: Theme.surface
            border.color: Theme.border
            clip: true
            ListView {
                id: cantripList
                anchors.fill: parent
                anchors.margins: Theme.space2
                clip: true
                spacing: Theme.space1
                model: root.searchSpells(root.cantripQuery, "cantrip")
                C.ScrollBar.vertical: C.ScrollBar { policy: C.ScrollBar.AlwaysOn }
                delegate: Rectangle {
                    id: cantripHit
                    required property var modelData
                    readonly property bool chosen: (root.trait.spellGrantCantripId || "") === modelData.id
                    width: cantripList.width - 14
                    height: 32
                    radius: Theme.radiusMd
                    color: chosen ? Qt.alpha(Theme.gold, 0.15) : "transparent"
                    Label { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: Theme.space5; text: cantripHit.modelData.name; color: cantripHit.chosen ? Theme.gold : Theme.text }
                    Tappable { anchors.fill: parent; name: cantripHit.modelData.name; checkable: true; checked: cantripHit.chosen; onClicked: root.set("spellGrantCantripId", cantripHit.modelData.id) }
                }
            }
        }
        FieldText { Layout.fillWidth: true; label: "Search the cantrips"; placeholder: "Fire Bolt"; text: root.cantripQuery; onEdited: v => root.cantripQuery = v }
        Label { text: "Casting ability"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips { options: root.abilities; value: root.trait.spellGrantAbility || "cha"; onPicked: id => root.set("spellGrantAbility", id) }

        Label {
            visible: !root.allowLeveledGrants
            Layout.fillWidth: true
            text: "Leveled spells are granted by species, class and subclass features. A feat or an item keeps only the cantrip."
            color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        Label { visible: root.allowLeveledGrants; text: "Leveled spells"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Repeater {
            model: root.allowLeveledGrants ? (root.trait.spellGrants || []) : []
            delegate: Rectangle {
                id: grantCard
                required property var modelData
                required property int index
                Layout.fillWidth: true
                implicitHeight: grantColumn.implicitHeight + 24
                radius: Theme.radiusXl
                color: Theme.surfaceHigh
                border.color: Theme.border
                function patch(change) {
                    const list = (root.trait.spellGrants || []).slice()
                    list[grantCard.index] = Object.assign({}, list[grantCard.index], change)
                    root.set("spellGrants", list)
                }
                ColumnLayout {
                    id: grantColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.space6
                    spacing: Theme.space4
                    RowLayout {
                        Layout.fillWidth: true
                        Label { Layout.fillWidth: true; text: (grantCard.modelData.spellName || grantCard.modelData.spellId) ; font.weight: Font.Medium }
                        PushButton {
                            text: "Remove"; implicitHeight: 28
                            onClicked: { const list = (root.trait.spellGrants || []).slice(); list.splice(grantCard.index, 1); root.set("spellGrants", list) }
                        }
                    }
                    Chips {
                        options: [{ id: "action", label: "Action" }, { id: "bonus_action", label: "Bonus action" }, { id: "reaction", label: "Reaction" }]
                        value: grantCard.modelData.actionType || "action"; onPicked: id => grantCard.patch({ actionType: id })
                    }
                    FieldText { Layout.preferredWidth: 200; label: "Gained at level"; text: grantCard.modelData.unlockLevel || ""; onEdited: v => grantCard.patch({ unlockLevel: v }) }
                    Chips {
                        options: [{ id: "resource", label: "Resource pool" }, { id: "slot", label: "Spell slot" }]
                        value: grantCard.modelData.mode || "resource"; onPicked: id => grantCard.patch({ mode: id })
                    }
                    ColumnLayout {
                        visible: (grantCard.modelData.mode || "resource") === "resource"
                        Layout.fillWidth: true
                        spacing: Theme.space4
                        Chips {
                            Layout.fillWidth: true
                            options: root.recharges
                            value: root.rechargeChip(grantCard.modelData.recharge, "long_rest"); onPicked: id => grantCard.patch({ recharge: id })
                        }
                        FieldText {
                            visible: root.rechargeChip(grantCard.modelData.recharge, "long_rest") === "dawn"
                            Layout.fillWidth: true; label: "Regains this many uses (optional, e.g. 2d4)"
                            text: root.rechargeDawnDice(grantCard.modelData.recharge)
                            onEdited: v => grantCard.patch({ recharge: v.trim().length > 0 ? "dawn:" + v.trim() : "dawn" })
                        }
                        FieldText {
                            visible: root.rechargeChip(grantCard.modelData.recharge, "long_rest") === "turn"
                            Layout.fillWidth: true; label: "Recharges on a roll of this or higher (d6)"; placeholder: "5"
                            text: root.rechargeTurnThreshold(grantCard.modelData.recharge)
                            onEdited: v => grantCard.patch({ recharge: "turn:" + v.replace(/[^0-9]/g, "") })
                        }
                        FieldText {
                            visible: root.isManualRecharge(grantCard.modelData.recharge, "long_rest")
                            Layout.fillWidth: true; label: "Recovers when"; text: grantCard.modelData.rechargeOther || ""; onEdited: v => grantCard.patch({ rechargeOther: v })
                        }
                        FieldText { Layout.preferredWidth: 160; label: "Uses"; text: grantCard.modelData.uses || ""; onEdited: v => grantCard.patch({ uses: v }) }
                    }
                    FieldText {
                        visible: (grantCard.modelData.mode || "resource") === "slot"
                        Layout.preferredWidth: 220; label: "Minimum slot level"; text: grantCard.modelData.minSlotLevel || ""; onEdited: v => grantCard.patch({ minSlotLevel: v })
                    }
                }
            }
        }
        // every leveled spell, in a window that scrolls; picking one adds it as a grant
        Rectangle {
            visible: root.allowLeveledGrants
            Layout.fillWidth: true
            Layout.preferredHeight: 220
            radius: Theme.radiusLg
            color: Theme.surface
            border.color: Theme.border
            clip: true
            ListView {
                id: spellList
                anchors.fill: parent
                anchors.margins: Theme.space2
                clip: true
                spacing: Theme.space1
                model: root.allowLeveledGrants ? root.searchSpells(root.spellQuery, "leveled") : []
                C.ScrollBar.vertical: C.ScrollBar { policy: C.ScrollBar.AlwaysOn }
                delegate: Rectangle {
                    id: spellHit
                    required property var modelData
                    width: spellList.width - 14
                    height: 32
                    radius: Theme.radiusMd
                    color: "transparent"
                    Label { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: Theme.space5; text: spellHit.modelData.name + "  (level " + spellHit.modelData.level + ")" }
                    Tappable {
                        anchors.fill: parent
                        name: "Add " + spellHit.modelData.name
                        onClicked: {
                            const ct = (spellHit.modelData.castingTime || "").toLowerCase()
                            const actionType = ct.indexOf("bonus") >= 0 ? "bonus_action" : ct.indexOf("reaction") >= 0 ? "reaction" : "action"
                            const list = (root.trait.spellGrants || []).slice()
                            list.push({ localId: "sg_" + Date.now().toString(36) + list.length, spellId: spellHit.modelData.id, spellName: spellHit.modelData.name,
                                        actionType: actionType, unlockLevel: "3", mode: "resource", recharge: "long_rest", rechargeOther: "", uses: "1",
                                        minSlotLevel: String(spellHit.modelData.level) })
                            root.set("spellGrants", list)
                        }
                    }
                }
            }
        }
        FieldText { visible: root.allowLeveledGrants; Layout.fillWidth: true; label: "Search the spells"; placeholder: "Shield"; text: root.spellQuery; onEdited: v => root.spellQuery = v }
        Label {
            Layout.fillWidth: true
            text: "Resource pool spends a dedicated charge, like a racial once-per-long-rest spell. Spell slot spends one of the character's own slots at or above the minimum level."
            color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
    }
    ColumnLayout {
        visible: root.kind === "resource_ability"
        Layout.fillWidth: true
        spacing: Theme.space4
        Chips { options: root.actionTypes; value: root.trait.actionType || "bonus_action"; onPicked: id => root.set("actionType", id) }
        FieldText {
            visible: root.trait.actionType === "other"
            Layout.fillWidth: true; label: "Name this action type"; placeholder: "Reflexive, Special, ..."
            text: root.trait.actionTypeOther || ""; onEdited: v => root.set("actionTypeOther", v)
        }
        FieldText {
            visible: root.trait.actionType === "custom_slot"
            Layout.fillWidth: true; label: "Name this economy slot"; placeholder: "Staff's own action"
            text: root.trait.actionTypeCustomSlot || ""; onEdited: v => root.set("actionTypeCustomSlot", v)
        }
        RowLayout {
            spacing: Theme.space6
            FieldText { Layout.preferredWidth: 100; label: "Uses"; text: root.trait.uses || ""; onEdited: v => root.set("uses", v) }
            FieldText { Layout.preferredWidth: 160; label: "Heals (dice)"; placeholder: "1d8"; text: root.trait.healDice || ""; onEdited: v => root.set("healDice", v) }
        }
        Label { text: "Recovers on"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips { Layout.fillWidth: true; options: root.recharges; value: root.rechargeChip(root.trait.recharge); onPicked: id => root.set("recharge", id) }
        FieldText {
            visible: root.rechargeChip(root.trait.recharge) === "dawn"
            Layout.fillWidth: true; label: "Regains this many uses (optional, e.g. 2d4)"
            text: root.rechargeDawnDice(root.trait.recharge)
            onEdited: v => root.set("recharge", v.trim().length > 0 ? "dawn:" + v.trim() : "dawn")
        }
        FieldText {
            visible: root.rechargeChip(root.trait.recharge) === "turn"
            Layout.fillWidth: true; label: "Recharges on a roll of this or higher (d6)"; placeholder: "5"
            text: root.rechargeTurnThreshold(root.trait.recharge)
            onEdited: v => root.set("recharge", "turn:" + v.replace(/[^0-9]/g, ""))
        }
        FieldText {
            visible: root.isManualRecharge(root.trait.recharge)
            Layout.fillWidth: true; label: "When it recovers"; placeholder: "When you finish a swim in cold water"
            text: root.trait.rechargeOther || ""; onEdited: v => root.set("rechargeOther", v)
        }
    }

    // ── limited use on any other kind ───────────────────────────────────────────────────────────────────────────────────
    ColumnLayout {
        visible: !root.ownsResource
        Layout.fillWidth: true
        spacing: Theme.space4
        Chips {
            Layout.fillWidth: true; Layout.maximumWidth: segmentWidth * options.length
            options: root.allowOwnPool || !!root.trait.limitedUse
                ? [{ id: "always", label: "Always on" }, { id: "limited", label: "Limited uses" }, { id: "atwill", label: "A card, no limit" }]
                : [{ id: "always", label: "Always on" }, { id: "atwill", label: "A card, no limit" }]
            value: root.trait.limitedUse ? "limited" : (root.trait.atWill ? "atwill" : "always")
            onPicked: id => {
                const next = Object.assign({}, root.trait)
                next.limitedUse = id === "limited"
                next.atWill = id === "atwill"
                root.edited(next)
            }
        }
        ColumnLayout {
            visible: !!root.trait.limitedUse
            Layout.fillWidth: true
            spacing: Theme.space4
            Chips { options: root.actionTypes; value: root.trait.actionType || "bonus_action"; onPicked: id => root.set("actionType", id) }
            FieldText {
                visible: root.trait.actionType === "other"
                Layout.fillWidth: true; label: "Name this action type"; placeholder: "Reflexive, Special, ..."
                text: root.trait.actionTypeOther || ""; onEdited: v => root.set("actionTypeOther", v)
            }
            FieldText {
                visible: root.trait.actionType === "custom_slot"
                Layout.fillWidth: true; label: "Name this economy slot"; placeholder: "Staff's own action"
                text: root.trait.actionTypeCustomSlot || ""; onEdited: v => root.set("actionTypeCustomSlot", v)
            }
            FieldText { Layout.preferredWidth: 100; label: "Uses"; text: root.trait.uses || ""; onEdited: v => root.set("uses", v) }
            Chips { Layout.fillWidth: true; options: root.recharges; value: root.rechargeChip(root.trait.recharge); onPicked: id => root.set("recharge", id) }
            FieldText {
                visible: root.rechargeChip(root.trait.recharge) === "dawn"
                Layout.fillWidth: true; label: "Regains this many uses (optional, e.g. 2d4)"
                text: root.rechargeDawnDice(root.trait.recharge)
                onEdited: v => root.set("recharge", v.trim().length > 0 ? "dawn:" + v.trim() : "dawn")
            }
            FieldText {
                visible: root.rechargeChip(root.trait.recharge) === "turn"
                Layout.fillWidth: true; label: "Recharges on a roll of this or higher (d6)"; placeholder: "5"
                text: root.rechargeTurnThreshold(root.trait.recharge)
                onEdited: v => root.set("recharge", "turn:" + v.replace(/[^0-9]/g, ""))
            }
            FieldText {
                visible: root.isManualRecharge(root.trait.recharge)
                Layout.fillWidth: true; label: "When it recovers"; placeholder: "When you finish a swim in cold water"
                text: root.trait.rechargeOther || ""; onEdited: v => root.set("rechargeOther", v)
            }
        }
    }

    // ── a card with no limit needs an action type too ─────────────────────────────────────────────────────────────────────
    ColumnLayout {
        visible: !root.ownsResource && !!root.trait.atWill && !root.trait.limitedUse && (root.trait.spendsResourceId || "").trim().length === 0
        Layout.fillWidth: true
        spacing: Theme.space4
        Chips {
            options: root.actionTypes
            value: root.trait.actionType || "bonus_action"
            onPicked: id => root.set("actionType", id)
        }
        FieldText {
            visible: root.trait.actionType === "custom_slot"
            Layout.fillWidth: true; label: "Name this economy slot"; placeholder: "Staff's own action"
            text: root.trait.actionTypeCustomSlot || ""; onEdited: v => root.set("actionTypeCustomSlot", v)
        }
    }
    FieldText {
        visible: !root.ownsResource && !!root.trait.atWill && !root.trait.limitedUse && (root.trait.spendsResourceId || "").trim().length === 0 && root.trait.actionType === "other"
        Layout.fillWidth: true; label: "Name this action type"; placeholder: "Reflexive, Special, ..."
        text: root.trait.actionTypeOther || ""; onEdited: v => root.set("actionTypeOther", v)
    }

    // ── spend from a pool that already exists ──────────────────────────────────────────────────────────────────────────────
    ColumnLayout {
        visible: !root.ownsResource && !root.trait.limitedUse
        Layout.fillWidth: true
        spacing: Theme.space4
        Label { text: "Spend from a pool that already exists"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            visible: root.siblings.length > 0
            Layout.fillWidth: true
            options: [{ id: "", label: "None" }].concat(root.siblings)
            value: root.trait.spendsResourceId || ""
            onPicked: id => root.set("spendsResourceId", id)
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space6
            FieldText {
                Layout.fillWidth: true; label: "Or a resource id (ki, rage, ...)"
                text: (root.trait.spendsResourceId || "").indexOf("local:") === 0 ? "" : (root.trait.spendsResourceId || "")
                onEdited: v => root.set("spendsResourceId", v)
            }
            FieldText {
                visible: (root.trait.spendsResourceId || "").length > 0
                Layout.preferredWidth: 120; label: "How many"; text: root.trait.spendsQuantity || "1"; onEdited: v => root.set("spendsQuantity", v)
            }
        }
    }

    // ── how a pool of its own scales ───────────────────────────────────────────────────────────────────────────────────────
    ColumnLayout {
        visible: root.kind === "resource_ability" || !!root.trait.limitedUse
        Layout.fillWidth: true
        spacing: Theme.space4
        Label { text: "The number of uses"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            options: [{ id: "none", label: "Fixed" }, { id: "proficiency", label: "Follows proficiency bonus" }, { id: "ability", label: "Follows an ability modifier" },
                      { id: "level", label: "Level times N" }, { id: "formula", label: "A formula" }]
            value: root.trait.usesScaling || "none"
            onPicked: id => root.set("usesScaling", id)
        }
        Chips {
            visible: root.trait.usesScaling === "ability"
            options: root.abilities
            value: root.trait.usesScalingAbility || ""
            onPicked: id => root.set("usesScalingAbility", id)
        }
        FieldText {
            visible: root.trait.usesScaling === "level"
            Layout.preferredWidth: 160; label: "Uses per level"; text: root.trait.usesPerLevel || ""; onEdited: v => root.set("usesPerLevel", v)
        }
        // uses of this pool can be given to another character (engine gaps, Task 5)
        Toggle {
            objectName: "canGive"
            text: "Its uses can be given to another character"
            checked: !!root.trait.canGive
            onToggled: root.set("canGive", !root.trait.canGive)
        }
        RowLayout {
            visible: !!root.trait.canGive
            Layout.fillWidth: true
            spacing: Theme.space6
            FieldText { Layout.fillWidth: true; label: "What the other character gets"; placeholder: "Inspiration die (d6)"; text: root.trait.giftLabel || ""; onEdited: v => root.set("giftLabel", v) }
        }
        Chips {
            visible: !!root.trait.canGive
            label: "When the other character loses it"
            options: [{ id: "long_rest", label: "Lost at a long rest" }, { id: "short_rest", label: "Lost at a short rest" }, { id: "manual", label: "Kept until used" }]
            value: root.trait.giftEndsOn || "long_rest"
            onPicked: id => root.set("giftEndsOn", id)
        }
        ColumnLayout {
            visible: root.trait.usesScaling === "formula"
            Layout.fillWidth: true
            spacing: Theme.space2
            FieldText {
                objectName: "usesFormula"
                Layout.fillWidth: true; label: "Number of uses (formula)"; placeholder: "2 + cha_modifier"
                text: root.trait.usesFormula || ""; onEdited: v => root.set("usesFormula", v)
            }
            Label {
                objectName: "usesFormulaProblem"
                readonly property string problem: root.inPointBudget ? FormulaCheck.budgetProblem(root.trait.usesFormula || "") : FormulaCheck.problem(root.trait.usesFormula || "", false)
                visible: problem.length > 0
                Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText
                text: problem; color: Theme.red; font.pixelSize: Theme.fontBody
            }
            Label {
                Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; color: Theme.dim; font.pixelSize: Theme.fontBody
                text: "You can use: level, proficiency_bonus, str_modifier (and dex, con, int, wis, cha), class.<id>.level. If the formula cannot be worked out the number of uses stays as it was."
            }
        }
    }

    // ── a saving throw it forces ─────────────────────────────────────────────────────────────────────────────────────────────
    ColumnLayout {
        visible: root.kind === "resource_ability" || !!root.trait.limitedUse || !!root.trait.atWill
        Layout.fillWidth: true
        spacing: Theme.space4
        Label { text: "Saving throw it forces"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            options: [{ id: "no", label: "None" }, { id: "yes", label: "Forces a saving throw" }]
            value: root.trait.saveEnabled ? "yes" : "no"
            onPicked: id => root.set("saveEnabled", id === "yes")
        }
        ColumnLayout {
            visible: !!root.trait.saveEnabled
            Layout.fillWidth: true
            spacing: Theme.space4
            Chips { options: root.abilities; value: root.trait.saveAbility || "wis"; onPicked: id => root.set("saveAbility", id) }
            Chips {
                options: [{ id: "ability", label: "8 + proficiency + modifier" }, { id: "spell", label: "Spell save DC" }, { id: "fixed", label: "A fixed number" }]
                value: root.trait.saveDcMode || "ability"; onPicked: id => root.set("saveDcMode", id)
            }
            Chips {
                visible: (root.trait.saveDcMode || "ability") === "ability"
                options: root.abilities; value: root.trait.saveDcAbility || "cha"; onPicked: id => root.set("saveDcAbility", id)
            }
            FieldText {
                visible: root.trait.saveDcMode === "fixed"
                Layout.preferredWidth: 160; label: "DC"; text: root.trait.saveDcFixed || ""; onEdited: v => root.set("saveDcFixed", v)
            }
        }
    }

    // ── raise a pool at this level (class and subclass features) ───────────────────────────────────────────────────────────
    ColumnLayout {
        visible: root.allowRaise
        Layout.fillWidth: true
        spacing: Theme.space4
        Label { text: "Raise a pool at this level"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            visible: root.siblings.length > 0
            Layout.fillWidth: true
            options: [{ id: "", label: "None" }].concat(root.siblings)
            value: root.trait.raiseResourceId || ""
            onPicked: id => root.set("raiseResourceId", id)
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space6
            FieldText {
                Layout.fillWidth: true; label: "Or a resource id"
                text: (root.trait.raiseResourceId || "").indexOf("local:") === 0 ? "" : (root.trait.raiseResourceId || "")
                onEdited: v => root.set("raiseResourceId", v)
            }
            FieldText { Layout.preferredWidth: 160; label: "New maximum"; text: root.trait.raiseResourceTo || ""; onEdited: v => root.set("raiseResourceTo", v) }
        }
    }

    TraitAdvanced {
        rulesetId: root.rulesetId
        Layout.fillWidth: true
        trait: root.trait
        hasPool: root.kind === "resource_ability" || !!root.trait.limitedUse
        onEdited: next => root.edited(next)
    }
}
