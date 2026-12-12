import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// What is wrong with the character against the content installed now (core/ruleset/dnd5e/rules/CharacterDiagnostics); read-only.
C.Popup {
    id: diagnosticsDialog
    objectName: "diagnosticsDialog"
    // what it uses from the page it sits in
    property var character
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 520
    height: Math.min(implicitHeight, C.Overlay.overlay.height - 60)
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
    contentItem: ColumnLayout {
        spacing: Theme.space5
        Text { textFormat: Text.PlainText; text: "Diagnostics"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
        Label { visible: character.versions.issues.length === 0; text: "No issues found. This character opens cleanly."; color: Theme.dim; Layout.fillWidth: true; wrapMode: Text.Wrap }
        C.ScrollView {
            id: issuesScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: issuesColumn.implicitHeight
            contentWidth: availableWidth
            clip: true
            ColumnLayout {
                id: issuesColumn
                width: issuesScroll.availableWidth
                spacing: Theme.space5
                Repeater {
                    model: character.versions.issues
                    delegate: ColumnLayout {
                        id: issue
                        required property var modelData
                        objectName: "issue_" + modelData.code
                        Layout.fillWidth: true
                        spacing: Theme.space1
                        Label {
                            Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText
                            text: (issue.modelData.severity === "error" ? "Error: " : issue.modelData.severity === "warning" ? "Warning: " : "Note: ") + issue.modelData.message
                            color: issue.modelData.severity === "error" ? Theme.red : Theme.text; font.pixelSize: Theme.fontBodyLarge
                        }
                        Label { visible: issue.modelData.suggestedFix.length > 0; text: issue.modelData.suggestedFix; Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText; color: Theme.dim; font.pixelSize: Theme.fontBody }
                    }
                }
            }
        }
        PushButton { text: "Close"; Layout.fillWidth: true; onClicked: diagnosticsDialog.close() }
    }
}
