import QtQuick
import Grimoire

// The pages a text names, one button each: under a box being typed in, where the words themselves cannot be links, and for the keyboard.
Flow {
    id: root
    required property CampaignPagesModel pages
    property string words: ""
    readonly property var rows: (pages.revision, pages.pagesIn(words))
    signal opened(string id)
    visible: rows.length > 0
    spacing: Theme.space6
    Repeater {
        model: root.rows
        delegate: Text {
            id: link
            required property var modelData
            textFormat: Text.PlainText
            text: modelData.name
            color: Theme.gold
            font.family: Theme.fontUi
            font.pixelSize: Theme.fontBody
            font.underline: tap.containsMouse
            Tappable { id: tap; objectName: "pageLink"; anchors.fill: parent; hoverEnabled: true; name: "Open the page " + link.modelData.name; onClicked: root.opened(link.modelData.id) }
        }
    }
}
