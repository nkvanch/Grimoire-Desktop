import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Swapping an already-held Fighting Style / Metamagic / Eldritch Invocation / similar pool pick for another from the same
// choice's pool (G06) — core/ruleset/dnd5e/rules/Choices.h's replacePoolOption. A locked option still shows its row (greyed, with the
// reason) rather than disappearing, matching mobile's own ReplaceChoicePanel treatment.
C.Popup {
    id: replaceDialog
    property var character
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 440
    height: Math.min(480, (C.Overlay.overlay ? C.Overlay.overlay.height : 480) - 40)
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property var picking: null   // {choiceId, optionId, label, rule} once a row is chosen to replace
    property string error: ""

    function openDialog() {
        picking = null
        error = ""
        heldList.model = replaceDialog.character ? replaceDialog.character.progression.replaceablePoolOptions() : []   // read when it opens: a plain call is not re-read as choices change
        open()
    }
    function pick(row) {
        if (row.blockedBy && row.blockedBy.length > 0) return   // locked: nothing to do until the dependent is gone
        picking = row
        candidates.model = replaceDialog.character.progression.poolOptionCandidates(row.choiceId, row.optionId)
    }
    function confirm(newOptionId, overruled) {
        const why = replaceDialog.character.progression.replacePoolOption(picking.choiceId, picking.optionId, newOptionId, overruled || [])
        if (why.length > 0) { error = why; return }
        close()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: ColumnLayout {
        spacing: Theme.space5
        Text {
            textFormat: Text.PlainText
            text: replaceDialog.picking ? "Replace " + replaceDialog.picking.label + " with…" : "Replace an option"
            color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitleSmall; font.weight: Font.DemiBold
        }
        Label { objectName: "swapError"; visible: replaceDialog.error.length > 0; text: replaceDialog.error; color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; Layout.fillWidth: true }
        // refused for a prerequisite the swap itself takes away: the person may go ahead anyway
        PushButton {
            objectName: "overruleSwap"
            visible: replaceDialog.error.length > 0 && replaceDialog.character.overrulable.reasons !== undefined && replaceDialog.character.overrulable.reasons.length > 0
            text: "Overrule"
            implicitHeight: 28
            onClicked: { replaceDialog.character.overruleLast(); replaceDialog.close() }
        }

        // step 1: which held option to replace
        ListView {
            id: heldList
            visible: !replaceDialog.picking
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: Theme.space3
            model: []
            delegate: Rectangle {
                id: optionRow
                required property var modelData
                readonly property bool locked: optionRow.modelData.blockedBy && optionRow.modelData.blockedBy.length > 0
                width: ListView.view.width
                height: 52
                radius: Theme.radiusLg
                color: Theme.surface
                border.color: Theme.surface
                opacity: locked ? 0.55 : 1.0
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.space4
                    spacing: Theme.space1
                    Label { text: optionRow.modelData.label; color: Theme.text; elide: Text.ElideRight }
                    Label {
                        text: optionRow.locked ? "Needed by " + optionRow.modelData.blockedBy : optionRow.modelData.rule
                        color: optionRow.locked ? Theme.red : Theme.dim
                        font.pixelSize: Theme.fontLabel; elide: Text.ElideRight; Layout.fillWidth: true
                    }
                }
                Tappable { anchors.fill: parent; enabled: !optionRow.locked; name: optionRow.modelData.label; onClicked: replaceDialog.pick(optionRow.modelData) }
            }
        }

        // step 2: pick the replacement from the same choice's own pool
        ListView {
            id: candidates
            visible: !!replaceDialog.picking
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: Theme.space3
            delegate: Rectangle {
                id: candidateRow
                required property var modelData
                readonly property bool locked: candidateRow.modelData.unmet && candidateRow.modelData.unmet.length > 0
                width: ListView.view.width
                height: 40
                radius: Theme.radiusLg
                color: Theme.surface
                border.color: Theme.surface
                opacity: locked ? 0.55 : 1.0
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.space5
                    anchors.rightMargin: Theme.space5
                    Label { text: candidateRow.modelData.label; Layout.fillWidth: true; elide: Text.ElideRight }
                    Label { visible: candidateRow.modelData.homebrew === true; text: "Homebrew"; color: Theme.homebrew; font.pixelSize: Theme.fontBody }
                    Label {
                        visible: candidateRow.locked
                        text: candidateRow.locked ? candidateRow.modelData.unmet.join(", ") : ""
                        color: Theme.red; font.pixelSize: Theme.fontLabel; elide: Text.ElideRight
                    }
                    PushButton {
                        objectName: "overruleCandidate_" + candidateRow.modelData.id
                        visible: candidateRow.locked && candidateRow.modelData.blockedBy !== undefined && candidateRow.modelData.blockedBy.length > 0
                        implicitHeight: 24
                        text: "Overrule"
                        onClicked: replaceDialog.confirm(candidateRow.modelData.id, candidateRow.modelData.blockedBy.map(b => b.id))
                    }
                }
                Tappable { anchors.fill: parent; enabled: !candidateRow.locked; name: candidateRow.modelData.label; onClicked: replaceDialog.confirm(candidateRow.modelData.id) }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { Layout.fillWidth: true; text: replaceDialog.picking ? "Back" : "Close"
                onClicked: { if (replaceDialog.picking) { replaceDialog.picking = null } else { replaceDialog.close() } } }
        }
    }
}
