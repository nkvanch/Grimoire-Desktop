import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// 2024 Weapon Mastery (C27): shows which weapon kinds the character has mastered and what each one's mastery
// property does, and lets the player change the picks (the rules let you swap one after each Long Rest; this app
// doesn't track rests for this, so the choice stays the player's to honor, same as every other rider shown as
// text rather than auto-applied). Renders nothing for a character whose class grants no Weapon Mastery. Shared by
// BuilderPage's creation step and CharacterSheet's status card -- src/components/sheet/WeaponMasteryPanel.tsx.
Card {
    id: root
    property var character
    readonly property var mastery: character ? character.play.weaponMastery : ({ capacity: 0, mastered: [], eligible: [] })
    visible: mastery.capacity > 0
    Layout.fillWidth: true
    implicitHeight: visible ? column.implicitHeight + 32 : 0

    property var draftPicks: []
    function begin() {
        const picks = []
        for (const m of root.mastery.mastered) picks.push(m.id)
        draftPicks = picks
        dialog.open()
    }
    function toggle(id) {
        const i = draftPicks.indexOf(id)
        if (i >= 0) {
            const next = draftPicks.slice()
            next.splice(i, 1)
            draftPicks = next
        } else if (draftPicks.length < mastery.capacity) {
            draftPicks = draftPicks.concat([id])
        }
    }
    function save() {
        character.play.setWeaponMasteryPicks(draftPicks)
        dialog.close()
    }
    function cap(word) { return word.length > 0 ? word.charAt(0).toUpperCase() + word.slice(1) : word }

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.space8
        spacing: Theme.space4

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space5
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Label { text: "Weapon mastery"; color: Theme.gold; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                Text { textFormat: Text.PlainText; text: root.mastery.mastered.length + " of " + root.mastery.capacity + " weapon kinds mastered"; color: Theme.text; font.pixelSize: Theme.fontBodyLarge }
            }
            PushButton {
                text: root.mastery.mastered.length < root.mastery.capacity ? "Choose" : "Change"
                implicitHeight: 26
                onClicked: root.begin()
            }
        }
        Repeater {
            model: root.mastery.mastered
            delegate: ColumnLayout {
                required property var modelData
                Layout.fillWidth: true
                spacing: Theme.space1
                Text {
                    textFormat: Text.PlainText
                    text: modelData.name + " · " + root.cap(modelData.mastery)
                    color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.DemiBold
                }
                Label {
                    Layout.fillWidth: true
                    text: modelData.masteryText
                    color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
            }
        }
        Label {
            visible: root.mastery.mastered.length === 0
            text: "Pick the weapons whose mastery property you can use."
            color: Theme.dim; font.pixelSize: Theme.fontBody
        }
    }

    C.Popup {
        id: dialog
        modal: true
        focus: true
        parent: C.Overlay.overlay
        anchors.centerIn: parent
        width: 420
        height: 480
        padding: Theme.space10
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space6
            Text { textFormat: Text.PlainText; text: "Weapon Mastery"; color: Theme.gold; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
            Label {
                Layout.fillWidth: true
                text: "Choose up to " + root.mastery.capacity + ". After a Long Rest you may change one of them. (" +
                      root.draftPicks.length + "/" + root.mastery.capacity + ")"
                color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: Theme.space3
                C.ScrollBar.vertical: C.ScrollBar {}
                model: root.mastery.eligible
                delegate: Rectangle {
                    id: pickRow
                    required property var modelData
                    readonly property bool on: root.draftPicks.indexOf(modelData.id) >= 0
                    width: ListView.view.width
                    height: 40
                    radius: Theme.radiusLg
                    color: on ? Qt.rgba(Theme.gold.r, Theme.gold.g, Theme.gold.b, 0.15) : Theme.surface
                    border.color: on ? Theme.gold : Theme.border
                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.space4
                        Text { textFormat: Text.PlainText; text: (pickRow.on ? "☑  " : "☐  ") + pickRow.modelData.name; color: Theme.text; Layout.fillWidth: true }
                        Text { textFormat: Text.PlainText; text: root.cap(pickRow.modelData.mastery); color: Theme.dim; font.pixelSize: Theme.fontBody }
                    }
                    Tappable { anchors.fill: parent; name: pickRow.modelData.name; checkable: true; checked: pickRow.on; onClicked: root.toggle(pickRow.modelData.id) }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: dialog.close() }
                PushButton { Layout.fillWidth: true; text: "Save"; primary: true; onClicked: root.save() }
            }
        }
    }
}
