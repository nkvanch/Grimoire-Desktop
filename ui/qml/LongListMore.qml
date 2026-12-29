import QtQuick
import Grimoire

// The button under a LongList that draws more of it: there while some are left out.
PushButton {
    objectName: "longListMore"
    property var list
    visible: list.hasMore
    text: "Show more (" + list.rows.length + " of " + list.matching.length + ")"
    onClicked: list.showMore()
}
