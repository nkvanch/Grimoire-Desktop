import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Narrowing a list of spells (CRE-05): by name, class, level, school, casting time, and by concentration and ritual. The narrowing is core's (filterSpells); this only
// holds what the person has asked for, in SpellFilterMemory so the next list opens as this one was left. A list asks `allows(id)` for each of its rows.
ColumnLayout {
    id: bar
    property var character
    property var spellIds: []          // the ids of the list being shown
    property bool showSearch: true     // a list with a search box of its own turns this off
    readonly property string text: searchField.text
    // what the list can be narrowed by
    readonly property var facets: character && spellIds.length > 0 ? character.spells.spellFacets(spellIds) : ({ levels: [], schools: [], classes: [], castingTimes: [] })
    // what was asked, as far as this list has it: a remembered class that none of these spells has does not empty the list
    readonly property var levels: SpellFilterMemory.levels.filter(l => facets.levels.some(f => f.value === l))
    readonly property var schools: SpellFilterMemory.schools.filter(s => facets.schools.indexOf(s) >= 0)
    readonly property var castingTimes: SpellFilterMemory.castingTimes.filter(t => facets.castingTimes.indexOf(t) >= 0)
    readonly property string classId: facets.classes.some(c => c.id === SpellFilterMemory.classId) ? SpellFilterMemory.classId : ""
    readonly property int concentration: SpellFilterMemory.concentration
    readonly property int ritual: SpellFilterMemory.ritual
    readonly property bool active: text.length > 0 || levels.length > 0 || schools.length > 0 || castingTimes.length > 0 || classId.length > 0 || concentration >= 0 || ritual >= 0
    readonly property var kept: {
        if (!character || !active) return ({})
        const out = {}
        const ids = character.spells.filterSpells(spellIds, { text: text, levels: levels, schools: schools, castingTimes: castingTimes, classId: classId,
                                                       concentration: concentration, ritual: ritual })
        for (const id of ids) out[id] = true
        return out
    }
    // how many ways of narrowing are on (the name is counted by the box it is in)
    readonly property int activeCount: (levels.length > 0 ? 1 : 0) + (schools.length > 0 ? 1 : 0) + (castingTimes.length > 0 ? 1 : 0) + (classId.length > 0 ? 1 : 0) + (concentration >= 0 ? 1 : 0) + (ritual >= 0 ? 1 : 0)
    function allows(id) { return !active || kept[id] === true }
    function clear() {
        searchField.text = ""
        SpellFilterMemory.levels = []
        SpellFilterMemory.schools = []
        SpellFilterMemory.castingTimes = []
        SpellFilterMemory.classId = ""
        SpellFilterMemory.concentration = -1
        SpellFilterMemory.ritual = -1
    }
    function toggled(list, value) {
        const next = list.slice()
        const i = next.indexOf(value)
        if (i >= 0) next.splice(i, 1)
        else next.push(value)
        return next
    }
    spacing: Theme.space3

    // one line: the search, the Filters button (counting what is on) and Clear
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space3
        FieldInput {
            id: searchField
            objectName: "spellSearch"
            visible: bar.showSearch
            Layout.fillWidth: true
            placeholderText: "Search spells"
            placeholderTextColor: Theme.dim
            color: Theme.text
            font.pixelSize: Theme.fontEmphasis
            background: Rectangle { color: Theme.surface; radius: Theme.radiusLg; border.color: searchField.activeFocus ? Theme.gold : Theme.border }
        }
        Item { visible: !bar.showSearch; Layout.fillWidth: true }
        PushButton {
            objectName: "spellFiltersToggle"
            implicitHeight: 34
            text: (SpellFilterMemory.open ? "Filters ▴" : "Filters ▾") + (bar.activeCount > 0 ? " (" + bar.activeCount + ")" : "")
            primary: bar.activeCount > 0
            onClicked: SpellFilterMemory.open = !SpellFilterMemory.open
        }
        PushButton {
            objectName: "spellFilterClear"
            visible: bar.active
            implicitHeight: 34
            text: "Clear"
            onClicked: bar.clear()
        }
    }

    // in a low window the filters scroll, so the spells beneath them keep some room
    C.ScrollView {
        id: filterScroll
        visible: SpellFilterMemory.open
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(filterBody.implicitHeight, C.Overlay.overlay ? Math.max(120, C.Overlay.overlay.height - 380) : filterBody.implicitHeight)
        contentWidth: availableWidth
        clip: true
        C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff
        ColumnLayout {
            id: filterBody
            objectName: "spellFilterBody"
            width: filterScroll.availableWidth
            spacing: Theme.space4
            Chips {
                objectName: "spellClassChips"
                visible: bar.facets.classes.length > 1
                Layout.fillWidth: true
                pills: true
                options: bar.facets.classes
                value: bar.classId
                onPicked: id => SpellFilterMemory.classId = (SpellFilterMemory.classId === id ? "" : id)
            }
            Chips {
                objectName: "spellLevelChips"
                visible: bar.facets.levels.length > 1
                Layout.fillWidth: true
                multi: true
                pills: true
                options: bar.facets.levels.map(l => ({ id: l.value, label: l.label }))
                value: bar.levels
                onPicked: id => SpellFilterMemory.levels = bar.toggled(SpellFilterMemory.levels, id)
            }
            Chips {
                objectName: "spellSchoolChips"
                visible: bar.facets.schools.length > 1
                Layout.fillWidth: true
                multi: true
                pills: true
                options: bar.facets.schools
                value: bar.schools
                onPicked: id => SpellFilterMemory.schools = bar.toggled(SpellFilterMemory.schools, id)
            }
            Chips {
                objectName: "spellTimeChips"
                visible: bar.facets.castingTimes.length > 1
                Layout.fillWidth: true
                multi: true
                pills: true
                options: bar.facets.castingTimes
                value: bar.castingTimes
                onPicked: id => SpellFilterMemory.castingTimes = bar.toggled(SpellFilterMemory.castingTimes, id)
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space3
                PushButton {
                    objectName: "spellConcentrationFilter"
                    implicitHeight: 28
                    text: bar.concentration === 1 ? "Concentration only" : (bar.concentration === 0 ? "No concentration" : "Concentration: any")
                    primary: bar.concentration >= 0
                    onClicked: SpellFilterMemory.concentration = bar.concentration === -1 ? 1 : (bar.concentration === 1 ? 0 : -1)
                }
                PushButton {
                    objectName: "spellRitualFilter"
                    implicitHeight: 28
                    text: bar.ritual === 1 ? "Rituals only" : (bar.ritual === 0 ? "No rituals" : "Ritual: any")
                    primary: bar.ritual >= 0
                    onClicked: SpellFilterMemory.ritual = bar.ritual === -1 ? 1 : (bar.ritual === 1 ? 0 : -1)
                }
                Item { Layout.fillWidth: true }
            }
        }
    }
}
