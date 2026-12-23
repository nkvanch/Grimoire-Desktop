import QtQuick
import QtQuick.Layouts

// A checkbox with a label.
Item {
    id: root
    property string text: ""
    property bool checked: false
    signal toggled()
    implicitHeight: Math.max(28, row.implicitHeight)   // a long label wraps and the box grows with it
    implicitWidth: row.implicitWidth
    Layout.minimumWidth: 0   // never holds a narrow layout at the width of its label on one line
    // a click never gives this item the focus (its MouseArea does not take it), so having the focus means the keyboard brought it here, unless
    // the window's dialog rule put it here for a dialog opened with the mouse (quietFocus). Qt 6.8 has no focusReason on a plain Item.
    property bool quietFocus: false
    onActiveFocusChanged: if (!activeFocus) quietFocus = false
    activeFocusOnTab: enabled && visible
    Keys.onSpacePressed: event => { if (!event.isAutoRepeat) root.toggled(); event.accepted = true }
    Accessible.role: Accessible.CheckBox
    Accessible.name: text
    Accessible.checkable: true
    Accessible.checked: checked
    Accessible.onToggleAction: root.toggled()
    Accessible.onPressAction: root.toggled()
    Rectangle {
        objectName: "focusRing"
        visible: root.activeFocus && !root.quietFocus
        anchors.fill: parent
        anchors.margins: -Theme.space1
        radius: Theme.radiusMd
        color: "transparent"
        border.color: Theme.focus
        border.width: 2
    }

    RowLayout {
        id: row
        anchors.verticalCenter: parent.verticalCenter
        anchors.left: parent.left; anchors.right: parent.right
        spacing: Theme.space5
        Rectangle {
            Layout.alignment: Qt.AlignTop
            Layout.topMargin: Theme.space2
            Layout.preferredWidth: 18
            Layout.preferredHeight: 18
            radius: Theme.radiusMd
            color: root.checked ? Theme.picked : Theme.field
            border.color: root.checked ? Theme.gold : Theme.borderStrong
            Text { textFormat: Text.PlainText; anchors.centerIn: parent; visible: root.checked; text: "✓"; color: Theme.pickedInk; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.DemiBold }
        }
        Label { Layout.fillWidth: true; text: root.text; color: Theme.text; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone }
    }
    MouseArea { anchors.fill: parent; onClicked: root.toggled() }
}
