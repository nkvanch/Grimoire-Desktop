import QtQuick
import QtQuick.Layouts
import Grimoire

// What the sheet has to say about the character itself, under the header: house rules gone, versions that differ, missing content, table reminders.
Item {
    id: noticeArea
    objectName: "noticeArea"
    // what it uses from the page it sits in
    property var character
    property var previewDialog
    property var speciesPicksDialog
    property var root
    height: noticeBar.implicitHeight > 0 ? noticeBar.implicitHeight + 16 : 0
    ColumnLayout {
        id: noticeBar
        anchors.top: parent.top
        anchors.topMargin: Theme.space4
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(parent.width - 56, root.contentMax)
        spacing: Theme.space2
        // the house rules this character names are gone or for another game: said, not silently replaced by the book's (MIG-022)
        Label {
            objectName: "ruleProfileWarning"
            visible: character.loaded && character.rules.ruleProfileWarning.length > 0
            text: "Rules: " + character.rules.ruleProfileWarning
            color: Theme.gold
            font.pixelSize: Theme.fontBody
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        // what this character was resolved with differs from what is installed now: told, and nothing is changed (ADR-005)
        Label {
            objectName: "versionNotice"
            visible: character.loaded && character.versions.versionNotice.length > 0
            text: "Versions: " + character.versions.versionNotice
            color: Theme.gold
            font.pixelSize: Theme.fontBody
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        // the upgrade: what differs and what would change on the sheet, then the person's approval; undo is the way back (ADR-005)
        PushButton {
            objectName: "reviewVersions"
            visible: character.loaded && character.versions.versionNotice.length > 0
            text: "Review…"
            implicitHeight: 26
            onClicked: {
                const p = character.versions.upgradePreview()
                previewDialog.openFor("Use the installed versions", p.effects, () => { character.versions.pinToInstalled() }, p.differences, p.canApprove ? "" : p.refusal)
            }
        }
        // content this character was pinned to that cannot be had exactly: the automatic steps that read it are off, and what is shown for it is the
        // installed version, for inspection only (ADR-005, VER-001)
        Label {
            objectName: "unavailableContent"
            visible: character.loaded && character.versions.unavailableContent.length > 0
            text: character.versions.unavailableContentText
            color: Theme.gold
            font.pixelSize: Theme.fontBody
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        // tools, languages and picks the background gives now, for a character made before it did: taken or left out, never added by itself
        Label {
            objectName: "backgroundMisses"
            visible: character.loaded && character.progression.backgroundMisses.length > 0
            text: "Your background also gives: " + (character.loaded ? character.progression.backgroundMisses.join(", ") : "") + ". This character was made before the app gave them."
            color: Theme.gold
            font.pixelSize: Theme.fontBody
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        Row {
            visible: character.loaded && character.progression.backgroundMisses.length > 0
            spacing: Theme.space2
            PushButton {
                objectName: "takeBackgroundMisses"
                text: "Add them"
                implicitHeight: 26
                onClicked: character.progression.answerBackgroundMisses(true)
            }
            PushButton {
                objectName: "declineBackgroundMisses"
                text: "No, thanks"
                implicitHeight: 26
                onClicked: character.progression.answerBackgroundMisses(false)
            }
        }
        // what the species lets the player choose, for a character made before the app asked: chosen now or left out, never picked by itself
        Label {
            objectName: "speciesMisses"
            readonly property var asks: character.loaded ? character.progression.speciesMisses : ({})
            readonly property var prompts: [asks.ancestry, asks.raises].filter(a => !!a).map(a => a.prompt)
            visible: prompts.length > 0
            text: "Your species also lets you choose. " + prompts.join(" ") + " This character was made before the app asked."
            color: Theme.gold
            font.pixelSize: Theme.fontBody
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        Row {
            visible: character.loaded && Object.keys(character.progression.speciesMisses).length > 0
            spacing: Theme.space2
            PushButton {
                objectName: "takeSpeciesMisses"
                text: "Choose…"
                implicitHeight: 26
                onClicked: noticeArea.speciesPicksDialog.openDialog()
            }
            PushButton {
                objectName: "declineSpeciesMisses"
                text: "No, thanks"
                implicitHeight: 26
                onClicked: character.progression.declineSpeciesMisses()
            }
        }
        // the table's own notes (reminder-only rules): told here, since the app resolves no attacks and counts no actions
        Repeater {
            model: character.loaded ? character.rules.tableReminders : []
            delegate: Label {
                required property string modelData
                objectName: "tableReminder"
                text: "Table rule: " + modelData
                color: Theme.muted
                font.pixelSize: Theme.fontBody
            }
        }
    }
}
