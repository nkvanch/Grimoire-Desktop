import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C

// A species, a class or a background laid out to read before it is picked, in layers like the phone app's: a short Summary first, then the
// features (or traits) one at a time, and for a class the table of levels. Nothing is all on one page.
C.Popup {
    id: root
    property var character                  // CharacterViewModel
    property string kind: ""                // "species" | "class" | "background"
    property string recordId: ""
    property color tint: Theme.gold
    property bool chosen: false
    property bool readOnly: false           // read only, as from the character's info page: nothing is being picked, so there is no Choose button
    property var detail: ({ title: "", subtitle: "", facts: [], sections: [] })
    property string layer: "summary"        // summary | features | progression | subraces
    property int openIndex: -1              // the feature whose text is open
    property bool profsOpen: false
    signal choose()

    modal: true
    focus: true
    parent: C.Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(700, parent ? parent.width - 80 : 700)
    height: Math.min(parent ? parent.height - 80 : 640, 700)
    padding: 0
    closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside

    function openFor(kind, id, tint, chosen) {
        root.kind = kind
        root.recordId = id
        root.tint = tint
        root.chosen = chosen
        detail = character.creation.creationDetail(kind, id)
        layer = "summary"
        openIndex = -1
        profsOpen = (kind === "class")
        scroll.contentItem.contentY = 0
        open()
    }

    // the layers this kind has
    readonly property var layers: {
        const out = [{ id: "summary", label: "Summary" }]
        if (kind === "class") {
            out.push({ id: "progression", label: "Progression" })
            out.push({ id: "features", label: "Features (" + (detail.features || []).length + ")" })
        } else {
            out.push({ id: "features", label: (kind === "species" ? "Traits" : "Features") + " (" + (detail.traits || []).length + ")" })
            if (kind === "species" && (detail.subraces || []).length > 0) out.push({ id: "subraces", label: "Subraces (" + detail.subraces.length + ")" })
        }
        return out
    }
    readonly property var featureList: kind === "class" ? (detail.features || []) : (detail.traits || [])
    function factValue(label) {
        for (const f of (detail.facts || [])) if (f.label === label) return f.value
        return ""
    }
    readonly property int hitDie: parseInt(String(factValue("Hit die")).replace("d", "")) || 0
    // how many spell levels the class has slots for, by the table of levels (0: none, so no columns)
    readonly property int slotColumns: {
        let most = 0
        for (const row of (detail.progression || [])) most = Math.max(most, (row.slotTiers || []).length)
        return most
    }
    function ordinal(n) { return n + (n === 1 ? "st" : n === 2 ? "nd" : n === 3 ? "rd" : "th") }
    function complexityColor(c) { return c === "Easy" ? String(Theme.green) : (c === "Complex" ? String(Theme.red) : String(Theme.gold)) }
    // what a class is, as groups of coloured pills: its role (a spellcaster is blue wherever it is shown), its main abilities, its hit die, how hard it is to play
    readonly property var metaGroups: {
        const m = detail.meta
        if (kind !== "class" || !m) return []
        const roles = (m.roleTags || []).map(t => ({ text: t.label, color: String(Theme.roleGroupColor(t.group)) }))
        const abilities = (m.primaryAbilities || []).map(a => ({ text: a.name, color: String(Theme.abilityColor(a.key)) }))
        return [
            { label: "Role", pills: roles.length > 0 ? roles : [{ text: m.role, color: String(tint) }] },
            { label: "Primary ability", pills: abilities.length > 0 ? abilities : (m.primary ? [{ text: m.primary, color: String(tint) }] : []) },
            { label: "Hit die", pills: hitDie > 0 ? [{ text: "d" + hitDie, color: String(Theme.hitDieColor(hitDie)) }] : [] },
            { label: "Complexity", pills: m.complexity ? [{ text: m.complexity, color: complexityColor(m.complexity) }] : [] }
        ].filter(g => g.pills.length > 0)
    }

    onLayerChanged: { openIndex = -1; if (scroll.contentItem) scroll.contentItem.contentY = 0 }

    background: Rectangle {
        color: Theme.surfaceHigh
        radius: Theme.radius4xl
        border.color: Qt.rgba(root.tint.r, root.tint.g, root.tint.b, 0.7)
        border.width: 1
    }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.6) }

    contentItem: ColumnLayout {
        spacing: 0

        // title
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 84
            radius: Theme.radius4xl
            color: Qt.rgba(root.tint.r, root.tint.g, root.tint.b, 0.16)
            Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: parent.radius; color: parent.color }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.space11
                anchors.rightMargin: Theme.space9
                spacing: Theme.space7
                Avatar { size: 48; label: root.detail.title || ""; tint: root.tint }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.hairline
                    Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: root.detail.title || ""; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineLarge; font.weight: Font.DemiBold; elide: Text.ElideRight }
                    Label {
                        Layout.fillWidth: true
                        visible: root.kind === "class" && !!root.detail.meta
                        text: root.detail.meta ? root.detail.meta.role : ""
                        color: root.tint; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight
                    }
                }
                PushButton { text: "Close"; onClicked: root.close() }
                PushButton {
                    visible: !root.readOnly
                    text: root.chosen ? "Chosen ✓" : "Choose this"
                    implicitHeight: 38
                    background: Rectangle { radius: Theme.radiusXl; color: root.tint }
                    contentItem: Text { textFormat: Text.PlainText; text: parent.text; color: Theme.inkOnAccent; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.DemiBold; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    onClicked: { root.choose(); root.close() }
                }
            }
        }

        // the layers
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.space10
            Layout.rightMargin: Theme.space10
            Layout.topMargin: Theme.space6
            Layout.bottomMargin: Theme.space2
            spacing: Theme.space3
            Repeater {
                model: root.layers
                delegate: Rectangle {
                    id: tab
                    required property var modelData
                    readonly property bool on: root.layer === modelData.id
                    Layout.preferredHeight: 32
                    Layout.preferredWidth: tabText.implicitWidth + 28
                    radius: Theme.radiusLg
                    color: on ? Qt.rgba(root.tint.r, root.tint.g, root.tint.b, 0.2) : (tabArea.containsMouse ? Qt.alpha(Theme.text, 0.04) : "transparent")
                    border.color: on ? root.tint : Theme.border
                    Text { textFormat: Text.PlainText; id: tabText; anchors.centerIn: parent; text: tab.modelData.label; color: tab.on ? Theme.text : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; font.weight: tab.on ? Font.DemiBold : Font.Normal }
                    Tappable { id: tabArea; anchors.fill: parent; hoverEnabled: true; name: tab.modelData.label; role: Accessible.PageTab; checkable: true; checked: tab.on; onClicked: root.layer = tab.modelData.id }
                }
            }
            Item { Layout.fillWidth: true }
        }

        C.ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true
            C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

            ColumnLayout {
                width: scroll.availableWidth
                spacing: Theme.space7

                Item { Layout.preferredHeight: 4 }

                // the record's large picture, when it has one (photos plan)
                Image {
                    objectName: "creationDetailPicture"
                    visible: (root.detail.imageDetailUri || "").length > 0
                    source: root.detail.imageDetailUri || ""
                    Layout.leftMargin: Theme.space11
                    Layout.preferredWidth: Math.min(360, scroll.availableWidth - 44)
                    Layout.preferredHeight: visible ? 220 : 0
                    fillMode: Image.PreserveAspectFit
                    horizontalAlignment: Image.AlignLeft
                    Accessible.role: Accessible.Graphic
                    Accessible.name: "Picture of " + (root.detail.title || "")
                }

                // ── summary ─────────────────────────────────────────────────────────────────────────────────────────────────
                ColumnLayout {
                    visible: root.layer === "summary"
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space11
                    Layout.rightMargin: Theme.space11
                    spacing: Theme.space7

                    // a class: its role, main abilities, hit die and how hard it is to play, each group in its own colours
                    Flow {
                        objectName: "classMeta"
                        visible: root.metaGroups.length > 0
                        Layout.fillWidth: true
                        spacing: Theme.space5
                        Repeater {
                            model: root.metaGroups
                            delegate: Rectangle {
                                id: cell
                                required property var modelData
                                width: cellCol.implicitWidth + 28
                                height: cellCol.implicitHeight + 20
                                radius: Theme.radiusXl
                                color: Qt.rgba(root.tint.r, root.tint.g, root.tint.b, 0.07)
                                border.color: Qt.rgba(root.tint.r, root.tint.g, root.tint.b, 0.4)
                                ColumnLayout {
                                    id: cellCol
                                    anchors.centerIn: parent
                                    spacing: Theme.space3
                                    Label { text: cell.modelData.label; color: root.tint; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                                    Row {
                                        spacing: Theme.space3
                                        Repeater {
                                            model: cell.modelData.pills
                                            delegate: Rectangle {
                                                id: pill
                                                required property var modelData
                                                objectName: "metaPill"
                                                property string pillText: modelData.text
                                                property string pillColor: modelData.color
                                                readonly property color tint: Theme.onPage(modelData.color)
                                                width: pillLabel.implicitWidth + 22; height: 26; radius: Theme.radiusMd
                                                color: Qt.alpha(tint, 0.18)
                                                border.color: Qt.alpha(tint, 0.75)
                                                Text { textFormat: Text.PlainText; id: pillLabel; anchors.centerIn: parent; text: pill.modelData.text; color: pill.tint; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.DemiBold }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Label {
                        visible: root.kind === "class" && !!root.detail.meta
                        Layout.fillWidth: true
                        text: root.detail.meta ? root.detail.meta.description : ""
                        color: Theme.text; font.pixelSize: Theme.fontEmphasis; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }

                    Label {
                        objectName: "detailPlain"
                        textFormat: Text.PlainText
                        visible: root.kind !== "class" && (root.detail.description || "").length > 0
                        Layout.fillWidth: true
                        text: root.detail.description || ""
                        color: Theme.text; font.pixelSize: Theme.fontEmphasis; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                    SourceLine { Layout.fillWidth: true; origin: root.detail.origin }

                    // key mechanics (a class) or key traits (a species, a background)
                    ColumnLayout {
                        visible: chips.count > 0
                        Layout.fillWidth: true
                        spacing: Theme.space3
                        Label { text: root.kind === "class" ? "Key mechanics" : "Key traits"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                        Flow {
                            Layout.fillWidth: true
                            spacing: Theme.space3
                            Repeater {
                                id: chips
                                model: root.kind === "class" ? (root.detail.meta ? root.detail.meta.keyMechanics : [])
                                                             : (root.detail.traits || []).filter(t => !t.onlyAbilities).slice(0, 6).map(t => t.name)
                                delegate: Rectangle {
                                    required property string modelData
                                    width: chipLabel.implicitWidth + 22; height: 28; radius: Theme.radiusMd
                                    color: Qt.rgba(root.tint.r, root.tint.g, root.tint.b, 0.14)
                                    border.color: Qt.rgba(root.tint.r, root.tint.g, root.tint.b, 0.5)
                                    Text { textFormat: Text.PlainText; id: chipLabel; anchors.centerIn: parent; text: parent.modelData; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                                }
                            }
                        }
                    }

                    // what a species gives to the scores, a background to the tools
                    Flow {
                        visible: root.kind !== "class" && (root.detail.facts || []).length > 0
                        Layout.fillWidth: true
                        spacing: Theme.space5
                        Repeater {
                            model: root.kind !== "class" ? (root.detail.facts || []) : []
                            delegate: Rectangle {
                                id: factCell
                                required property var modelData
                                width: Math.min(factCol.implicitWidth + 28, 600)
                                height: factCol.implicitHeight + 20
                                radius: Theme.radiusXl
                                color: Qt.rgba(root.tint.r, root.tint.g, root.tint.b, 0.10)
                                border.color: Qt.rgba(root.tint.r, root.tint.g, root.tint.b, 0.4)
                                ColumnLayout {
                                    id: factCol
                                    anchors.centerIn: parent
                                    width: parent.width - 28
                                    spacing: Theme.space1
                                    Label { text: factCell.modelData.label; color: root.tint; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                                    Text { objectName: "detailPlain"; textFormat: Text.PlainText; Layout.fillWidth: true; text: factCell.modelData.value; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; wrapMode: Text.Wrap }
                                }
                            }
                        }
                    }

                    Label { visible: root.kind === "class" && !!root.detail.meta; text: "Playstyle"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                    Label {
                        visible: root.kind === "class" && !!root.detail.meta
                        Layout.fillWidth: true
                        text: root.detail.meta ? root.detail.meta.playstyle : ""
                        color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                    Rectangle {
                        visible: root.kind === "class" && !!root.detail.meta && root.detail.meta.recommendation.length > 0
                        Layout.fillWidth: true
                        implicitHeight: recColumn.implicitHeight + 24
                        radius: Theme.radiusXl
                        color: Qt.rgba(Theme.gold.r, Theme.gold.g, Theme.gold.b, 0.08)
                        border.color: Qt.rgba(Theme.gold.r, Theme.gold.g, Theme.gold.b, 0.4)
                        ColumnLayout {
                            id: recColumn
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: Theme.space6
                            spacing: Theme.space2
                            Label { text: "Recommended build"; color: Theme.gold; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                            Label { Layout.fillWidth: true; text: root.detail.meta ? root.detail.meta.recommendation : ""; color: Theme.muted; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone }
                        }
                    }

                    // proficiencies and saving throws, behind a header (the phone's collapsible)
                    Rectangle {
                        visible: root.kind === "class" && (root.detail.facts || []).length > 0
                        Layout.fillWidth: true
                        implicitHeight: profColumn.implicitHeight
                        radius: Theme.radiusXl
                        color: "transparent"
                        border.color: Theme.border
                        ColumnLayout {
                            id: profColumn
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            spacing: 0
                            Item {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 42
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: Theme.space7
                                    anchors.rightMargin: Theme.space7
                                    Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: "Proficiencies & Saving Throws"; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium }
                                    Text { textFormat: Text.PlainText; text: root.profsOpen ? "▲" : "▼"; color: Theme.dim; font.pixelSize: Theme.fontBody }
                                }
                                Tappable { anchors.fill: parent; name: "Proficiencies & Saving Throws"; checkable: true; checked: root.profsOpen; onClicked: root.profsOpen = !root.profsOpen }
                            }
                            Repeater {
                                model: root.profsOpen ? (root.detail.facts || []).filter(f => f.label !== "Hit die" && f.label !== "Subclass" && f.label !== "Ability improvements") : []
                                delegate: RowLayout {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    Layout.leftMargin: Theme.space7
                                    Layout.rightMargin: Theme.space7
                                    Layout.bottomMargin: Theme.space4
                                    spacing: Theme.space6
                                    Label { text: modelData.label; color: Theme.dim; font.pixelSize: Theme.fontBody; Layout.preferredWidth: 110 }
                                    Label { objectName: "detailPlain"; textFormat: Text.PlainText; Layout.fillWidth: true; text: modelData.value; color: Theme.text; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone }
                                }
                            }
                        }
                    }
                }

                // ── features / traits: one at a time ──────────────────────────────────────────────────────────────────────
                ColumnLayout {
                    visible: root.layer === "features"
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space11
                    Layout.rightMargin: Theme.space11
                    spacing: Theme.space4
                    Label {
                        visible: root.featureList.length === 0
                        text: "Nothing is listed here for this one."
                        color: Theme.dim; font.pixelSize: Theme.fontBodyLarge
                    }
                    Repeater {
                        model: root.featureList
                        delegate: Rectangle {
                            id: featRow
                            required property var modelData
                            required property int index
                            readonly property bool open: root.openIndex === index
                            Layout.fillWidth: true
                            implicitHeight: featColumn.implicitHeight
                            radius: Theme.radiusXl
                            color: open ? Qt.rgba(root.tint.r, root.tint.g, root.tint.b, 0.08) : Theme.surface
                            border.color: open ? Qt.rgba(root.tint.r, root.tint.g, root.tint.b, 0.6) : Theme.border
                            ColumnLayout {
                                id: featColumn
                                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                                spacing: 0
                                Item {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 44
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: Theme.space7
                                        anchors.rightMargin: Theme.space7
                                        spacing: Theme.space5
                                        Text { objectName: "detailPlain"; textFormat: Text.PlainText; text: featRow.modelData.name; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium; elide: Text.ElideRight; Layout.maximumWidth: featRow.width * 0.5 }
                                        Row {
                                            objectName: "featureTags"
                                            spacing: Theme.space2
                                            Repeater {
                                                model: featRow.modelData.tags || []
                                                delegate: Rectangle {
                                                    id: tagChip
                                                    required property var modelData
                                                    width: tagText.implicitWidth + 14; height: 20; radius: Theme.radiusMd
                                                    readonly property color tint: Theme.onPage(modelData.color)
                                                    color: Qt.alpha(tint, 0.16)
                                                    border.color: Qt.alpha(tint, 0.6)
                                                    Text { textFormat: Text.PlainText; id: tagText; anchors.centerIn: parent; text: tagChip.modelData.text; color: tagChip.tint; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel; font.weight: Font.Medium }
                                                }
                                            }
                                        }
                                        Item { Layout.fillWidth: true }
                                        Rectangle {
                                            visible: featRow.modelData.level !== undefined
                                            Layout.preferredHeight: 22; Layout.preferredWidth: lvText.implicitWidth + 16; radius: Theme.radiusMd
                                            color: Qt.rgba(root.tint.r, root.tint.g, root.tint.b, 0.2)
                                            Text { textFormat: Text.PlainText; id: lvText; anchors.centerIn: parent; text: "Lv " + featRow.modelData.level; color: root.tint; font.family: Theme.fontUi; font.pixelSize: Theme.fontLabel }
                                        }
                                        Text { textFormat: Text.PlainText; text: featRow.open ? "▲" : "▼"; color: Theme.dim; font.pixelSize: Theme.fontBody }
                                    }
                                    Tappable { anchors.fill: parent; name: featRow.modelData.name || ""; checkable: true; checked: featRow.open; onClicked: root.openIndex = featRow.open ? -1 : featRow.index }
                                }
                                RowLayout {
                                    visible: featRow.open
                                    Layout.fillWidth: true
                                    Layout.leftMargin: Theme.space7
                                    Layout.rightMargin: Theme.space7
                                    Layout.bottomMargin: Theme.space6
                                    spacing: Theme.space5
                                    Rectangle { Layout.preferredWidth: 3; Layout.fillHeight: true; radius: Theme.radiusMd; color: root.tint }
                                    Label {
                                        objectName: "featureText"
                                        Layout.fillWidth: true
                                        textFormat: Text.StyledText
                                        text: root.character ? Theme.onPageHtml(root.character.highlightRules(featRow.modelData.text)) : featRow.modelData.text
                                        color: Theme.text; font.pixelSize: Theme.fontBodyLarge; wrapMode: Text.Wrap; elide: Text.ElideNone
                                        lineHeight: 1.2
                                    }
                                }
                            }
                        }
                    }
                }

                // ── progression: the table of levels ─────────────────────────────────────────────────────────────────────────
                ColumnLayout {
                    visible: root.layer === "progression"
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space11
                    Layout.rightMargin: Theme.space11
                    spacing: 0
                    Label {
                        objectName: "slotsCaption"
                        visible: root.slotColumns > 0
                        Layout.fillWidth: true
                        Layout.bottomMargin: Theme.space4
                        text: "Spell slots: under each spell level is how many slots of that level you have at that character level. Under 2nd, a 3 is three 2nd-level slots."
                        color: Theme.dim; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.bottomMargin: Theme.space3
                        spacing: 0   // as in the rows below, or the headings drift off their columns
                        Label { text: "LV"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.preferredWidth: 36 }
                        Label { text: "Features"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold; Layout.fillWidth: true }
                        Repeater {
                            model: root.slotColumns
                            delegate: Label { required property int index; text: root.ordinal(index + 1); color: Theme.spells; font.pixelSize: Theme.fontLabel; Layout.preferredWidth: 34; horizontalAlignment: Text.AlignHCenter }
                        }
                    }
                    Repeater {
                        model: root.detail.progression || []
                        delegate: Rectangle {
                            id: levelRow
                            required property var modelData
                            required property int index
                            Layout.fillWidth: true
                            implicitHeight: Math.max(36, levelText.implicitHeight + 16)
                            color: index % 2 === 0 ? "transparent" : Qt.alpha(Theme.text, 0.02)
                            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
                            RowLayout {
                                anchors.fill: parent
                                spacing: 0
                                Text { textFormat: Text.PlainText; Layout.preferredWidth: 36; text: levelRow.modelData.level; color: root.tint; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge }
                                Text {
                                    textFormat: Text.PlainText
                                    id: levelText
                                    Layout.fillWidth: true
                                    text: {
                                        const parts = levelRow.modelData.features.slice()
                                        if (levelRow.modelData.improvement) parts.push("Ability Score Improvement")
                                        return parts.length > 0 ? parts.join(", ") : "—"
                                    }
                                    color: levelRow.modelData.features.length === 0 && !levelRow.modelData.improvement ? Theme.dim : Theme.text
                                    font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge
                                    wrapMode: Text.Wrap
                                }
                                Repeater {
                                    model: root.slotColumns
                                    delegate: Text {
                                        textFormat: Text.PlainText
                                        required property int index
                                        readonly property int count: (levelRow.modelData.slotTiers || [])[index] || 0
                                        Layout.preferredWidth: 34
                                        horizontalAlignment: Text.AlignHCenter
                                        text: count > 0 ? count : "–"
                                        color: count > 0 ? Theme.spells : Theme.border
                                        font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge
                                    }
                                }
                            }
                        }
                    }
                }

                // ── subraces ────────────────────────────────────────────────────────────────────────────────────────────────
                ColumnLayout {
                    visible: root.layer === "subraces"
                    Layout.fillWidth: true
                    Layout.leftMargin: Theme.space11
                    Layout.rightMargin: Theme.space11
                    spacing: Theme.space4
                    Repeater {
                        model: root.detail.subraces || []
                        delegate: Rectangle {
                            id: subRow
                            required property var modelData
                            required property int index
                            readonly property bool open: root.openIndex === index
                            Layout.fillWidth: true
                            implicitHeight: subColumn.implicitHeight
                            radius: Theme.radiusXl
                            color: open ? Qt.rgba(root.tint.r, root.tint.g, root.tint.b, 0.08) : Theme.surface
                            border.color: open ? Qt.rgba(root.tint.r, root.tint.g, root.tint.b, 0.6) : Theme.border
                            ColumnLayout {
                                id: subColumn
                                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                                spacing: 0
                                Item {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 48
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: Theme.space7
                                        anchors.rightMargin: Theme.space7
                                        spacing: Theme.space5
                                        Text { objectName: "detailPlain"; textFormat: Text.PlainText; Layout.fillWidth: true; text: subRow.modelData.name; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium }
                                        Text { textFormat: Text.PlainText; visible: subRow.modelData.bonus.length > 0; text: subRow.modelData.bonus; color: root.tint; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                                        Text { textFormat: Text.PlainText; text: subRow.open ? "▲" : "▼"; color: Theme.dim; font.pixelSize: Theme.fontBody }
                                    }
                                    Tappable { anchors.fill: parent; name: subRow.modelData.name || ""; checkable: true; checked: subRow.open; onClicked: root.openIndex = subRow.open ? -1 : subRow.index }
                                }
                                Repeater {
                                    model: subRow.open ? subRow.modelData.traits : []
                                    delegate: ColumnLayout {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        Layout.leftMargin: Theme.space7
                                        Layout.rightMargin: Theme.space7
                                        Layout.bottomMargin: Theme.space5
                                        spacing: Theme.space1
                                        Text { objectName: "detailPlain"; textFormat: Text.PlainText; text: modelData.name; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; font.weight: Font.Medium }
                                        Label { Layout.fillWidth: true; textFormat: Text.StyledText; text: root.character ? Theme.onPageHtml(root.character.highlightRules(modelData.text)) : modelData.text; color: Theme.text; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; elide: Text.ElideNone; lineHeight: 1.15 }
                                    }
                                }
                            }
                        }
                    }
                }

                Item { Layout.preferredHeight: 20 }
            }
        }
    }
}
