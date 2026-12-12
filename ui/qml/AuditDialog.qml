import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// "Why is this number what it is?" (src/components/sheet/AuditModal.tsx, the Technical half — the Plain-sentence mode isn't
// built natively yet). One shared popup for every explainable stat: ability scores, saves, skills, initiative, passive
// scores, spell save DC/attack, ki save DC.
C.Popup {
    id: auditDialog
    property var character
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 360
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property string title: ""
    property var parts: []
    readonly property int total: parts.reduce((sum, p) => sum + p.value, 0)

    function openFor(statId, label) {
        title = label
        parts = character.explainStat(statId)
        open()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        spacing: Theme.space5
        Text {
            textFormat: Text.PlainText
            Layout.alignment: Qt.AlignHCenter
            text: auditDialog.title + " = " + auditDialog.total
            color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitleSmall; font.weight: Font.DemiBold
        }
        Label {
            visible: auditDialog.parts.length === 0
            Layout.alignment: Qt.AlignHCenter
            text: "Nothing is contributing to this number yet."
            color: Theme.dim; font.pixelSize: Theme.fontBodyLarge
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.space2
            Repeater {
                model: auditDialog.parts
                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    Label { text: modelData.label; Layout.fillWidth: true; color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight }
                    Text {
                        textFormat: Text.PlainText
                        text: (modelData.value >= 0 ? "+" : "") + modelData.value
                        color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontBodyLarge
                    }
                }
            }
        }
        PushButton { Layout.alignment: Qt.AlignHCenter; text: "Close"; onClicked: auditDialog.close() }
    }
}
