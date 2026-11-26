import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Taking a pending choice in a dialog: the same body the Builder shows in its steps (ChoicePanel), in a window over the page. The sheet uses it for its
// waiting choices, and the Builder for the ones that are not ordinary (an ability score improvement, a feat).
C.Popup {
    id: choiceDialog
    property alias character: panel.character          // the CharacterViewModel whose choice is taken
    signal createRequested(string kind, var resumeState)
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 540
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside

    function openFor(c) { panel.openFor(c); open() }
    function openForExtraFeat() { panel.openForExtraFeat(); open() }
    function resumeFor(c, state, kind) { panel.resumeFor(c, state, kind); open() }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
    contentItem: ChoicePanel {
        id: panel
        onFinished: choiceDialog.close()
        onCreateRequested: (kind, state) => choiceDialog.createRequested(kind, state)
    }
}
