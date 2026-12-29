import QtQuick
import QtQuick.Layouts
import Grimoire

// The cards of a builder step (species, classes, backgrounds), narrowed and ordered by the step's search and filters. They are made while the step is open.
ColumnLayout {
    id: cards
    property var builder
    property var detailDialog
    property string step: ""            // the step they belong to, which is also what the details dialog calls them
    property var options: []            // what there is to pick from
    property string pickedId: ""
    property int minimumWidth: 240      // of a card
    property var tintOf: () => Theme.gold
    signal picked(string id)
    spacing: Theme.space6
    LongList { id: list; all: cards.builder.stepId === cards.step ? cards.builder.view(cards.options) : []; search: cards.builder.search }
    Label { visible: list.all.length === 0; text: "Nothing matches."; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge }
    Flow {
        id: flow
        objectName: cards.step + "Cards"
        Layout.fillWidth: true
        spacing: Theme.space6
        readonly property int columns: Math.max(1, Math.floor((width + spacing) / (cards.minimumWidth + spacing)))
        readonly property real cardWidth: (width - (columns - 1) * spacing) / columns
        Repeater {
            model: list.rows
            delegate: ChoiceCard {
                required property var modelData
                objectName: cards.step + "Card"
                width: flow.cardWidth
                iconUri: modelData.imageUri || ""
                title: modelData.name
                detail: modelData.summary || ""
                note: modelData.bonus || ""
                badge: modelData.hitDie > 0 ? "d" + modelData.hitDie : ""
                badgeTint: Theme.hitDieColor(modelData.hitDie || 0)
                source: modelData.source || ""
                tint: cards.tintOf(modelData.id)
                on: cards.pickedId === modelData.id
                hasDetails: true
                onPicked: cards.picked(modelData.id)
                onDetailsRequested: cards.detailDialog.openFor(cards.step, modelData.id, tint, on)
            }
        }
    }
    LongListMore { list: list }
}
