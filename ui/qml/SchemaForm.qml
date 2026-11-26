import QtQuick
import QtQuick.Layouts

// The whole form for the record a GenericFormModel has open: one SchemaFieldEditor per field of its schema, in the schema's order.
// Reusable for any category (or any schema at all); it holds no knowledge of what is being edited.
ColumnLayout {
    id: root
    property var form: null
    readonly property string schemaId: form && form.open ? form.schemaId : ""
    objectName: "schemaForm"
    spacing: Theme.space9

    Repeater {
        model: root.form && root.form.open ? (root.form.view, root.form.fieldsOf(root.schemaId)) : []
        delegate: SchemaFieldEditor {
            required property var modelData
            form: root.form
            path: modelData.id
            field: modelData
            visible: (root.form.view, root.form.shown(modelData))   // a field the view does not draw keeps its value and its place
        }
    }
}
