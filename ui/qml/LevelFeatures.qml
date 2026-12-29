import QtQuick
import QtQuick.Layouts

// The features a class or subclass grants at each level: a list of draft traits that each carry a `level`.
ColumnLayout {
    id: root
    property int maxLevel: Rulesets.maxLevel("")   // the highest level of the record's ruleset (the page sets it)
    property var features: []
    property var blankTrait: (name) => { return ({}) }   // makes a new draft trait
    property int newLevel: 1
    property bool allowRaise: false
    // named resources ("Ki", "Rage", ...) the parent class already grants (H06, subclass only): [{id, label}]
    property var classResources: []
    property var searchSpells: (query, wanted) => { return [] }
    property var excludeKinds: []
    property bool withLevel: true      // false for traits that have no level (a species' traits)
    property string newName: ""
    property int openIndex: -1
    signal edited(var next)
    spacing: Theme.space5
    function spellsFor(query, wanted) { return root.searchSpells(query, wanted) }   // what a spell-granting trait in this list can name

    // `Repeater`'s `model` is a plain JS array, not a ListModel -- it has no per-item identity to diff against, so
    // reassigning `root.features` to a new array (as this function used to do synchronously, on every single
    // keystroke anywhere in the open row's fields) makes Qt Quick destroy and recreate EVERY delegate, including
    // the currently-open, currently-focused one. A brand-new TextField has no focus, so every keystroke past the
    // first lands nowhere -- a second, deeper contributor to the resource-id truncation bug beyond FieldText's own
    // binding (see FieldText.qml's comment), and the reason even a focus-guarded field still lost characters.
    // Fixed the same way as HomebrewPage's `preview`: debounce the actual array-reassignment/rebuild instead of
    // doing it synchronously on every edit. Only one row can be open at a time (`openIndex` is a single int, not a
    // set), so one shared timer for the single pending edit is sufficient -- no per-row timers needed.
    property int pendingIndex: -1
    property var pendingTrait: null
    function replaceAt(index, trait) {
        pendingIndex = index
        pendingTrait = trait
        commitTimer.restart()
    }
    Timer {
        id: commitTimer
        interval: 200
        onTriggered: root.flushPendingEdit()
    }
    // Applies a still-pending debounced edit immediately instead of waiting for the timer -- called before any
    // structural change (adding or removing a row) so a fast click right after typing can't race the debounce:
    // without this, Remove/Add would read `root.features` before the pending edit lands, then the debounce would
    // later try to write it back into an index that no longer means the same row.
    function flushPendingEdit() {
        if (pendingIndex < 0) return
        const list = root.features.slice()
        list[pendingIndex] = pendingTrait
        pendingIndex = -1
        pendingTrait = null
        root.edited(list)
    }
    // the pools the other features make, as "local:" references
    function poolsOtherThan(index) {
        const out = []
        for (let i = 0; i < root.features.length; ++i) {
            if (i === index) continue
            const f = root.features[i]
            if (f.effectKind === "resource_ability" || f.limitedUse) out.push({ id: "local:" + f.localId, label: f.name })
        }
        return out
    }
    function kindLabel(kind) {
        const labels = {
            none: "Flavor only", ability_score: "Ability score bonus", ac_bonus: "AC bonus (+N, stacks)", unarmored_defense: "Unarmored Defense (AC formula)",
            skill_proficiency: "Skill proficiency", tool_proficiency: "Tool/kit proficiency", gear_proficiency: "Weapon/armor proficiency",
            advantage_disadvantage: "Advantage/Disadvantage", sense: "Grants a sense", movement: "Grants movement",
            movement_condition: "Movement conditions", damage_resistance: "Resistance", damage_immunity: "Immunity",
            damage_vulnerability: "Vulnerability", condition_immunity: "Condition immunity", stat_bonus: "Speed, initiative, saves & more",
            resource_ability: "Limited-use ability", spell_grant: "Grants spells"
        }
        return labels[kind] || kind
    }

    Label { visible: root.features.length === 0; text: "Nothing yet. Add a feature at the level it is gained."; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge }

    Repeater {
        model: root.features
        delegate: Rectangle {
            id: row
            required property var modelData
            required property int index
            readonly property bool open: root.openIndex === index
            Layout.fillWidth: true
            implicitHeight: rowColumn.implicitHeight + 20
            radius: Theme.radiusXl
            color: Theme.surfaceHigh
            border.color: open ? Theme.gold : Theme.border

            ColumnLayout {
                id: rowColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Theme.space6
                spacing: Theme.space5
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space5
                    Rectangle {
                        visible: root.withLevel
                        Layout.preferredWidth: 54; Layout.preferredHeight: 26; radius: Theme.radiusMd
                        color: Theme.surface; border.color: Theme.surface
                        Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: "Lv " + row.modelData.level; color: Theme.gold; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Label { text: row.modelData.name; font.weight: Font.Medium; Layout.fillWidth: true }
                        Label { text: (row.modelData.effectKind || "none") === "none" && row.modelData.mechanicsSummary ? row.modelData.mechanicsSummary : root.kindLabel(row.modelData.effectKind || "none"); Layout.fillWidth: true; color: Theme.dim; font.pixelSize: Theme.fontBody }
                    }
                    PushButton { objectName: "traitEdit_" + row.index; text: row.open ? "Done" : "Edit"; implicitHeight: 28; onClicked: root.openIndex = row.open ? -1 : row.index }
                    PushButton {
                        text: "Remove"; implicitHeight: 28
                        onClicked: {
                            root.flushPendingEdit()
                            const list = root.features.slice()
                            list.splice(row.index, 1)
                            root.openIndex = -1
                            root.edited(list)
                        }
                    }
                }
                // the editing part is built only while the row is open (found 2026-11-19: every row built a whole trait editor, open or not, and each
                // committed edit rebuilt them all, which made a species with many traits slow to edit)
                Loader {
                    active: row.open
                    visible: active
                    Layout.fillWidth: true
                    sourceComponent: Component {
                        ColumnLayout {
                            spacing: Theme.space5
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.space6
                                FieldText {
                                    visible: root.withLevel
                                    Layout.preferredWidth: 90; label: "Level"; text: String(row.modelData.level)
                                    onEdited: v => { const n = parseInt(v); if (n >= 1 && n <= root.maxLevel) root.replaceAt(row.index, Object.assign({}, row.modelData, { level: n })) }
                                }
                                FieldText {
                                    Layout.fillWidth: true; label: "Name"; text: row.modelData.name
                                    onEdited: v => root.replaceAt(row.index, Object.assign({}, row.modelData, { name: v }))
                                }
                            }
                            FieldText {
                                Layout.fillWidth: true; multiline: true; label: "Description"; text: row.modelData.description || ""
                                onEdited: v => root.replaceAt(row.index, Object.assign({}, row.modelData, { description: v }))
                            }
                            TraitEditor {
                                Layout.fillWidth: true
                                trait: row.modelData
                                kept: row.modelData.mechanicsSummary || ""
                                allowRaise: root.allowRaise
                                excludeKinds: root.excludeKinds
                                searchSpells: root.searchSpells
                                siblings: root.classResources.concat(root.poolsOtherThan(row.index))
                                onEdited: next => root.replaceAt(row.index, next)
                            }
                        }
                    }
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space6
        FieldText { visible: root.withLevel; Layout.preferredWidth: 90; label: "Level"; text: String(root.newLevel); onEdited: v => { const n = parseInt(v); if (n >= 1 && n <= 20) root.newLevel = n } }
        FieldText { Layout.fillWidth: true; label: "New feature"; placeholder: "Name"; text: root.newName; onEdited: v => root.newName = v }
        PushButton {
            Layout.alignment: Qt.AlignBottom
            text: "Add"
            primary: true
            enabled: root.newName.trim().length > 0
            onClicked: {
                root.flushPendingEdit()
                const t = root.withLevel ? Object.assign({}, root.blankTrait(root.newName.trim()), { level: root.newLevel }) : root.blankTrait(root.newName.trim())
                const list = root.features.slice()
                list.push(t)
                root.newName = ""
                root.openIndex = list.length - 1
                root.edited(list)
            }
        }
    }
}
