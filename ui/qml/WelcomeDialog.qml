import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// The welcome on first launch (D5; the phone's app/onboarding.tsx): three screens, skippable, ending with "Use the sample character" or
// "Create a character". Any way out marks it as seen.
C.Popup {
    id: welcome
    objectName: "welcomeDialog"
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 520
    padding: Theme.space16
    closePolicy: C.Popup.NoAutoClose
    property int panel: 0
    property string error: ""
    signal sampleRequested()
    signal createRequested()

    readonly property var panels: [
        { title: "Welcome to Grimoire", body: "A table companion for 5th-edition-compatible tabletop games. Character sheets, campaigns and live play, built for playing at a real table." },
        { title: "Offline-first, always", body: "Everything lives on your computer. Live play connects devices directly over the same network: no account, no internet required, no data leaves the room." },
        { title: "Ready to start?", body: "Create your own character, or explore a ready-made level-3 Fighter to see how everything works first." }
    ]
    readonly property bool last: panel === panels.length - 1

    function openWelcome() { panel = 0; error = ""; open() }
    function finish() { appSettings.welcomeDone = true; close() }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius4xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.6) }

    contentItem: ColumnLayout {
        spacing: Theme.space8
        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            PushButton { objectName: "welcomeSkip"; visible: !welcome.last; text: "Skip"; implicitHeight: 28; onClicked: welcome.finish() }
        }
        Text {
            textFormat: Text.PlainText
            objectName: "welcomeTitle"
            Layout.fillWidth: true
            text: welcome.panels[welcome.panel].title
            color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontDisplaySmall; font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
        }
        Text {
            textFormat: Text.PlainText
            Layout.fillWidth: true
            text: welcome.panels[welcome.panel].body
            color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; lineHeight: 1.3
            wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter
        }
        Row {
            Layout.alignment: Qt.AlignHCenter
            spacing: Theme.space4
            Repeater {
                model: welcome.panels.length
                delegate: Rectangle { required property int index; width: 8; height: 8; radius: Theme.radiusFull; color: index === welcome.panel ? Theme.gold : Theme.border }
            }
        }
        Label { visible: welcome.error.length > 0; Layout.fillWidth: true; text: welcome.error; textFormat: Text.PlainText; color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap }
        PushButton { objectName: "welcomeNext"; visible: !welcome.last; Layout.fillWidth: true; primary: true; text: "Next"; onClicked: welcome.panel += 1 }
        PushButton { objectName: "welcomeSample"; visible: welcome.last; Layout.fillWidth: true; primary: true; text: "Use the sample character"; onClicked: welcome.sampleRequested() }
        PushButton { objectName: "welcomeCreate"; visible: welcome.last; Layout.fillWidth: true; text: "Create a character"; onClicked: { welcome.finish(); welcome.createRequested() } }
    }
}
