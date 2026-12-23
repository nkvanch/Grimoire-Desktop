import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// An item the character holds, made their own: its name, its description, the numbers in what it does (a belt that sets Strength to 22) and its uses.
// Saved as a copy in the person's own library that takes the place of the one held; the item it was made from is not changed (the view model does this).
C.Popup {
    id: customize
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: Math.min(540, (C.Overlay.overlay ? C.Overlay.overlay.width : 540) - 32)
    // the window's height, not the parent's: this pop-up sits inside the bag's card, which is only as tall as the list of items
    height: Math.min(640, (C.Overlay.overlay ? C.Overlay.overlay.height : 640) - 40)
    padding: Theme.space11
    // typed changes are never thrown away unasked (found 2026-11-15): Escape and a click outside close as always, and with anything typed the pop-up opens
    // again at once asking first; Cancel asks before closing. Saving and Discard close for good.
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
    property bool closingForGood: false
    onClosed: {
        if (closingForGood || !dirty) return
        askingDiscard = true
        Qt.callLater(open)
    }
    property var start: ({})          // the form as it opened, to tell whether anything was typed
    property bool askingDiscard: false
    readonly property bool dirty: nameText !== start.name || descriptionText !== start.description || usesText !== start.uses
                                  || recharge !== start.recharge || Object.keys(typedEffects).length > 0
                                  || modesEditor.snapshot() !== startModes
    property var character: null
    property string instanceId: ""
    property string error: ""
    property string nameText: ""
    property string descriptionText: ""
    property string usesText: "0"
    property string recharge: "long_rest"
    property bool usesEditable: true  // false: the uses grow with the level or the proficiency bonus, and are made in the homebrew builder
    property var effects: []          // [{key, label, operation, value}]
    property var typedEffects: ({})   // key -> number, only for what was edited
    property var choices: ({ bases: [], weapons: [], ammoKinds: [], bonuses: [], baseArmor: "", baseWeapon: "", ammoKind: "", magicBonus: 0 })   // the copy's own picks
    // the copy's picks with one of them changed, kept at once (a step Undo takes back)
    function pick(key, value) {
        const next = { baseArmor: choices.baseArmor, baseWeapon: choices.baseWeapon, ammoKind: choices.ammoKind, magicBonus: choices.magicBonus }
        next[key] = value
        error = character.bag.setItemChoices(instanceId, next)
        choices = character.bag.itemChoiceOptions(instanceId)
    }
    property string startModes: "[]"   // the modes as the form opened (AbilityModesEditor.snapshot), to tell whether they were changed

    function openFor(instance, itemId) {
        const form = character.bag.itemForCustomizing(itemId)
        if (!form.found) return
        instanceId = instance
        choices = character.bag.itemChoiceOptions(instance)
        error = ""
        nameText = form.name
        descriptionText = form.description
        effects = form.effects
        typedEffects = ({})
        usesText = String(form.usesMaximum)
        usesEditable = form.usesEditable
        recharge = form.usesRecharge
        modesEditor.load(form.modes)
        startModes = modesEditor.snapshot()
        start = { name: nameText, description: descriptionText, uses: usesText, recharge: recharge }
        askingDiscard = false
        closingForGood = false
        open()
    }
    function setEffect(key, text) {
        const next = Object.assign({}, typedEffects)
        const n = parseFloat(text)
        if (isNaN(n)) delete next[key]; else next[key] = n
        typedEffects = next
        error = ""
    }
    function save() {
        error = character.bag.customizeItem(instanceId, {
            name: nameText, description: descriptionText, effects: typedEffects,
            usesMaximum: parseInt(usesText) || 0, usesRecharge: recharge, modes: modesEditor.modes
        })
        if (error.length === 0) { closingForGood = true; close() }
    }
    function requestClose() { if (dirty) askingDiscard = true; else close() }
    function operationText(op) { return op === "set" ? "is set to" : op === "add" ? "changes by" : op }

    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
    // a click outside: closes when nothing was typed (the close policy does that), asks when something was

    contentItem: ColumnLayout {
        objectName: "itemCustomizeForm"
        spacing: Theme.space5
        Text { textFormat: Text.PlainText; text: "Make this item your own"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
        Label {
            Layout.fillWidth: true
            text: "Saved as your own copy. The original item is not changed."
            color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap
        }
        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentHeight: fields.implicitHeight
            C.ScrollBar.vertical: C.ScrollBar {}
            ColumnLayout {
                id: fields
                width: parent.width - 14
                spacing: Theme.space6
                // the base and the bonus this copy is, for an item whose rules leave them to the owner ("Armor (Any Medium or Heavy)", "+1, +2, or +3"):
                // each pick is kept on the copy at once, a step Undo takes back
                ColumnLayout {
                    visible: customize.choices.bases.length > 0
                    Layout.fillWidth: true
                    spacing: Theme.space2
                    Label { text: "Base armor"; color: Theme.text; font.pixelSize: Theme.fontEmphasis }
                    Chips {
                        objectName: "customizeBaseArmor"
                        Layout.fillWidth: true   // pills flow across the form; without a width each took a line of its own, the last ones out of sight
                        pills: true
                        options: customize.choices.bases
                        value: customize.choices.baseArmor
                        onPicked: id => customize.pick("baseArmor", id)
                    }
                }
                ColumnLayout {
                    visible: customize.choices.weapons.length > 0
                    Layout.fillWidth: true
                    spacing: Theme.space2
                    Label { text: "Weapon"; color: Theme.text; font.pixelSize: Theme.fontEmphasis }
                    Chips {
                        objectName: "customizeBaseWeapon"
                        Layout.fillWidth: true   // pills flow across the form; without a width each took a line of its own, the last ones out of sight
                        pills: true
                        options: customize.choices.weapons
                        value: customize.choices.baseWeapon
                        onPicked: id => customize.pick("baseWeapon", id)
                    }
                }
                ColumnLayout {
                    visible: customize.choices.ammoKinds.length > 0
                    Layout.fillWidth: true
                    spacing: Theme.space2
                    Label { text: "Ammunition"; color: Theme.text; font.pixelSize: Theme.fontEmphasis }
                    Chips {
                        objectName: "customizeAmmoKind"
                        Layout.fillWidth: true   // pills flow across the form; without a width each took a line of its own, the last ones out of sight
                        pills: true
                        options: customize.choices.ammoKinds
                        value: customize.choices.ammoKind
                        onPicked: id => customize.pick("ammoKind", id)
                    }
                }
                ColumnLayout {
                    visible: customize.choices.bonuses.length > 0
                    Layout.fillWidth: true
                    spacing: Theme.space2
                    Label { text: "Bonus"; color: Theme.text; font.pixelSize: Theme.fontEmphasis }
                    Chips {
                        objectName: "customizeBonus"
                        Layout.fillWidth: true   // pills flow across the form; without a width each took a line of its own, the last ones out of sight
                        pills: true
                        options: customize.choices.bonuses
                        value: customize.choices.magicBonus
                        onPicked: id => customize.pick("magicBonus", id)
                    }
                }
                FieldText {
                    objectName: "customizeName"
                    Layout.fillWidth: true
                    label: "Name"
                    text: customize.nameText
                    onEdited: v => { customize.nameText = v; customize.error = "" }
                }
                FieldText {
                    objectName: "customizeDescription"
                    Layout.fillWidth: true
                    label: "Description"
                    multiline: true
                    text: customize.descriptionText
                    onEdited: v => { customize.descriptionText = v; customize.error = "" }
                }

                Label {
                    visible: customize.effects.length > 0
                    text: "What it does"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold
                }
                Repeater {
                    model: customize.effects
                    delegate: RowLayout {
                        id: effectRow
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Theme.space5
                        Label {
                            Layout.fillWidth: true
                            text: effectRow.modelData.label + " " + customize.operationText(effectRow.modelData.operation)
                            textFormat: Text.PlainText
                            color: Theme.text; font.pixelSize: Theme.fontEmphasis; elide: Text.ElideRight
                        }
                        FieldInput {
                            objectName: "customizeEffect_" + effectRow.modelData.key
                            Layout.preferredWidth: 90
                            Layout.preferredHeight: 34
                            text: String(effectRow.modelData.value)
                            color: Theme.text
                            font.family: Theme.fontUi
                            font.pixelSize: Theme.fontEmphasis
                            horizontalAlignment: Text.AlignRight
                            selectByMouse: true
                            validator: RegularExpressionValidator { regularExpression: /-?\d*\.?\d*/ }
                            background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: parent.activeFocus ? Theme.gold : Theme.border }
                            onTextEdited: customize.setEffect(effectRow.modelData.key, text)
                        }
                    }
                }

                Label {
                    visible: customize.effects.some(e => e.operation === "set")
                    Layout.fillWidth: true
                    text: "A number that is set is the final score: other bonuses to the same score (your species, a feat) are not added to it."
                    color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap
                }

                Label { text: "Uses"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                Label {
                    visible: !customize.usesEditable
                    Layout.fillWidth: true
                    text: "This item's uses grow with the level or the proficiency bonus. Change them in the homebrew builder."
                    color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap
                }
                RowLayout {
                    visible: customize.usesEditable
                    Layout.fillWidth: true
                    spacing: Theme.space5
                    Label { text: "How many"; color: Theme.text; font.pixelSize: Theme.fontEmphasis; Layout.fillWidth: true }
                    FieldInput {
                        objectName: "customizeUses"
                        Layout.preferredWidth: 90
                        Layout.preferredHeight: 34
                        text: customize.usesText
                        color: Theme.text
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.fontEmphasis
                        horizontalAlignment: Text.AlignRight
                        selectByMouse: true
                        validator: IntValidator { bottom: 0; top: 999 }
                        background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: parent.activeFocus ? Theme.gold : Theme.border }
                        onTextEdited: { customize.usesText = text; customize.error = "" }
                    }
                }
                Label { visible: customize.usesEditable && (parseInt(customize.usesText) || 0) === 0; text: "0 means the item has no counted uses."; color: Theme.dim; font.pixelSize: Theme.fontBody }
                ColumnLayout {
                    visible: customize.usesEditable && (parseInt(customize.usesText) || 0) > 0
                    spacing: Theme.space2
                    Label { text: "Comes back after"; color: Theme.text; font.pixelSize: Theme.fontEmphasis }
                    Chips {
                        pills: true
                        options: [{ id: "short_rest", label: "A short rest" }, { id: "long_rest", label: "A long rest" }, { id: "dawn", label: "Dawn" }, { id: "never", label: "Never" }]
                        value: customize.recharge
                        onPicked: id => { customize.recharge = id; customize.error = "" }
                    }
                }

                AbilityModesEditor {
                    id: modesEditor
                    Layout.fillWidth: true
                    prefix: "customize"
                    emptyHint: "An item can work in more than one way, each with its own ability changes, switched on the sheet."
                    onEdited: customize.error = ""
                }
            }
        }
        Label { objectName: "itemCustomizeError"; visible: customize.error.length > 0; Layout.fillWidth: true; text: customize.error; textFormat: Text.PlainText; color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap }
        RowLayout {
            objectName: "customizeDiscardAsk"
            visible: customize.askingDiscard
            Layout.fillWidth: true
            spacing: Theme.space5
            Label { Layout.fillWidth: true; text: "Throw away what you typed?"; color: Theme.gold; wrapMode: Text.Wrap }
            PushButton { objectName: "customizeKeepEditing"; text: "Keep editing"; onClicked: customize.askingDiscard = false }
            PushButton { objectName: "customizeDiscard"; text: "Discard"; onClicked: { customize.askingDiscard = false; customize.closingForGood = true; customize.close() } }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space5
            PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: customize.requestClose() }
            PushButton { objectName: "itemCustomizeSave"; Layout.fillWidth: true; text: "Save"; primary: true; onClicked: customize.save() }
        }
    }
}
