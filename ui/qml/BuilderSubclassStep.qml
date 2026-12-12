import QtQuick
import QtQuick.Layouts
import Grimoire

// The builder's subclass step, once the starting level unlocks one (CRE-08): the class's subclasses as cards, and "choose later".
ColumnLayout {
    // what it uses from the page it sits in
    property var builder
    visible: builder.stepId === "subclass"
    spacing: Theme.space8
    Flow {
        id: subclassFlow
        objectName: "subclassCards"
        Layout.fillWidth: true
        spacing: Theme.space6
        readonly property int columns: Math.max(1, Math.floor((width + spacing) / (220 + spacing)))
        readonly property real cardWidth: (width - (columns - 1) * spacing) / columns
        Repeater {
            model: builder.subclasses
            delegate: ChoiceCard {
                required property var modelData
                objectName: "subclassCard_" + modelData.id
                width: subclassFlow.cardWidth
                title: modelData.name
                detail: modelData.summary || ""
                tint: Theme.typeColor("subclass")
                on: builder.subclassId === modelData.id
                onPicked: builder.subclassId = modelData.id
            }
        }
        ChoiceCard {
            objectName: "subclassCard_later"
            width: subclassFlow.cardWidth
            title: "Choose later"
            detail: "Start without one. The choice waits among the class features."
            tint: Theme.muted
            on: builder.subclassId === ""
            onPicked: builder.subclassId = ""
        }
    }
    PushButton {
        text: "+ Create a new homebrew subclass"
        onClicked: builder.requestHomebrewCreate("subclass", { classId: builder.classId, rulesetId: builder.rulesetId })
    }
}
