import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Another language (D9): a feature added by hand, as on the sheet.
C.Popup {
    id: extraLanguageDialog
    // what it uses from the page it sits in
    property var builder
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 560
    padding: Theme.space11
    property string language: ""
    property var choices: []
    function openDialog() {
        language = ""
        builder.extraError = ""
        choices = builder.character.edits.languagesToAdd().map(l => ({ id: l.id, label: l.name }))   // read once: the list does not change while it is open
        open()
    }
    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
    contentItem: ColumnLayout {
        spacing: Theme.space6
        Text { textFormat: Text.PlainText; text: "Add another language"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
        Label { visible: extraLanguageDialog.choices.length === 0; text: "The character speaks every language there is to pick."; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge }
        Chips {
            objectName: "extraLanguageChoice"
            Layout.fillWidth: true; pills: true
            options: extraLanguageDialog.choices
            value: extraLanguageDialog.language
            onPicked: id => extraLanguageDialog.language = id
        }
        Label { visible: builder.extraError.length > 0; Layout.fillWidth: true; text: builder.extraError; textFormat: Text.PlainText; color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: extraLanguageDialog.close() }
            PushButton {
                objectName: "extraLanguageSave"
                Layout.fillWidth: true; primary: true; text: "Add"
                enabled: extraLanguageDialog.language.length > 0
                onClicked: {
                    builder.extraError = builder.character.edits.addExtraLanguage(extraLanguageDialog.language)
                    if (builder.extraError.length === 0) { builder.extrasCleared = false; extraLanguageDialog.close() }
                }
            }
        }
    }
}
