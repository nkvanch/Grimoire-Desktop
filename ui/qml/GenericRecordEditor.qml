import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C

// The page for one record of a category the person defined as data: its identifier, the form its schema describes, and what is
// still wrong with it. It is the same for every category. Saving checks the record exactly as an import would and refuses while
// anything is an error; whatever the schema does not list is kept as it was.
ColumnLayout {
    id: editor
    property var form: null
    signal closed(string notice)
    property var saveErrors: []
    spacing: 0
    objectName: "genericEditor"

    function leave(notice) {
        saveErrors = []
        form.close()
        closed(notice)
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 76
        color: "transparent"
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.space14
            anchors.rightMargin: Theme.space14
            spacing: Theme.space6
            ColumnLayout {
                spacing: 0
                Text {
                    textFormat: Text.PlainText
                    objectName: "genericTitle"
                    text: (editor.form.isNew ? "New " : "Edit ") + editor.form.categoryLabel.toLowerCase()
                    color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineLarge; font.weight: Font.DemiBold
                }
                Label {
                    text: editor.form.categoryLabel + " · " + editor.form.schemaId
                          + (editor.form.extraCount > 0 ? " · " + editor.form.extraCount + " extra propert" + (editor.form.extraCount === 1 ? "y" : "ies") + " kept as they are" : "")
                    color: Theme.dim; font.pixelSize: Theme.fontBody
                }
            }
            Item { Layout.fillWidth: true }
            Label {
                objectName: "genericStatus"
                visible: editor.form.errorCount > 0
                text: editor.form.errorCount + (editor.form.errorCount === 1 ? " thing to fix" : " things to fix")
                color: Theme.red; font.pixelSize: Theme.fontBodyLarge
            }
            PushButton { objectName: "genericCancel"; text: editor.form.dirty ? "Discard" : "Close"; onClicked: editor.leave("") }
            PushButton {
                objectName: "genericSave"
                text: "Save"
                primary: true
                enabled: editor.form.errorCount === 0 && editor.form.recordId.length > 0
                onClicked: {
                    const result = editor.form.save()
                    if (result.ok) editor.leave("Saved " + editor.form.categoryLabel.toLowerCase() + " " + result.id + ".")
                    else editor.saveErrors = result.errors
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 0

        C.ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true
            C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

            ColumnLayout {
                x: Math.max(28, (scroll.availableWidth - width) / 2)
                width: Math.min(scroll.availableWidth - 56, 760)
                spacing: Theme.space9

                Item { Layout.preferredHeight: 6 }

                // the identifier: every record has one, whatever its category; it cannot change once the record exists
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space3
                    Label { text: "Identifier"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; elide: Text.ElideNone }
                    FieldInput {
                        id: idField
                        objectName: "genericId"
                        Layout.fillWidth: true
                        Layout.preferredHeight: 36
                        readOnly: !editor.form.isNew
                        leftPadding: Theme.space6; rightPadding: Theme.space6
                        placeholderText: "a short unique name, e.g. antiquarian"
                        placeholderTextColor: Theme.dim
                        color: readOnly ? Theme.muted : Theme.text
                        font.pixelSize: Theme.fontEmphasis; font.family: Theme.fontUi
                        selectByMouse: true
                        verticalAlignment: TextInput.AlignVCenter
                        background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: idField.activeFocus ? Theme.gold : Theme.border }
                        onTextEdited: editor.form.setRecordId(text)
                    }
                    Binding { target: idField; property: "text"; value: editor.form.recordId; when: !idField.activeFocus; restoreMode: Binding.RestoreNone }
                }

                // the view (ADR-008): how much of the form is drawn. It never changes a value, and what it hides is said.
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space4
                    Label { text: "View"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                    Repeater {
                        model: [{ id: "basic", label: "Basic" }, { id: "advanced", label: "Advanced" }, { id: "expert", label: "Expert" }]
                        delegate: PushButton {
                            required property var modelData
                            objectName: "view_" + modelData.id
                            text: modelData.label
                            implicitHeight: 28
                            primary: editor.form.view === modelData.id
                            onClicked: editor.form.view = modelData.id
                        }
                    }
                }
                Label {
                    objectName: "hiddenSettingsNotice"
                    visible: editor.form.hiddenInUse.length > 0
                    Layout.fillWidth: true
                    text: editor.form.hiddenInUse.length + (editor.form.hiddenInUse.length === 1 ? " setting in use is" : " settings in use are") + " not shown in this view ("
                          + editor.form.hiddenInUse.join(", ") + "). They keep their values."
                          + (editor.form.hiddenProblemCount > 0 ? " " + editor.form.hiddenProblemCount + " of the things to fix are in them." : "")
                    color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                }

                SchemaForm { Layout.fillWidth: true; form: editor.form }

                Item { Layout.preferredHeight: 30 }
            }
        }

        // what is left to fix, and why a save was refused
        Rectangle {
            Layout.preferredWidth: 300
            Layout.fillHeight: true
            color: "transparent"
            Rectangle { anchors.left: parent.left; width: 1; height: parent.height; color: Theme.border }
            C.ScrollView {
                anchors.fill: parent
                anchors.margins: Theme.space9
                contentWidth: availableWidth
                clip: true
                ColumnLayout {
                    width: parent.width
                    spacing: Theme.space4
                    Label { text: "Checks"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                    Label {
                        visible: editor.form.issues.length === 0
                        objectName: "genericAllClear"
                        Layout.fillWidth: true
                        text: "Nothing to fix. This record would be accepted on import."
                        color: Theme.green; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                    Repeater {
                        model: editor.form.issues
                        delegate: Label {
                            required property var modelData
                            Layout.fillWidth: true
                            text: (modelData.path.length > 0 ? modelData.path + ": " : "") + modelData.message + (modelData.hidden ? " (a setting this view does not show)" : "")
                            color: modelData.severity === "error" ? Theme.red : Theme.gold
                            font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                        }
                    }
                    Label {
                        visible: editor.saveErrors.length > 0
                        objectName: "genericSaveRefused"
                        Layout.fillWidth: true
                        Layout.topMargin: Theme.space5
                        text: "Not saved: " + editor.saveErrors.join("; ")
                        color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                }
            }
        }
    }
}
