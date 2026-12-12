import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Another tool (D9): a feature added by hand, as on the sheet.
C.Popup {
    id: extraToolDialog
    // what it uses from the page it sits in
    property var builder
    // its parts the page reaches
    property alias extraToolField: extraToolField
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 420
    padding: Theme.space11
    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
    contentItem: ColumnLayout {
        spacing: Theme.space6
        Text { textFormat: Text.PlainText; text: "Add another tool"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
        FieldInput {
            id: extraToolField
            objectName: "extraToolName"
            Layout.fillWidth: true
            implicitHeight: 36
            leftPadding: Theme.space5
            placeholderText: "e.g. Thieves' tools"
            placeholderTextColor: Theme.dim
            color: Theme.text
            font.pixelSize: Theme.fontEmphasis; font.family: Theme.fontUi
            background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: extraToolField.activeFocus ? Theme.gold : Theme.border }
            onAccepted: extraToolSave.clicked()
        }
        Label { visible: builder.extraError.length > 0; Layout.fillWidth: true; text: builder.extraError; textFormat: Text.PlainText; color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: extraToolDialog.close() }
            PushButton {
                id: extraToolSave
                objectName: "extraToolSave"
                Layout.fillWidth: true; primary: true; text: "Add"
                // a tool already added by hand is not added again (the skill list leaves out skills the character has)
                readonly property bool alreadyThere: builder.character.edits.customFeatures.some(f => f.name.toLowerCase() === ("Extra tool: " + extraToolField.text.trim()).toLowerCase())
                enabled: extraToolField.text.trim().length > 0 && !alreadyThere
                onClicked: {
                    const name = extraToolField.text.trim()
                    const t = builder.character.edits.newCustomTrait()
                    t.name = "Extra tool: " + name
                    t.effectKind = "tool_proficiency"
                    t.toolName = name
                    if (builder.addExtra(t)) extraToolDialog.close()
                }
            }
        }
    }
}
