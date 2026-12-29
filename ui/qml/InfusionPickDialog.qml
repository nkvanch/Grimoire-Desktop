import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Picking an infusion to learn: one more, or in the place of one known. Past the number the class teaches it asks first.
C.Popup {
    id: dialog
    property var character
    property var ask                    // the AskDialog of the page
    property var replacing: null        // the infusion given up for the one picked; null: one more is learned
    property string picked: ""
    signal createRequested()            // the one wanted is not there yet: it is made in Homebrew
    readonly property var all: character.bag.infusions
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 460
    height: Math.min(560, (C.Overlay.overlay ? C.Overlay.overlay.height : 560) - 40)
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside

    function openFor(infusion) {
        replacing = infusion
        picked = ""
        open()
    }
    function confirm() {
        const bag = character.bag, id = picked, old = replacing, limit = all.limit, known = all.known.length
        close()
        if (old) bag.swapInfusion(old.id, id)
        else if (known < limit) bag.learnInfusion(id)
        else ask.openFor("Learn one more? Your levels teach " + limit + " infusions and you know " + known + ".", "Learn anyway", () => bag.learnInfusion(id))
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        spacing: Theme.space5
        Text {
            Layout.fillWidth: true
            textFormat: Text.PlainText
            text: dialog.replacing ? "Swap " + dialog.replacing.name : "Learn an infusion"
            color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold; wrapMode: Text.Wrap
        }
        Label {
            visible: !!dialog.replacing
            Layout.fillWidth: true
            text: "The rules allow one swap each time you gain a level in the class."
                  + (dialog.replacing && dialog.replacing.place.length > 0 ? " It comes off your " + dialog.replacing.place + "." : "")
            color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        Label {
            visible: dialog.all.learnable.length === 0
            Layout.fillWidth: true
            text: "There is no other infusion this character can learn now."
            color: Theme.dim; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: Theme.space3
            model: dialog.all.learnable
            C.ScrollBar.vertical: C.ScrollBar {}
            delegate: Rectangle {
                id: option
                required property var modelData
                readonly property bool on: dialog.picked === modelData.id
                width: ListView.view.width
                implicitHeight: words.implicitHeight + 2 * Theme.space5
                radius: Theme.radiusLg
                color: on ? Qt.alpha(Theme.gold, 0.15) : Theme.surface
                border.color: on ? Theme.gold : Theme.border
                InfusionText { id: words; anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: Theme.space5; infusion: option.modelData }
                Tappable {
                    objectName: "infusionOption_" + option.modelData.id
                    anchors.fill: parent
                    name: option.modelData.name; checkable: true; checked: option.on
                    onClicked: dialog.picked = option.modelData.id
                }
            }
        }
        PushButton { objectName: "infusionCreate"; text: "+ Create a new homebrew infusion"; onClicked: { dialog.close(); dialog.createRequested() } }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: dialog.close() }
            PushButton {
                objectName: "infusionPickConfirm"
                Layout.fillWidth: true; primary: true
                text: dialog.replacing ? "Swap for this one" : "Learn it"
                enabled: dialog.picked.length > 0
                onClicked: dialog.confirm()
            }
        }
    }
}
