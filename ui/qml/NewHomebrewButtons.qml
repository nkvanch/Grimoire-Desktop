import QtQuick
import QtQuick.Layouts
import Grimoire

// Under a list of character creation: make one of these oneself, or bring in a pack someone shared. Both come back to this step.
Flow {
    id: buttons
    property var builder
    property string type                 // the kind of record the list holds: "race", "class", ...
    property string noun                 // the same in words
    property var prefill: ({})           // what a new one starts with, besides the ruleset
    property bool offersImport: true     // off for the second list of a step: a pack is imported whole, whichever list asks
    Layout.fillWidth: true
    spacing: Theme.space5
    PushButton {
        text: "+ Create a new homebrew " + buttons.noun
        onClicked: buttons.builder.requestHomebrewCreate(buttons.type, Object.assign({ rulesetId: buttons.builder.rulesetId }, buttons.prefill))
    }
    PushButton {
        objectName: "importPackHere"
        visible: buttons.offersImport
        text: "Import a pack\u2026"
        onClicked: buttons.builder.requestPackImport()
    }
}
