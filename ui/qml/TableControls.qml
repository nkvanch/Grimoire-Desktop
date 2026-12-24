import QtQuick
import Grimoire

// The DM's side of the table screen: open and close it, and what it shows. The screen itself is TableScreen.
Flow {
    id: root
    required property var table        // the TableScreen
    property int buttonHeight: 34
    spacing: Theme.space4
    PushButton {
        implicitHeight: root.buttonHeight
        objectName: "tableToggle"
        text: root.table.visible ? "Close table screen" : "Table screen"
        onClicked: root.table.visible ? root.table.close() : root.table.start()
    }
    PushButton {
        implicitHeight: root.buttonHeight
        objectName: "tableFight"
        visible: root.table.visible
        text: root.table.fightShown ? "Hide the turn order" : "Show the turn order"
        onClicked: root.table.fightShown = !root.table.fightShown
    }
    PushButton {
        implicitHeight: root.buttonHeight
        objectName: "tableClear"
        visible: root.table.visible && root.table.pageShown
        text: "Take the page away"
        onClicked: root.table.pages.clearTable()
    }
}
