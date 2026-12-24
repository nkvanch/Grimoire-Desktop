import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import Grimoire

// The players' own screen (a television, a second monitor): the turn order as a player may see it, and the page or picture the DM shows. It is given
// only what is for the players (TableScreenModel, CampaignPagesModel.onTable), so there is no secret here to hide. Everything grows with the screen.
Window {
    id: root
    objectName: "tableScreen"
    required property CampaignPagesModel pages
    property alias rules: table.rules
    property string campaignName: ""
    property string homeScreen: ""     // the monitor the DM's window is on
    property bool fightShown: true
    readonly property var shown: pages.onTable
    readonly property bool pageShown: !!(shown.title || shown.picture || shown.text)
    readonly property bool fightHere: fightShown && !!table.fight.rows
    readonly property bool full: visibility === Window.FullScreen
    // the size of the words: a thirty-sixth of the height, and less on a narrow window
    readonly property real unit: Math.max(8, Math.min(width / 56, height / 36))
    readonly property real gap: unit * 0.8
    readonly property real edge: unit * 1.6

    // on the other monitor when there is one, and then the whole of it
    function start() {
        for (const s of Qt.application.screens) {
            if (homeScreen.length === 0 || s.name === homeScreen) continue
            screen = s
            x = s.virtualX
            y = s.virtualY
            showFullScreen()
            return
        }
        show()
    }
    function toggleFull() { if (full) showNormal(); else showFullScreen() }

    transientParent: null              // a window of its own: it stays when the DM's is minimized
    title: "Grimoire: table screen"
    color: Theme.bg
    width: 960
    height: 540
    minimumWidth: 480
    minimumHeight: 270

    TableScreenModel { id: table; open: root.visible }
    Shortcut { sequences: ["F11"]; onActivated: root.toggleFull() }
    Shortcut { sequences: ["Escape"]; enabled: root.full; onActivated: root.showNormal() }

    Text {
        visible: !root.pageShown && !root.fightHere
        anchors.centerIn: parent
        width: parent.width - root.edge * 2
        horizontalAlignment: Text.AlignHCenter
        textFormat: Text.PlainText
        text: root.campaignName
        color: Theme.muted
        font.family: Theme.fontSerif
        font.pixelSize: root.unit * 3
        wrapMode: Text.Wrap
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: root.edge
        spacing: root.edge

        // what the DM shows
        ColumnLayout {
            visible: root.pageShown
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: root.width * 0.62
            spacing: root.gap
            Image {
                objectName: "tablePicture"
                visible: !!root.shown.picture
                Layout.fillWidth: true
                Layout.fillHeight: true
                source: root.shown.picture || ""
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                Accessible.role: Accessible.Graphic
                Accessible.name: root.shown.title || "A picture"
            }
            Text {
                objectName: "tableTitle"
                visible: text.length > 0
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: root.shown.title || ""
                color: Theme.text
                font.family: Theme.fontSerif
                font.pixelSize: root.unit * 2.4
                wrapMode: Text.Wrap
            }
            Text {
                objectName: "tableText"
                visible: text.length > 0
                Layout.fillWidth: true
                Layout.fillHeight: !root.shown.picture
                Layout.maximumHeight: root.shown.picture ? root.height * 0.3 : root.height
                textFormat: Text.MarkdownText      // made and escaped by the view model
                text: root.shown.text || ""
                color: Theme.text
                font.family: Theme.fontUi
                font.pixelSize: root.unit * 1.2
                wrapMode: Text.Wrap
                clip: true
            }
            Item { visible: !root.shown.picture && !root.shown.text; Layout.fillHeight: true }
        }

        // the turn order
        ColumnLayout {
            visible: root.fightHere
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: root.width * 0.38
            spacing: root.gap
            Text {
                objectName: "tableRound"
                textFormat: Text.PlainText
                text: "Round " + (table.fight.round || 1)
                color: Theme.muted
                font.family: Theme.fontSerif
                font.pixelSize: root.unit * 1.6
            }
            ListView {
                id: order
                objectName: "tableOrder"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                interactive: false             // no one stands at the television to scroll it: it follows the turn
                model: table.fight.rows || []
                onModelChanged: Qt.callLater(() => positionViewAtIndex(model.findIndex(r => r.active), ListView.Contain))
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    width: ListView.view.width
                    height: words.implicitHeight + root.gap * 1.4
                    radius: Theme.radiusLg
                    color: modelData.active ? Theme.picked : "transparent"
                    readonly property color ink: modelData.active ? Theme.pickedInk : Theme.text
                    readonly property color quiet: modelData.active ? Theme.pickedInk : Theme.muted
                    ColumnLayout {
                        id: words
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: root.gap
                        anchors.rightMargin: root.gap
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 0
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: root.gap
                            Text { Layout.fillWidth: true; textFormat: Text.PlainText; text: row.modelData.name; color: row.ink; font.family: Theme.fontUi; font.pixelSize: root.unit * 1.35; font.weight: Font.Medium; elide: Text.ElideRight }
                            Text { textFormat: Text.PlainText; text: row.modelData.hp; color: row.quiet; font.family: Theme.fontUi; font.pixelSize: root.unit * 1.2 }
                        }
                        Text {
                            visible: text.length > 0
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: [row.modelData.ac.length > 0 ? "AC " + row.modelData.ac : "", row.modelData.conditions].filter(t => t.length > 0).join(", ")
                            color: row.quiet; font.family: Theme.fontUi; font.pixelSize: root.unit; wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }
    }
}
