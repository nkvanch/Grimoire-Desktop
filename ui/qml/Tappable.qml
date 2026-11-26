import QtQuick

// A clickable area that works for the keyboard and screen readers as much as for the mouse (PLAT-KEY-001, PLAT-FOCUS-001, PLAT-A11Y-001): it takes the
// tab focus, Enter, Return and Space press it, a ring shows while the keyboard is on it, and a screen reader hears its name and role. Use it instead of a
// bare MouseArea for anything a person clicks. Fill it over what it makes clickable: `Tappable { anchors.fill: parent; name: "Open the sheet"; onClicked: ... }`.
Item {
    id: root
    property string name: ""                 // what a screen reader says; required
    property string description: ""
    property bool checkable: false
    property bool checked: false
    property int role: Accessible.Button
    property real ringRadius: 8
    property alias containsMouse: area.containsMouse
    property alias hoverEnabled: area.hoverEnabled
    property alias cursorShape: area.cursorShape
    property alias pressed: area.pressed
    property bool secondaryEnabled: false        // a second action: right click, or the menu key or Shift+F10 from the keyboard
    signal clicked()
    signal secondaryClicked()

    // a click never gives this item the focus (its MouseArea does not take it), so having the focus means the keyboard brought it here, unless
    // the window's dialog rule put it here for a dialog opened with the mouse (quietFocus). Qt 6.8 has no focusReason on a plain Item.
    property bool quietFocus: false
    property bool reachedByArrows: false   // a row of a long list: the list is one tab stop and the arrow keys reach this (the audit accepts it)
    onActiveFocusChanged: if (!activeFocus) quietFocus = false
    activeFocusOnTab: enabled && visible
    // a held key presses once: the repeats the system sends while it is down are not more presses
    Keys.onSpacePressed: event => { if (!event.isAutoRepeat) root.clicked(); event.accepted = true }
    Keys.onReturnPressed: event => { if (!event.isAutoRepeat) root.clicked(); event.accepted = true }
    Keys.onEnterPressed: event => { if (!event.isAutoRepeat) root.clicked(); event.accepted = true }
    Keys.onPressed: event => {
        if (secondaryEnabled && (event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier)))) { root.secondaryClicked(); event.accepted = true }
    }
    Accessible.role: role
    Accessible.name: name
    Accessible.description: description
    Accessible.checkable: checkable
    Accessible.checked: checked
    Accessible.focusable: true
    Accessible.onPressAction: root.clicked()
    Accessible.onToggleAction: root.clicked()

    MouseArea {
        id: area
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: root.secondaryEnabled ? (Qt.LeftButton | Qt.RightButton) : Qt.LeftButton
        onClicked: mouse => { if (mouse.button === Qt.RightButton) root.secondaryClicked(); else root.clicked() }
    }
    Rectangle {
        objectName: "focusRing"
        visible: root.activeFocus && !root.quietFocus
        anchors.fill: parent
        anchors.margins: -Theme.space1
        radius: root.ringRadius
        color: "transparent"
        border.color: Theme.focus
        border.width: 2
    }
}
