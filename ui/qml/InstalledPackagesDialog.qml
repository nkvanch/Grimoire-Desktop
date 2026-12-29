import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Installed-package management (G17, PACK-MGMT-001, CONTENT-REMOVE-001) -- core/storage/HomebrewLibrary.h's InstalledPackage and
// core/app/PackManagement.h. Lists what arrived together as one imported pack and lets it be switched off and on (its records
// stay stored), checked, or removed. Removing shows, before anything is deleted, what is removed, what stays because another
// package carries it too, and which characters and campaigns can no longer find what; after any change the same is reported as it
// turned out. A character or campaign is never changed by any of it: it keeps what it holds, and the sheet names what is missing.
// No per-item drill-down and no re-seeded "export this pack again" here (disclosed in the G17 plan).
C.Popup {
    id: installedDialog
    property var homebrew
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 560
    height: Math.min(560, (C.Overlay.overlay ? C.Overlay.overlay.height : 560) - 40)
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside

    property var packages: []
    property var pendingPackage: null   // the row a Remove tap is confirming, or null
    property var pendingPreview: ({ deleted: 0, hidden: 0, restored: 0, affected: [] })
    property string reportTitle: ""    // a result being shown (after a change, or a check), instead of the list
    property var reportLines: []

    function reload() {
        packages = installedDialog.homebrew ? installedDialog.homebrew.installedPackages() : []
    }
    function openDialog() {
        pendingPackage = null
        reportTitle = ""
        reload()
        open()
    }
    function show(title, lines) {
        reportTitle = title
        reportLines = lines
    }
    // "Ana can no longer find: spell “Spark”, item “Blade”" for each character or campaign affected
    function affectedLines(affected) {
        const lines = []
        for (let i = 0; i < affected.length; i++)
            lines.push(affected[i].name + " (" + affected[i].kind + ") can no longer find: " + affected[i].items.join(", "))
        return lines
    }
    function askRemove(row) {
        pendingPackage = row
        pendingPreview = installedDialog.homebrew.packageChangePreview(row.id, "remove")
    }
    function confirmRemove() {
        if (!installedDialog.pendingPackage) return
        const name = installedDialog.pendingPackage.name
        const r = installedDialog.homebrew.removePackage(installedDialog.pendingPackage.id)
        pendingPackage = null
        reload()
        if (!r.ok) { show("Not removed", [r.error]); return }
        let lines = [r.removed + " record" + (r.removed === 1 ? "" : "s") + " removed."]
        if (r.kept > 0) lines.push(r.kept + " kept, because another installed package carries them too.")
        const who = affectedLines(r.affected)
        lines = lines.concat(who.length > 0 ? who : ["No saved character or campaign used any of it."])
        lines.push("No character or campaign was changed. Installing the package again brings the content back.")
        show("Removed " + name, lines)
    }
    function switchPackage(row) {
        const r = installedDialog.homebrew.setPackageDisabled(row.id, !row.disabled)
        reload()
        if (!r.ok) { show("Not changed", [r.error]); return }
        let lines = row.disabled ? ["Switched on. Its content is offered again, and a sheet that was missing it finds it."]
                                 : ["Switched off. Its content is kept, and is not offered while the package is off."]
        if (!row.disabled) {
            const who = affectedLines(r.affected)
            lines = lines.concat(who.length > 0 ? who : ["No saved character or campaign used any of it."])
        }
        show((row.disabled ? "Switched on " : "Switched off ") + row.name, lines)
    }
    function checkRow(row) {
        const issues = installedDialog.homebrew.checkPackage(row.id)
        const lines = []
        for (let i = 0; i < issues.length; i++)
            lines.push((issues[i].severity === "error" ? "Problem: " : "Note: ") + issues[i].name + " (" + issues[i].type + "): " + issues[i].message)
        if (lines.length === 0) lines.push("Nothing wrong found: every record is there, passes the checks, and has what it needs.")
        show("Check: " + row.name, lines)
    }
    function formatDate(seconds) {
        return new Date(seconds * 1000).toLocaleDateString()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        spacing: Theme.space5

        // ── the list ──
        ColumnLayout {
            objectName: "packageList"
            visible: !installedDialog.pendingPackage && installedDialog.reportTitle === ""
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.space4
            Text { textFormat: Text.PlainText; text: "Installed packages"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold }
            Label {
                text: "What arrived together, last import first. A package can be switched off and on; removing one removes the records only it brought in."
                color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; Layout.fillWidth: true
            }
            C.ScrollView {
                id: scroll1
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                ColumnLayout {
                    width: scroll1.availableWidth
                    spacing: Theme.space3
                    Repeater {
                        model: installedDialog.packages
                        delegate: Rectangle {
                            id: pkgRow
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: content.implicitHeight + 20
                            radius: Theme.radiusLg
                            color: Theme.surface
                            border.color: Theme.border
                            RowLayout {
                                id: content
                                anchors.fill: parent
                                anchors.margins: Theme.space5
                                spacing: Theme.space5
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.space1
                                    Text { textFormat: Text.PlainText; text: pkgRow.modelData.name + (pkgRow.modelData.disabled ? "  (switched off)" : ""); color: pkgRow.modelData.disabled ? Theme.dim : Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.DemiBold; elide: Text.ElideRight; Layout.fillWidth: true }
                                    Label {
                                        text: [pkgRow.modelData.version, pkgRow.modelData.author].filter(s => s && s.length > 0).join(" · ")
                                              + (pkgRow.modelData.version || pkgRow.modelData.author ? " · " : "") + installedDialog.formatDate(pkgRow.modelData.importedAt)
                                        color: Theme.dim; font.pixelSize: Theme.fontLabel
                                    }
                                    Label { text: pkgRow.modelData.composition + " (" + pkgRow.modelData.itemCount + " total)"; color: Theme.muted; font.pixelSize: Theme.fontLabel }
                                }
                                PushButton { objectName: "switchPackage"; text: pkgRow.modelData.disabled ? "Switch on" : "Switch off"; onClicked: installedDialog.switchPackage(pkgRow.modelData) }
                                PushButton { objectName: "checkPackage"; text: "Check"; onClicked: installedDialog.checkRow(pkgRow.modelData) }
                                PushButton { objectName: "removePackage"; text: "Remove…"; onClicked: installedDialog.askRemove(pkgRow.modelData) }
                            }
                        }
                    }
                    Label { visible: installedDialog.packages.length === 0; text: "Nothing has been imported yet."; color: Theme.dim; font.pixelSize: Theme.fontBody }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                PushButton { text: "Close"; onClicked: installedDialog.close() }
            }
        }

        // ── a result: after a change, or a check ──
        ColumnLayout {
            objectName: "packageReport"
            visible: installedDialog.reportTitle !== ""
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.space5
            Text { textFormat: Text.PlainText; text: installedDialog.reportTitle; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold; wrapMode: Text.Wrap; Layout.fillWidth: true }
            C.ScrollView {
                id: scroll2
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                ColumnLayout {
                    width: scroll2.availableWidth
                    spacing: Theme.space3
                    LongList { id: report; all: installedDialog.reportLines }
                    Repeater {
                        model: report.rows
                        delegate: Label { objectName: "reportLine"; required property var modelData; text: modelData; color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; Layout.fillWidth: true }
                    }
                    LongListMore { list: report }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                PushButton { objectName: "reportBack"; text: "Back"; onClicked: installedDialog.reportTitle = "" }
            }
        }

        // ── confirm removal ──
        ColumnLayout {
            visible: !!installedDialog.pendingPackage
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.space5
            Text {
                textFormat: Text.PlainText
                text: "Remove " + (installedDialog.pendingPackage ? installedDialog.pendingPackage.name : "") + "?"
                color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold
                wrapMode: Text.Wrap; Layout.fillWidth: true
            }
            Label {
                objectName: "removeSummary"
                text: "This removes " + installedDialog.pendingPreview.deleted + " record" + (installedDialog.pendingPreview.deleted === 1 ? "" : "s")
                      + " from your homebrew. This can't be undone. A record another installed package carries too stays. No character or campaign is changed: "
                      + "each keeps what it holds, and the sheet says what it can no longer find."
                color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; Layout.fillWidth: true
            }
            Label {
                objectName: "removeAffected"
                visible: installedDialog.pendingPreview.affected.length > 0
                text: installedDialog.affectedLines(installedDialog.pendingPreview.affected).join("\n")
                color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; Layout.fillWidth: true
            }
            Item { Layout.fillHeight: true }
            RowLayout {
                Layout.fillWidth: true
                PushButton { text: "Back"; onClicked: installedDialog.pendingPackage = null }
                Item { Layout.fillWidth: true }
                PushButton {
                    text: "Remove"
                    background: Rectangle { radius: Theme.radiusLg; color: Theme.red }
                    contentItem: Text { textFormat: Text.PlainText; text: parent.text; color: Theme.redInk; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.Medium; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: installedDialog.confirmRemove()
                }
            }
        }
    }
}
