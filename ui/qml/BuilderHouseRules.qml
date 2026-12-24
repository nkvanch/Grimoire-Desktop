import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder's house rules, on the first step when any are saved: the character is built under them (point buy, hit points, ability score rules).
ColumnLayout {
    // what it uses from the page it sits in
    property var builderRules
    property var builder
    visible: builder.stepId === "basics"
    spacing: Theme.space4
    RowLayout {
        Layout.fillWidth: true
        Label { text: "House rules"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.fillWidth: true }
        PushButton {
            objectName: "createRuleset"
            text: "Create homebrew ruleset"
            implicitHeight: 28
            onClicked: { builderRules.open(); builderRules.openNew(builder.rulesetId) }
        }
    }
    // each set as a card that says what it changes, so the choice can be made without opening the editor
    GridLayout {
        objectName: "ruleProfileChips"
        visible: builder.customProfiles.length > 0
        Layout.fillWidth: true
        columns: width > 440 ? 2 : 1
        columnSpacing: Theme.space6
        rowSpacing: Theme.space6
        Repeater {
            model: [{ id: "", name: "As written", summary: "The rules as the book has them" }].concat(builder.customProfiles)
            delegate: ChoiceCard {
                required property var modelData
                Layout.fillWidth: true
                title: modelData.name
                detail: modelData.summary
                tint: Theme.rules
                on: builder.ruleProfileId === modelData.id
                onPicked: builder.ruleProfileId = modelData.id
            }
        }
    }
    Label {
        Layout.fillWidth: true
        text: "A saved set of house rules decides the point buy budget, how hit points are taken and what an ability score improvement offers."
        color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
    }
}
