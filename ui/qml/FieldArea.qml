import QtQuick
import QtQuick.Controls.Basic as C

// The house text area (CODING_RULES W-04): the theme's text and font, wrapped lines, a name a screen reader can say (its placeholder, unless
// the page gives one), and Tab that moves on to the next control instead of typing a tab (PLAT-KEY-001: a text area never traps the keyboard).
C.TextArea {
    Keys.onTabPressed: event => { nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); event.accepted = true }
    Keys.onBacktabPressed: event => { nextItemInFocusChain(false).forceActiveFocus(Qt.BacktabFocusReason); event.accepted = true }
    color: Theme.text
    placeholderTextColor: Theme.dim
    font.family: Theme.fontUi
    font.pixelSize: Theme.fontEmphasis
    wrapMode: TextEdit.Wrap
    selectByMouse: true
    selectionColor: Theme.goldDim            // the system's own is a bright blue
    selectedTextColor: Theme.text
    Accessible.name: placeholderText
}
