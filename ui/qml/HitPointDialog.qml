import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Damage, heal or temporary hit points: the same inputs as the phone app's HP sheet.
C.Popup {
    id: hpDialog
    // what it uses from the page it sits in
    property var character
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 440
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property string damageType: ""
    property bool nonmagical: false
    readonly property var damageTypes: GameVocab.damageTypes
    readonly property int amount: parseInt(amountField.text)
    readonly property bool valid: !isNaN(amount) && amount > 0

    function openDialog() {
        amountField.text = ""
        damageType = ""
        nonmagical = false
        open()
        amountField.forceActiveFocus()
    }
    function submit(kind) {
        if (!valid) return
        if (kind === "damage") character.play.damageForm(amount, damageType, nonmagical)
        else if (kind === "heal") character.play.heal(amount)
        else character.play.addTempHp(amount)
        close()
    }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }

    contentItem: DialogBody {
        spacing: Theme.space7
        Text {
            textFormat: Text.PlainText
            Layout.alignment: Qt.AlignHCenter
            text: "HP: " + character.shownHp + " / " + character.shownMaxHp + (character.tempHp > 0 ? "   (+" + character.tempHp + " temporary)" : "")
            color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold
        }
        Label { visible: character.dying.length > 0; Layout.alignment: Qt.AlignHCenter; text: character.dying; color: Theme.red; font.pixelSize: Theme.fontBodyLarge }
        FieldInput {
            id: amountField
            objectName: "hpAmount"
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            placeholderText: "Enter amount"
            placeholderTextColor: Theme.dim
            color: Theme.text
            font.pixelSize: Theme.fontHeadline
            font.family: Theme.fontUi
            validator: IntValidator { bottom: 0; top: 9999 }
            inputMethodHints: Qt.ImhDigitsOnly
            background: Rectangle { color: Theme.surface; radius: Theme.radiusXl; border.color: amountField.activeFocus ? Theme.gold : Theme.border }
            onAccepted: hpDialog.submit("damage")
        }
        Label { text: "Damage type (optional, only matters for resistance and immunity)"; color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.fillWidth: true; elide: Text.ElideNone; wrapMode: Text.Wrap }
        Flow {
            Layout.fillWidth: true
            spacing: Theme.space3
            Repeater {
                model: hpDialog.damageTypes
                delegate: Rectangle {
                    required property string modelData
                    readonly property bool on: hpDialog.damageType === modelData
                    width: chipLabel.implicitWidth + 18; height: 26; radius: Theme.radiusMd
                    color: on ? Qt.alpha(Theme.gold, 0.15) : Theme.surface
                    border.color: on ? Theme.gold : Theme.border
                    Text { textFormat: Text.PlainText; id: chipLabel; anchors.centerIn: parent; text: parent.modelData; color: parent.on ? Theme.gold : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                    Tappable { anchors.fill: parent; name: parent.modelData; checkable: true; checked: parent.on; onClicked: hpDialog.damageType = parent.on ? "" : parent.modelData }
                }
            }
        }
        RowLayout {
            visible: character.play.wildShape.active === true && character.play.wildShape.nonmagicalResistance === true
            Layout.fillWidth: true
            spacing: Theme.space4
            Toggle { text: "A nonmagical weapon or attack (this form resists it)"; checked: hpDialog.nonmagical; onToggled: hpDialog.nonmagical = !hpDialog.nonmagical }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton {
                objectName: "hpDamage"; Layout.fillWidth: true; text: "Damage"; enabled: hpDialog.valid
                background: Rectangle { radius: Theme.radiusLg; color: Theme.red; opacity: parent.enabled ? 1 : 0.4 }
                contentItem: Text { textFormat: Text.PlainText; text: parent.text; color: Theme.redInk; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.DemiBold; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                onClicked: hpDialog.submit("damage")
            }
            PushButton {
                objectName: "hpHeal"; Layout.fillWidth: true; text: "Heal"; enabled: hpDialog.valid
                background: Rectangle { radius: Theme.radiusLg; color: Theme.green; opacity: parent.enabled ? 1 : 0.4 }
                contentItem: Text { textFormat: Text.PlainText; text: parent.text; color: Theme.greenInk; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.DemiBold; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                onClicked: hpDialog.submit("heal")
            }
            PushButton { Layout.fillWidth: true; text: "Temp HP"; enabled: hpDialog.valid; onClicked: hpDialog.submit("temp") }
        }
        PushButton { Layout.alignment: Qt.AlignHCenter; text: "Cancel"; onClicked: hpDialog.close() }
    }
}
