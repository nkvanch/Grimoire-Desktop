import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Which campaigns this character plays in, from the character's own page: the same party list the campaigns page edits, seen from the other side.
C.Popup {
    id: root
    property var campaigns                 // CampaignViewModel
    property string characterId: ""
    property string characterName: ""
    property var rows: []

    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 420
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside

    function openFor(id, name) {
        characterId = id
        characterName = name
        refresh()
        open()
    }
    function refresh() { rows = campaigns ? campaigns.membership(characterId) : [] }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        objectName: "campaignMembershipDialog"
        spacing: Theme.space5
        Text { textFormat: Text.PlainText; text: "Campaigns"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
        Label {
            text: root.rows.length === 0 ? "There are no campaigns yet. Make one on the Campaigns page, then choose the parties here."
                                         : "Choose the campaigns " + root.characterName + " plays in."
            color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        Repeater {
            model: root.rows
            delegate: Rectangle {
                id: row
                required property var modelData
                Layout.fillWidth: true
                implicitHeight: row.modelData.notice.length > 0 ? 70 : 44
                radius: Theme.radiusLg
                color: Theme.surface
                border.color: Theme.surface
                Toggle {
                    objectName: "membership_" + row.modelData.id
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: Theme.space6
                    anchors.rightMargin: Theme.space6
                    anchors.verticalCenterOffset: row.modelData.notice.length > 0 ? -12 : 0
                    text: row.modelData.name
                    checked: row.modelData.member
                    onToggled: {
                        root.campaigns.setMembership(root.characterId, row.modelData.id, !row.modelData.member)
                        root.refresh()
                    }
                }
                Label {
                    objectName: "membershipNotice_" + row.modelData.id
                    visible: row.modelData.notice.length > 0
                    anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                    anchors.leftMargin: Theme.space6; anchors.rightMargin: Theme.space6; anchors.bottomMargin: Theme.space3
                    text: row.modelData.notice
                    color: Theme.gold; font.pixelSize: Theme.fontLabel; elide: Text.ElideRight
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            PushButton { objectName: "campaignMembershipDone"; text: "Done"; primary: true; onClicked: root.close() }
        }
    }
}
