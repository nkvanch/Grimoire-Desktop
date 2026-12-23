import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Where the app opens: carry on with the character played last, start something, or run a game. Every kind of thing has its colour, so
// the page can be read by colour first.
Item {
    id: page
    property var character                  // CharacterViewModel
    property var campaigns                  // CampaignViewModel
    signal openRequested(string id)
    signal builderRequested()
    signal importRequested()
    signal charactersRequested()
    signal campaignsRequested()
    signal liveRequested()
    signal homebrewRequested()
    signal libraryRequested()

    property var rows: []
    function reload() { rows = character.kept.storedCharacters() }
    onVisibleChanged: if (visible) reload()
    Component.onCompleted: reload()
    Connections {
        target: page.character.kept
        function onStoredChanged() { if (page.visible) page.reload() }
    }

    readonly property var last: rows.length > 0 ? rows[0] : null
    readonly property color lastTint: last ? Theme.classColor(last.classId) : Theme.gold

    component Heading: SectionTitle { font.pixelSize: Theme.fontTitleLarge }

    C.ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true
        C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

        ColumnLayout {
            x: Math.max(28, (parent.width - width) / 2)
            width: Math.min(parent.width - 56, 1080)
            spacing: Theme.space10

            Text { Layout.topMargin: Theme.space13; textFormat: Text.PlainText; text: page.last ? "Welcome back" : "Welcome to Grimoire"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHero; font.weight: Font.DemiBold }

            // continue: tinted by the class of the character
            Rectangle {
                objectName: "homeLastCard"
                readonly property string cardName: page.last ? page.last.name : ""
                visible: page.last !== null
                Layout.fillWidth: true
                implicitHeight: 152
                radius: Theme.radius4xl
                color: Theme.surface
                RowLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.space12
                    spacing: Theme.space10
                    Avatar { size: 92; label: page.last ? page.last.name : ""; tint: page.lastTint; imageUri: page.last ? (page.last.portraitUri || "") : "" }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Theme.space2
                        Text {
                            textFormat: Text.PlainText
                            Layout.fillWidth: true
                            text: page.last ? page.last.name : ""
                            color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHero
                            elide: Text.ElideRight
                        }
                        Label { Layout.fillWidth: true; text: page.last ? page.last.subtitle : ""; color: Theme.muted; font.pixelSize: Theme.fontEmphasis }
                    }
                    HitDie { visible: page.last !== null && page.last.maxHp > 0; value: page.last ? page.last.hp : 0; maximum: page.last ? page.last.maxHp : 0; size: 92 }
                    PushButton {
                        text: "Open the sheet"
                        primary: true
                        implicitHeight: 44
                        onClicked: page.openRequested(page.last.id)
                    }
                }
            }

            // start something
            Heading { text: "Start something" }
            GridLayout {
                Layout.fillWidth: true
                columns: width > 760 ? 3 : 1
                columnSpacing: Theme.space7
                rowSpacing: Theme.space7
                Repeater {
                    model: [
                        { icon: "🧙", title: "Create a character", tint: Theme.gold, go: "builder" },
                        { icon: "📥", title: "Import a character", tint: Theme.rules, go: "import" },
                        { icon: "⚔", title: "Run a game", tint: Theme.monsters, go: "live" }
                    ]
                    delegate: Rectangle {
                        id: tile
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: 72
                        radius: Theme.radius3xl
                        color: tileArea.containsMouse ? Theme.surfaceHigh : Theme.surface
                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: Theme.space8
                            spacing: Theme.space7
                            Text { textFormat: Text.PlainText; text: tile.modelData.icon; color: tile.modelData.tint; font.family: Theme.fontUi; font.pixelSize: Theme.fontHeadlineLarge }
                            Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: tile.modelData.title; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitleSmall; font.weight: Font.DemiBold; elide: Text.ElideRight }
                        }
                        Tappable {
                            id: tileArea
                            anchors.fill: parent
                            hoverEnabled: true
                            name: tile.modelData.title
                            ringRadius: 12
                            onClicked: {
                                if (tile.modelData.go === "builder") page.builderRequested()
                                else if (tile.modelData.go === "import") page.importRequested()
                                else page.liveRequested()
                            }
                        }
                    }
                }
            }

            // characters, each in the colour of its class
            RowLayout {
                visible: page.rows.length > 1
                Layout.fillWidth: true
                Heading { text: "Your characters"; Layout.fillWidth: true }
                PushButton { text: "See all (" + page.rows.length + ")"; implicitHeight: 28; onClicked: page.charactersRequested() }
            }
            Flow {
                id: recent
                visible: page.rows.length > 1
                Layout.fillWidth: true
                spacing: Theme.space6
                readonly property int columns: Math.max(1, Math.floor((width + spacing) / (250 + spacing)))
                readonly property real cardWidth: (width - (columns - 1) * spacing) / columns
                Repeater {
                    model: page.rows.slice(1, 5)
                    delegate: Rectangle {
                        id: mini
                        required property var modelData
                        readonly property color tint: Theme.classColor(modelData.classId)
                        width: recent.cardWidth
                        height: 84
                        radius: Theme.radius2xl
                        color: miniArea.containsMouse ? Theme.surfaceHigh : Theme.surface
                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: Theme.space6
                            spacing: Theme.space6
                            Avatar { size: 46; label: mini.modelData.name; tint: mini.tint; imageUri: mini.modelData.portraitUri || "" }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: Theme.space1
                                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: mini.modelData.name; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium; elide: Text.ElideRight }
                                Label { Layout.fillWidth: true; text: mini.modelData.subtitle; color: Theme.muted; font.pixelSize: Theme.fontBody; elide: Text.ElideRight }
                            }
                        }
                        Tappable { id: miniArea; anchors.fill: parent; hoverEnabled: true; name: "Open " + mini.modelData.name; ringRadius: 12; onClicked: page.openRequested(mini.modelData.id) }
                    }
                }
            }

            // the active campaign (D1): the one marked, else the most recently changed one
            Rectangle {
                id: activeCard
                objectName: "activeCampaignCard"
                readonly property var info: page.campaigns ? page.campaigns.activeCampaign : ({})
                readonly property string campaignName: info.name || ""
                readonly property bool marked: info.marked === true
                readonly property color tint: Theme.nameColor(campaignName)
                visible: campaignName.length > 0
                Layout.fillWidth: true
                implicitHeight: activeColumn.implicitHeight + 28
                radius: Theme.radius2xl
                color: activeArea.containsMouse ? Theme.surfaceHigh : Theme.surface
                ColumnLayout {
                    id: activeColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.space7
                    spacing: Theme.space3
                    Label { text: activeCard.marked ? "Active campaign" : "Most recent campaign"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                    Text { Layout.fillWidth: true; text: activeCard.campaignName; textFormat: Text.PlainText; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold; elide: Text.ElideRight }
                    Row {
                        spacing: Theme.space4
                        Repeater {
                            model: [
                                activeCard.info.activeQuests > 0 ? activeCard.info.activeQuests + (activeCard.info.activeQuests === 1 ? " quest active" : " quests active") : "",
                                activeCard.info.partyCount > 0 ? activeCard.info.partyCount + (activeCard.info.partyCount === 1 ? " character" : " characters") : ""
                            ].filter(t => t.length > 0)
                            delegate: Rectangle {
                                required property string modelData
                                width: pillText.implicitWidth + 16; height: 24; radius: Theme.radiusMd
                                color: Theme.field
                                Text { textFormat: Text.PlainText; id: pillText; anchors.centerIn: parent; text: parent.modelData; color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                            }
                        }
                    }
                    Label { visible: (activeCard.info.lastEntry || "").length > 0; text: "Last session"; color: Theme.dim; font.pixelSize: Theme.fontLabel }
                    Text {
                        visible: (activeCard.info.lastEntry || "").length > 0
                        Layout.fillWidth: true
                        text: activeCard.info.lastEntry || ""
                        textFormat: Text.PlainText
                        color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge
                        wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight
                    }
                }
                Tappable {
                    id: activeArea
                    anchors.fill: parent
                    hoverEnabled: true
                    name: "Open the campaign " + activeCard.campaignName
                    ringRadius: 12
                    onClicked: { page.campaigns.selectedId = activeCard.info.id; page.campaignsRequested() }
                }
            }

            // campaigns
            RowLayout {
                visible: page.campaigns && page.campaigns.campaigns.length > 0
                Layout.fillWidth: true
                Heading { text: "Your campaigns"; Layout.fillWidth: true }
                PushButton { text: "Open campaigns"; implicitHeight: 28; onClicked: page.campaignsRequested() }
            }
            Flow {
                id: campaignFlow
                visible: page.campaigns && page.campaigns.campaigns.length > 0
                Layout.fillWidth: true
                spacing: Theme.space6
                readonly property int columns: Math.max(1, Math.floor((width + spacing) / (250 + spacing)))
                readonly property real cardWidth: (width - (columns - 1) * spacing) / columns
                Repeater {
                    model: page.campaigns ? page.campaigns.campaigns.slice(0, 4) : []
                    delegate: Rectangle {
                        id: camp
                        required property var modelData
                        readonly property color tint: Theme.nameColor(modelData.name)
                        width: campaignFlow.cardWidth
                        height: 72
                        radius: Theme.radius2xl
                        color: campArea.containsMouse ? Theme.surfaceHigh : Theme.surface
                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: Theme.space6
                            spacing: Theme.space6
                            Avatar { size: 42; label: camp.modelData.name; tint: camp.tint }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: Theme.space1
                                Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: camp.modelData.name; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium; elide: Text.ElideRight }
                                Label { Layout.fillWidth: true; text: camp.modelData.summary; color: Theme.muted; font.pixelSize: Theme.fontBody; elide: Text.ElideRight }
                            }
                        }
                        Tappable { id: campArea; anchors.fill: parent; hoverEnabled: true; name: "Open the campaign " + camp.modelData.name; ringRadius: 12; onClicked: page.campaignsRequested() }
                    }
                }
            }

            // make and look things up
            Heading { text: "Make and look up" }
            GridLayout {
                Layout.fillWidth: true
                Layout.bottomMargin: Theme.space14
                columns: width > 760 ? 2 : 1
                columnSpacing: Theme.space7
                rowSpacing: Theme.space7
                Repeater {
                    model: [
                        { icon: "🧪", title: "Homebrew", tint: Theme.homebrew, go: "homebrew" },
                        { icon: "📖", title: "Library", tint: Theme.spells, go: "library" }
                    ]
                    delegate: Rectangle {
                        id: door
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: 72
                        radius: Theme.radius3xl
                        color: doorArea.containsMouse ? Theme.surfaceHigh : Theme.surface
                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: Theme.space7
                            spacing: Theme.space7
                            Text { textFormat: Text.PlainText; text: door.modelData.icon; color: door.modelData.tint; font.family: Theme.fontUi; font.pixelSize: Theme.fontHeadlineLarge }
                            Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: door.modelData.title; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontTitleSmall; font.weight: Font.DemiBold; elide: Text.ElideRight }
                        }
                        Tappable {
                            id: doorArea
                            anchors.fill: parent
                            hoverEnabled: true
                            name: door.modelData.title
                            ringRadius: 12
                            onClicked: door.modelData.go === "homebrew" ? page.homebrewRequested() : page.libraryRequested()
                        }
                    }
                }
            }
        }
    }
}
