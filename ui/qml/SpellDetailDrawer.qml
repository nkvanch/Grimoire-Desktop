import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// A spell in full, slid in from the right (CRE-05): its level and school, casting time, range, components and duration, what it does, what more a higher slot
// does, and the classes that have it. What it says is core's (spellDetail). Open it with openFor(spellId).
C.Drawer {
    id: drawer
    objectName: "spellDrawer"
    property var character
    property var detail: ({ found: false })
    property bool removable: false      // the sheet sets it: a spell in the character's own lists can be removed from here
    property string spellId: ""
    property bool askingRemove: false
    property string removeProblem: ""
    edge: Qt.RightEdge
    modal: true
    width: Math.min(420, C.Overlay.overlay ? C.Overlay.overlay.width : 420)
    height: C.Overlay.overlay ? C.Overlay.overlay.height : 600
    parent: C.Overlay.overlay
    // each side by name: the Basic style's Drawer sets the four sides itself (0, or 1 for its edge line), and a side set by name wins over `padding`
    topPadding: Theme.space10
    leftPadding: Theme.space10
    rightPadding: Theme.space10
    bottomPadding: Theme.space10
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside

    function openFor(spellId) {
        detail = character ? character.spells.spellDetail(spellId) : ({ found: false })
        drawer.spellId = spellId
        askingRemove = false
        removeProblem = ""
        open()
    }

    background: Rectangle { color: Theme.surfaceHigh; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.45) }

    contentItem: ColumnLayout {
        objectName: "spellDrawerBody"
        spacing: Theme.space5
        Text {
            textFormat: Text.PlainText
            objectName: "spellDrawerName"
            Layout.fillWidth: true
            text: drawer.detail.found ? drawer.detail.name : "Spell not found"
            color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadline; font.weight: Font.DemiBold
            wrapMode: Text.Wrap
        }
        Label {
            visible: drawer.detail.found === true
            text: drawer.detail.levelText + (drawer.detail.tags && drawer.detail.tags.length > 0 ? " · " + drawer.detail.tags : "")
            color: Theme.gold; font.pixelSize: Theme.fontBodyLarge
            Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        C.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            ColumnLayout {
                width: parent.width
                spacing: Theme.space5
                visible: drawer.detail.found === true
                GridLayout {
                    columns: 2
                    columnSpacing: Theme.space6
                    rowSpacing: Theme.space2
                    Layout.fillWidth: true
                    Label { text: "Casting time"; color: Theme.dim; font.pixelSize: Theme.fontBody }
                    Label { objectName: "spellCastingTime"; text: drawer.detail.castingTime || ""; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
                    Label { text: "Range"; color: Theme.dim; font.pixelSize: Theme.fontBody }
                    Label { text: drawer.detail.range || ""; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
                    Label { text: "Components"; color: Theme.dim; font.pixelSize: Theme.fontBody }
                    Label { text: drawer.detail.components || ""; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
                    Label { text: "Duration"; color: Theme.dim; font.pixelSize: Theme.fontBody }
                    Label { text: drawer.detail.duration || ""; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
                    Label { text: "Changed by"; color: Theme.dim; font.pixelSize: Theme.fontBody; visible: (drawer.detail.changedBy || []).length > 0 }
                    Label {
                        objectName: "spellChangedBy"
                        visible: (drawer.detail.changedBy || []).length > 0
                        text: (drawer.detail.changedBy || []).join(", ")
                        textFormat: Text.PlainText
                        Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                    Label { text: "Classes"; color: Theme.dim; font.pixelSize: Theme.fontBody; visible: (drawer.detail.classes || "").length > 0 }
                    Label { text: drawer.detail.classes || ""; visible: (drawer.detail.classes || "").length > 0; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone }
                }
                Label {
                    objectName: "spellDescription"
                    Layout.fillWidth: true
                    text: drawer.detail.description || ""
                    wrapMode: Text.Wrap; elide: Text.ElideNone
                    color: Theme.text; font.pixelSize: Theme.fontEmphasis
                }
                Label {
                    visible: (drawer.detail.upcast || "").length > 0
                    Layout.fillWidth: true
                    text: "At higher levels. " + (drawer.detail.upcast || "")
                    wrapMode: Text.Wrap; elide: Text.ElideNone
                    color: Theme.muted; font.pixelSize: Theme.fontBodyLarge
                }
            }
        }
        Label {
            visible: drawer.removeProblem.length > 0
            Layout.fillWidth: true
            text: drawer.removeProblem
            textFormat: Text.PlainText
            color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        // removing it from the character: asked first, and Undo on the sheet brings it back
        RowLayout {
            visible: drawer.removable && drawer.detail.found && drawer.askingRemove
            Layout.fillWidth: true
            spacing: Theme.space4
            Label { Layout.fillWidth: true; text: "Remove " + (drawer.detail.name || "") + " from this character?"; color: Theme.gold; wrapMode: Text.Wrap; elide: Text.ElideNone }
            PushButton { objectName: "spellRemoveKeep"; text: "Keep it"; onClicked: drawer.askingRemove = false }
            PushButton {
                objectName: "spellRemoveConfirm"
                text: "Remove"
                onClicked: {
                    drawer.askingRemove = false
                    drawer.removeProblem = drawer.character.spells.removeSpell(drawer.spellId)
                    if (drawer.removeProblem.length === 0) drawer.close()
                }
            }
        }
        PushButton {
            objectName: "spellRemove"
            visible: drawer.removable && drawer.detail.found && !drawer.askingRemove
            Layout.fillWidth: true
            text: "Remove spell"
            onClicked: { drawer.removeProblem = ""; drawer.askingRemove = true }
        }
        PushButton { objectName: "spellDrawerClose"; Layout.fillWidth: true; text: "Close"; onClicked: drawer.close() }
    }
}
