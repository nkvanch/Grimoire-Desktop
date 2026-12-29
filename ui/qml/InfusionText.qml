import QtQuick
import QtQuick.Layouts
import Grimoire

// What an infusion is, the same wherever one is listed: its name, its level and kind of item, where it is, what it does, and who counts it.
ColumnLayout {
    id: root
    property var infusion
    property string place: ""
    spacing: Theme.space1
    Label { Layout.fillWidth: true; text: root.infusion.name; textFormat: Text.PlainText; font.weight: Font.Medium }
    Label {
        Layout.fillWidth: true
        text: [root.infusion.homebrew ? "Homebrew" : "", root.infusion.level > 0 ? "Level " + root.infusion.level : "", root.infusion.itemType, root.place].filter(t => t.length > 0).join("  ·  ")
        textFormat: Text.PlainText
        color: Theme.dim; font.pixelSize: Theme.fontLabel; wrapMode: Text.Wrap; elide: Text.ElideNone
    }
    Label {
        Layout.fillWidth: true
        visible: text.length > 0
        text: root.infusion.description
        textFormat: Text.PlainText
        color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
    }
    Label {
        Layout.fillWidth: true
        visible: !root.infusion.applied
        text: "The app does not count this one, play it from its text."
        color: Theme.rules; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
    }
}
