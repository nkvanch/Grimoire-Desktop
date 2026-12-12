import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// The info page: what this character has chosen, in one place. The species, class and background can be read in full, as they were when they were picked.
C.Popup {
    id: info
    objectName: "characterInfoDialog"
    modal: true
    focus: true
    parent: C.Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(640, parent ? parent.width - 80 : 640)
    height: Math.min(parent ? parent.height - 80 : 720, 760)
    padding: Theme.space12
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property var character: null
    property var sections: []

    function openDialog() {
        sections = character.characterInfo()
        open()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        spacing: Theme.space6
        Text { textFormat: Text.PlainText; text: "Character info"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadline; font.weight: Font.DemiBold }
        Label { text: info.character ? info.character.name : ""; textFormat: Text.PlainText; color: Theme.muted; font.pixelSize: Theme.fontEmphasis }
        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentHeight: column.implicitHeight
            C.ScrollBar.vertical: C.ScrollBar {}
            ColumnLayout {
                id: column
                width: parent.width - 14
                spacing: Theme.space9
                Repeater {
                    model: info.sections
                    delegate: ColumnLayout {
                        id: section
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Theme.space3
                        Label { text: section.modelData.title.toUpperCase(); color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }
                        Repeater {
                            model: section.modelData.rows
                            delegate: RowLayout {
                                id: infoRow
                                objectName: "infoRow"
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: Theme.space6
                                Label {
                                    Layout.preferredWidth: 190
                                    Layout.alignment: Qt.AlignTop
                                    text: infoRow.modelData.label
                                    textFormat: Text.PlainText
                                    color: Theme.dim; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap
                                }
                                Label {
                                    Layout.fillWidth: true
                                    Layout.alignment: Qt.AlignTop
                                    text: infoRow.modelData.value
                                    textFormat: Text.PlainText
                                    color: Theme.text; font.pixelSize: Theme.fontEmphasis; wrapMode: Text.Wrap
                                }
                                PushButton {
                                    visible: infoRow.modelData.kind.length > 0
                                    objectName: "infoRead"
                                    Layout.alignment: Qt.AlignTop
                                    text: "Read"; implicitHeight: 26
                                    onClicked: detail.openFor(infoRow.modelData.kind, infoRow.modelData.id, Theme.gold, true)
                                }
                            }
                        }
                    }
                }
            }
        }
        PushButton { Layout.alignment: Qt.AlignHCenter; text: "Close"; onClicked: info.close() }
    }

    CreationDetailDialog { id: detail; objectName: "infoDetailDialog"; character: info.character; readOnly: true }
}
