import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Using an ability or casting a spell when something has to be chosen first.
C.Popup {
    id: useDialog
    // what it uses from the page it sits in
    property var character
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 460
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property var card: ({ name: "", description: "", options: [], payments: [], contexts: [] })
    property string optionId: ""
    property string payKind: ""
    property string payTier: ""
    property string contextKey: ""
    property var blocks: []   // what keeps the card from being used that the person may go ahead past
    // a picked option past its limits (a beast form past the Druid's, decision 10): going ahead overrules them too
    readonly property var pickedOption: { for (const o of card.options) if (o.id === optionId) return o; return ({}) }
    readonly property string pickedReason: pickedOption.overruleReason || ""
    readonly property bool overruling: blocks.length > 0 || pickedReason.length > 0
    property bool showPast: false   // the options past the limits wait behind one row
    readonly property int pastCount: card.options.filter(o => (o.overruleReason || "").length > 0).length
    property bool ritual: false
    function openFor(c) {
        card = c
        optionId = c.options.length > 0 ? c.options[0].id : ""
        payKind = c.payments.length > 0 ? c.payments[0].kind : ""
        payTier = c.payments.length > 0 ? c.payments[0].tier : ""
        contextKey = c.contextKey || ""
        blocks = !c.available && c.blocks ? c.blocks : []
        showPast = false
        ritual = false
        open()
    }
    function go() {
        const ids = blocks.map(b => b.id).concat(pickedReason.length > 0 ? [pickedOption.overruleId] : [])
        character.play.useCard(card.featureId, card.sourceId, optionId, ritual ? "" : payKind, ritual ? "" : payTier, contextKey,
                          overruling ? ids : [], ritual)
        close()
    }
    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
    contentItem: ColumnLayout {
        spacing: Theme.space6
        Text { textFormat: Text.PlainText; text: useDialog.card.name; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold }
        Label {
            Layout.fillWidth: true
            text: useDialog.card.description.length > 260 ? useDialog.card.description.substring(0, 260) + "\u2026" : useDialog.card.description
            color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        // which source casts it
        Label { visible: useDialog.card.contexts.length > 1; text: "Cast as"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Repeater {
            model: useDialog.card.contexts
            delegate: Rectangle {
                id: ctxRow
                required property var modelData
                Layout.fillWidth: true
                implicitHeight: 34
                radius: Theme.radiusLg
                color: useDialog.contextKey === modelData.key ? Qt.alpha(Theme.gold, 0.15) : Theme.surface
                border.color: useDialog.contextKey === modelData.key ? Theme.gold : Theme.border
                Label { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: Theme.space6; text: ctxRow.modelData.label }
                Tappable { anchors.fill: parent; name: ctxRow.modelData.label || ctxRow.modelData.key; role: Accessible.RadioButton; checkable: true; checked: useDialog.contextKey === ctxRow.modelData.key; onClicked: useDialog.contextKey = ctxRow.modelData.key }
            }
        }
        // which option
        Label { visible: useDialog.card.options.length > 0; text: "How"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Repeater {
            model: useDialog.card.options
            delegate: Rectangle {
                id: optRow
                required property var modelData
                objectName: "useOption_" + modelData.id
                visible: (modelData.overruleReason || "").length === 0 || useDialog.showPast
                Layout.fillWidth: true
                implicitHeight: 34
                radius: Theme.radiusLg
                color: useDialog.optionId === modelData.id ? Qt.alpha(Theme.gold, 0.15) : Theme.surface
                border.color: useDialog.optionId === modelData.id ? Theme.gold : Theme.border
                Label { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: Theme.space6; text: optRow.modelData.label }
                Tappable { anchors.fill: parent; name: optRow.modelData.label || optRow.modelData.id; role: Accessible.RadioButton; checkable: true; checked: useDialog.optionId === optRow.modelData.id; onClicked: useDialog.optionId = optRow.modelData.id }
            }
        }
        PushButton {
            objectName: "showPastLimits"
            visible: useDialog.pastCount > 0 && !useDialog.showPast
            Layout.fillWidth: true
            text: "Show " + useDialog.pastCount + " past your limits (Overrule)"
            onClicked: useDialog.showPast = true
        }
        Label {
            objectName: "useOverruleReason"
            visible: useDialog.pickedReason.length > 0
            Layout.fillWidth: true
            text: useDialog.pickedReason
            textFormat: Text.PlainText
            color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        // which slot pays
        Label { visible: useDialog.card.payments.length > 1 && !useDialog.ritual; text: "Slot"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Flow {
            visible: useDialog.card.payments.length > 1 && !useDialog.ritual
            Layout.fillWidth: true
            spacing: Theme.space3
            Repeater {
                model: useDialog.card.payments
                delegate: Rectangle {
                    id: payChip
                    required property var modelData
                    readonly property bool on: useDialog.payKind === modelData.kind && useDialog.payTier === modelData.tier
                    width: chipText.implicitWidth + 20; height: 30; radius: Theme.radiusLg
                    color: on ? Qt.alpha(Theme.gold, 0.15) : Theme.surface
                    border.color: on ? Theme.gold : Theme.border
                    Text { textFormat: Text.PlainText; id: chipText; anchors.centerIn: parent; text: payChip.modelData.label; color: payChip.on ? Theme.gold : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
                    Tappable { anchors.fill: parent; name: payChip.modelData.label || payChip.modelData.kind; role: Accessible.RadioButton; checkable: true; checked: payChip.on; onClicked: { useDialog.payKind = payChip.modelData.kind; useDialog.payTier = payChip.modelData.tier } }
                }
            }
        }
        // overrides
        C.CheckBox { visible: useDialog.card.ritualEligible; text: "Cast as a ritual (no slot)"; checked: useDialog.ritual; onToggled: useDialog.ritual = checked
            contentItem: Text { textFormat: Text.PlainText; text: parent.text; color: Theme.text; leftPadding: parent.indicator.width + Theme.space4; verticalAlignment: Text.AlignVCenter; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge } }
        // what keeps it from being used, and that the person may go ahead past it
        ColumnLayout {
            objectName: "useBlocks"
            visible: useDialog.overruling
            Layout.fillWidth: true
            spacing: Theme.space2
            Label { text: "Standing in the way"; color: Theme.red; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
            Repeater {
                model: useDialog.blocks
                delegate: Label {
                    required property var modelData
                    Layout.fillWidth: true
                    text: "• " + modelData.reason
                    color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { text: "Cancel"; Layout.fillWidth: true; onClicked: useDialog.close() }
            PushButton { objectName: "useGo"; text: useDialog.overruling ? "Overrule" : "Go"; primary: true; Layout.fillWidth: true; onClicked: useDialog.go() }
        }
    }
}
