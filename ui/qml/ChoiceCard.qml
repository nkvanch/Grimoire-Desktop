import QtQuick
import QtQuick.Layouts
import Grimoire

// A choice as a card: what it is called and a line about it; the picked one is tinted and outlined.
Rectangle {
    id: cc
    property string title: ""
    property string detail: ""
    property string badge: ""          // a short mark beside the name (a class's hit die)
    property color badgeTint: Theme.muted
    property string note: ""           // a line of its own under the name (what a species adds to the scores)
    property string source: ""         // where it comes from: SRD 5.1, Non-SRD, Homebrew
    property color tint: Theme.gold
    property bool on: false
    property bool hasDetails: false
    property string iconUri: ""        // the record's picture, as a small icon beside the name (photos plan)
    signal picked()
    signal detailsRequested()
    implicitHeight: note.length > 0 ? 116 : 96
    radius: Theme.radius2xl
    border.color: Theme.gold; border.width: on ? 1 : 0
    color: on ? Theme.picked : (ccArea.containsMouse ? Theme.surfaceHigh : Theme.surface)
    readonly property color ink: on ? Theme.pickedInk : Theme.text
    readonly property color inkSoft: on ? Theme.pickedInk : Theme.muted
    Tappable { id: ccArea; anchors.fill: parent; hoverEnabled: true; name: cc.title; checkable: true; checked: cc.on; ringRadius: 12; onClicked: cc.picked() }
    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.space8
        anchors.rightMargin: Theme.space6
        anchors.topMargin: Theme.space5
        anchors.bottomMargin: Theme.space4
        spacing: Theme.space1
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            Image {
                objectName: "cardPicture"
                visible: cc.iconUri.length > 0
                source: cc.iconUri
                Layout.preferredWidth: 28; Layout.preferredHeight: 28
                sourceSize.width: 56; sourceSize.height: 56
                fillMode: Image.PreserveAspectCrop
                Accessible.ignored: true   // the card is named after its title
            }
            Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: cc.title; color: cc.ink; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.DemiBold; elide: Text.ElideRight }
            Rectangle {
                visible: cc.badge.length > 0
                Layout.preferredHeight: 20; Layout.preferredWidth: badgeText.implicitWidth + 14; radius: Theme.radiusMd
                color: cc.on ? Theme.surface : Theme.surfaceHigh
                Text { textFormat: Text.PlainText; id: badgeText; anchors.centerIn: parent; text: cc.badge; color: cc.on ? Theme.pickedInk : cc.badgeTint; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold }
            }
            Text { textFormat: Text.PlainText; visible: cc.on; text: "✓"; color: cc.ink; font.pixelSize: Theme.fontTitleSmall; font.weight: Font.Bold }
        }
        Rectangle {
            visible: cc.note.length > 0
            Layout.preferredHeight: 20
            Layout.preferredWidth: Math.min(noteText.implicitWidth + 16, cc.width - 36)
            radius: Theme.radiusMd
            color: cc.on ? Theme.surface : Theme.surfaceHigh
            Text { textFormat: Text.PlainText; id: noteText; anchors.centerIn: parent; width: parent.width - 12; text: cc.note; color: cc.ink; elide: Text.ElideRight; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel; horizontalAlignment: Text.AlignHCenter }
        }
        Label { Layout.fillWidth: true; Layout.fillHeight: true; text: cc.detail; color: cc.inkSoft; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideRight; maximumLineCount: 2 }
        RowLayout {
            visible: cc.hasDetails || cc.source.length > 0
            Layout.fillWidth: true
            Rectangle {
                visible: cc.source.length > 0
                Layout.preferredHeight: 18; Layout.preferredWidth: sourceText.implicitWidth + 12; radius: Theme.radiusMd
                color: cc.on ? Theme.surface : Theme.surfaceHigh
                Text {
                    textFormat: Text.PlainText
                    id: sourceText; anchors.centerIn: parent; text: cc.source
                    color: cc.on ? Theme.pickedInk : (cc.source === "Homebrew" ? Theme.homebrew : (cc.source === "Non-SRD" ? Theme.red : Theme.muted))
                    font.family: Theme.fontUi; font.pixelSize: Theme.fontFine
                }
            }
            Item { Layout.fillWidth: true }
            Text {
                textFormat: Text.PlainText
                visible: cc.hasDetails
                text: "Details \u203A"
                color: cc.on ? Theme.pickedInk : Theme.gold
                font.family: Theme.fontUi; font.pixelSize: Theme.fontBody; font.weight: Font.Medium
                Tappable { anchors.fill: parent; anchors.margins: -Theme.space3; name: "Details of " + cc.title; onClicked: cc.detailsRequested() }
            }
        }
    }
}
