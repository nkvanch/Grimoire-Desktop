import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// One window of the campaign's board. The bar moves it, the corner sizes it; from the keyboard the arrows move it and Shift with the arrows sizes it.
Rectangle {
    id: root
    objectName: "boardWindow"
    required property var modelData
    required property var board                // the CampaignBoard it lies on
    readonly property var pages: board.pages
    readonly property string kind: modelData.kind
    readonly property var page: kind === "page" || kind === "picture" ? (pages.revision, pages.pageById(modelData.ref)) : ({})
    readonly property string name: ({ note: "Note", party: "Party", fight: "Turn order", quests: "Quests", log: "Session log" })[kind] || page.name || ""
    readonly property int smallest: 160
    readonly property int step: 20

    x: modelData.x
    y: modelData.y
    width: modelData.w
    height: modelData.h
    color: Theme.surface
    radius: Theme.radiusXl
    border.color: Theme.border                 // windows lie on one another: without an edge two of them would be one
    border.width: 1

    function save() { pages.placeWindow(modelData.id, Math.round(x), Math.round(y), Math.round(width), Math.round(height)) }
    function sizeTo(w, h) { width = Math.max(smallest, w); height = Math.max(smallest, h) }

    MouseArea { objectName: "pointerOnly"; anchors.fill: parent; onPressed: root.board.raise(root) }   // a press brings it to the front; Tab does the same

    // ── the bar ─────────────────────────────────────────────────────────────────────────────────────────────────────────
    Rectangle {
        id: bar
        anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
        anchors.margins: Theme.hairline
        height: 32
        color: Theme.surfaceHigh
        radius: root.radius
        activeFocusOnTab: true
        Accessible.role: Accessible.Pane
        Accessible.focusable: true
        Accessible.name: root.name
        Accessible.description: "The arrow keys move this window. With Shift they size it."
        onActiveFocusChanged: if (activeFocus) { root.board.raise(root); root.board.bringIntoView(root) }
        Keys.onPressed: event => {
            const dx = event.key === Qt.Key_Left ? -root.step : event.key === Qt.Key_Right ? root.step : 0
            const dy = event.key === Qt.Key_Up ? -root.step : event.key === Qt.Key_Down ? root.step : 0
            if (dx === 0 && dy === 0) return
            if (event.modifiers & Qt.ShiftModifier) root.sizeTo(root.width + dx, root.height + dy)
            else { root.x += dx; root.y += dy }
            root.save()
            root.board.bringIntoView(root)
            event.accepted = true
        }
        Label {
            anchors.left: parent.left; anchors.leftMargin: Theme.space6
            anchors.right: buttons.left; anchors.rightMargin: Theme.space4
            anchors.verticalCenter: parent.verticalCenter
            text: root.name
            font.family: Theme.fontSerif
            font.pixelSize: Theme.fontTitleSmall
        }
        MouseArea {
            objectName: "pointerOnly"          // the arrow keys on the bar do the same
            anchors.fill: parent
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            drag.target: root
            drag.threshold: 2
            onPressed: root.board.raise(root)
            onReleased: root.save()
        }
        Row {
            id: buttons
            anchors.right: parent.right; anchors.rightMargin: Theme.space3
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.space2
            PushButton {
                objectName: "windowShow"
                visible: root.kind === "page" || root.kind === "picture"
                implicitHeight: 26
                flat: true
                text: "Show"
                Accessible.name: "Show " + root.name + " to the players"
                onClicked: {
                    if (root.kind === "page") root.pages.showPage(root.modelData.ref); else root.pages.showPicture(root.modelData.ref)
                    root.board.table.start()
                }
            }
            PushButton { objectName: "windowClose"; implicitHeight: 26; flat: true; text: "✕"; Accessible.name: "Take " + root.name + " off the board"; onClicked: root.pages.closeWindow(root.modelData.id) }
        }
        Rectangle { visible: bar.activeFocus; objectName: "focusRing"; anchors.fill: parent; color: "transparent"; radius: root.radius; border.color: Theme.focus; border.width: 2 }
    }

    // ── what it holds ───────────────────────────────────────────────────────────────────────────────────────────────────
    Loader {
        anchors.left: parent.left; anchors.right: parent.right; anchors.top: bar.bottom; anchors.bottom: parent.bottom
        anchors.margins: Theme.space5
        clip: true
        sourceComponent: ({ page: pageBody, picture: pictureBody, note: noteBody, party: partyBody, fight: fightBody, quests: questsBody, log: logBody })[root.kind] || null
    }
    // the corner, over what the window holds
    MouseArea {
        objectName: "pointerOnly"              // Shift and the arrow keys on the bar do the same
        anchors.right: parent.right; anchors.bottom: parent.bottom
        width: 18; height: 18
        cursorShape: Qt.SizeFDiagCursor
        onPressed: root.board.raise(root)
        onPositionChanged: mouse => { const at = mapToItem(root, mouse.x, mouse.y); root.sizeTo(at.x, at.y) }
        onReleased: root.save()
        Rectangle { anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: Theme.space2; width: 8; height: 2; color: Theme.borderStrong }
        Rectangle { anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: Theme.space2; width: 2; height: 8; color: Theme.borderStrong }
    }

    Component {
        id: pageBody
        C.ScrollView {
            id: pageScroll
            contentWidth: availableWidth
            C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff
            ColumnLayout {
                width: pageScroll.availableWidth
                spacing: Theme.space5
                Image {
                    visible: !!root.page.picture
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(220, implicitWidth > 0 ? width * implicitHeight / implicitWidth : 0)
                    source: root.page.picture || ""
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    Accessible.ignored: true   // the name on the bar says whose it is
                }
                LinkText { visible: !!root.page.text; Layout.fillWidth: true; pages: root.pages; drawn: root.page.drawn || ""; font.pixelSize: Theme.fontBodyLarge; onOpened: id => root.board.openBeside(root, id) }
                Label { visible: !root.page.text; text: "Nothing written yet."; color: Theme.dim }
                PushButton { text: "Open the page"; onClicked: root.board.openPage(root.modelData.ref) }
            }
        }
    }
    Component {
        id: pictureBody
        Image { source: root.page.picture || ""; fillMode: Image.PreserveAspectFit; asynchronous: true; Accessible.role: Accessible.Graphic; Accessible.name: "The picture of " + root.name }
    }
    Component {
        id: noteBody
        C.ScrollView {
            FieldArea {
                objectName: "boardNote"
                placeholderText: "Write a note"
                font.pixelSize: Theme.fontBodyLarge
                Component.onCompleted: text = root.modelData.text
                onTextChanged: if (activeFocus) root.pages.setWindowText(root.modelData.id, text)
                onActiveFocusChanged: if (activeFocus) root.board.raise(root)
            }
        }
    }
    Component {
        id: partyBody
        ListView {
            model: root.board.campaign.party || []
            delegate: Item {
                id: member
                required property var modelData
                width: ListView.view.width
                height: 32
                Label { anchors.left: parent.left; anchors.right: level.left; anchors.verticalCenter: parent.verticalCenter; text: member.modelData.name }
                Label { id: level; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; visible: !member.modelData.missing; text: "Level " + member.modelData.level; color: Theme.muted; font.pixelSize: Theme.fontBody }
            }
            Label { visible: parent.count === 0; text: "No one in the party yet."; color: Theme.dim }
        }
    }
    Component {
        id: fightBody
        ColumnLayout {
            readonly property var fight: root.board.fight
            spacing: Theme.space4
            Label { visible: fightList.count > 0; text: "Round " + (parent.fight ? parent.fight.round : 1); color: Theme.muted; font.pixelSize: Theme.fontBody }
            ListView {
                id: fightList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: parent.fight ? parent.fight.combatants : []
                delegate: Rectangle {
                    id: fighter
                    required property var modelData
                    width: ListView.view.width
                    height: 36
                    radius: Theme.radiusMd
                    color: modelData.now ? Theme.picked : "transparent"
                    Label { anchors.left: parent.left; anchors.leftMargin: Theme.space4; anchors.right: points.left; anchors.rightMargin: Theme.space4; anchors.verticalCenter: parent.verticalCenter; text: fighter.modelData.name; color: fighter.modelData.now ? Theme.pickedInk : Theme.text }
                    Label { id: points; anchors.right: parent.right; anchors.rightMargin: Theme.space4; anchors.verticalCenter: parent.verticalCenter; text: fighter.modelData.hpText; color: fighter.modelData.now ? Theme.pickedInk : Theme.muted; font.pixelSize: Theme.fontBody }
                }
                Label { visible: fightList.count === 0; text: "No fight yet. It is set up on the Live play page."; width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Theme.dim }
            }
            PushButton { visible: fightList.count > 0; Layout.alignment: Qt.AlignRight; implicitHeight: 28; text: parent.fight && parent.fight.activeId.length > 0 ? "Next turn" : "Start the fight"; onClicked: parent.fight.nextTurn() }
        }
    }
    Component {
        id: questsBody
        ListView {
            spacing: Theme.space6
            model: (root.board.campaign.quests || []).filter(q => q.status === "active")
            delegate: ColumnLayout {
                id: quest
                required property var modelData
                width: ListView.view.width
                spacing: Theme.space1
                LinkText { Layout.fillWidth: true; pages: root.pages; words: quest.modelData.title; font.weight: Font.Medium; onOpened: id => root.board.openBeside(root, id) }
                LinkText { visible: quest.modelData.notes.length > 0; Layout.fillWidth: true; pages: root.pages; words: quest.modelData.notes; color: Theme.muted; font.pixelSize: Theme.fontBody; onOpened: id => root.board.openBeside(root, id) }
            }
            Label { visible: parent.count === 0; text: "No active quests."; color: Theme.dim }
        }
    }
    Component {
        id: logBody
        ColumnLayout {
            spacing: Theme.space5
            FieldInput {
                objectName: "boardLogField"
                Layout.fillWidth: true
                Layout.preferredHeight: 34
                leftPadding: Theme.space5
                placeholderText: "What happened"
                onAccepted: { if (text.trim().length === 0) return; root.board.campaigns.addSessionLogEntry(root.board.campaign.id, "note", text); text = "" }
            }
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: Theme.space5
                model: root.board.campaign.sessionLog || []
                delegate: LinkText { required property var modelData; width: ListView.view.width; pages: root.pages; words: modelData.text; font.pixelSize: Theme.fontBodyLarge; onOpened: id => root.board.openBeside(root, id) }
            }
        }
    }
}
