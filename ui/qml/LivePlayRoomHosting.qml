import QtQuick
import QtQuick.Layouts
import Grimoire

// The room panel's hosting part: opening a room on this computer, who is in it, and what the host does with it.
ColumnLayout {
    // what it uses from the page it sits in
    property var enc
    property var endDialog
    property var page
    property var roomTools
    property var sendPrepMenu
    visible: page.roomMode === "host"
    spacing: Theme.space4
    Label {
        visible: !RoomService.running
        Layout.fillWidth: true
        text: "Open the room and players on the same network, a router's Wi-Fi or a hotspot, can join this fight with its code. No internet is needed."
        color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
    }
    Label {
        visible: RoomService.error.length > 0
        Layout.fillWidth: true
        text: RoomService.error
        color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
    }
    // before it is open: whether the room lets in only protected devices (an older app that cannot protect its connection is turned away)
    Toggle {
        objectName: "requireProtection"
        Layout.fillWidth: true
        visible: !RoomService.running
        text: "Only let in protected devices (older apps that cannot protect their connection are turned away)"
        checked: RoomService.requireProtection
        onToggled: RoomService.requireProtection = !RoomService.requireProtection
    }
    // before it is open: which network the players are on, when this computer is on more than one (a router and a hotspot it makes, say)
    Label {
        visible: !RoomService.running && RoomService.addresses.length > 1
        text: "The players are on"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold
    }
    Chips {
        objectName: "roomNetwork"
        visible: !RoomService.running && RoomService.addresses.length > 1
        Layout.fillWidth: true
        options: RoomService.addresses.map(a => ({ id: a.address, label: a.label }))
        value: RoomService.chosenAddress
        onPicked: id => RoomService.chooseAddress(id)
    }
    // before it is open: whether this device also plays the DM (G22) -- "Host only" just relays
    // the network while the DM and players claim their roles from their own devices
    Chips {
        visible: !RoomService.running
        Layout.fillWidth: true
        options: [{ id: "host+dm", label: "Host + DM" }, { id: "host", label: "Host only" }]
        value: page.hostRole
        onPicked: id => page.hostRole = id
    }
    // before it is open: a name and a limit, then a new room or the one left
    GridLayout {
        visible: !RoomService.running
        Layout.fillWidth: true
        columns: page.tight ? 1 : 2
        columnSpacing: Theme.space4
        rowSpacing: Theme.space4
        FieldInput {
            id: roomName
            Layout.fillWidth: true; Layout.preferredHeight: 34
            text: enc.name
            placeholderText: "Room name"; placeholderTextColor: Theme.dim
            color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontUi
            leftPadding: Theme.space5
            background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: roomName.activeFocus ? Theme.gold : Theme.border }
        }
        FieldInput {
            id: roomLimit
            Layout.preferredWidth: 104; Layout.preferredHeight: 34
            placeholderText: "Max players"; placeholderTextColor: Theme.dim
            color: Theme.text; font.pixelSize: Theme.fontBodyLarge; font.family: Theme.fontUi
            inputMethodHints: Qt.ImhDigitsOnly
            validator: IntValidator { bottom: 1; top: 99 }
            leftPadding: Theme.space5
            background: Rectangle { color: Theme.field; radius: Theme.radiusMd; border.color: roomLimit.activeFocus ? Theme.gold : Theme.border }
        }
    }
    PushButton {
        visible: !RoomService.running && RoomService.hasSavedRoom
        Layout.fillWidth: true
        text: "Resume the last room"
        primary: true
        onClicked: RoomService.start(roomName.text, parseInt(roomLimit.text) || 0, false, page.hostRole)
    }
    PushButton {
        visible: !RoomService.running
        Layout.fillWidth: true
        text: RoomService.hasSavedRoom ? "Start a new room" : "Open the room"
        primary: !RoomService.hasSavedRoom
        onClicked: RoomService.start(roomName.text, parseInt(roomLimit.text) || 0, true, page.hostRole)
    }
    Text {
        textFormat: Text.PlainText
        visible: RoomService.running
        Layout.alignment: Qt.AlignHCenter
        text: RoomService.roomCode
        color: Theme.gold; font.family: Theme.fontSerif; font.pixelSize: Theme.fontDisplay
    }
    Label {
        visible: RoomService.running
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignHCenter
        text: "In the phone app: Live, Join, then this code. In this app: Join a room, then this code. The same network as this computer (" + RoomService.address + "). If a player cannot join, allow Grimoire through this computer's firewall for that network."
        color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
    }
    Label {
        objectName: "roomNeedsAttention"
        visible: RoomService.running && RoomService.needsAttention > 0
        Layout.fillWidth: true
        text: "Needs attention: " + RoomService.needsAttention + (RoomService.needsAttention === 1 ? " character" : " characters") + ", see below."
        color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
    }
    Repeater {
        model: RoomService.running ? RoomService.participants : []
        delegate: ColumnLayout {
            id: guest
            required property var modelData
            Layout.fillWidth: true
            spacing: Theme.space1
            // the buttons beside the name when both fit, else under it: a name is not shortened to make room for them
            GridLayout {
                id: guestLine
                Layout.fillWidth: true
                columnSpacing: Theme.space4
                rowSpacing: Theme.space2
                readonly property real buttonsWidth: { let w = 0; for (const b of guestButtons.children) if (b.visible) w += b.implicitWidth + Theme.space4; return w }
                readonly property bool stacked: 8 + Theme.space4 + guestName.implicitWidth + buttonsWidth > width
                columns: stacked ? 1 : 2
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space4
                    Rectangle { Layout.preferredWidth: 8; Layout.preferredHeight: 8; radius: Theme.radiusFull; color: guest.modelData.connected ? Theme.green : Theme.dim }
                    Text { id: guestName; textFormat: Text.PlainText; Layout.fillWidth: true; text: guest.modelData.nickname + (guest.modelData.dm ? "  (DM)" : "") + (guest.modelData.cohost ? "  (co-host)" : ""); color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight }
                }
                Flow {
                    id: guestButtons
                    Layout.fillWidth: guestLine.stacked
                    Layout.leftMargin: guestLine.stacked ? Theme.space8 : 0
                    spacing: Theme.space4
                    // the co-host takes the room over if this computer goes (decision 2); the host may choose another who is ready
                    PushButton {
                        objectName: "makeCohost_" + guest.modelData.id
                        visible: guest.modelData.canCohost && !guest.modelData.cohost
                        text: "Make co-host"
                        implicitHeight: 24
                        onClicked: RoomService.setCohost(guest.modelData.id)
                    }
                    PushButton {
                        visible: guest.modelData.requestedDm; text: "Allow DM"; implicitHeight: 24
                        onClicked: {
                            RoomService.setDm(guest.modelData.id, true)
                            // the linked campaign remembers this DM's device, seated at once next time (decision 2)
                            const linked = RoomService.campaign.campaignId || ""
                            if (linked.length > 0 && page.campaigns) page.campaigns.setDmDevice(linked, RoomService.deviceIdOf(guest.modelData.id), RoomService.deviceKeyOf(guest.modelData.id))
                        }
                    }
                    PushButton { visible: guest.modelData.dm; text: "Remove DM"; implicitHeight: 24; onClicked: RoomService.setDm(guest.modelData.id, false) }
                    // the linked campaign's session prep, sealed to this device (decision 3): full or blocked
                    PushButton {
                        objectName: "sendPrep_" + guest.modelData.id
                        visible: RoomService.localIsDm && guest.modelData.connected
                        text: "Send prep"
                        implicitHeight: 24
                        onClicked: sendPrepMenu.openFor(guest.modelData.id, guest.modelData.nickname)
                    }
                }
            }
            Text {
                textFormat: Text.PlainText
                visible: guest.modelData.character.length > 0
                Layout.leftMargin: Theme.space8
                text: guest.modelData.character
                color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel
            }
            Label {
                objectName: "guestNotAllowed_" + guest.modelData.id
                visible: (guest.modelData.notAllowed || "").length > 0
                Layout.fillWidth: true
                Layout.leftMargin: Theme.space8
                text: guest.modelData.notAllowed || ""
                textFormat: Text.PlainText
                color: Theme.gold; font.pixelSize: Theme.fontLabel; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
            Label {
                objectName: "guestRulesetNotice_" + guest.modelData.id
                visible: (guest.modelData.rulesetNotice || "").length > 0
                Layout.fillWidth: true
                Layout.leftMargin: Theme.space8
                text: guest.modelData.rulesetNotice || ""
                color: Theme.gold; font.pixelSize: Theme.fontLabel; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
        }
    }
    Label {
        objectName: "hostPrepNote"
        visible: RoomService.running && page.prepNote.length > 0
        Layout.fillWidth: true
        text: page.prepNote
        textFormat: Text.PlainText
        color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
    }
    // the takeover (decision 2): this computer took the room over, or, as the old host, the room was taken over
    Label {
        objectName: "tookOverNote"
        visible: RoomService.running && RoomService.tookOver
        Layout.fillWidth: true
        text: "You took over the room: the host's computer went. Desktops follow by themselves; players on phones join again with this room code."
        color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
    }
    RowLayout {
        visible: RoomService.running && RoomService.takenOverBy.length > 0
        Layout.fillWidth: true
        spacing: Theme.space4
        Label {
            objectName: "takenOverNote"
            Layout.fillWidth: true
            text: "This room was taken over by " + RoomService.takenOverBy + " while this computer was away. Join it to go on."
            textFormat: Text.PlainText
            color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        PushButton { objectName: "joinTakenOverRoom"; text: "Join the new room"; onClicked: RoomService.joinTakenOverRoom() }
    }
    Label {
        visible: RoomService.running && !RoomService.localIsDm
        Layout.fillWidth: true
        text: "You are hosting without the DM role. Whoever claims DM plays the fight from their own device."
        color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
    }
    PushButton { visible: RoomService.running && RoomService.localIsDm; Layout.fillWidth: true; text: "Room tools"; onClicked: roomTools.open() }
    Label {
        visible: RoomService.running && RoomService.ended
        Layout.fillWidth: true
        text: "The session has ended. Players have been told; nothing more is taken."
        color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
    }
    PushButton { visible: RoomService.running && RoomService.localIsDm && !RoomService.ended; Layout.fillWidth: true; text: "End the session"; onClicked: endDialog.open() }
    PushButton { visible: RoomService.running; Layout.fillWidth: true; text: "Close the room"; onClicked: RoomService.stop() }
    // how much of what is connected is protected (the sealed transport): said plainly, and never hidden
    Label {
        objectName: "roomProtection"
        visible: RoomService.running && RoomService.connected > 0
        Layout.fillWidth: true
        text: RoomService.unprotected > 0
              ? RoomService.unprotected + (RoomService.unprotected === 1 ? " connected device is" : " connected devices are") + " not protected (an older copy of the app that cannot protect its connection): what it sends and receives can be read by others on this network."
              : "Every connected device is protected."
        color: RoomService.unprotected > 0 ? Theme.gold : Theme.green; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
    }
    Label {
        visible: RoomService.running && !RoomService.ended
        Layout.fillWidth: true
        text: "Closing keeps the room: open it again and the same players can come back."
        color: Theme.dim; font.pixelSize: Theme.fontLabel; wrapMode: Text.Wrap; elide: Text.ElideNone
    }
}
