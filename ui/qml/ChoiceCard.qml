import QtQuick
import QtQuick.Layouts
import Grimoire

// A choice as a card: what it is called, a line about it, a colour of its own; picked ones are lit.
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
    color: Qt.rgba(tint.r, tint.g, tint.b, on ? 0.22 : (ccArea.containsMouse ? 0.12 : 0.06))
    border.color: on ? tint : Qt.rgba(tint.r, tint.g, tint.b, 0.35)
    border.width: on ? 2 : 1
    Rectangle { x: 0; y: 12; width: 4; height: parent.height - 24; radius: Theme.radiusFull; color: cc.tint; opacity: cc.on ? 1 : 0.5 }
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
            Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: cc.title; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.DemiBold; elide: Text.ElideRight }
            Rectangle {
                visible: cc.badge.length > 0
                Layout.preferredHeight: 20; Layout.preferredWidth: badgeText.implicitWidth + 14; radius: Theme.radiusFull
                color: Qt.rgba(cc.badgeTint.r, cc.badgeTint.g, cc.badgeTint.b, 0.25)
                border.color: cc.badgeTint
                Text { textFormat: Text.PlainText; id: badgeText; anchors.centerIn: parent; text: cc.badge; color: cc.badgeTint; font.family: Theme.fontMono; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold }
            }
            Text { textFormat: Text.PlainText; visible: cc.on; text: "✓"; color: cc.tint; font.pixelSize: Theme.fontTitleSmall; font.weight: Font.Bold }
        }
        Rectangle {
            visible: cc.note.length > 0
            Layout.preferredHeight: 20
            Layout.preferredWidth: Math.min(noteText.implicitWidth + 16, cc.width - 36)
            radius: Theme.radiusFull
            color: Qt.rgba(cc.tint.r, cc.tint.g, cc.tint.b, 0.22)
            Text { textFormat: Text.PlainText; id: noteText; anchors.centerIn: parent; width: parent.width - 12; text: cc.note; color: Theme.text; elide: Text.ElideRight; font.family: Theme.fontMono; font.pixelSize: Theme.fontLabel; horizontalAlignment: Text.AlignHCenter }
        }
        Label { Layout.fillWidth: true; Layout.fillHeight: true; text: cc.detail; color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideRight; maximumLineCount: 2 }
        RowLayout {
            visible: cc.hasDetails || cc.source.length > 0
            Layout.fillWidth: true
            Rectangle {
                visible: cc.source.length > 0
                Layout.preferredHeight: 18; Layout.preferredWidth: sourceText.implicitWidth + 12; radius: Theme.radiusFull
                color: cc.source === "Homebrew" ? Qt.rgba(Theme.homebrew.r, Theme.homebrew.g, Theme.homebrew.b, 0.2)
                       : (cc.source === "Non-SRD" ? Qt.rgba(Theme.red.r, Theme.red.g, Theme.red.b, 0.18) : Theme.surfaceHigh)
                border.color: cc.source === "Homebrew" ? Theme.homebrew : (cc.source === "Non-SRD" ? Theme.red : Theme.border)
                Text {
                    textFormat: Text.PlainText
                    id: sourceText; anchors.centerIn: parent; text: cc.source
                    color: cc.source === "Homebrew" ? Theme.homebrew : (cc.source === "Non-SRD" ? Theme.red : Theme.muted)
                    font.family: Theme.fontUi; font.pixelSize: Theme.fontFine
                }
            }
            Item { Layout.fillWidth: true }
            Text {
                textFormat: Text.PlainText
                visible: cc.hasDetails
                text: "Details \u203A"
                color: cc.tint
                font.family: Theme.fontUi; font.pixelSize: Theme.fontBody; font.weight: Font.Medium
                Tappable { anchors.fill: parent; anchors.margins: -Theme.space3; name: "Details of " + cc.title; onClicked: cc.detailsRequested() }
            }
        }
    }
}
