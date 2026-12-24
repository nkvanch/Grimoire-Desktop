import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// The campaign's board: a wide table to lay windows on, a page beside the turn order beside a note. Drag the table to look around, turn the wheel to come
// closer; from the keyboard Tab goes from window to window and brings each into view.
Item {
    id: root
    objectName: "campaignBoard"
    required property var campaigns            // the CampaignViewModel
    required property var table                // the TableScreen
    property var fight: null                   // the Live play page's EncounterViewModel
    readonly property CampaignPagesModel pages: campaigns.pages
    readonly property var campaign: campaigns.selected
    signal openPage(string id)
    clip: true

    readonly property real closest: 2
    readonly property real farthest: 0.25
    readonly property int beside: 20           // between a window and one opened from it
    property real zoom: 1
    property int front: 1

    function raise(window) {
        if (window.z === front) return
        window.z = ++front
        pages.raiseWindow(window.modelData.id)
    }
    function windowOf(kind, ref) {
        for (let i = 0; i < windows.count; ++i) {
            const w = windows.itemAt(i)
            if (w && w.kind === kind && w.modelData.ref === ref) return w
        }
        return null
    }
    // a new window in the middle of what is seen, each a little further than the last; a page or a list that is there already is only brought to the front
    function put(kind, ref) {
        const there = kind === "note" ? null : windowOf(kind, ref)
        if (there) { raise(there); bringIntoView(there); return }
        const shift = windows.count % 6 * beside
        addAt(kind, ref, (width / 2 - world.x) / zoom - 180 + shift, (height / 2 - world.y) / zoom - 200 + shift)
    }
    function openBeside(window, id) {
        const there = windowOf("page", id)
        if (there) { raise(there); bringIntoView(there); return }
        addAt("page", id, window.x + window.width + beside, window.y)
    }
    function addAt(kind, ref, x, y) {
        const id = pages.addWindow(kind, ref, Math.round(x), Math.round(y))
        for (let i = 0; i < windows.count; ++i) if (windows.itemAt(i).modelData.id === id) bringIntoView(windows.itemAt(i))
    }
    function zoomAt(px, py, to) {
        const next = Math.max(farthest, Math.min(closest, to))
        world.x = px - (px - world.x) * next / zoom
        world.y = py - (py - world.y) * next / zoom
        zoom = next
    }
    function bringIntoView(window) {
        const left = world.x + window.x * zoom, top = world.y + window.y * zoom
        const right = left + window.width * zoom, bottom = top + window.height * zoom
        if (right > width) world.x -= right - width + beside
        if (bottom > height) world.y -= bottom - height + beside
        if (left < 0 || window.width * zoom > width) world.x = beside - window.x * zoom
        if (top < 0 || window.height * zoom > height) world.y = beside - window.y * zoom
    }
    // every window in sight
    function fit() {
        if (windows.count === 0 || width <= 0) { zoom = 1; world.x = 0; world.y = 0; return }
        let left = Infinity, top = Infinity, right = -Infinity, bottom = -Infinity
        for (let i = 0; i < windows.count; ++i) {
            const w = windows.itemAt(i)
            left = Math.min(left, w.x); top = Math.min(top, w.y)
            right = Math.max(right, w.x + w.width); bottom = Math.max(bottom, w.y + w.height)
        }
        zoom = Math.max(farthest, Math.min(1, (width - beside * 2) / (right - left), (height - beside * 2) / (bottom - top)))
        world.x = (width - (right - left) * zoom) / 2 - left * zoom
        world.y = (height - (bottom - top) * zoom) / 2 - top * zoom
    }
    onVisibleChanged: if (visible) Qt.callLater(fit)

    Rectangle { anchors.fill: parent; color: Theme.field }
    MouseArea {
        objectName: "pointerOnly"              // looking around with the mouse; Tab brings each window into view
        anchors.fill: parent
        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.ArrowCursor
        drag.target: world
        drag.threshold: 2
    }
    WheelHandler {
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: event => root.zoomAt(event.x, event.y, root.zoom * Math.pow(1.0015, event.angleDelta.y))
    }

    Item {
        id: world
        transformOrigin: Item.TopLeft
        scale: root.zoom
        Repeater {
            id: windows
            model: root.pages.board
            delegate: BoardWindow { board: root }
        }
    }

    Label {
        visible: windows.count === 0
        anchors.centerIn: parent
        width: Math.min(420, parent.width - 48)
        horizontalAlignment: Text.AlignHCenter
        text: "Put here what this session needs: the pages, the turn order, a note. It stays as you leave it."
        color: Theme.muted; wrapMode: Text.Wrap; elide: Text.ElideNone
    }

    Row {
        anchors.right: parent.right; anchors.bottom: parent.bottom
        anchors.margins: Theme.space6
        spacing: Theme.space2
        PushButton { objectName: "boardFarther"; text: "−"; Accessible.name: "Farther"; enabled: root.zoom > root.farthest; onClicked: root.zoomAt(root.width / 2, root.height / 2, root.zoom / 1.25) }
        PushButton { objectName: "boardZoom"; text: Math.round(root.zoom * 100) + "%"; Accessible.name: "At full size"; onClicked: root.zoomAt(root.width / 2, root.height / 2, 1) }
        PushButton { objectName: "boardCloser"; text: "+"; Accessible.name: "Closer"; enabled: root.zoom < root.closest; onClicked: root.zoomAt(root.width / 2, root.height / 2, root.zoom * 1.25) }
        PushButton { objectName: "boardFit"; text: "Show all"; onClicked: root.fit() }
    }

    // which page to lay down
    function pickPage() { picker.openDialog() }
    C.Popup {
        id: picker
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 460
        height: 460
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        function openDialog() { pickerSearch.text = ""; open(); pickerSearch.forceActiveFocus() }
        function take(kind, id) { close(); root.put(kind, id) }
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space6
            FieldInput {
                id: pickerSearch
                objectName: "boardPageSearch"
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                leftPadding: Theme.space6
                placeholderText: "Which page"
                onAccepted: if (pickerList.count > 0) picker.take("page", pickerList.model[0].id)
            }
            ListView {
                id: pickerList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                C.ScrollBar.vertical: C.ScrollBar { policy: C.ScrollBar.AsNeeded }
                model: {
                    const q = pickerSearch.text.trim().toLowerCase()
                    return root.pages.pages.filter(p => q === "" || p.name.toLowerCase().indexOf(q) >= 0 || p.also.toLowerCase().indexOf(q) >= 0)
                }
                delegate: Item {
                    id: choice
                    required property var modelData
                    width: ListView.view.width
                    height: 38
                    Label { anchors.left: parent.left; anchors.right: choiceButtons.left; anchors.verticalCenter: parent.verticalCenter; text: choice.modelData.name }
                    Row {
                        id: choiceButtons
                        anchors.right: parent.right; anchors.rightMargin: Theme.space6
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: Theme.space2
                        PushButton { visible: choice.modelData.picture.length > 0; implicitHeight: 28; text: "Its picture"; Accessible.name: "Lay down the picture of " + choice.modelData.name; onClicked: picker.take("picture", choice.modelData.id) }
                        PushButton { objectName: "boardPagePick"; implicitHeight: 28; text: "Lay down"; Accessible.name: "Lay down " + choice.modelData.name; onClicked: picker.take("page", choice.modelData.id) }
                    }
                }
                Label { visible: pickerList.count === 0; text: root.pages.pages.length === 0 ? "This campaign has no pages yet." : "No page of that name."; color: Theme.dim }
            }
        }
    }
}
