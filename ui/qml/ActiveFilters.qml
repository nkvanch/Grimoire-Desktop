import QtQuick
import QtQuick.Layouts
import Grimoire

// What is narrowing the list, each one a chip that takes it off.
Flow {
    // what it uses from the page it sits in
    property var builder
    visible: builder.activeFilterCount > 0
    Layout.fillWidth: true
    spacing: Theme.space3
    Repeater {
        model: {
            const out = []
            if (builder.sourceFilter.length > 0) out.push({ label: builder.sourceFilter, clear: "source" })
            if (builder.stepId === "species") {
                for (const a of builder.abilityFilter) out.push({ label: "+" + a.toUpperCase(), clear: "ability:" + a })
                if (builder.subracesOnly) out.push({ label: "Has subraces", clear: "subraces" })
                if (builder.darkvisionOnly) out.push({ label: "Darkvision", clear: "darkvision" })
            } else if (builder.stepId === "class") {
                if (builder.casterFilter.length > 0) out.push({ label: builder.casterFilter, clear: "caster" })
                if (builder.dieFilter > 0) out.push({ label: "d" + builder.dieFilter, clear: "die" })
                for (const s of builder.saveFilter) out.push({ label: "Save " + s.toUpperCase(), clear: "save:" + s })
            } else if (builder.stepId === "background") {
                for (const k of builder.skillFilter) out.push({ label: k, clear: "skill:" + k })
            }
            return out
        }
        delegate: Rectangle {
            required property var modelData
            width: afLabel.implicitWidth + 36; height: 26; radius: Theme.radiusFull
            color: Qt.rgba(Theme.gold.r, Theme.gold.g, Theme.gold.b, 0.14)
            border.color: Theme.goldDim
            Text { textFormat: Text.PlainText; id: afLabel; x: 12; anchors.verticalCenter: parent.verticalCenter; text: parent.modelData.label; color: Theme.gold; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
            Text { textFormat: Text.PlainText; anchors.right: parent.right; anchors.rightMargin: Theme.space4; anchors.verticalCenter: parent.verticalCenter; text: "\u00d7"; color: Theme.gold; font.pixelSize: Theme.fontEmphasis }
            Tappable {
                anchors.fill: parent
                name: "Clear the filter " + parent.modelData.label
                onClicked: {
                    const c = parent.modelData.clear
                    if (c === "source") builder.sourceFilter = ""
                    else if (c === "subraces") builder.subracesOnly = false
                    else if (c === "darkvision") builder.darkvisionOnly = false
                    else if (c === "caster") builder.casterFilter = ""
                    else if (c === "die") builder.dieFilter = 0
                    else if (c.indexOf("ability:") === 0) builder.abilityFilter = builder.toggled(builder.abilityFilter, c.substring(8))
                    else if (c.indexOf("save:") === 0) builder.saveFilter = builder.toggled(builder.saveFilter, c.substring(5))
                    else if (c.indexOf("skill:") === 0) builder.skillFilter = builder.toggled(builder.skillFilter, c.substring(6))
                }
            }
        }
    }
    PushButton { text: "Clear all"; implicitHeight: 26; onClicked: builder.clearFilters() }
}
