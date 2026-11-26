pragma Singleton
import QtQuick

// What the person last narrowed a list of spells by (CRE-05), kept for the length of the session so that the next list opens as the last one was left: a class picked
// in the Prepare dialog is still picked in Replace. The name typed is not kept: it belongs to the list it was typed in. A list uses only what it has (see
// SpellFilterBar), so a remembered choice that a list does not offer never empties it.
QtObject {
    property var levels: []
    property var schools: []
    property var castingTimes: []
    property string classId: ""
    property int concentration: -1
    property int ritual: -1
    property bool open: false   // the filters are folded away until asked for: they used to take more room than the list
}
