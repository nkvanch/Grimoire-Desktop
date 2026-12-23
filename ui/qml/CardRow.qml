import QtQuick
import QtQuick.Layouts

// One ability or spell: what it is, whether it can be used now (and why not), and the button.
Rectangle {
    id: root
    required property var card
    property bool isSpell: false
    signal act(var card)
    signal togglePrepare(var card)
    signal details(var card)   // the name was clicked: show it in full
    signal favorite(var card)  // the star was clicked: star it, or take the star away

    Layout.fillWidth: true
    implicitHeight: row.implicitHeight + 20
    color: "transparent"
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }

    // what keeps it from being used is something the person may go ahead past (the card lists it in `blocks`)
    readonly property bool overridable: !card.available && card.blocks.length > 0
    readonly property bool usable: card.available || overridable
    // a spell that only waits to be prepared: its name is dimmed and Prepare stands beside it, so the row need not say it in red as well
    readonly property bool unprepared: isSpell && card.canPrepare === true && !card.prepared && card.blocks.length === 1 && card.blocks[0].id === "dnd5e.not_prepared"
    // too narrow for the name beside the buttons (a prepared caster's spell has Prepare as well): the DC and the buttons go on a line of their own
    // under the name (found 2026-11-20: in a windowed sheet the name got no room and the buttons went past the column's edge)
    // worked out from the side-by-side sizes below, not from the controls' width: stacking changes that width, and the row would flip back and forth
    readonly property real sideBySideControls: (isSpell && card.saveDc !== undefined ? 84 + 12 : 0) + (isSpell && card.canPrepare === true ? 92 + 12 : 0) + 18 + 12 + 118
    readonly property bool stacked: width > 0 && width < sideBySideControls + (isSpell ? 40 : 0) + 12 + 160

    GridLayout {
        id: row
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        columns: 3
        columnSpacing: Theme.space6
        rowSpacing: Theme.space4

        Rectangle {
            visible: root.isSpell
            Layout.row: 0
            Layout.column: 0
            Layout.alignment: root.stacked ? Qt.AlignTop : Qt.AlignVCenter
            Layout.preferredWidth: 28
            Layout.preferredHeight: 28
            radius: Theme.radiusMd
            color: Theme.surfaceHigh
            border.color: Theme.border
            Text {
                textFormat: Text.PlainText
                anchors.centerIn: parent
                text: root.card.spellLevel === 0 ? "C" : String(root.card.spellLevel)
                color: Theme.gold
                font.family: Theme.fontUi
                font.pixelSize: Theme.fontBodyLarge
            }
        }

        ColumnLayout {
            Layout.row: 0
            Layout.column: 1
            Layout.fillWidth: true
            Layout.preferredWidth: 100   // a small preferred width: the buttons keep their size and the text takes what is left
            Layout.minimumWidth: 0
            spacing: Theme.space1
            Label {
                objectName: "cardName_" + root.card.featureId
                Layout.fillWidth: true
                text: root.card.name + (root.card.concentration ? "  (concentration)" : "")
                font.weight: Font.Medium
                color: root.usable && !root.unprepared ? Theme.text : Theme.dim
                elide: Text.ElideRight
                Tappable { anchors.fill: parent; name: "What " + root.card.name + " does"; onClicked: root.details(root.card) }
            }
            Label {
                Layout.fillWidth: true
                text: root.card.layer2.length > 0 ? root.card.layer2 : root.card.layer1
                color: Theme.dim
                font.pixelSize: Theme.fontBody
                elide: Text.ElideRight
            }
            Label {
                objectName: "cardNote_" + root.card.featureId
                Layout.fillWidth: true
                visible: (root.card.layer3 || "").length > 0
                text: root.card.layer3 || ""
                color: Theme.rules
                font.pixelSize: Theme.fontBody
                wrapMode: Text.Wrap
                elide: Text.ElideNone
            }
            Label {
                Layout.fillWidth: true
                visible: root.card.unsupported.length > 0 || (!root.card.available && root.card.reason.length > 0 && !root.unprepared)
                text: root.card.unsupported.length > 0 ? root.card.unsupported : root.card.reason
                color: Theme.red
                font.pixelSize: Theme.fontBody
                elide: Text.ElideRight
            }
        }

        RowLayout {
            id: controls
            Layout.row: root.stacked ? 1 : 0
            Layout.column: root.stacked ? 0 : 2
            Layout.columnSpan: root.stacked ? 2 : 1
            Layout.fillWidth: root.stacked
            // on its own line the DC and the buttons take less room (the layout did not narrow them, measured 2026-11-20): about 280 px in all
            spacing: root.stacked ? Theme.space4 : Theme.space6
            Item { visible: root.stacked; Layout.fillWidth: true }   // on its own line the buttons keep to the right
            Text {
                textFormat: Text.PlainText
                visible: root.isSpell && root.card.saveDc !== undefined
                text: "DC " + root.card.saveDc + "  " + root.card.attackBonus
                color: Theme.muted
                font.family: Theme.fontUi
                font.pixelSize: Theme.fontBody
                Layout.preferredWidth: root.stacked ? implicitWidth : 84
                horizontalAlignment: Text.AlignRight
            }
            PushButton {
                visible: root.isSpell && root.card.canPrepare === true
                text: root.card.prepared ? "Prepared" : "Prepare"
                flat: root.card.prepared
                primary: false
                Layout.preferredWidth: root.stacked ? 84 : 92
                implicitHeight: 28
                onClicked: root.togglePrepare(root.card)
            }
            Text {
                textFormat: Text.PlainText
                objectName: "cardStar_" + root.card.featureId
                text: root.card.favorite ? "\u2605" : "\u2606"
                color: root.card.favorite ? Theme.gold : Theme.dim
                font.pixelSize: Theme.fontTitle
                Tappable {
                    anchors.fill: parent
                    anchors.margins: -Theme.space3
                    name: (root.card.favorite ? "Take " + root.card.name + " out of the favorites" : "Make " + root.card.name + " a favorite")
                    onClicked: root.favorite(root.card)
                }
            }
            PushButton {
                objectName: "cardAct_" + root.card.featureId
                text: root.card.available ? (root.isSpell ? "Cast" : "Use") : (root.overridable ? "Overrule…" : (root.isSpell ? "Cast" : "Use"))
                enabled: root.usable && root.card.unsupported.length === 0
                tinted: root.card.available
                flat: root.unprepared
                Layout.preferredWidth: root.stacked ? 88 : 118
                implicitHeight: 28
                onClicked: root.act(root.card)
            }
        }
    }
}
