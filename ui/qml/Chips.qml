import QtQuick
import QtQuick.Layouts

// A row of chips to pick from: one value, or several (`multi`). Options are strings, or {id, label}.
// A short list of one-of-N choices is drawn as one segmented control; anything longer, or any multi-select, as pills. A row that changes what the
// page shows (`tabs`) is words, the picked one underlined. Of a very long list the first ones are drawn, with a search and "Show more" (LongList).
Flow {
    id: root
    property var options: []
    property int first: 60              // how many of a very long list
    property var value: ""
    property bool multi: false
    property bool pills: false          // always draw pills, however short the list
    property bool tabs: false
    signal picked(var id)
    property string label: ""           // what a screen reader calls the row (optional)
    spacing: tabs ? Theme.space6 : Theme.space3

    LongList { id: longList; all: root.options; first: root.first; words: root.labelOf; isPicked: root.isOn }
    readonly property var shown: longList.rows

    // the keyboard: the row is one tab stop; Left and Right move between the options (picking at once in a one-of-N row), Space and Enter pick
    activeFocusOnTab: enabled && visible && options.length > 0
    Keys.enabled: activeFocus           // not the keys of the search inside it
    property int cursor: 0
    // the arrow keys start from what is picked, however it was picked (the mouse, the program, the keys)
    function syncCursor() { cursor = Math.max(0, shown.findIndex(o => isOn(o))) }
    onValueChanged: syncCursor()
    onShownChanged: syncCursor()
    Component.onCompleted: syncCursor()
    readonly property var cursorOption: shown.length > 0 ? shown[Math.min(cursor, shown.length - 1)] : undefined
    // a click never gives this row the focus (its chips' MouseAreas do not take it), so having the focus means the keyboard brought it here, unless
    // the window's dialog rule put it here for a dialog opened with the mouse (quietFocus). Qt 6.8 has no focusReason on a plain Item.
    property bool quietFocus: false
    readonly property bool keyboardFocus: activeFocus && (!quietFocus || cursorMoved)
    property bool cursorMoved: false
    onActiveFocusChanged: if (!activeFocus) { cursorMoved = false; quietFocus = false }
    function step(by) {
        if (shown.length === 0) return
        // nothing picked yet: the first press picks the first option rather than skipping it
        if (multi || shown.some(o => isOn(o))) cursor = (cursor + by + shown.length) % shown.length
        cursorMoved = true
        if (!multi) picked(idOf(shown[cursor]))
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
    // under one another, pills wrap at the column's edge instead of holding the column at the width of the whole row
    Layout.fillWidth: !segmented && parent instanceof ColumnLayout

    function idOf(option) { return typeof option === "string" ? option : option.id }
    function labelOf(option) { return typeof option === "string" ? option : option.label }
    function isOn(option) {
        const id = idOf(option)
        return multi ? (value && value.indexOf(id) >= 0) : value === id
    }

    FontMetrics { id: metrics; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.DemiBold }   // as the picked one is drawn
    readonly property real widestLabel: {
        // a property of the metrics, so the labels are measured again once the font is set (a function call alone is not: every row came out too narrow)
        let widest = metrics.averageCharacterWidth
        for (const o of shown) widest = Math.max(widest, Math.ceil(metrics.advanceWidth(labelOf(o))))
        return widest
    }
    readonly property real segmentWidth: widestLabel + 32
    // given less room than the labels need, the row is pills, which wrap: a label is never shortened
    readonly property bool squeezed: width > 0 && width < (widestLabel + 8) * options.length
    readonly property bool segmented: !pills && !tabs && !multi && options.length >= 2 && options.length <= 5 && segmentWidth <= 190 && !squeezed

    // one control: a tray, and a tinted piece that slides to what is picked
    Rectangle {
        visible: root.segmented
        width: root.segmented ? (root.width > 0 ? root.width : root.segmentWidth * root.options.length) : 0   // the width it is given, else what its labels need
        height: 38
        radius: Theme.radiusMd
        color: Theme.field
        readonly property int pickedIndex: root.segmented ? root.options.findIndex(o => root.isOn(o)) : -1
        Rectangle {
            visible: parent.pickedIndex >= 0
            width: parent.width / Math.max(1, root.options.length) - 6
            height: parent.height - 6
            x: 3 + Math.max(0, parent.pickedIndex) * parent.width / Math.max(1, root.options.length)
            y: 3
            radius: Theme.radiusMd
            color: Theme.picked
            border.color: Theme.gold
            Behavior on x { NumberAnimation { duration: Theme.durationMove; easing.type: Easing.OutCubic } }
        }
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
                    color: "transparent"
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: root.labelOf(modelData)
                    Accessible.checkable: true
                    Accessible.checked: on
                    Accessible.onPressAction: root.picked(root.idOf(modelData))
                    Rectangle {
                        objectName: "focusRing"
                        visible: root.keyboardFocus && root.cursor === segment.index
                        anchors.fill: parent; anchors.margins: Theme.space1
                        radius: Theme.radiusMd; color: "transparent"; border.color: segment.on ? Theme.pickedInk : Theme.focus; border.width: 2
                    }
                    Text {
                        textFormat: Text.PlainText
                        anchors.centerIn: parent
                        width: Math.min(Math.ceil(implicitWidth), parent.width - 8)
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignHCenter
                        text: root.labelOf(segment.modelData)
                        color: segment.on ? Theme.pickedInk : (segArea.containsMouse ? Theme.text : Theme.muted)
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.fontBodyLarge
                        font.weight: segment.on ? Font.DemiBold : Font.Medium
                    }
                    MouseArea { id: segArea; anchors.fill: parent; hoverEnabled: true; onClicked: root.picked(root.idOf(segment.modelData)) }
                }
            }
        }
    }

    // pills
    Loader { active: longList.isLong; visible: active; sourceComponent: LongListSearch { list: longList; implicitHeight: 28 } }
    Repeater {
        model: root.segmented ? [] : root.shown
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
                radius: Theme.radiusMd; color: "transparent"; border.color: Theme.focus; border.width: 2
            }
            readonly property bool on: root.isOn(modelData)
            // an option may name its own colour (a kind of content): a dot always, the whole chip when it is the one picked
            readonly property bool tinted: typeof modelData === "object" && modelData.color !== undefined
            readonly property color accent: tinted ? modelData.color : Theme.gold
            readonly property real around: root.tabs ? 8 : 24 + (tinted ? 14 : 0)
            // a name longer than the whole row wraps inside its pill. Only where the row is given its width: elsewhere the pills are what sets it
            width: Math.min(Math.ceil(chipText.implicitWidth) + around, root.Layout.fillWidth && root.width > 0 ? root.width : Infinity)
            height: Math.max(root.tabs ? 32 : 28, chipText.implicitHeight + Theme.space4)
            radius: root.tabs ? Theme.radiusSm : Theme.radiusMd
            color: root.tabs ? "transparent" : on ? Theme.picked : Theme.surfaceHigh
            border.color: Theme.gold
            border.width: on && !root.tabs ? 1 : 0
            Rectangle { visible: root.tabs && chip.on; anchors.bottom: parent.bottom; width: parent.width; height: 2; color: chip.accent }
            Rectangle {
                visible: chip.tinted && !root.tabs
                x: 11; anchors.verticalCenter: parent.verticalCenter
                width: 8; height: 8; radius: Theme.radiusFull
                color: chip.accent
            }
            Text {
                textFormat: Text.PlainText
                id: chipText
                anchors.centerIn: parent
                anchors.horizontalCenterOffset: chip.tinted && !root.tabs ? 7 : 0
                width: chip.width - chip.around
                wrapMode: Text.Wrap
                text: root.labelOf(chip.modelData)
                color: chip.on ? (root.tabs ? Theme.text : Theme.pickedInk) : (chipArea.containsMouse ? Theme.text : Theme.muted)
                font.family: Theme.fontUi
                font.pixelSize: Theme.fontBodyLarge
            }
            MouseArea { id: chipArea; anchors.fill: parent; hoverEnabled: true; onClicked: root.picked(root.idOf(chip.modelData)) }
        }
    }
    Loader { active: longList.hasMore; visible: active; sourceComponent: LongListMore { list: longList; implicitHeight: 28 } }
}
