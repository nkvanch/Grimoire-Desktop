import QtQuick
import QtQuick.Layouts

// A row of chips to pick from: one value, or several (`multi`). Options are strings, or {id, label}.
// A short list of one-of-N choices is drawn as one segmented control; anything longer, or any multi-select, as pills.
Flow {
    id: root
    property var options: []
    property var value: ""
    property bool multi: false
    property bool pills: false          // always draw pills, however short the list
    signal picked(var id)
    property string label: ""           // what a screen reader calls the row (optional)
    spacing: Theme.space3

    // the keyboard: the row is one tab stop; Left and Right move between the options (picking at once in a one-of-N row), Space and Enter pick
    activeFocusOnTab: enabled && visible && options.length > 0
    property int cursor: 0
    // the arrow keys start from what is picked, however it was picked (the mouse, the program, the keys)
    function syncCursor() { cursor = Math.max(0, options.findIndex(o => isOn(o))) }
    onValueChanged: syncCursor()
    onOptionsChanged: syncCursor()
    Component.onCompleted: syncCursor()
    readonly property var cursorOption: options.length > 0 ? options[Math.min(cursor, options.length - 1)] : undefined
    // a click never gives this row the focus (its chips' MouseAreas do not take it), so having the focus means the keyboard brought it here, unless
    // the window's dialog rule put it here for a dialog opened with the mouse (quietFocus). Qt 6.8 has no focusReason on a plain Item.
    property bool quietFocus: false
    readonly property bool keyboardFocus: activeFocus && (!quietFocus || cursorMoved)
    property bool cursorMoved: false
    onActiveFocusChanged: if (!activeFocus) { cursorMoved = false; quietFocus = false }
    function step(by) {
        if (options.length === 0) return
        // nothing picked yet: the first press picks the first option rather than skipping it
        if (multi || options.some(o => isOn(o))) cursor = (cursor + by + options.length) % options.length
        cursorMoved = true
        if (!multi) picked(idOf(options[cursor]))
    }
    Keys.onLeftPressed: step(-1)
    Keys.onRightPressed: step(1)
    Keys.onSpacePressed: event => { if (!event.isAutoRepeat && cursorOption !== undefined) picked(idOf(cursorOption)); event.accepted = true }
    Keys.onReturnPressed: event => { if (!event.isAutoRepeat && cursorOption !== undefined) picked(idOf(cursorOption)); event.accepted = true }
    Keys.onEnterPressed: event => { if (!event.isAutoRepeat && cursorOption !== undefined) picked(idOf(cursorOption)); event.accepted = true }
    Accessible.role: Accessible.Grouping
    // the focus stays on the row, so the row says what the arrow keys are on
    Accessible.name: (label ? label + ": " : "") + (cursorOption !== undefined ? labelOf(cursorOption) : "")
    // in a layout this may be narrower than its options would like: the segments then shorten their labels. It never makes the layout around it wider (a switch of
    // two segments held every line of a narrow panel at its own width, and the panel's text ran off the window)
    Layout.minimumWidth: 0

    function idOf(option) { return typeof option === "string" ? option : option.id }
    function labelOf(option) { return typeof option === "string" ? option : option.label }
    function isOn(option) {
        const id = idOf(option)
        return multi ? (value && value.indexOf(id) >= 0) : value === id
    }

    FontMetrics { id: metrics; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
    readonly property real segmentWidth: {
        let widest = 0
        for (const o of options) widest = Math.max(widest, metrics.advanceWidth(labelOf(o)))
        return widest + 32
    }
    readonly property bool segmented: !pills && !multi && options.length >= 2 && options.length <= 5 && segmentWidth <= 190

    // one control, hairlines between the segments
    Rectangle {
        visible: root.segmented
        width: root.segmented ? (root.width > 0 ? root.width : root.segmentWidth * root.options.length) : 0   // the width it is given, else what its labels need
        height: 38
        radius: Theme.radiusLg
        color: "transparent"
        border.color: Theme.border
        clip: true
        Row {
            anchors.fill: parent
            Repeater {
                model: root.segmented ? root.options : []
                delegate: Rectangle {
                    id: segment
                    required property var modelData
                    required property int index
                    readonly property bool on: root.isOn(modelData)
                    width: parent.width / root.options.length
                    height: parent.height
                    color: on ? Qt.alpha(Theme.gold, 0.12) : (segArea.containsMouse ? Qt.rgba(1, 1, 1, 0.03) : "transparent")
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: root.labelOf(modelData)
                    Accessible.checkable: true
                    Accessible.checked: on
                    Accessible.onPressAction: root.picked(root.idOf(modelData))
                    Rectangle {
                        objectName: "focusRing"
                        visible: root.keyboardFocus && root.cursor === segment.index
                        anchors.fill: parent; anchors.margins: Theme.space1
                        radius: Theme.radiusMd; color: "transparent"; border.color: Theme.focus; border.width: 2
                    }
                    Rectangle { visible: segment.index < root.options.length - 1; anchors.right: parent.right; width: 1; height: parent.height; color: Theme.border }
                    Text {
                        textFormat: Text.PlainText
                        anchors.centerIn: parent
                        width: Math.min(implicitWidth, parent.width - 8)
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignHCenter
                        text: root.labelOf(segment.modelData)
                        color: segment.on ? Theme.gold : Theme.muted
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.fontBodyLarge
                        font.weight: segment.on ? Font.Medium : Font.Normal
                    }
                    MouseArea { id: segArea; anchors.fill: parent; hoverEnabled: true; onClicked: root.picked(root.idOf(segment.modelData)) }
                }
            }
        }
    }

    // pills
    Repeater {
        model: root.segmented ? [] : root.options
        delegate: Rectangle {
            id: chip
            required property var modelData
            required property int index
            Accessible.role: root.multi ? Accessible.CheckBox : Accessible.RadioButton
            Accessible.name: root.labelOf(modelData)
            Accessible.checkable: true
            Accessible.checked: on
            Accessible.onPressAction: root.picked(root.idOf(modelData))
            Rectangle {
                objectName: "focusRing"
                visible: root.keyboardFocus && root.cursor === chip.index
                anchors.fill: parent; anchors.margins: -Theme.space1
                radius: Theme.radius4xl; color: "transparent"; border.color: Theme.focus; border.width: 2
            }
            readonly property bool on: root.isOn(modelData)
            // an option may name its own colour (a kind of content): a dot always, the whole chip when it is the one picked
            readonly property bool tinted: typeof modelData === "object" && modelData.color !== undefined
            readonly property color accent: tinted ? modelData.color : Theme.gold
            width: chipText.implicitWidth + 24 + (tinted ? 14 : 0)
            height: 28
            radius: Theme.radiusFull
            color: on ? Qt.rgba(accent.r, accent.g, accent.b, 0.16) : Theme.surfaceHigh
            border.color: on ? (tinted ? accent : Theme.goldDim) : Theme.border
            Rectangle {
                visible: chip.tinted
                x: 11; anchors.verticalCenter: parent.verticalCenter
                width: 8; height: 8; radius: Theme.radiusFull
                color: chip.accent
            }
            Text {
                textFormat: Text.PlainText
                id: chipText
                anchors.centerIn: parent
                anchors.horizontalCenterOffset: chip.tinted ? 7 : 0
                text: root.labelOf(chip.modelData)
                color: chip.on ? (chip.tinted ? Theme.text : Theme.gold) : Theme.muted
                font.family: Theme.fontUi
                font.pixelSize: Theme.fontBodyLarge
            }
            MouseArea { anchors.fill: parent; onClicked: root.picked(root.idOf(chip.modelData)) }
        }
    }
}
