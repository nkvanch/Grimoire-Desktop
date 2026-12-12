import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C

// One library record laid out for reading: title and kind, the numbers, the text, where it comes from. `detail` is what
// LibraryViewModel::detail gives.
Item {
    id: root
    property var detail: ({})
    property color accent: Theme.gold       // the colour of the kind of record, from the page
    readonly property bool has: !!detail.title
    // "Start a homebrew copy of this" (Phase 5): only for an official record -- an already-homebrew one is edited
    // through Homebrew's own list, not duplicated from here
    signal copyRequested()

    Label { visible: !root.has; anchors.centerIn: parent; text: "Pick something from the list."; color: Theme.dim }

        C.ScrollView {
            id: detailScroll
            visible: root.has
            anchors.fill: parent
            contentWidth: availableWidth
            clip: true
            C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

            ColumnLayout {
                width: detailScroll.availableWidth
                spacing: Theme.space7

                Item { Layout.preferredHeight: 8 }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space13
                    Layout.rightMargin: Theme.space13
                    spacing: Theme.space5
                    Text {
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        text: root.detail.title || ""
                        color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineLarge; font.weight: Font.DemiBold
                        wrapMode: Text.Wrap
                    }
                    Rectangle {
                        visible: (root.detail.chip || "").length > 0
                        Layout.preferredHeight: 24
                        Layout.preferredWidth: chipText.implicitWidth + 20
                        radius: Theme.radiusFull
                        color: Qt.rgba(root.accent.r, root.accent.g, root.accent.b, 0.16)
                        border.color: root.accent
                        Text { textFormat: Text.PlainText; id: chipText; anchors.centerIn: parent; text: root.detail.chip || ""; color: root.accent; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                    }
                    PushButton {
                        visible: !root.detail.homebrew
                        text: "Start a homebrew copy"
                        implicitHeight: 28
                        onClicked: root.copyRequested()
                    }
                }
                // the record's large picture, when it has one (photos plan)
                Image {
                    objectName: "detailPicture"
                    visible: (root.detail.imageDetailUri || "").length > 0
                    source: root.detail.imageDetailUri || ""
                    Layout.leftMargin: Theme.space13
                    Layout.preferredWidth: Math.min(360, detailScroll.availableWidth - 52)
                    Layout.preferredHeight: visible ? 240 : 0
                    fillMode: Image.PreserveAspectFit
                    horizontalAlignment: Image.AlignLeft
                    Accessible.role: Accessible.Graphic
                    Accessible.name: "Picture of " + (root.detail.title || "")
                }
                Label {
                    visible: (root.detail.subtitle || "").length > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space13
                    Layout.rightMargin: Theme.space13
                    text: root.detail.subtitle || ""
                    color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                }

                // the numbers
                GridLayout {
                    visible: (root.detail.facts || []).length > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space13
                    Layout.rightMargin: Theme.space13
                    columns: 3
                    columnSpacing: Theme.space5
                    rowSpacing: Theme.space5
                    Repeater {
                        model: root.detail.facts || []
                        delegate: Rectangle {
                            id: tile
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            Layout.columnSpan: tile.modelData.value.length > 26 ? 3 : (tile.modelData.value.length > 11 ? 2 : 1)
                            Layout.preferredHeight: tileColumn.implicitHeight + 20
                            radius: Theme.radiusFull
                            color: Theme.surfaceHigh
                            ColumnLayout {
                                id: tileColumn
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.margins: Theme.space6
                                spacing: Theme.space2
                                Label { text: tile.modelData.label.toUpperCase(); color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: tile.modelData.value; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap }
                            }
                        }
                    }
                }

                // the six scores of a creature
                GridLayout {
                    visible: (root.detail.abilities || []).length > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space13
                    Layout.rightMargin: Theme.space13
                    columns: 6
                    columnSpacing: Theme.space4
                    Repeater {
                        model: root.detail.abilities || []
                        delegate: Rectangle {
                            id: score
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            Layout.preferredHeight: 62
                            radius: Theme.radiusFull
                            color: Theme.surfaceHigh
                            Column {
                                anchors.centerIn: parent
                                spacing: Theme.space1
                                Label { anchors.horizontalCenter: parent.horizontalCenter; text: score.modelData.label; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                                Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter; text: score.modelData.value; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontTitleSmall }
                                Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter; text: score.modelData.note; color: Theme.muted; font.family: Theme.fontMono; font.pixelSize: Theme.fontLabel }
                            }
                        }
                    }
                }

                // the text
                Repeater {
                    model: root.detail.sections || []
                    delegate: ColumnLayout {
                        id: block
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.leftMargin: Theme.space13
                        Layout.rightMargin: Theme.space13
                        spacing: Theme.space2
                        Label { visible: block.modelData.heading.length > 0; text: block.modelData.heading.toUpperCase(); color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                        Label {
                            Layout.fillWidth: true
                            text: block.modelData.text
                            color: Theme.muted; font.pixelSize: Theme.fontEmphasis; lineHeight: 1.35; wrapMode: Text.Wrap; elide: Text.ElideNone
                        }
                    }
                }

                // where it comes from
                Flow {
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space13
                    Layout.rightMargin: Theme.space13
                    spacing: Theme.space4
                    Repeater {
                        model: (root.detail.tags || []).concat([root.detail.source || ""])
                        delegate: Rectangle {
                            required property string modelData
                            visible: modelData.length > 0
                            width: tagText.implicitWidth + 20
                            height: 24
                            radius: Theme.radiusFull
                            color: Theme.surfaceHigh
                            border.color: modelData === "Homebrew" ? Theme.goldDim : Theme.border
                            Text { textFormat: Text.PlainText; id: tagText; anchors.centerIn: parent; text: parent.modelData; color: parent.modelData === "Homebrew" ? Theme.gold : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                        }
                    }
                }

                Item { Layout.preferredHeight: 20 }
            }
        }
}
