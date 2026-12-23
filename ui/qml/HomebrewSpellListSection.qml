import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder form's spell list part: what it is and the spells on it.
ColumnLayout {
    id: spellListForm
    // what it uses from the page it sits in
    property var homebrew
    property var page
    // its parts the page reaches
    property alias slAbout: slAbout
    property alias slSpells: slSpells
    visible: page.editType === "spellList"
    spacing: Theme.space6
    property string search: ""
    readonly property var chosenInfo: homebrew.spellInfo(page.draft.spellIds || [], page.draft.rulesetId || "")
    readonly property var found: homebrew.findAnySpells(search, page.draft.rulesetId || "")
    ColumnLayout {
        visible: page.currentStepItem === slAbout
        Layout.fillWidth: true
        spacing: Theme.space6
    Label { id: slAbout; text: "About this list"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
    FieldText { Layout.fillWidth: true; multiline: true; label: "Description"; text: page.draft.description || ""; onEdited: v => page.setField("description", v) }
    Label { text: "Suggested for this class (optional)"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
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
    Label { id: slSpells; text: "Spells on the list (" + (page.draft.spellIds || []).length + ")"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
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
                radius: Theme.radiusMd
                color: Qt.alpha(Theme.gold, 0.12)
                border.color: modelData.known ? Theme.goldDim : Theme.red
                Row {
                    id: chosenRow
                    anchors.centerIn: parent
                    spacing: Theme.space4
                    Text { textFormat: Text.PlainText; text: chosenChip.modelData.name + (chosenChip.modelData.known ? "  " + (chosenChip.modelData.level === 0 ? "C" : chosenChip.modelData.level) : "  (not installed)"); color: Theme.gold; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
                    Text { textFormat: Text.PlainText; text: "✕"; color: Theme.muted; font.pixelSize: Theme.fontBody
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
            color: on ? Qt.alpha(Theme.gold, 0.10) : Theme.surface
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
