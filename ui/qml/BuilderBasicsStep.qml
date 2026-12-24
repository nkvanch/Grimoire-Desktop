import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder's first step: the character's name, the rules it is built under, and the campaign it is made for.
ColumnLayout {
    // what it uses from the page it sits in
    property var builder
    visible: builder.stepId === "basics"
    spacing: Theme.space9
    // a field keeps what is typed in it; the names the flow sets itself (a start, a resumed character) are put in for it
    Connections {
        target: builder
        function onNamesReset() {
            nameField.text = builder.charName
            campaignNameField.text = builder.newCampaignName
        }
    }
    FieldText {
        id: nameField
        Layout.fillWidth: true
        Layout.maximumWidth: 560
        label: "Name"
        placeholder: "What is the character called?"
        onEdited: (value) => { builder.charName = value }
    }
    // the level the character starts at, where it is easy to find (it is the same level the Class step shows)
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space5
        Label { text: "Starting level"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        PushButton { objectName: "basicsLevelMinus"; text: "−"; implicitWidth: 32; implicitHeight: 28; onClicked: builder.level = Math.max(1, builder.level - 1) }
        Text { textFormat: Text.PlainText; objectName: "basicsLevel"; text: builder.level; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleSmall; Layout.preferredWidth: 26; horizontalAlignment: Text.AlignHCenter }
        PushButton { objectName: "basicsLevelPlus"; text: "+"; implicitWidth: 32; implicitHeight: 28; onClicked: builder.level = Math.min(20 - builder.extraLevels, builder.level + 1) }
        Label { text: builder.level > 1 ? "A character who starts above the first level takes every level now." : "A new character starts at the first level."; color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
    }
    // the campaign this character is for, if it is for one: it joins that party when it is made
    ColumnLayout {
        Layout.fillWidth: true
        spacing: Theme.space4
        Label { text: "Campaign (optional)"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            objectName: "campaignChips"
            Layout.fillWidth: true
            pills: true
            options: builder.campaignOptions
            value: builder.newCampaignMode ? "__new" : builder.campaignId
            onPicked: (id) => {
                builder.newCampaignMode = id === "__new"
                builder.campaignId = id === "__new" ? "" : id
                if (id !== "__new") { builder.newCampaignName = ""; campaignNameField.text = "" }
            }
        }
        FieldText {
            id: campaignNameField
            objectName: "newCampaignField"
            visible: builder.newCampaignMode
            Layout.fillWidth: true
            Layout.maximumWidth: 560
            label: "Campaign name"
            placeholder: "What is the campaign called?"
            onEdited: (value) => { builder.newCampaignName = value }
        }
    }
    ColumnLayout {
        visible: builder.rulesets.length > 0
        Layout.fillWidth: true
        spacing: Theme.space4
        Label { text: "Rules"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        GridLayout {
            Layout.fillWidth: true
            columns: width > 440 ? 2 : 1
            columnSpacing: Theme.space6
            rowSpacing: Theme.space6
            Repeater {
                model: builder.rulesets
                delegate: ChoiceCard {
                    required property var modelData
                    Layout.fillWidth: true
                    title: modelData.label
                    detail: modelData.description
                    tint: Theme.accent(modelData.accent)
                    on: builder.rulesetId === modelData.id
                    onPicked: builder.loadRuleset(modelData.id)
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
