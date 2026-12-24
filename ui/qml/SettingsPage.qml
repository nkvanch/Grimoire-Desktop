import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import QtQuick.Dialogs
import Grimoire

// Settings (D4; the phone's app/settings.tsx): the phone's Game rules, Data and About, plus the desktop's live play protection and the welcome.
// Each setting is kept where it already lives (the rule profiles in the character store, the protection options in the room services).
Rectangle {
    id: page
    objectName: "settingsPage"
    color: Theme.bg
    property var character            // CharacterViewModel: the rule profiles, the kept characters
    property var campaigns            // CampaignViewModel
    signal aboutRequested()
    signal welcomeRequested()

    // backup and restore (D3): what the file dialogs call
    property var restorePreview: ({})
    property string backupNote: ""
    function backupTo(url) { const why = backup.exportTo(url); backupNote = why.length > 0 ? why : backup.message }
    function reviewRestore(url) {
        const r = backup.review(url)
        if (!r.ok) { backupNote = r.error; return }
        restorePreview = r
        replaceChoice = "replace"
        characterChoices = ({})
        restoreDialog.open()
    }
    property string replaceChoice: "replace"
    // for a character already here, by its id: "replace" (the default) or "copy" (kept beside it as a second character; decision 7)
    property var characterChoices: ({})
    function chooseFor(id, choice) { const next = Object.assign({}, characterChoices); next[id] = choice; characterChoices = next }

    BackupViewModel { id: backup; character: page.character; campaigns: page.campaigns }
    FileDialog {
        id: saveDialog
        title: "Back up everything"
        fileMode: FileDialog.SaveFile
        nameFilters: ["Grimoire backup (*.grimoire-pack)"]
        defaultSuffix: "grimoire-pack"
        onAccepted: page.backupTo(selectedFile)
    }
    FileDialog {
        id: openDialog
        title: "Restore from a backup"
        nameFilters: ["Grimoire backup (*.grimoire-pack)", "All files (*)"]
        onAccepted: page.reviewRestore(selectedFile)
    }

    C.Popup {
        id: restoreDialog
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 520
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape
        onClosed: if (page.restorePreview.ok) backup.cancel()
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            objectName: "restoreReview"
            spacing: Theme.space5
            readonly property var r: page.restorePreview
            Text { textFormat: Text.PlainText; text: "Restore from a backup"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
            SectionTitle { text: "Characters" }
            ColumnLayout {
                objectName: "restoreCharacters"
                readonly property string summary: (parent.r.characters || []).map(c => c.name + ":" + c.status).join("|")   // for tests
                Layout.fillWidth: true
                spacing: Theme.space1
                Label { visible: (parent.parent.r.characters || []).length === 0; text: "None"; color: Theme.muted; font.pixelSize: Theme.fontBodyLarge }
                Repeater {
                    model: page.restorePreview.characters || []
                    delegate: ColumnLayout {
                        id: restoreRow
                        required property var modelData
                        readonly property bool copying: page.characterChoices[modelData.id] === "copy"
                        Layout.fillWidth: true
                        spacing: Theme.space1
                        Text {
                            Layout.fillWidth: true
                            text: restoreRow.modelData.name + "  \u2014  " + (restoreRow.modelData.status === "new" ? "new"
                                                                       : restoreRow.copying ? "added beside the one here, as a second character"
                                                                       : restoreRow.modelData.status === "replaces" ? "replaces the one here"
                                                                       : "replaces one changed after this backup")
                            textFormat: Text.PlainText
                            color: restoreRow.modelData.status === "replaces_newer" && !restoreRow.copying ? Theme.red : Theme.text
                            font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap
                        }
                        // already here: replaced, or added as a copy (decision 7)
                        Chips {
                            objectName: "restoreChoice_" + restoreRow.modelData.id
                            visible: restoreRow.modelData.status !== "new"
                            options: [{ id: "replace", label: "Replace" }, { id: "copy", label: "Add a copy" }]
                            value: restoreRow.copying ? "copy" : "replace"
                            onPicked: id => page.chooseFor(restoreRow.modelData.id, id)
                        }
                    }
                }
                Repeater {
                    model: page.restorePreview.characterProblems || []
                    delegate: Text { required property string modelData; Layout.fillWidth: true; text: "Cannot be read: " + modelData; textFormat: Text.PlainText; color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap }
                }
            }
            Label {
                visible: (page.restorePreview.pictureWarning || "").length > 0
                Layout.fillWidth: true
                text: page.restorePreview.pictureWarning || ""
                textFormat: Text.PlainText
                color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
            SectionTitle { text: "Homebrew" }
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                readonly property var h: page.restorePreview.homebrew || ({ records: 0, conflicts: 0, inUse: 0 })
                text: h.records + (h.records === 1 ? " record" : " records") + (h.conflicts > 0 ? ", " + h.conflicts + " already here in another form" : "")
                      + (h.inUse > 0 ? ". Replacing changes " + h.inUse + (h.inUse === 1 ? " record" : " records") + " your characters or saved fights use." : "")
                color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap
            }
            Chips {
                visible: (page.restorePreview.homebrew || {}).conflicts > 0
                options: [{ id: "replace", label: "Replace mine" }, { id: "keep", label: "Keep mine" }]
                value: page.replaceChoice
                onPicked: id => page.replaceChoice = id
            }
            Text {
                textFormat: Text.PlainText
                Layout.fillWidth: true
                text: "Campaigns: " + (page.restorePreview.campaigns || 0) + ".  House rules: " + (page.restorePreview.ruleProfiles || 0) + "."
                color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { objectName: "restoreCancel"; Layout.fillWidth: true; text: "Cancel"; onClicked: restoreDialog.close() }
                PushButton {
                    objectName: "restoreConfirm"
                    Layout.fillWidth: true
                    primary: true
                    text: "Restore"
                    enabled: page.restorePreview.ok === true
                    onClicked: {
                        const why = backup.restore(page.replaceChoice === "replace", page.characterChoices)
                        page.backupNote = why.length > 0 ? why : backup.message
                        page.restorePreview = ({})
                        restoreDialog.close()
                    }
                }
            }
        }
    }

    component Heading: SectionTitle { Layout.topMargin: Theme.space7 }
    component Note: Label { Layout.fillWidth: true; color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap }

    RuleProfileDialog { id: rules; character: page.character }

    C.ScrollView {
        id: scroll
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true
        C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

        ColumnLayout {
            width: Math.min(scroll.availableWidth - 48, 720)
            x: (scroll.availableWidth - width) / 2
            spacing: Theme.space5

            Item { Layout.preferredHeight: 18 }
            Text { textFormat: Text.PlainText; text: "Settings"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontDisplay; font.weight: Font.DemiBold }

            Heading { text: "Game rules" }
            Note { text: "House rules a table plays by: how scores are chosen, hit points, multiclassing, feats and more. A character or a campaign picks one." }
            PushButton { objectName: "settingsRules"; text: "House rules…"; onClicked: rules.openDialog() }

            Heading { text: "Data" }
            ColumnLayout {
                objectName: "settingsData"
                Layout.fillWidth: true
                spacing: Theme.space4
                Note { text: "One file with every kept character, your homebrew, campaigns and house rules. The phone app can restore it too, and this app a phone's." }
                RowLayout {
                    spacing: Theme.space4
                    PushButton {
                        objectName: "settingsBackup"
                        text: "Back up everything\u2026"
                        onClicked: {
                            saveDialog.selectedFile = "grimoire-backup-" + Qt.formatDate(new Date(), "yyyy-MM-dd") + ".grimoire-pack"
                            saveDialog.open()
                        }
                    }
                    PushButton { objectName: "settingsRestore"; text: "Restore from a backup\u2026"; onClicked: openDialog.open() }
                }
                Label { objectName: "settingsMessage"; visible: page.backupNote.length > 0; Layout.fillWidth: true; text: page.backupNote; textFormat: Text.PlainText; color: Theme.gold; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap }
                // the characters the last restore added (new ones and copies), taken away again; never one that was here before (decision 7)
                PushButton {
                    objectName: "deleteRestoredAdditions"
                    visible: backup.restoredAdditions > 0
                    text: "Delete what this restore added (" + backup.restoredAdditions + ")"
                    onClicked: { const why = backup.deleteRestoredAdditions(); page.backupNote = why.length > 0 ? why : backup.message }
                }
            }

            Heading { text: "Live play" }
            Toggle {
                objectName: "settingsOnlyProtected"
                Layout.fillWidth: true
                text: "Only join protected rooms"
                checked: RoomClientService.onlyProtected
                onToggled: RoomClientService.onlyProtected = !RoomClientService.onlyProtected
            }
            Toggle {
                objectName: "settingsRequireProtection"
                Layout.fillWidth: true
                text: "Only let in protected devices (older apps that cannot protect their connection are turned away)"
                enabled: !RoomService.running   // decided when the room is opened: an open room keeps what it was opened with
                checked: RoomService.requireProtection
                onToggled: RoomService.requireProtection = !RoomService.requireProtection
            }

            Heading { text: "Colours" }
            Chips {
                objectName: "settingsTheme"
                Layout.fillWidth: true
                Layout.maximumWidth: 520
                label: "Colours"
                options: [{ id: "system", label: "Same as the computer" }, { id: "light", label: "Light" }, { id: "dark", label: "Dark" }]
                value: appSettings.theme
                onPicked: id => appSettings.theme = id
            }
            Heading { text: "Welcome" }
            PushButton { objectName: "settingsShowWelcome"; text: "Show the welcome again"; onClicked: { appSettings.welcomeDone = false; page.welcomeRequested() } }

            Heading { text: "About" }
            PushButton { objectName: "settingsAbout"; text: "About & legal"; onClicked: page.aboutRequested() }
            Item { Layout.preferredHeight: 28 }
        }
    }
}
