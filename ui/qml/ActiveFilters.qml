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
            // `clear` names the builder's property; a list has the one value to take out of it
            const out = []
            const each = (list, key, label) => { for (const v of list) out.push({ label: label(v), clear: key, value: v }) }
            const one = (on, key, label) => { if (on) out.push({ label: label, clear: key }) }
            one(builder.sourceFilter.length > 0, "sourceFilter", builder.sourceFilter)
            if (builder.stepId === "species") {
                each(builder.abilityFilter, "abilityFilter", a => "+" + a.toUpperCase())
                one(builder.subracesOnly, "subracesOnly", "Has subraces")
                one(builder.darkvisionOnly, "darkvisionOnly", "Darkvision")
                one(builder.sizeFilter.length > 0, "sizeFilter", builder.sizeFilter)
                each(builder.movementFilter, "movementFilter", m => builder.capitalized(m))
                each(builder.givesFilter, "givesFilter", g => builder.capitalized(g))
            } else if (builder.stepId === "class") {
                one(builder.casterFilter.length > 0, "casterFilter", builder.casterFilter)
                one(builder.dieFilter > 0, "dieFilter", "d" + builder.dieFilter)
                each(builder.saveFilter, "saveFilter", s => "Save " + s.toUpperCase())
                each(builder.armorFilter, "armorFilter", a => builder.capitalized(a) + (a === "shield" ? "" : " armor"))
                each(builder.weaponFilter, "weaponFilter", w => builder.capitalized(w) + (w === "simple" || w === "martial" ? " weapons" : ""))
            } else if (builder.stepId === "background") {
                each(builder.skillFilter, "skillFilter", k => Rulesets.skillLabel(k))
                each(builder.toolFilter, "toolFilter", t => t)
                each(builder.raisesFilter, "raisesFilter", a => "+" + a.toUpperCase())
            } else if (builder.stepId === "subclass") {
                each(builder.addsFilter, "addsFilter", a => builder.addWords[a])
            }
            return out
        }
        delegate: Rectangle {
            required property var modelData
            width: afLabel.implicitWidth + 36; height: 26; radius: Theme.radiusMd
            color: Qt.rgba(Theme.gold.r, Theme.gold.g, Theme.gold.b, 0.14)
            border.color: Theme.goldDim
            Text { textFormat: Text.PlainText; id: afLabel; x: 12; anchors.verticalCenter: parent.verticalCenter; text: parent.modelData.label; color: Theme.gold; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
            Text { textFormat: Text.PlainText; anchors.right: parent.right; anchors.rightMargin: Theme.space4; anchors.verticalCenter: parent.verticalCenter; text: "\u00d7"; color: Theme.gold; font.pixelSize: Theme.fontEmphasis }
            Tappable {
                anchors.fill: parent
                name: "Clear the filter " + parent.modelData.label
                onClicked: {
                    const key = parent.modelData.clear
                    if (parent.modelData.value !== undefined) builder[key] = builder.toggled(builder[key], parent.modelData.value)
                    else builder[key] = typeof builder[key] === "boolean" ? false : typeof builder[key] === "number" ? 0 : ""
                }
            }
        }
    }
    PushButton { text: "Clear all"; implicitHeight: 26; onClicked: builder.clearFilters() }
}
