import QtQuick
import QtQuick.Layouts
import Grimoire

// The advanced half of the trait editor: riders on attacks and spells, timing, card effects, auras, derived-stat rules, a speed for a
// while, an outcome, infusions and ability substitution. Everything here is optional; nothing set means nothing added.
ColumnLayout {
    id: root
    property var trait: ({})
    property bool hasPool: false
    signal edited(var next)
    spacing: Theme.space5

    property bool open: false

    function set(key, value) {
        const next = Object.assign({}, root.trait)
        next[key] = value
        root.edited(next)
    }
    function digits(v) { return v.replace(/[^0-9]/g, "") }
    readonly property var riders: trait.riders || []
    // Riders sit in their own Repeater over a plain array (`model: root.riders` below); patching one used to call
    // `root.set("riders", list)` synchronously on every keystroke in a rider's own fields, which -- same root cause
    // as LevelFeatures.qml's `replaceAt` -- reassigns the array and makes Qt Quick destroy and recreate every rider
    // delegate, including the one currently focused. This path reaches the page through `page.setTrait(next)`
    // (HomebrewPage.qml), which has no debounce of its own (items/feats/conditions edit their trait directly, not
    // through LevelFeatures), so the fix has to live here rather than rely on a caller debouncing it. Same
    // debounced-commit-plus-flush-before-structural-change pattern as LevelFeatures.qml.
    property int pendingRiderIndex: -1
    property var pendingRiderPatch: null
    function patchRider(index, change) {
        if (pendingRiderIndex >= 0 && pendingRiderIndex !== index) flushPendingRiderPatch()
        pendingRiderIndex = index
        pendingRiderPatch = Object.assign({}, pendingRiderPatch, change)
        riderCommitTimer.restart()
    }
    function flushPendingRiderPatch() {
        if (pendingRiderIndex < 0) return
        const list = root.riders.slice()
        list[pendingRiderIndex] = Object.assign({}, list[pendingRiderIndex], pendingRiderPatch)
        pendingRiderIndex = -1
        pendingRiderPatch = null
        root.set("riders", list)
    }
    Timer { id: riderCommitTimer; interval: 200; onTriggered: root.flushPendingRiderPatch() }
    property string rulesetId: ""   // the ruleset of the record being edited; empty reads the default ruleset's
    readonly property var abilities: Rulesets.abilities(rulesetId)
    readonly property var untilOptions: [{ id: "end_of_this_turn", label: "End of this turn" }, { id: "end_of_next_turn", label: "End of my next turn" }]
    readonly property var untilOptionsNone: [{ id: "none", label: "Until I end it" }, { id: "end_of_this_turn", label: "End of this turn" }, { id: "end_of_next_turn", label: "End of my next turn" },
                                             { id: "short_rest", label: "Until a short rest" }, { id: "long_rest", label: "Until a long rest" }]

    function sectionLabel(t) { return t }

    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 36
        radius: Theme.radiusLg
        color: Theme.surface
        border.color: root.open ? Theme.gold : Theme.border
        Label {
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            anchors.leftMargin: Theme.space6
            text: (root.open ? "▾ " : "▸ ") + "Advanced: riders, timing, per-target effects, auras"
            color: root.open ? Theme.gold : Theme.muted
        }
        Tappable { anchors.fill: parent; name: "Advanced: riders, timing, per-target effects, auras"; checkable: true; checked: root.open; onClicked: root.open = !root.open }
    }

    ColumnLayout {
        visible: root.open
        Layout.fillWidth: true
        spacing: Theme.space6

        Label {
            Layout.fillWidth: true
            text: "Nothing here is required. Each part adds a typed behaviour to the trait; the table still resolves the rolls."
            color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }

        // ── riders ──────────────────────────────────────────────────────────────────────────────────────────────────────
        Label { text: "Riders on attacks and spells"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Repeater {
            model: root.riders
            delegate: Rectangle {
                id: riderCard
                required property var modelData
                required property int index
                Layout.fillWidth: true
                implicitHeight: riderColumn.implicitHeight + 24
                radius: Theme.radiusXl
                color: Theme.surfaceHigh
                border.color: Theme.border
                function patch(change) { root.patchRider(riderCard.index, change) }
                ColumnLayout {
                    id: riderColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.space6
                    spacing: Theme.space4
                    FieldText { Layout.fillWidth: true; label: "Rider name"; placeholder: "Searing Strike"; text: riderCard.modelData.name || ""; onEdited: v => riderCard.patch({ name: v }) }
                    Chips {
                        Layout.fillWidth: true
                        options: [{ id: "weapon_attack", label: "Weapon attack" }, { id: "cantrip", label: "Cantrip" }, { id: "spell", label: "Spell" },
                                  { id: "spell_attack", label: "Spell attack" }, { id: "any_damage", label: "Any damage" }]
                        value: riderCard.modelData.on || "weapon_attack"
                        onPicked: id => riderCard.patch({ on: id })
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        FieldText { Layout.fillWidth: true; label: "Extra dice"; placeholder: "1d6"; text: riderCard.modelData.dice || ""; onEdited: v => riderCard.patch({ dice: v }) }
                        FieldText { Layout.fillWidth: true; label: "Damage type"; placeholder: "fire"; text: riderCard.modelData.damageType || ""; onEdited: v => riderCard.patch({ damageType: v }) }
                    }
                    FieldText { Layout.fillWidth: true; label: "What else it does (settled at the table)"; text: riderCard.modelData.note || ""; onEdited: v => riderCard.patch({ note: v }) }
                    Chips {
                        options: [{ id: "once_per_turn", label: "Once per turn" }, { id: "none", label: "No limit" }]
                        value: riderCard.modelData.limit || "once_per_turn"
                        onPicked: id => riderCard.patch({ limit: id })
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        FieldText { Layout.fillWidth: true; label: "Needs flag (optional)"; text: riderCard.modelData.requires || ""; onEdited: v => riderCard.patch({ requires: v }) }
                        FieldText { Layout.fillWidth: true; label: "Clears flag (optional)"; text: riderCard.modelData.clears || ""; onEdited: v => riderCard.patch({ clears: v }) }
                    }
                    Toggle {
                        visible: root.hasPool
                        text: "Spends one use of this trait's pool"
                        checked: !!riderCard.modelData.usesPool
                        onToggled: riderCard.patch({ usesPool: !riderCard.modelData.usesPool })
                    }
                    PushButton {
                        text: "Remove rider"; implicitHeight: 28
                        onClicked: {
                            root.flushPendingRiderPatch()
                            const list = root.riders.slice(); list.splice(riderCard.index, 1); root.set("riders", list)
                        }
                    }
                }
            }
        }
        PushButton {
            text: "Add a rider"
            onClicked: {
                root.flushPendingRiderPatch()
                const list = root.riders.slice()
                list.push({ localId: "r_" + Date.now().toString(36) + list.length, name: "", on: "weapon_attack", dice: "", damageType: "", note: "",
                            limit: "once_per_turn", requires: "", clears: "", usesPool: false })
                root.set("riders", list)
            }
        }

        // ── timing ──────────────────────────────────────────────────────────────────────────────────────────────────────
        Label { text: "Timing"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        FieldText {
            Layout.fillWidth: true; label: "Switches off when you take this damage type"; placeholder: "fire"
            text: root.trait.suspendDamageType || ""; onEdited: v => root.set("suspendDamageType", v)
        }
        Chips {
            visible: (root.trait.suspendDamageType || "").trim().length > 0
            options: root.untilOptions
            value: root.trait.suspendUntil || "end_of_next_turn"
            onPicked: id => root.set("suspendUntil", id)
        }
        Label { text: "Also uses your"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            options: [{ id: "", label: "Nothing else" }, { id: "bonus_action", label: "Bonus action" }, { id: "action", label: "Action" }]
            value: root.trait.alsoCosts || ""
            onPicked: id => root.set("alsoCosts", id)
        }

        // ── card effects ────────────────────────────────────────────────────────────────────────────────────────────────
        Label { text: "Card effects (make the trait a usable ability)"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        FieldText {
            objectName: "tempHpDice"
            Layout.fillWidth: true; label: "Temporary hit points"; placeholder: "2d6 or (proficiency_bonus)d6"
            text: root.trait.tempHpDice || ""; onEdited: v => root.set("tempHpDice", v)
        }
        Label {
            objectName: "tempHpDiceProblem"
            // older text such as "PBd6" is only shown as written; a formula in brackets is checked
            readonly property string problem: (root.trait.tempHpDice || "").indexOf("(") >= 0 ? FormulaCheck.problem(root.trait.tempHpDice, true) : ""
            visible: problem.length > 0
            Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText
            text: problem; color: Theme.red; font.pixelSize: Theme.fontBody
        }
        Label { text: "Heal from damage you took"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            options: [{ id: "", label: "No" }, { id: "0.5", label: "Half" }, { id: "1", label: "All" }]
            value: root.trait.healFromDamageFraction || ""
            onPicked: id => root.set("healFromDamageFraction", id)
        }
        Chips {
            visible: (root.trait.healFromDamageFraction || "").length > 0
            options: [{ id: "0", label: "This turn only" }, { id: "1", label: "Since your previous turn began" }, { id: "2", label: "Last two turns" }]
            value: root.trait.healFromDamageTurnsBack || "1"
            onPicked: id => root.set("healFromDamageTurnsBack", id)
        }
        FieldText {
            Layout.fillWidth: true; label: "Puts an effect on a target"; placeholder: "Marked"
            text: root.trait.trackEffectName || ""; onEdited: v => root.set("trackEffectName", v)
        }
        ColumnLayout {
            visible: (root.trait.trackEffectName || "").trim().length > 0
            Layout.fillWidth: true
            spacing: Theme.space4
            Toggle { text: "Add up the damage the target takes"; checked: !!root.trait.trackRecords; onToggled: root.set("trackRecords", !root.trait.trackRecords) }
            Chips { options: root.untilOptionsNone; value: root.trait.trackUntil || "none"; onPicked: id => root.set("trackUntil", id) }
            Label { visible: !!root.trait.trackRecords; text: "Stop adding up damage"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
            Chips {
                visible: !!root.trait.trackRecords
                options: [{ id: "none", label: "When it ends" }, { id: "end_of_this_turn", label: "End of this turn" }, { id: "end_of_next_turn", label: "End of my next turn" }]
                value: root.trait.trackRecordUntil || "none"
                onPicked: id => root.set("trackRecordUntil", id)
            }
        }

        // ── aura ────────────────────────────────────────────────────────────────────────────────────────────────────────
        Label { text: "Aura"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Toggle { text: "This trait is an aura that benefits others"; checked: !!root.trait.auraEnabled; onToggled: root.set("auraEnabled", !root.trait.auraEnabled) }
        ColumnLayout {
            visible: !!root.trait.auraEnabled
            Layout.fillWidth: true
            spacing: Theme.space4
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space6
                FieldText { Layout.fillWidth: true; label: "Label"; text: root.trait.auraLabel || ""; onEdited: v => root.set("auraLabel", v) }
                FieldText { Layout.fillWidth: true; label: "Range (text)"; placeholder: "10 feet"; text: root.trait.auraRange || ""; onEdited: v => root.set("auraRange", v) }
            }
            Chips {
                options: [{ id: "allies", label: "Allies" }, { id: "allies_and_self", label: "Allies and you" }, { id: "enemies", label: "Enemies" }]
                value: root.trait.auraAffects || "allies"; onPicked: id => root.set("auraAffects", id)
            }
            Label { text: "Gives"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
            Chips {
                options: [{ id: "ac", label: "AC" }, { id: "saves", label: "All saves" }, { id: "speed", label: "Speed" }, { id: "initiative", label: "Initiative" }, { id: "resistance", label: "Resistance" }]
                value: root.trait.auraStat || "ac"; onPicked: id => root.set("auraStat", id)
            }
            FieldText {
                visible: root.trait.auraStat === "resistance"
                Layout.fillWidth: true; label: "Damage type"; text: root.trait.auraResistType || ""; onEdited: v => root.set("auraResistType", v)
            }
            ColumnLayout {
                visible: root.trait.auraStat !== "resistance"
                Layout.fillWidth: true
                spacing: Theme.space4
                FieldText { Layout.preferredWidth: 160; label: "Bonus (+N)"; text: root.trait.auraAmount || ""; onEdited: v => root.set("auraAmount", v) }
                Label { text: "Plus the source's modifier"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                Chips {
                    options: [{ id: "", label: "None" }].concat(root.abilities)
                    value: root.trait.auraAddAbility || ""; onPicked: id => root.set("auraAddAbility", id)
                }
            }
        }

        // ── HP threshold (activates a condition as the owner's HP crosses a percentage) ────────────────────────────────
        // Not hardcoded to "50%"/"bloodied": an author sets whatever percentage and direction their own concept needs.
        // HP isn't visible to effect resolution at all (core/ruleset/dnd5e/rules/EffectPipeline.cpp), so this can't be an ordinary
        // effect -- it's read directly in core/ruleset/dnd5e/rules/Rest.cpp's reconcileEntity, right after HP is finalized for the
        // change, the same "one more small pass over entity" pattern already used there for other HP-derived resyncs.
        Label { text: "HP threshold"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Toggle {
            text: "Activate a condition as HP crosses a percentage"
            checked: !!root.trait.hpThresholdEnabled
            onToggled: root.set("hpThresholdEnabled", !root.trait.hpThresholdEnabled)
        }
        ColumnLayout {
            visible: !!root.trait.hpThresholdEnabled
            Layout.fillWidth: true
            spacing: Theme.space4
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space6
                FieldText {
                    Layout.preferredWidth: 160; label: "HP percent (0-100)"
                    text: root.trait.hpThresholdPercent || ""; onEdited: v => root.set("hpThresholdPercent", root.digits(v))
                }
                Chips {
                    options: [{ id: "at_or_below", label: "At or below" }, { id: "at_or_above", label: "At or above" }]
                    value: root.trait.hpThresholdDirection || "at_or_below"; onPicked: id => root.set("hpThresholdDirection", id)
                }
            }
            FieldText {
                Layout.fillWidth: true; label: "Condition to activate (e.g. \"poisoned\", or a homebrew condition's name)"
                text: root.trait.hpThresholdConditionId || ""; onEdited: v => root.set("hpThresholdConditionId", v)
            }
        }

        // ── derived-stat rules ──────────────────────────────────────────────────────────────────────────────────────────
        Label { text: "Derived-stat rules"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Toggle { text: "Full Dexterity bonus in medium armor"; checked: !!root.trait.armorDexCap; onToggled: root.set("armorDexCap", !root.trait.armorDexCap) }
        Toggle { text: "Critical hits against you are normal hits"; checked: !!root.trait.critImmune; onToggled: root.set("critImmune", !root.trait.critImmune) }
        Toggle { text: "AC and speed bonuses also apply in a Wild Shape form"; checked: !!root.trait.appliesInBeastForm; onToggled: root.set("appliesInBeastForm", !root.trait.appliesInBeastForm) }
        FieldText {
            Layout.preferredWidth: 360; label: "Your attacks crit on this roll or higher (2 to 19)"
            text: root.trait.critRange || ""; onEdited: v => root.set("critRange", root.digits(v))
        }

        // ── a speed for a while ─────────────────────────────────────────────────────────────────────────────────────────
        Label { text: "A movement speed for a while"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            options: [{ id: "", label: "None" }, { id: "fly", label: "Fly" }, { id: "swim", label: "Swim" }, { id: "climb", label: "Climb" }, { id: "walk", label: "Walking +" }]
            value: root.trait.grantSpeedType || ""; onPicked: id => root.set("grantSpeedType", id)
        }
        ColumnLayout {
            visible: (root.trait.grantSpeedType || "").length > 0
            Layout.fillWidth: true
            spacing: Theme.space4
            RowLayout {
                spacing: Theme.space6
                FieldText { Layout.preferredWidth: 120; label: "Feet"; text: root.trait.grantSpeedAmount || ""; onEdited: v => root.set("grantSpeedAmount", root.digits(v)) }
                FieldText { Layout.preferredWidth: 140; label: "For how many"; text: root.trait.grantSpeedFor || ""; onEdited: v => root.set("grantSpeedFor", root.digits(v)) }
            }
            Chips {
                options: [{ id: "rounds", label: "Rounds" }, { id: "minutes", label: "Minutes" }, { id: "hours", label: "Hours" }, { id: "until_rest", label: "Until a rest" }]
                value: root.trait.grantSpeedUnit || "rounds"; onPicked: id => root.set("grantSpeedUnit", id)
            }
            Label {
                Layout.fillWidth: true
                text: "Rounds count down on End Turn and end by themselves. Minutes and hours stay on the sheet until you take them off, because the app keeps no clock."
                color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
        }

        // ── after it is used ────────────────────────────────────────────────────────────────────────────────────────────
        Label { text: "After it is used"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            Layout.fillWidth: true
            options: [{ id: "none", label: "Nothing" }, { id: "hit", label: "If it hit" }, { id: "miss", label: "If it missed" },
                      { id: "success", label: "If the save succeeded" }, { id: "failure", label: "If the save failed" }]
            value: root.trait.outcomeOn || "none"; onPicked: id => root.set("outcomeOn", id)
        }
        FieldText {
            visible: (root.trait.outcomeOn || "none") !== "none"
            Layout.preferredWidth: 360; label: "Uses of this trait's pool it gives back"
            text: root.trait.outcomeRegain || ""; onEdited: v => root.set("outcomeRegain", root.digits(v))
        }

        // ── infusions and substitution ──────────────────────────────────────────────────────────────────────────────────
        Label { text: "Infusions"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        FieldText {
            Layout.preferredWidth: 360; label: "Extra items you can have infused at once"
            text: root.trait.infusionBonus || ""; onEdited: v => root.set("infusionBonus", root.digits(v))
        }
        Label { text: "Use one ability instead of another"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Label { text: "Instead of"; color: Theme.muted; font.pixelSize: Theme.fontBody }
        Chips { options: root.abilities; value: root.trait.substituteFrom || ""; onPicked: id => root.set("substituteFrom", id) }
        Label { text: "Use"; color: Theme.muted; font.pixelSize: Theme.fontBody }
        Chips { options: root.abilities; value: root.trait.substituteTo || ""; onPicked: id => root.set("substituteTo", id) }
        Label { text: "For"; color: Theme.muted; font.pixelSize: Theme.fontBody }
        Chips {
            Layout.fillWidth: true
            multi: true
            options: [{ id: "weapon_attacks", label: "Weapon attacks and damage" }, { id: "ability_checks", label: "Ability checks" }, { id: "saving_throws", label: "Saving throws" }]
            value: root.trait.substituteFor || []
            onPicked: id => {
                const list = (root.trait.substituteFor || []).slice()
                const i = list.indexOf(id)
                if (i >= 0) list.splice(i, 1)
                else list.push(id)
                root.set("substituteFor", list)
            }
        }
        Label {
            Layout.fillWidth: true
            text: "The better of the two scores is used. Only the rolls you tick are affected."
            color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
    }
}
