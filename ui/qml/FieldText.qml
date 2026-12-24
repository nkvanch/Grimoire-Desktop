import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C

// A labelled text field. `edited` is emitted only for what the person types.
ColumnLayout {
    id: root
    property string label: ""
    property string text: ""
    property string placeholder: ""
    property bool multiline: false
    property int areaHeight: 110        // of a multiline one
    signal edited(string value)
    spacing: Theme.space3

    Label {
        visible: root.label.length > 0
        Layout.fillWidth: true
        text: root.label
        color: Theme.muted
        font.pixelSize: Theme.fontBody
        font.weight: Font.DemiBold
    }

    FieldInput {
        id: field
        visible: !root.multiline
        Layout.fillWidth: true
        Layout.preferredHeight: 38
        leftPadding: Theme.space6
        rightPadding: Theme.space6
        placeholderText: root.placeholder
        placeholderTextColor: Theme.dim
        color: Theme.text
        font.pixelSize: Theme.fontEmphasis
        font.family: Theme.fontUi
        selectByMouse: true
        verticalAlignment: TextInput.AlignVCenter
        background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: parent.activeFocus ? Theme.gold : Theme.border }
        onTextEdited: root.edited(text)
    }
    // A plain `text: root.text` binding here would be a destructively-controlled input: whenever `root.text`
    // changes for ANY reason (including a slow upstream recompute racing this field's own keystroke -- see
    // HomebrewPage.qml's `preview` property, which recompiles the whole draft on every edit), QML reasserts
    // `text:` and stomps whatever the widget currently shows, discarding an in-progress, not-yet-committed
    // keystroke. On a small draft the recompute finishes inside one frame and nothing visible breaks; on a
    // larger one (a multi-level subclass, an item's rider) it doesn't, and exactly one typed character survives
    // before the next render reverts the rest -- confirmed root cause of the resource-id/rider-field truncation
    // bug. The fix: only resync from `root.text` while this field does NOT have focus, so a value this field
    // itself just pushed upstream can never be reflected back in to clobber live typing. restoreMode: RestoreNone
    // is required here -- the TextField's `text` has no OTHER declarative binding left on it (that's the whole
    // point), so Qt's default restoreMode (RestoreBinding, falling back to restoring the property's pre-binding
    // default) would reset `text` to empty the instant this Binding deactivates on focus-in, which is exactly the
    // data loss this fix exists to prevent. RestoreNone leaves the field exactly as the user left it instead.
    Binding { target: field; property: "text"; value: root.text; when: !field.activeFocus; restoreMode: Binding.RestoreNone }

    Rectangle {
        visible: root.multiline
        Layout.fillWidth: true
        Layout.preferredHeight: root.areaHeight
        color: Theme.field
        radius: Theme.radiusLg
        border.color: area.activeFocus ? Theme.gold : Theme.border
        C.ScrollView {
            anchors.fill: parent
            anchors.margins: Theme.space1
            FieldArea {
                id: area
                placeholderText: root.placeholder
                placeholderTextColor: Theme.dim
                color: Theme.text
                font.pixelSize: Theme.fontEmphasis
                font.family: Theme.fontUi
                leftPadding: Theme.space5
                topPadding: Theme.space4
                wrapMode: TextEdit.Wrap
                selectByMouse: true
                background: null
                onTextChanged: if (activeFocus) root.edited(text)
            }
        }
    }
    // Same focus-guarded resync as the single-line TextField above, same reason and same restoreMode fix.
    Binding { target: area; property: "text"; value: root.text; when: !area.activeFocus; restoreMode: Binding.RestoreNone }
}
