import QtQuick
import QtQuick.Controls.Basic as C

// The house one-line text box (CODING_RULES W-04): the theme's text, font and field, and a name a screen reader can say (its placeholder,
// unless the page gives one). A labelled form field is FieldText, which is built on it. Everything a TextField does (a validator, Enter,
// editing finished) works on it as it is.
C.TextField {
    color: Theme.text
    placeholderTextColor: Theme.dim
    font.family: Theme.fontUi
    font.pixelSize: Theme.fontEmphasis
    selectByMouse: true
    selectionColor: Theme.goldDim            // the system's own is a bright blue
    selectedTextColor: Theme.text
    Accessible.name: placeholderText
    background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: parent.activeFocus ? Theme.gold : Theme.borderStrong }
}
