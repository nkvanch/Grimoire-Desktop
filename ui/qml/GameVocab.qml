pragma Singleton
import QtQuick

// Shared vocabulary lists that more than one QML file needs the exact same copy of -- a single source instead of a
// second hardcoded copy drifting out of sync with the first (found during the "nothing hardcoded" audit: TraitEditor.qml
// and CharacterSheet.qml each carried their own literal copy of the same 13 damage types).
QtObject {
    readonly property var damageTypes: ["acid", "bludgeoning", "cold", "fire", "force", "lightning", "necrotic", "piercing", "poison", "psychic", "radiant", "slashing", "thunder"]
}
