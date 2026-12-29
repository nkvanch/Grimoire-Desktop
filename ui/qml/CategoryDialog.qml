import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C

// Defines a kind of content as data: a schema written as JSON (its fields, their kinds and limits). It is checked the same way an
// imported one is, and is refused while it cannot be used or would stop another category working. Once defined, the category
// appears on the Homebrew page with its own "New ..." card and form; no program change is involved.
WorkPopup {
    id: dialog
    property var homebrew
    property var errors: []
    property string text: ""
    typed: text
    signal defined(string id)

    objectName: "categoryDialog"
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 620
    height: Math.min(600, (C.Overlay.overlay ? C.Overlay.overlay.height : 600) - 40)
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape
    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    readonly property string example: JSON.stringify({
        id: "my.occupation", label: "Occupation", rulesetId: "my-game",
        fields: [
            { id: "name", label: "Name", kind: "text" },
            { id: "era", kind: "enum", constraints: { options: ["classic", "modern"] } },
            { id: "income", kind: "number", constraints: { integer: true, min: 0, optional: true } },
            { id: "skills", kind: "list", constraints: { itemKind: "text", entryLabel: "Skill", minItems: 1 } }
        ]
    }, null, 2)

    function openNew() { errors = []; text = ""; workStarts(); open() }
    function openFor(id) { errors = []; text = homebrew.categoryJson(id); workStarts(); open() }

    contentItem: ColumnLayout {
        spacing: Theme.space5
        Text { textFormat: Text.PlainText; text: "Define a category"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
        Label {
            Layout.fillWidth: true
            text: "A category is a kind of content described as data: an id, a label, and fields. Field kinds: text, number, boolean, enum, reference, reference_list, list, object, fixed_or_choice, expression, formula, opaque."
            color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: Theme.field
            radius: Theme.radiusLg
            border.color: area.activeFocus ? Theme.gold : Theme.border
            C.ScrollView {
                anchors.fill: parent
                anchors.margins: Theme.space1
                FieldArea {
                    id: area
                    objectName: "categoryJson"
                    color: Theme.text
                    font.pixelSize: Theme.fontBodyLarge
                    font.family: Theme.fontUi
                    leftPadding: Theme.space5
                    topPadding: Theme.space4
                    wrapMode: TextEdit.Wrap
                    selectByMouse: true
                    background: null
                    placeholderText: "{ \"id\": \"my.occupation\", \"label\": \"Occupation\", \"fields\": [ ... ] }"
                    placeholderTextColor: Theme.dim
                    onTextChanged: if (activeFocus) dialog.text = text
                }
            }
        }
        Binding { target: area; property: "text"; value: dialog.text; when: !area.activeFocus; restoreMode: Binding.RestoreNone }
        Repeater {
            model: dialog.errors
            delegate: Label {
                required property string modelData
                objectName: "categoryError"
                Layout.fillWidth: true
                text: modelData
                color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
        }
        RowLayout {
            Layout.fillWidth: true
            PushButton { objectName: "categoryExample"; text: "Insert an example"; onClicked: { dialog.text = dialog.example; dialog.errors = [] } }
            Item { Layout.fillWidth: true }
            PushButton { objectName: "categoryCancel"; text: "Cancel"; onClicked: dialog.close() }
            PushButton {
                objectName: "categoryDefine"
                text: "Define"
                primary: true
                enabled: dialog.text.trim().length > 0
                onClicked: {
                    const result = dialog.homebrew.defineCategory(dialog.text)
                    if (result.ok) { dialog.closeSaved(); dialog.defined(result.id) }
                    else dialog.errors = result.errors
                }
            }
        }
    }
}
