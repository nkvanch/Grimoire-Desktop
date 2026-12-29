import QtQuick
import QtQuick.Controls.Basic as C
import Grimoire

// A pop-up with typed work in it: Escape, a click outside and Cancel ask before the work is thrown away. The dialog gives everything typed as one
// text (`typed`), calls workStarts() once it is filled in, and closeSaved() once the work is kept.
C.Popup {
    id: work
    property string typed: ""
    property string typedAtStart: ""
    readonly property bool changed: typed !== typedAtStart
    function workStarts() { typedAtStart = typed }
    function closeSaved() { workStarts(); close() }
    // `go` at once when nothing was typed, else once the person says so
    function leaveWork(go) {
        if (!changed) { go(); return }
        askLeave.openFor("Throw away what you typed?", "Discard", () => { workStarts(); go() })
    }
    readonly property AskDialog askLeave: AskDialog { parent: work.parent }
    onClosed: if (changed) Qt.callLater(() => { open(); leaveWork(close) })
}
