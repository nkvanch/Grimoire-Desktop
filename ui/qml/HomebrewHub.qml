import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// The homebrew hub: make something, and what was made.
ColumnLayout {
    objectName: "homebrewHub"
    // what it uses from the page it sits in
    property var categoryDialog
    property var deletePopup
    property var homebrew
    property var importDialog
    property var importMonstersDialog
    property var installedPackagesDialog
    property var packDownloadDialog
    property var packageBuilder
    property var page
    property var standaloneRuleProfiles
    property var versionHistoryDialog
    visible: !page.editing && !page.reviewing && !page.genericOpen
    spacing: 0

    // title, and the two things done with whole packs
    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 88
        color: "transparent"
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.space14
            anchors.rightMargin: Theme.space14
            spacing: page.tight ? Theme.space2 : Theme.space4
            ColumnLayout {
                spacing: Theme.space2
                Text { textFormat: Text.PlainText; text: "Homebrew"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontDisplaySmall; font.weight: Font.DemiBold }
            }
            Item { Layout.fillWidth: true }
            PushButton { objectName: "defineCategory"; text: "Define a category…"; onClicked: categoryDialog.openNew() }
            PushButton { text: "Installed packages…"; onClicked: installedPackagesDialog.openDialog() }
            PushButton { objectName: "importPack"; text: "Import a pack…"; onClicked: importDialog.open() }
            PushButton { objectName: "getPack"; text: "Get a pack…"; onClicked: packDownloadDialog.openDialog() }
            PushButton { objectName: "exportPacks"; text: "Export…"; enabled: homebrew.total > 0; onClicked: packageBuilder.openDialog() }
        }
    }

    C.ScrollView {
        id: hubScroll
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentWidth: availableWidth
        clip: true
        C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

        ColumnLayout {
            x: Math.max(28, (hubScroll.availableWidth - width) / 2)
            width: Math.min(hubScroll.availableWidth - 56, 1120)
            spacing: Theme.space7

            Item { Layout.preferredHeight: 6 }

            Label {
                visible: homebrew.message.length > 0
                Layout.fillWidth: true
                text: homebrew.message
                color: Theme.gold; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
            Label {
                objectName: "homebrewNotice"
                visible: page.notice.length > 0
                Layout.fillWidth: true
                text: page.notice
                color: Theme.gold; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
            }
            Repeater {
                model: homebrew.problems
                delegate: Label {
                    required property string modelData
                    Layout.fillWidth: true
                    text: modelData
                    color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
            }

            // what to make
            Repeater {
                model: page.makeGroups
                delegate: ColumnLayout {
                    id: group
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: Theme.space4
                    Label { text: group.modelData.title; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.topMargin: Theme.space3 }
                    Flow {
                        id: cards
                        Layout.fillWidth: true
                        spacing: Theme.space6
                        readonly property int columns: Math.max(1, Math.floor((width + spacing) / (250 + spacing)))
                        readonly property real cardWidth: (width - (columns - 1) * spacing) / columns
                        Repeater {
                            model: group.modelData.items
                            delegate: Rectangle {
                                id: card
                                required property var modelData
                                readonly property color accent: Theme.typeColor(modelData.t)
                                readonly property string title: modelData.title || "New " + modelData.l.toLowerCase()   // a card with its own title is not a builder
                                readonly property int made: modelData.title ? 0 : homebrew.counts[modelData.t] || 0
                                width: cards.cardWidth
                                height: 104
                                radius: Theme.radius3xl
                                color: cardArea.containsMouse ? Theme.surfaceHigh : Theme.surface
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.margins: Theme.space7
                                    spacing: Theme.space7
                                    Rectangle {
                                        Layout.preferredWidth: 52; Layout.preferredHeight: 52; radius: Theme.radius3xl
                                        color: Theme.bg
                                        Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: card.modelData.i; color: card.accent; font.family: Theme.fontUi; font.pixelSize: Theme.fontHeadlineLarge }
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: Theme.space1
                                        RowLayout {
                                            Layout.fillWidth: true
                                            Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: card.title; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitleSmall; font.weight: Font.DemiBold; elide: Text.ElideRight }
                                            Rectangle {
                                                visible: card.made > 0
                                                Layout.preferredHeight: 20; Layout.preferredWidth: madeText.implicitWidth + 14; radius: Theme.radiusMd
                                                color: Qt.rgba(card.accent.r, card.accent.g, card.accent.b, 0.25)
                                                Text { textFormat: Text.PlainText; id: madeText; anchors.centerIn: parent; text: card.made; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold }
                                            }
                                        }
                                        Label { Layout.fillWidth: true; text: card.modelData.d; color: Theme.muted; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone; maximumLineCount: 2 }
                                    }
                                }
                                Tappable {
                                    id: cardArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    name: card.title
                                    description: card.modelData.d
                                    ringRadius: 14
                                    // a rule profile has its own complete dialog already (G03); it is not authored through this page's wizard
                                    onClicked: card.modelData.title ? importMonstersDialog.openDialog() : card.modelData.t === "ruleProfile" ? standaloneRuleProfiles.openDialog() : page.startNew(card.modelData.t)
                                }
                            }
                        }
                    }
                }
            }

            // kinds of content the person defined as data: one card each, all drawn the same way
            ColumnLayout {
                visible: homebrew.categories.length > 0
                Layout.fillWidth: true
                spacing: Theme.space4
                Label { text: "Your categories"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.topMargin: Theme.space3 }
                Flow {
                    id: categoryCards
                    Layout.fillWidth: true
                    spacing: Theme.space6
                    readonly property int columns: Math.max(1, Math.floor((width + spacing) / (250 + spacing)))
                    readonly property real cardWidth: (width - (columns - 1) * spacing) / columns
                    Repeater {
                        model: homebrew.categories
                        delegate: Rectangle {
                            id: categoryCard
                            required property var modelData
                            objectName: "newCategory:" + modelData.id
                            readonly property color accent: Theme.homebrew
                            width: categoryCards.cardWidth
                            height: 84
                            radius: Theme.radius3xl
                            color: categoryArea.containsMouse ? Theme.surfaceHigh : Theme.surface
                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: Theme.space7
                                spacing: Theme.space1
                                RowLayout {
                                    Layout.fillWidth: true
                                    Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: "New " + categoryCard.modelData.label.toLowerCase(); color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitleSmall; font.weight: Font.DemiBold; elide: Text.ElideRight }
                                    Rectangle {
                                        visible: categoryCard.modelData.count > 0
                                        Layout.preferredHeight: 20; Layout.preferredWidth: categoryCount.implicitWidth + 14; radius: Theme.radiusMd
                                        color: Qt.rgba(categoryCard.accent.r, categoryCard.accent.g, categoryCard.accent.b, 0.25)
                                        Text { textFormat: Text.PlainText; id: categoryCount; anchors.centerIn: parent; text: categoryCard.modelData.count; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel; font.weight: Font.DemiBold }
                                    }
                                }
                                Label { Layout.fillWidth: true; text: categoryCard.modelData.id + " · " + categoryCard.modelData.fieldCount + " fields"; color: Theme.muted; font.pixelSize: Theme.fontBody }
                            }
                            Tappable {
                                id: categoryArea
                                anchors.fill: parent
                                hoverEnabled: true
                                name: "New " + categoryCard.modelData.label.toLowerCase()
                                ringRadius: 14
                                onClicked: page.openGeneric(categoryCard.modelData.id, "")
                            }
                        }
                    }
                }
            }

            // what was made
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: Theme.space7
                Label { text: "Your homebrew"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                Label { text: homebrew.total === 0 ? "" : String(homebrew.total); color: Theme.muted; font.pixelSize: Theme.fontLabel }
                Item { Layout.fillWidth: true }
            }
            Chips {
                visible: homebrew.total > 0
                Layout.fillWidth: true
                tabs: true
                options: {
                    const all = [{ id: "", label: "All (" + homebrew.total + ")" }]
                    const order = ["race", "subrace", "class", "subclass", "background", "feat", "feature", "spell", "spellList", "item", "dnd5e.infusion", "dnd5e.option", "condition", "monster"]
                    const names = { race: "Species", subrace: "Subraces", "class": "Classes", subclass: "Subclasses", background: "Backgrounds", feat: "Feats", feature: "Features",
                                    spell: "Spells", spellList: "Spell lists", item: "Items", condition: "Conditions", monster: "Monsters",
                                    "dnd5e.infusion": "Infusions", "dnd5e.option": "Class options" }
                    for (const t of order) if ((homebrew.counts[t] || 0) > 0) all.push({ id: t, label: names[t] + " (" + homebrew.counts[t] + ")", color: Theme.typeColor(t) })
                    // categories the person defined, and the definitions themselves
                    for (const c of homebrew.categories) if (c.count > 0) all.push({ id: c.id, label: c.label + " (" + c.count + ")", color: Theme.homebrew })
                    if ((homebrew.counts["schema"] || 0) > 0) all.push({ id: "schema", label: "Category definitions (" + homebrew.counts["schema"] + ")", color: Theme.homebrew })
                    return all
                }
                value: homebrew.filter
                onPicked: id => homebrew.filter = id
            }
            Rectangle {
                visible: homebrew.total === 0
                Layout.fillWidth: true
                implicitHeight: 90
                radius: Theme.radius2xl
                color: "transparent"
                border.color: Theme.border
                Label {
                    anchors.fill: parent
                    anchors.margins: Theme.space9
                    verticalAlignment: Text.AlignVCenter
                    wrapMode: Text.Wrap; elide: Text.ElideNone
                    color: Theme.muted
                    text: "Nothing made yet. Pick one of the cards above to start, or import a pack someone shared with you."
                }
            }

            LongList { id: records; all: homebrew.records; words: row => row.name + " " + row.typeLabel }
            LongListSearch { list: records; what: "records"; Layout.fillWidth: true; Layout.maximumWidth: 360 }
            Repeater {
                model: records.rows
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    readonly property color accent: Theme.typeColor(modelData.type)
                    Layout.fillWidth: true
                    implicitHeight: 58
                    radius: Theme.radius2xl
                    color: Qt.rgba(row.accent.r, row.accent.g, row.accent.b, rowArea.containsMouse ? 0.14 : 0.07)
                    border.color: Qt.rgba(row.accent.r, row.accent.g, row.accent.b, 0.4)
                    objectName: "record:" + modelData.type + ":" + modelData.id
                    MouseArea { id: rowArea; objectName: "pointerOnly"; anchors.fill: parent; hoverEnabled: true; onDoubleClicked: if (row.modelData.editable) page.editRow(row.modelData) }   // a double-click shortcut; the row's Edit button is the keyboard's way
                    Rectangle { x: 0; y: 10; width: 4; height: parent.height - 20; radius: Theme.radiusMd; color: row.accent }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.space10
                        anchors.rightMargin: Theme.space6
                        spacing: Theme.space7
                        Rectangle {
                            Layout.preferredWidth: 122
                            Layout.preferredHeight: 28
                            radius: Theme.radiusMd
                            color: Qt.rgba(row.accent.r, row.accent.g, row.accent.b, 0.18)
                            border.color: row.accent
                            Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: (page.typeIcons[row.modelData.type] || "") + "  " + row.modelData.typeLabel; color: row.accent; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                        }
                        Label { text: row.modelData.name; font.weight: Font.Medium; Layout.fillWidth: true; Layout.preferredWidth: 260; Layout.minimumWidth: page.tight ? 80 : 260; Layout.maximumWidth: 260 }
                        Label { text: row.modelData.summary; color: Theme.dim; font.pixelSize: Theme.fontBodyLarge; Layout.fillWidth: true }
                        Rectangle {
                            Layout.preferredHeight: 24
                            Layout.preferredWidth: rulesetText.implicitWidth + 20
                            radius: Theme.radiusMd
                            color: Theme.surfaceHigh
                            border.color: Theme.border
                            Text { textFormat: Text.PlainText; id: rulesetText; anchors.centerIn: parent; text: row.modelData.ruleset; color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                        }
                        PushButton { objectName: "edit:" + row.modelData.type + ":" + row.modelData.id; visible: row.modelData.editable; text: "Edit"; implicitHeight: 30; onClicked: page.editRow(row.modelData) }
                        PushButton {
                            text: "History…"; implicitHeight: 30
                            onClicked: versionHistoryDialog.openFor(row.modelData.type, row.modelData.id, row.modelData.name)
                        }
                        PushButton {
                            text: "Delete"; implicitHeight: 30
                            onClicked: {
                                page.deleteType = row.modelData.type
                                page.deleteId = row.modelData.id
                                page.deleteName = row.modelData.name
                                page.deleteAffected = homebrew.removalPreview(row.modelData.type, row.modelData.id).affected
                                deletePopup.open()
                            }
                        }
                    }
                }
            }
            LongListMore { list: records }

            Item { Layout.preferredHeight: 20 }
        }
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 28
        color: Theme.chrome
        Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.border }
        Label { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: Theme.space8
                text: "Your homebrew is kept on this computer. Export it as a pack to share it or use it in the phone app."; color: Theme.dim; font.pixelSize: Theme.fontBody }
    }
}
