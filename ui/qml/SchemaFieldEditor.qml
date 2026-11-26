import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C

// One field of a record, drawn from the schema's own description of it and edited through a GenericFormModel. Nothing here knows
// what a category is: the widget is chosen by the field KIND (text, number, boolean, enum, reference, list, object, fixed_or_choice,
// formula, ...) and every limit comes from the field's constraints. A kind with no widget of its own falls back to a JSON box,
// so a field kind added later is editable before anyone writes it a nicer one. Lists and objects draw their entries with this same
// component, so any depth of nesting works.
//
// `path` is the path validation reports ("skills[1].points"), so an issue appears under the field it is about.
ColumnLayout {
    id: root
    property var form: null
    property string path: ""
    property var field: ({})
    property string title: ""          // overrides the schema's label
    property bool entry: false         // a list entry or the fixed side of a choice: the parent draws any heading and remove button
    property int level: 0
    property string localError: ""     // why the last edit was refused (the stored value is then unchanged)

    objectName: "field:" + path
    Layout.fillWidth: true
    spacing: Theme.space3

    readonly property string kind: field && field.kind ? field.kind : ""
    readonly property var cons: field && field.constraints ? field.constraints : ({})
    readonly property string heading: title.length > 0 ? title : (field && field.label ? field.label : path)
    readonly property bool present: (form.revision, form.hasAt(path))
    readonly property var messages: (form.revision, form.messagesAt(path))
    readonly property int problems: (form.revision, form.problemsUnder(path))
    readonly property bool isOptional: !!(field && field.optional)

    function report(message) { root.localError = message }

    // a single-line input in the app's own style; `shown` is what the model holds, and is only pushed in while the person is not typing
    component Input: FieldInput {
        id: input
        property string shown: ""
        signal typed(string value)
        Layout.fillWidth: true
        Layout.preferredHeight: 36
        leftPadding: Theme.space6
        rightPadding: Theme.space6
        placeholderTextColor: Theme.dim
        color: Theme.text
        font.pixelSize: Theme.fontEmphasis
        font.family: Theme.fontUi
        selectByMouse: true
        verticalAlignment: TextInput.AlignVCenter
        background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: input.activeFocus ? Theme.gold : Theme.border }
        onTextEdited: typed(text)
        Binding { target: input; property: "text"; value: input.shown; when: !input.activeFocus; restoreMode: Binding.RestoreNone }
    }

    // A nested field is this same component, loaded by URL: QML does not allow a component to name itself directly, but a Loader
    // may load the file that contains it, which is what makes any depth of nesting possible.
    component Nested: Loader {
        id: nested
        property var form: null
        property string path: ""
        property var field: ({})
        property string title: ""
        property bool entry: false
        property int level: 0
        Layout.fillWidth: true
        source: "SchemaFieldEditor.qml"
        Binding { target: nested.item; property: "form"; value: nested.form; when: nested.item !== null }
        Binding { target: nested.item; property: "path"; value: nested.path; when: nested.item !== null }
        Binding { target: nested.item; property: "field"; value: nested.field; when: nested.item !== null }
        Binding { target: nested.item; property: "title"; value: nested.title; when: nested.item !== null }
        Binding { target: nested.item; property: "entry"; value: nested.entry; when: nested.item !== null }
        Binding { target: nested.item; property: "level"; value: nested.level; when: nested.item !== null }
    }

    // ── heading: what it is, whether it is optional, how many problems are inside it, and a way to take an optional one away ──
    RowLayout {
        visible: root.present && !root.entry
        Layout.fillWidth: true
        spacing: Theme.space4
        Label { text: root.heading.toUpperCase(); color: root.problems > 0 ? Theme.red : Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; elide: Text.ElideNone }
        Label { visible: root.isOptional; text: "optional"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.italic: true }
        Item { Layout.fillWidth: true }
        Label { visible: root.problems > 0 && root.problems !== root.messages.length; text: root.problems + " to fix"; color: Theme.red; font.pixelSize: Theme.fontLabel }
        PushButton {
            visible: root.isOptional
            objectName: "removeField:" + root.path
            text: "Remove"
            implicitHeight: 26
            onClicked: root.report(root.form.removeAt(root.path))
        }
    }
    // an optional member that is not there yet, or a required one that was removed
    RowLayout {
        visible: !root.present && !root.entry
        Layout.fillWidth: true
        spacing: Theme.space4
        Label { text: root.heading.toUpperCase(); color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; elide: Text.ElideNone }
        Label { text: root.isOptional ? "not set" : "missing"; color: root.isOptional ? Theme.dim : Theme.red; font.pixelSize: Theme.fontLabel; font.italic: true }
        Item { Layout.fillWidth: true }
        PushButton { objectName: "addField:" + root.path; text: "Add"; implicitHeight: 26; onClicked: root.report(root.form.addAt(root.path)) }
    }

    Loader {
        id: body
        Layout.fillWidth: true
        active: root.present
        visible: root.present
        sourceComponent: {
            switch (root.kind) {
            case "text": case "reference": case "expression": return textBody
            case "number": case "formula": return numberBody
            case "boolean": return boolBody
            case "enum": return enumBody
            case "list": case "reference_list": return listBody
            case "object": return root.cons.schema ? objectBody : rawBody
            case "fixed_or_choice": return choiceBody
            default: return rawBody   // opaque, or a kind this form has no widget for
            }
        }
    }

    // what is wrong with this field, from the same checks an import applies
    Repeater {
        model: root.messages
        delegate: Label {
            required property string modelData
            objectName: "issue:" + root.path
            Layout.fillWidth: true
            text: modelData
            color: Theme.red
            font.pixelSize: Theme.fontBody
            wrapMode: Text.Wrap
            elide: Text.ElideNone
        }
    }
    Label {
        visible: root.localError.length > 0
        objectName: "refused:" + root.path
        Layout.fillWidth: true
        text: root.localError
        color: Theme.gold
        font.pixelSize: Theme.fontBody
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }

    // ── text, a reference to another definition, an expression ──
    Component {
        id: textBody
        Input {
            objectName: "input:" + root.path
            placeholderText: root.kind === "reference" ? "id of another definition" : (root.kind === "expression" ? "a formula, e.g. 8 + con_modifier" : "")
            shown: (root.form.revision, root.form.textAt(root.path))
            onTyped: v => root.report(root.form.setText(root.path, v))
        }
    }

    // ── a number, or a formula (a number or an expression) ──
    Component {
        id: numberBody
        RowLayout {
            spacing: Theme.space5
            Input {
                objectName: "input:" + root.path
                inputMethodHints: root.kind === "number" ? Qt.ImhFormattedNumbersOnly : Qt.ImhNone
                placeholderText: root.kind === "formula" ? "a number or a formula, e.g. 2d6 + 3" : ""
                shown: (root.form.revision, root.form.pendingTextAt(root.path) || root.form.textAt(root.path))
                onTyped: v => root.report(root.form.setNumber(root.path, v))
            }
            Label {
                visible: root.cons.min !== undefined || root.cons.max !== undefined
                color: Theme.dim
                font.pixelSize: Theme.fontBody
                text: (root.cons.min !== undefined ? root.cons.min : "") + " to " + (root.cons.max !== undefined ? root.cons.max : "")
            }
        }
    }

    // ── true or false ──
    Component {
        id: boolBody
        Toggle {
            objectName: "toggle:" + root.path
            text: root.heading
            checked: (root.form.revision, root.form.boolAt(root.path))
            onToggled: root.report(root.form.setBool(root.path, !checked))
        }
    }

    // ── one of the schema's options ──
    Component {
        id: enumBody
        Chips {
            objectName: "enum:" + root.path
            pills: true
            options: (root.cons.options || []).map(o => ({ id: String(o), label: String(o) }))
            value: (root.form.revision, String(root.form.valueAt(root.path)))
            onPicked: id => {
                for (const o of (root.cons.options || [])) {
                    if (String(o) === id) { root.report(root.form.setVariant(root.path, o)); break }
                }
            }
        }
    }

    // ── a list: each entry is drawn by this same component, so lists of objects of lists work ──
    Component {
        id: listBody
        ColumnLayout {
            spacing: Theme.space4
            Repeater {
                model: (root.form.revision, root.form.countAt(root.path))
                delegate: Rectangle {
                    id: entryBox
                    required property int index
                    readonly property string entryPath: root.path + "[" + index + "]"
                    readonly property int total: (root.form.revision, root.form.countAt(root.path))
                    Layout.fillWidth: true
                    implicitHeight: entryColumn.implicitHeight + 20
                    radius: Theme.radiusXl
                    color: Qt.rgba(1, 1, 1, 0.025)
                    border.color: (root.form.revision, root.form.problemsUnder(entryPath)) > 0 ? Theme.red : Theme.border
                    ColumnLayout {
                        id: entryColumn
                        anchors.fill: parent
                        anchors.margins: Theme.space5
                        spacing: Theme.space4
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.space3
                            Label { text: ((root.cons.entryLabel || "Entry") + " " + (entryBox.index + 1)).toUpperCase(); color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1; elide: Text.ElideNone }
                            Item { Layout.fillWidth: true }
                            PushButton { objectName: "up:" + entryBox.entryPath; text: "↑"; implicitHeight: 26; implicitWidth: 34; enabled: entryBox.index > 0
                                         onClicked: root.report(root.form.moveAt(root.path, entryBox.index, entryBox.index - 1)) }
                            PushButton { objectName: "down:" + entryBox.entryPath; text: "↓"; implicitHeight: 26; implicitWidth: 34; enabled: entryBox.index < entryBox.total - 1
                                         onClicked: root.report(root.form.moveAt(root.path, entryBox.index, entryBox.index + 1)) }
                            PushButton { objectName: "remove:" + entryBox.entryPath; text: "Remove"; implicitHeight: 26
                                         onClicked: root.report(root.form.removeAt(entryBox.entryPath)) }
                        }
                        Nested {
                            form: root.form
                            path: entryBox.entryPath
                            field: root.form.fieldAt(entryBox.entryPath)
                            entry: true
                            level: root.level + 1
                        }
                    }
                }
            }
            RowLayout {
                spacing: Theme.space5
                PushButton { objectName: "append:" + root.path; text: "+ Add " + (root.cons.entryLabel || "entry").toLowerCase(); implicitHeight: 30
                             onClicked: root.report(root.form.appendAt(root.path)) }
                Label {
                    visible: root.cons.minItems !== undefined || root.cons.maxItems !== undefined
                    color: Theme.dim
                    font.pixelSize: Theme.fontBody
                    text: (root.cons.minItems !== undefined ? "at least " + root.cons.minItems : "") + (root.cons.minItems !== undefined && root.cons.maxItems !== undefined ? ", " : "")
                          + (root.cons.maxItems !== undefined ? "at most " + root.cons.maxItems : "")
                }
            }
        }
    }

    // ── a nested object: the fields of its own schema ──
    Component {
        id: objectBody
        RowLayout {
            spacing: Theme.space6
            Rectangle { Layout.preferredWidth: 2; Layout.fillHeight: true; color: root.problems > 0 ? Theme.red : Theme.border }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.space6
                Repeater {
                    model: (root.form.revision, root.form.fieldsOf(root.cons.schema))
                    delegate: Nested {
                        required property var modelData
                        form: root.form
                        path: root.path + "." + modelData.id
                        field: modelData
                        level: root.level + 1
                        visible: (root.form.view, root.form.shown(modelData))
                    }
                }
            }
        }
    }

    // ── fixed by the author, or supplied by a choice the player makes ──
    Component {
        id: choiceBody
        ColumnLayout {
            id: choiceColumn
            spacing: Theme.space4
            readonly property bool choosing: (root.form.revision, root.form.hasAt(root.path + ".choiceId"))
            Chips {
                objectName: "mode:" + root.path
                options: [{ id: "fixed", label: "Fixed value" }, { id: "choice", label: "Player chooses" }]
                value: choiceColumn.choosing ? "choice" : "fixed"
                onPicked: id => {
                    if ((id === "choice") === choiceColumn.choosing) return
                    root.report(id === "choice" ? root.form.useChoice(root.path, root.form.choiceIds.length > 0 ? root.form.choiceIds[0] : "")
                                                : root.form.useFixed(root.path))
                }
            }
            Nested {
                visible: !choiceColumn.choosing
                form: root.form
                path: root.path + ".fixed"
                field: root.form.fieldAt(root.path + ".fixed")
                title: "Value"
                entry: true
                level: root.level + 1
            }
            ColumnLayout {
                visible: choiceColumn.choosing
                spacing: Theme.space3
                Label { text: "Which choice of this record supplies the value"; color: Theme.dim; font.pixelSize: Theme.fontBody; elide: Text.ElideNone }
                Chips {
                    objectName: "choice:" + root.path
                    pills: true
                    options: root.form.choiceIds.map(id => ({ id: id, label: id }))
                    value: (root.form.revision, root.form.textAt(root.path + ".choiceId"))
                    onPicked: id => root.report(root.form.setText(root.path + ".choiceId", id))
                }
                Repeater {
                    model: (root.form.revision, root.form.messagesAt(root.path + ".choiceId"))
                    delegate: Label {
                        required property string modelData
                        objectName: "issue:" + root.path + ".choiceId"
                        Layout.fillWidth: true
                        text: modelData
                        color: Theme.red
                        font.pixelSize: Theme.fontBody
                        wrapMode: Text.Wrap
                        elide: Text.ElideNone
                    }
                }
                Label {
                    visible: root.form.choiceIds.length === 0
                    Layout.fillWidth: true
                    text: "This record offers no choices yet. Add one to its choices, then pick it here."
                    color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
            }
        }
    }

    // ── anything else: the value as JSON, applied once typing pauses (a value that is not valid JSON is kept out, and said so) ──
    Component {
        id: rawBody
        ColumnLayout {
            spacing: Theme.space2
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 100
                color: Theme.field
                radius: Theme.radiusLg
                border.color: area.activeFocus ? Theme.gold : Theme.border
                C.ScrollView {
                    anchors.fill: parent
                    anchors.margins: Theme.space1
                    FieldArea {
                        id: area
                        objectName: "json:" + root.path
                        color: Theme.text
                        font.pixelSize: Theme.fontBodyLarge
                        font.family: Theme.fontUi
                        leftPadding: Theme.space5
                        topPadding: Theme.space4
                        wrapMode: TextEdit.Wrap
                        selectByMouse: true
                        background: null
                        onTextChanged: if (activeFocus) debounce.restart()
                    }
                }
            }
            Binding {
                target: area
                property: "text"
                value: (root.form.revision, root.form.pendingTextAt(root.path) || root.form.rawJsonAt(root.path))
                when: !area.activeFocus
                restoreMode: Binding.RestoreNone
            }
            Timer { id: debounce; interval: 450; onTriggered: root.report(root.form.setRaw(root.path, area.text)) }
        }
    }
}
