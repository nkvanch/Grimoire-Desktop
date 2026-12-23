import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder form's basics, for every kind: name, source, description and picture.
ColumnLayout {
    id: basicsSection
    // what it uses from the page it sits in
    property var homebrew
    property var page
    // its parts the page reaches
    property alias basicsAnchor: basicsAnchor
    visible: page.currentStepItem === basicsAnchor
    spacing: Theme.space6
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.space10
        FieldText { id: basicsAnchor; Layout.fillWidth: true; label: "Name *"; text: page.draft.name || ""; onEdited: v => page.setField("name", v) }
    }
    DraftPicture { homebrew: basicsSection.homebrew; page: basicsSection.page; visible: page.prominentPicture }
    // the Game/Ruleset registry picker (H02): a homebrew record's ruleset is a metadata TAG, not
    // an engine claim -- see the `rulesets`/`games` property comments above
    ColumnLayout {
        Layout.fillWidth: true
        spacing: Theme.space3
        Label {
            visible: !page.rulesetKnown(page.draft.rulesetId)
            Layout.fillWidth: true
            text: "This content's ruleset (\"" + page.draft.rulesetId + "\") isn't in the registry — preserved as-is. Pick a new one below to replace it, or leave it alone to keep editing in degraded mode."
            color: Theme.gold; font.pixelSize: Theme.fontLabel; font.italic: true; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        Label { text: "Game"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            Layout.fillWidth: true
            pills: true
            options: page.games
            value: page.rulesetGameId
            onPicked: id => page.pickGame(id)
        }
        Label { text: "Ruleset"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Chips {
            Layout.fillWidth: true
            pills: true
            options: [{ id: "", label: "Generic / Untagged" }].concat(page.rulesets.filter(r => r.gameId === page.rulesetGameId))
            value: page.draft.rulesetId || ""
            onPicked: id => page.setField("rulesetId", id)
        }
    }
    ColumnLayout {
        id: photoBlock
        visible: !page.prominentPicture
        Layout.fillWidth: true
        spacing: Theme.space4
        property bool open: false
        readonly property string chosenText: (page.draft.imageUri || "").indexOf("data:image/") === 0 ? " (one chosen)" : " (optional)"
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 36
            radius: Theme.radiusLg
            color: Theme.surface
            border.color: photoBlock.open ? Theme.gold : Theme.border
            Label {
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.leftMargin: Theme.space6
                text: (photoBlock.open ? "\u25BE " : "\u25B8 ") + "Photo" + photoBlock.chosenText
                color: photoBlock.open ? Theme.gold : Theme.muted
            }
            Tappable { objectName: "photoSection"; anchors.fill: parent; name: "Photo" + photoBlock.chosenText; checkable: true; checked: photoBlock.open; onClicked: photoBlock.open = !photoBlock.open }
        }
        DraftPicture { homebrew: basicsSection.homebrew; page: basicsSection.page; visible: photoBlock.open }
    }
}
