import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// The import review: what a pack holds, what it clashes with, and what to do about each.
ColumnLayout {
    objectName: "importReview"
    // what it uses from the page it sits in
    property var homebrew
    property var page
    visible: page.reviewing
    spacing: 0

    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 72
        color: "transparent"
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.space14
            anchors.rightMargin: Theme.space14
            spacing: Theme.space6
            ColumnLayout {
                spacing: 0
                Text { textFormat: Text.PlainText; text: "Import homebrew"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineLarge; font.weight: Font.DemiBold }
                Label { textFormat: Text.PlainText; text: "Nothing is saved until you confirm. " + (page.importReturns ? "Then you are back at your new character. " : "") + (page.review.fileName || ""); color: Theme.dim; font.pixelSize: Theme.fontBody }
            }
            Item { Layout.fillWidth: true }
            PushButton { objectName: "importCancel"; text: "Cancel"; onClicked: homebrew.cancelImport() }
            PushButton {
                visible: (page.review.blocking || []).length === 0 && !!page.review.needsAcknowledgement
                text: "Replace what is in use"
                onClicked: homebrew.acknowledgeImportInUse(true)
            }
            PushButton {
                objectName: "importConfirm"
                visible: (page.review.blocking || []).length === 0
                primary: true
                text: page.review.toSave > 0 ? "Import " + page.review.toSave + (page.review.toSave === 1 ? " item" : " items") : "Nothing to import"
                enabled: page.review.toSave > 0 && !page.review.needsAcknowledgement
                onClicked: homebrew.confirmImport()
            }
        }
    }

    C.ScrollView {
        id: reviewScroll
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentWidth: availableWidth
        clip: true
        C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

        ColumnLayout {
            width: Math.min(reviewScroll.availableWidth, 900)
            x: 0
            spacing: Theme.space8

            Item { Layout.preferredHeight: 2 }

            // what the last confirmation said when it did not commit (the library changed underneath, a save failed, ...)
            Label {
                visible: (page.review.note || "").length > 0
                Layout.fillWidth: true
                Layout.leftMargin: Theme.space14
                Layout.rightMargin: Theme.space14
                textFormat: Text.PlainText; text: page.review.note || ""
                color: Theme.gold; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
            }

            // a pack of this id is installed already: update it, or keep both
            ColumnLayout {
                objectName: "updateChoice"
                visible: (page.review.blocking || []).length === 0 && !!(page.review.update && page.review.update.available)
                Layout.fillWidth: true
                Layout.leftMargin: Theme.space14
                Layout.rightMargin: Theme.space14
                spacing: Theme.space3
                Label {
                    Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone; textFormat: Text.PlainText; color: Theme.gold; font.pixelSize: Theme.fontBodyLarge
                    text: !page.review.update ? "" : "This pack is installed already (version " + page.review.update.installedVersion + "); this file is version " + page.review.update.incomingVersion
                          + (page.review.update.newer ? ", which is newer." : ".")
                }
                Label {
                    visible: !!page.review.update && (page.review.update.dropped || []).length > 0
                    Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone; textFormat: Text.PlainText; color: Theme.dim; font.pixelSize: Theme.fontBody
                    text: !page.review.update ? "" : "The installed version also has " + (page.review.update.dropped || []).join(", ") + ", which this one does not: they stay where they are."
                }
                Label {
                    objectName: "updateAuthorWarning"
                    visible: !!page.review.update && page.review.update.sameAuthor === false
                    Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone; textFormat: Text.PlainText; color: Theme.red; font.pixelSize: Theme.fontBody
                    text: !page.review.update ? "" : "The installed pack is by \u201c" + page.review.update.installedAuthor + "\u201d and this file says it is by \u201c" + page.review.update.incomingAuthor + "\u201d. Only update it if it is the same publisher's."
                }
                RowLayout {
                    spacing: Theme.space4
                    PushButton { objectName: "updatePack"; text: "Update it"; primary: !page.review.update || page.review.update.sameAuthor !== false; onClicked: homebrew.chooseUpdate("update") }
                    PushButton { objectName: "keepBothPacks"; text: "Keep both"; onClicked: homebrew.chooseUpdate("copy") }
                }
                Label { Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Theme.dim; font.pixelSize: Theme.fontBody; text: "Update replaces the records this pack owns; your own and other packs' stay. Keep both adds this one as copies. Nothing is saved until you import." }
            }

            // the file cannot be imported at all
            ColumnLayout {
                visible: (page.review.blocking || []).length > 0
                Layout.fillWidth: true
                Layout.leftMargin: Theme.space14
                Layout.rightMargin: Theme.space14
                spacing: Theme.space3
                Label { text: "This file can't be imported"; color: Theme.red; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                Repeater {
                    model: page.review.blocking || []
                    delegate: Label {
                        required property string modelData
                        Layout.fillWidth: true
                        textFormat: Text.PlainText; text: modelData
                        color: Theme.text; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                }
                Label {
                    Layout.fillWidth: true
                    text: "Nothing was changed. Fix the file, or export it again from the app that made it."
                    color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
            }

            // the package itself
            ColumnLayout {
                visible: (page.review.blocking || []).length === 0
                Layout.fillWidth: true
                Layout.leftMargin: Theme.space14
                Layout.rightMargin: Theme.space14
                spacing: Theme.space2
                Text { textFormat: Text.PlainText; text: page.review.name || ""; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineSmall; font.weight: Font.DemiBold; Layout.fillWidth: true; elide: Text.ElideRight }
                Label { visible: (page.review.version || "").length > 0; textFormat: Text.PlainText; text: "Version " + page.review.version; color: Theme.dim; font.pixelSize: Theme.fontBody }
                Label { visible: (page.review.author || "").length > 0; textFormat: Text.PlainText; text: "By " + page.review.author; color: Theme.dim; font.pixelSize: Theme.fontBody }
                Label {
                    visible: (page.review.description || "").length > 0
                    Layout.fillWidth: true; textFormat: Text.PlainText; text: page.review.description
                    color: Theme.text; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
                Label { visible: (page.review.rulesets || []).length > 0; text: "Rulesets: " + (page.review.rulesets || []).join(", "); color: Theme.dim; font.pixelSize: Theme.fontBody }
                Label {
                    visible: page.review.charactersInFile > 0
                    Layout.fillWidth: true
                    text: "This file also holds " + page.review.charactersInFile + " character" + (page.review.charactersInFile === 1 ? "" : "s")
                          + ". They are not imported here; use Characters to open them."
                    color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
                Label {
                    objectName: "reviewPictureWarning"
                    visible: (page.review.pictureWarning || "").length > 0
                    Layout.fillWidth: true
                    text: page.review.pictureWarning || ""
                    textFormat: Text.PlainText
                    color: Theme.gold; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
            }

            // warnings: they do not stop the import
            ColumnLayout {
                visible: (page.review.blocking || []).length === 0 && (page.review.issues || []).length > 0
                Layout.fillWidth: true
                Layout.leftMargin: Theme.space14
                Layout.rightMargin: Theme.space14
                spacing: Theme.space3
                Label { text: "Worth knowing"; color: Theme.gold; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                LongList { id: issues; all: page.review.issues || [] }
                Repeater {
                    model: issues.rows
                    delegate: Label {
                        required property string modelData
                        Layout.fillWidth: true
                        textFormat: Text.PlainText; text: modelData
                        color: Theme.text; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                }
                LongListMore { list: issues }
            }

            // what is in it
            ColumnLayout {
                visible: (page.review.blocking || []).length === 0
                Layout.fillWidth: true
                Layout.leftMargin: Theme.space14
                Layout.rightMargin: Theme.space14
                spacing: Theme.space3
                Label { text: "Content (" + (page.review.total || 0) + ")"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                Repeater {
                    model: page.review.content || []
                    delegate: ColumnLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Theme.space1
                        LongList { id: names; all: modelData.names }
                        Label { text: modelData.label; font.weight: Font.Medium }
                        Label {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText; text: names.rows.join(", ")
                            color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                        }
                        LongListMore { list: names }
                    }
                }
                Label { visible: (page.review.dependencies || []).length > 0; text: "Included automatically, because something above needs it"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.topMargin: Theme.space3 }
                Repeater {
                    model: page.review.dependencies || []
                    delegate: ColumnLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Theme.space1
                        LongList { id: names; all: modelData.names }
                        Label { text: modelData.label; font.weight: Font.Medium }
                        Label {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText; text: names.rows.join(", ")
                            color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                        }
                        LongListMore { list: names }
                    }
                }
            }

            // already here, no different: skipped without a choice
            ColumnLayout {
                visible: (page.review.blocking || []).length === 0 && (page.review.identical || []).length > 0
                Layout.fillWidth: true
                Layout.leftMargin: Theme.space14
                Layout.rightMargin: Theme.space14
                spacing: Theme.space2
                Label { text: "Already here, identical (" + (page.review.identical || []).length + ")"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                Label {
                    Layout.fillWidth: true
                    text: "These are on this computer with no differences, so they are skipped. No choice needed."
                    color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
                LongList { id: identical; all: page.review.identical || [] }
                Repeater {
                    model: identical.rows
                    delegate: Label { required property var modelData; textFormat: Text.PlainText; text: modelData.name + "  \u00b7  " + modelData.typeLabel; font.pixelSize: Theme.fontBodyLarge }
                }
                LongListMore { list: identical }
            }

            // already here, and different: the person decides
            ColumnLayout {
                visible: (page.review.blocking || []).length === 0 && (page.review.conflicts || []).length > 0
                Layout.fillWidth: true
                Layout.leftMargin: Theme.space14
                Layout.rightMargin: Theme.space14
                spacing: Theme.space4
                Label { text: "Already here, and different (" + (page.review.conflicts || []).length + ")"; color: Theme.gold; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                Label {
                    Layout.fillWidth: true
                    text: "Each of these is on this computer already. Nothing is overwritten unless you choose Replace. A copy is saved under a new name and everything in this file that refers to it follows the copy."
                    color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
                RowLayout {
                    spacing: Theme.space4
                    Label { text: "Do this for all:"; color: Theme.dim; font.pixelSize: Theme.fontBody }
                    PushButton { text: "Keep mine"; implicitHeight: 28; onClicked: homebrew.setImportChoiceForAll("keep_local") }
                    PushButton { text: "Replace"; implicitHeight: 28; onClicked: homebrew.setImportChoiceForAll("replace") }
                    PushButton { text: "Import as copies"; implicitHeight: 28; onClicked: homebrew.setImportChoiceForAll("copy") }
                }
                LongList { id: conflicts; all: page.review.conflicts || []; words: row => row.id + " " + row.localName + " " + row.incomingName }
                LongListSearch { list: conflicts; Layout.fillWidth: true; Layout.maximumWidth: 360 }
                Repeater {
                    model: conflicts.rows
                    delegate: Rectangle {
                        id: conflictCard
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: conflictColumn.implicitHeight + 24
                        radius: Theme.radiusXl
                        color: Theme.surfaceHigh
                        border.color: Theme.border
                        ColumnLayout {
                            id: conflictColumn
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: Theme.space6
                            spacing: Theme.space3
                            Label { text: conflictCard.modelData.id + "  \u00b7  " + conflictCard.modelData.typeLabel; font.weight: Font.Medium }
                            Label {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                text: (conflictCard.modelData.official ? "Official content has this id; the file's would take its place everywhere it is used."
                                                                       : "On this computer: \u201c" + conflictCard.modelData.localName + "\u201d.")
                                      + "  In the file: \u201c" + conflictCard.modelData.incomingName + "\u201d."
                                color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                            }
                            Chips {
                                visible: !conflictCard.modelData.withCopy
                                options: [{ id: "keep_local", label: conflictCard.modelData.official ? "Keep the official one" : "Keep mine" }, { id: "replace", label: "Replace with the file's" }, { id: "copy", label: "Import as a copy" }]
                                value: conflictCard.modelData.choice
                                onPicked: id => homebrew.setImportChoice(conflictCard.modelData.key, id)
                            }
                            Label {
                                visible: !!conflictCard.modelData.withCopy
                                Layout.fillWidth: true
                                text: "Goes with the copy of its category. Yours stays as it is."
                                color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                            }
                            Label {
                                visible: (conflictCard.modelData.usedBy || []).length > 0
                                Layout.fillWidth: true
                                text: "In use by " + (conflictCard.modelData.usedBy || []).join(", ") + ". They keep what they already have; what they gain from here on comes from the replacement."
                                color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                            }
                        }
                    }
                }
                LongListMore { list: conflicts }
            }

            Item { Layout.preferredHeight: 24 }
        }
    }
}
