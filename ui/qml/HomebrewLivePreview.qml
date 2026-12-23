import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// The builder's live preview: the record as it will read, checked as it is typed.
Rectangle {
    // what it uses from the page it sits in
    property var page
    visible: page.showPreview
    color: Theme.rail
    Rectangle { anchors.left: parent.left; width: 1; height: parent.height; color: Theme.border }

    C.ScrollView {
        id: previewScroll
        anchors.fill: parent
        anchors.leftMargin: Theme.hairline
        contentWidth: availableWidth
        clip: true
        C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

        ColumnLayout {
            width: previewScroll.availableWidth
            spacing: Theme.space8

            Item { Layout.preferredHeight: 6 }

            // who it is tried on
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.space12
                Layout.rightMargin: Theme.space12
                Label { text: "Test character"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.fillWidth: true }
                Rectangle {
                    Layout.preferredHeight: 24
                    Layout.preferredWidth: scoresText.implicitWidth + 20
                    radius: Theme.radiusMd
                    color: Theme.surfaceHigh
                    border.color: Theme.border
                    Text { textFormat: Text.PlainText; id: scoresText; anchors.centerIn: parent; text: "Every score 10"; color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                }
            }

            // level to test: the number is typed above the slider (a condition or a monster does not depend on it)
            Rectangle {
                visible: page.testable && page.editType !== "condition" && page.editType !== "monster"
                Layout.fillWidth: true
                Layout.leftMargin: Theme.space12
                Layout.rightMargin: Theme.space12
                Layout.preferredHeight: levelColumn.implicitHeight + 28
                radius: Theme.radiusXl
                color: Theme.surface
                border.color: Theme.surface
                ColumnLayout {
                    id: levelColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.space7
                    spacing: Theme.space4
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: "Level to test"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.fillWidth: true }
                        FieldInput {
                            id: levelField
                            Layout.preferredWidth: 64
                            Layout.preferredHeight: 34
                            horizontalAlignment: Text.AlignHCenter
                            text: String(page.testLevel)
                            color: Theme.gold
                            font.pixelSize: Theme.fontTitleSmall
                            font.weight: Font.DemiBold
                            font.family: Theme.fontUi
                            selectByMouse: true
                            inputMethodHints: Qt.ImhDigitsOnly
                            validator: IntValidator { bottom: 1; top: 20 }
                            background: Rectangle { color: Theme.field; radius: Theme.radiusLg; border.color: levelField.activeFocus ? Theme.gold : Theme.border }
                            onTextEdited: { const n = parseInt(text); if (n >= 1 && n <= page.maxLevel) page.setTestLevel(n) }
                            onEditingFinished: text = String(page.testLevel)
                        }
                    }
                    C.Slider {
                        id: levelSlider
                        Layout.fillWidth: true
                        from: 1; to: page.maxLevel; stepSize: 1; snapMode: C.Slider.SnapAlways
                        value: page.testLevel
                        onMoved: page.setTestLevel(Math.round(value))
                        background: Rectangle {
                            x: levelSlider.leftPadding
                            y: levelSlider.topPadding + levelSlider.availableHeight / 2 - height / 2
                            width: levelSlider.availableWidth; height: 4; radius: Theme.radiusMd
                            color: Theme.surfaceHigh
                            Rectangle { width: levelSlider.visualPosition * parent.width; height: parent.height; radius: Theme.radiusXs; color: Theme.gold }
                        }
                        handle: Rectangle {
                            x: levelSlider.leftPadding + levelSlider.visualPosition * (levelSlider.availableWidth - width)
                            y: levelSlider.topPadding + levelSlider.availableHeight / 2 - height / 2
                            width: 16; height: 16; radius: Theme.radiusFull
                            color: Theme.gold
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: "1"; color: Theme.dim; font.pixelSize: Theme.fontLabel; Layout.fillWidth: true }
                        Text { textFormat: Text.PlainText; text: "Level " + page.testLevel; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                        Label { text: "20"; color: Theme.dim; font.pixelSize: Theme.fontLabel; Layout.fillWidth: true; horizontalAlignment: Text.AlignRight }
                    }
                }
            }

            // the card
            Label { text: "Card as it will appear"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.leftMargin: Theme.space12 }
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.space12
                Layout.rightMargin: Theme.space12
                Layout.preferredHeight: cardColumn.implicitHeight + 32
                radius: Theme.radiusXl
                color: Theme.goldWashDim
                border.color: Theme.goldDim
                ColumnLayout {
                    id: cardColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.space8
                    spacing: Theme.space4
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.space5
                        Text {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            text: (page.draft.name || "").trim().length > 0 ? page.draft.name.trim() : "Untitled " + page.kindLabel
                            color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Rectangle {
                            Layout.preferredHeight: 24
                            Layout.preferredWidth: kindChipText.implicitWidth + 20
                            radius: Theme.radiusMd
                            color: Theme.surfaceHigh
                            border.color: Theme.border
                            Text { textFormat: Text.PlainText; id: kindChipText; anchors.centerIn: parent; text: page.kindLabel.charAt(0).toUpperCase() + page.kindLabel.slice(1); color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                        }
                    }
                    Label {
                        visible: (page.draft.description || "").trim().length > 0
                        Layout.fillWidth: true
                        text: (page.draft.description || "").trim()
                        color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                        maximumLineCount: 8
                    }
                    Repeater {
                        model: page.preview.effects
                        delegate: Label {
                            required property string modelData
                            Layout.fillWidth: true
                            text: modelData
                            color: Theme.gold; font.pixelSize: Theme.fontBody; font.family: Theme.fontUi; wrapMode: Text.Wrap; elide: Text.ElideNone
                        }
                    }
                    Label {
                        visible: (page.draft.description || "").trim().length === 0 && page.preview.effects.length === 0
                        text: "Nothing to show yet."
                        color: Theme.dim; font.pixelSize: Theme.fontBodyLarge
                    }
                }
            }

            // what it changes
            Label { visible: page.testable; text: "What changes on that character"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.leftMargin: Theme.space12 }
            Rectangle {
                visible: page.testable
                Layout.fillWidth: true
                Layout.leftMargin: Theme.space12
                Layout.rightMargin: Theme.space12
                Layout.preferredHeight: changesColumn.implicitHeight + 8
                radius: Theme.radiusXl
                color: Theme.surface
                border.color: Theme.surface
                ColumnLayout {
                    id: changesColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.topMargin: Theme.space2
                    spacing: 0
                    Label {
                        visible: page.testResult.rows.length === 0
                        Layout.fillWidth: true
                        Layout.margins: Theme.space8
                        text: page.testResult.ok ? "No mechanical change. What it says is in its description." : "Fix what is marked on the left to see what it changes."
                        color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                    Repeater {
                        model: page.testResult.rows
                        delegate: Item {
                            id: changeRow
                            required property string modelData
                            required property int index
                            readonly property var parts: page.splitRow(modelData)
                            Layout.fillWidth: true
                            Layout.preferredHeight: 40
                            Rectangle { visible: changeRow.index > 0; anchors.top: parent.top; width: parent.width; height: 1; color: Theme.border }
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Theme.space8
                                anchors.rightMargin: Theme.space8
                                spacing: Theme.space4
                                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: changeRow.parts.name; color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight }
                                Text { textFormat: Text.PlainText; visible: changeRow.parts.changed && changeRow.parts.before.length > 0; text: changeRow.parts.before; color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
                                Text { textFormat: Text.PlainText; visible: changeRow.parts.changed && changeRow.parts.before.length > 0; text: "→"; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge }
                                Text {
                                    textFormat: Text.PlainText
                                    text: changeRow.parts.after
                                    color: changeRow.parts.changed || changeRow.parts.name.indexOf("New ") === 0 ? Theme.green : Theme.text
                                    font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge
                                }
                            }
                        }
                    }
                }
            }
            Repeater {
                model: page.testResult.notes
                delegate: Label {
                    required property string modelData
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space12
                    Layout.rightMargin: Theme.space12
                    text: modelData
                    color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
            }
            Label {
                visible: page.editing && !page.testable
                Layout.fillWidth: true
                Layout.leftMargin: Theme.space12
                Layout.rightMargin: Theme.space12
                text: "A spell does not change a character's numbers, so there is nothing to test. Check the card above."
                color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
            }

            Item { Layout.preferredHeight: 20 }
        }
    }
}
