import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Gaining a level: which class, and how the hit points are decided.
C.Popup {
    id: levelDialog
    // what it uses from the page it sits in
    property var character
    property var previewDialog
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 500
    padding: Theme.space11
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property string classId: ""
    property string className: ""
    property int hpDie: 0
    property bool isNew: false
    readonly property bool rolled: character.rules.hpMode === "rolled"
    readonly property int roll: parseInt(rollField.text)
    readonly property bool rollOk: !rolled || (!isNaN(roll) && roll >= 1 && roll <= hpDie)
    // what the new class asks of the abilities that the character does not have; empty for a class it has or one it meets the requirement of
    readonly property string needs: isNew ? (newClasses.all.find(c => c.classId === classId) || {}).needs || "" : ""
    // why this level cannot be taken at all (the top level, the table's cap, a class it may not take), known as soon as the class is picked,
    // so no die roll is asked for a level that will be refused. A class that only asks for abilities is not this: it has Overrule.
    readonly property var firstLook: classId.length === 0 || needs.length > 0 ? ({}) : character.progression.previewLevelUp(classId, 0, false)
    readonly property string refusal: firstLook.ok === false ? firstLook.note : ""
    // the campaign's package rules do not allow the class: said, never a refusal (decision 8)
    readonly property string campaignNotice: firstLook.campaignNotice || ""
    function openDialog() {
        classId = ""
        className = ""
        hpDie = 0
        isNew = false
        rollField.text = ""
        open()
    }
    function pick(id, name, die, fresh) {
        classId = id
        className = name
        hpDie = die
        isNew = fresh
        rollField.text = ""
    }
    function confirm() {
        if (classId.length === 0 || !rollOk || needs.length > 0) return
        character.progression.levelUp(classId, rolled ? roll : 0)
        close()
    }
    // what the level would give, before taking it; Confirm there takes it the same way the dialog's own button does
    function preview() {
        if (classId.length === 0) return
        const p = character.progression.previewLevelUp(classId, rolled && rollOk ? roll : 0, false)
        const notes = p.note && p.ok ? [p.note] : []
        const whyNot = !p.ok ? p.note : (needs.length > 0 ? "This class asks for " + needs + "." : (!rollOk ? "Enter the roll to take the level." : ""))
        previewDialog.openFor((isNew ? "Take " : "Level up ") + className, p.rows || [], () => { levelDialog.confirm() }, notes, whyNot)
    }
    // the abilities are short and the person decides to take the class anyway
    function overrule() {
        if (classId.length === 0 || !rollOk) return
        character.progression.levelUpOverruling(classId, rolled ? roll : 0)
        close()
    }
    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
    contentItem: DialogBody {
        spacing: Theme.space6
        Text { textFormat: Text.PlainText; text: "Level up"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadline; font.weight: Font.DemiBold }
        Label { text: "Hit points"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Flow {
            Layout.fillWidth: true
            spacing: Theme.space3
            Repeater {
                model: [
                    { id: "fixed", label: "Average" },
                    { id: "max", label: "Maximum" },
                    { id: "rolled", label: "Rolled at the table" }
                ]
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool on: character.rules.hpMode === modelData.id
                    width: hpChipLabel.implicitWidth + 22; height: 30; radius: Theme.radiusLg
                    color: on ? Qt.alpha(Theme.gold, 0.15) : Theme.surface
                    border.color: on ? Theme.gold : Theme.border
                    Text { textFormat: Text.PlainText; id: hpChipLabel; anchors.centerIn: parent; text: parent.modelData.label; color: parent.on ? Theme.gold : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
                    Tappable { anchors.fill: parent; name: parent.modelData.label; role: Accessible.RadioButton; checkable: true; checked: parent.on; onClicked: character.rules.setHpMode(parent.modelData.id) }
                }
            }
        }
        Label { text: "Class"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        Repeater {
            model: character.progression.levelTargets
            delegate: Rectangle {
                id: targetRow
                objectName: "levelTarget_" + modelData.classId
                required property var modelData
                readonly property bool on: levelDialog.classId === modelData.classId && !levelDialog.isNew
                Layout.fillWidth: true
                implicitHeight: 40
                radius: Theme.radiusLg
                opacity: modelData.canLevel ? 1 : 0.55
                color: on ? Qt.alpha(Theme.gold, 0.15) : Theme.surface
                border.color: on ? Theme.gold : Theme.border
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.space6
                    anchors.rightMargin: Theme.space6
                    Label { text: targetRow.modelData.name + "  " + targetRow.modelData.level + " → " + targetRow.modelData.next; Layout.fillWidth: true }
                    Label { text: targetRow.modelData.canLevel ? "d" + targetRow.modelData.hpDie : targetRow.modelData.reason; color: Theme.dim; font.pixelSize: Theme.fontBody }
                }
                Tappable {
                    anchors.fill: parent
                    enabled: targetRow.modelData.canLevel
                    name: "Level up " + targetRow.modelData.name
                    onClicked: levelDialog.pick(targetRow.modelData.classId, targetRow.modelData.name, targetRow.modelData.hpDie, false)
                }
            }
        }
        LongList { id: newClasses; all: levelDialog.visible ? character.progression.addableClasses : []; first: 24; words: row => row.name }
        Label { visible: newClasses.all.length > 0; text: "Or take a new class"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
        LongListSearch { list: newClasses; what: "classes"; Layout.fillWidth: true }
        Flow {
            Layout.fillWidth: true
            spacing: Theme.space3
            Repeater {
                model: newClasses.rows
                delegate: Rectangle {
                    id: addRow
                    required property var modelData
                    objectName: "addClass_" + modelData.classId
                    readonly property bool on: levelDialog.classId === modelData.classId && levelDialog.isNew
                    readonly property bool lacking: (modelData.needs || "").length > 0
                    opacity: lacking ? 0.6 : 1
                    width: addLabel.implicitWidth + 22; height: 30; radius: Theme.radiusLg
                    color: on ? Qt.alpha(Theme.gold, 0.15) : Theme.surface
                    border.color: on ? Theme.gold : Theme.border
                    Text { textFormat: Text.PlainText; id: addLabel; anchors.centerIn: parent; text: addRow.modelData.name; color: addRow.on ? Theme.gold : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
                    Tappable { anchors.fill: parent; name: "Take " + addRow.modelData.name; onClicked: levelDialog.pick(addRow.modelData.classId, addRow.modelData.name, addRow.modelData.hpDie, true) }
                }
            }
        }
        LongListMore { list: newClasses }
        Label {
            objectName: "newClassNeeds"
            readonly property string needs: levelDialog.needs
            visible: needs.length > 0
            Layout.fillWidth: true
            text: needs + "."
            color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        Label {
            objectName: "levelCampaignNotice"
            visible: levelDialog.campaignNotice.length > 0
            Layout.fillWidth: true
            text: levelDialog.campaignNotice
            textFormat: Text.PlainText
            color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        Label {
            objectName: "levelRefusal"
            visible: levelDialog.refusal.length > 0
            Layout.fillWidth: true
            text: levelDialog.refusal
            textFormat: Text.PlainText
            color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
        }
        RowLayout {
            visible: levelDialog.rolled && levelDialog.classId.length > 0 && levelDialog.refusal.length === 0
            Layout.fillWidth: true
            spacing: Theme.space5
            Label { text: "Result of the d" + levelDialog.hpDie + ":"; Layout.fillWidth: true }
            FieldInput {
                id: rollField
                Layout.preferredWidth: 90
                horizontalAlignment: Text.AlignHCenter
                color: Theme.text
                font.pixelSize: Theme.fontTitle
                font.family: Theme.fontUi
                validator: IntValidator { bottom: 1; top: 100 }
                inputMethodHints: Qt.ImhDigitsOnly
                background: Rectangle { color: Theme.surface; radius: Theme.radiusLg; border.color: rollField.activeFocus ? Theme.gold : Theme.border }
                onAccepted: levelDialog.confirm()
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { text: "Cancel"; Layout.fillWidth: true; onClicked: levelDialog.close() }
            PushButton {
                objectName: "levelPreview"
                Layout.fillWidth: true
                enabled: levelDialog.classId.length > 0
                text: "Preview"
                onClicked: levelDialog.preview()
            }
            PushButton {
                objectName: "overruleRequirements"
                visible: levelDialog.needs.length > 0
                Layout.fillWidth: true
                enabled: levelDialog.rollOk
                text: "Overrule"
                onClicked: levelDialog.overrule()
            }
            PushButton {
                objectName: "levelConfirm"
                Layout.fillWidth: true
                primary: true
                enabled: levelDialog.classId.length > 0 && levelDialog.rollOk && levelDialog.needs.length === 0 && levelDialog.refusal.length === 0
                text: levelDialog.classId.length === 0 ? "Choose a class" : (levelDialog.isNew ? "Take " + levelDialog.className : "Level up " + levelDialog.className)
                onClicked: levelDialog.confirm()
            }
        }
    }
}
