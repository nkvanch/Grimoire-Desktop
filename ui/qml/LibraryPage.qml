import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// The library: every spell, item, monster, feat and rule the installed packs (and your own homebrew) hold. A list to search, and the
// record you pick laid out beside it.
Item {
    id: page
    LibraryViewModel { id: library }
    // only to compute a prefill draft for "Start a homebrew copy of this" (HomebrewPage keeps its own instance for
    // actual authoring) -- a second HomebrewViewModel here is cheap and stateless, same ContentService underneath
    HomebrewViewModel { id: homebrewLookup }
    // the record kinds this page browses, by their plural category name, matching LibraryViewModel::homebrewType's
    // own mapping (not exposed to QML, so mirrored here -- these are the app's own fixed content kinds, not
    // homebrew-authorable vocabulary, the same category this principle already leaves alone elsewhere, e.g. "there
    // are exactly 6 ability scores")
    function homebrewTypeFor(category) {
        const map = { spells: "spell", items: "item", monsters: "monster", feats: "feat", races: "race", subraces: "subrace",
                      classes: "class", subclasses: "subclass", backgrounds: "background" }
        return map[category] || "condition"
    }
    // "Start a homebrew copy of this" (Phase 5): asks Homebrew to open a brand-new draft prefilled from the official
    // record currently shown -- never touches or edits the official record itself
    signal requestHomebrewCreate(string type, var prefill)
    function startHomebrewCopy() {
        const type = page.homebrewTypeFor(page.detail.category || "")
        const prefill = homebrewLookup.draftFromOfficial(type, page.detail.ruleset || "", page.detail.id || "")
        page.requestHomebrewCreate(type, prefill)
    }

    // a narrow window (or a large display scale): the header takes two rows, the list drops its side columns, the record is narrower
    readonly property bool narrow: width < 1180
    readonly property bool twoRowHeader: width < titleRow.implicitWidth + toolsRow.implicitWidth + 80   // the kinds and the tools do not fit side by side
    property string selectedId: ""
    // the keyboard's way down the list: the row is created if it was off screen, then takes the focus
    property int keyRow: 0   // the list is one tab stop, this row; Down and Up move it
    function focusRow(i) {
        if (i < 0 || i >= list.count) return
        keyRow = i
        list.positionViewAtIndex(i, ListView.Contain)
        const target = list.itemAtIndex(i)
        if (target) target.tap.forceActiveFocus(Qt.TabFocusReason)
    }
    readonly property var detail: selectedId.length > 0 ? library.detail(selectedId) : ({})
    readonly property bool hasDetail: !!detail.title

    // shows one record: its kind, its ruleset, narrowed to its name
    function show(category, ruleset, id, name) {
        library.category = category
        library.ruleset = ruleset
        library.query = name
        selectedId = id
    }
    function pickFirst() {
        selectedId = library.rows.length > 0 ? library.rows[0].id : ""
    }
    Connections {
        target: library
        function onChanged() {
            // keep the selection while it is still listed; otherwise the first row
            for (const r of library.rows) if (r.id === page.selectedId) return
            page.pickFirst()
        }
    }
    Component.onCompleted: {
        if (debugLibrary.length > 0) {           // screenshots: "<category>:<search>"
            const parts = debugLibrary.split(":")
            if (parts[0].length > 0) library.category = parts[0]
            library.query = parts.length > 1 ? parts[1] : ""
        }
        pickFirst()
    }

    readonly property var categories: [
        { id: "spells", label: "Spells", color: Theme.spells }, { id: "items", label: "Items", color: Theme.items },
        { id: "monsters", label: "Monsters", color: Theme.monsters }, { id: "feats", label: "Feats", color: Theme.feats },
        { id: "conditions", label: "Conditions", color: Theme.monsters }, { id: "rules", label: "Rules", color: Theme.rules },
        { id: "races", label: "Species", color: Theme.lore }, { id: "subraces", label: "Subspecies", color: Theme.lore },
        { id: "classes", label: "Classes", color: Theme.lore }, { id: "subclasses", label: "Subclasses", color: Theme.lore },
        { id: "backgrounds", label: "Backgrounds", color: Theme.lore }
    ]
    readonly property color accent: Theme.categoryColor(library.category)

    // the colour of each column of a row: what is distinctive for that kind (school, rarity, challenge), else the kind's own
    function colorA(row) {
        if (library.category === "items") return Theme.itemKindColor(row.a)
        if (library.category === "monsters") return Theme.crColor(parseFloat(String(row.a).replace("CR ", "").replace("1/8", "0.125").replace("1/4", "0.25").replace("1/2", "0.5")))
        return page.accent
    }
    function colorB(row) {
        if (library.category === "spells") return Theme.schoolColor(row.b)
        return Theme.muted
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // title, kinds, ruleset, search
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: page.twoRowHeader ? Math.max(124, headerGrid.implicitHeight + 28) : 72
            color: "transparent"
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
            GridLayout {
                id: headerGrid
                anchors.fill: parent
                anchors.leftMargin: Theme.space14
                anchors.rightMargin: Theme.space14
                columns: page.twoRowHeader ? 1 : 2
                columnSpacing: Theme.space8
                rowSpacing: Theme.space4

              RowLayout {
                id: titleRow
                Layout.alignment: Qt.AlignVCenter
                Layout.fillWidth: page.twoRowHeader
                spacing: Theme.space8
                Text { textFormat: Text.PlainText; text: "Library"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontHeadlineLarge; font.weight: Font.DemiBold }
                Chips {
                    Layout.leftMargin: Theme.space6
                    Layout.fillWidth: page.twoRowHeader
                    tabs: true
                    objectName: "libraryCategories"
                    label: "Category"
                    options: page.categories.filter(c => c.id === library.category || library.emptyCategories.indexOf(c.id) < 0)   // a category with nothing for this ruleset is left out
                    value: library.category
                    onPicked: id => { library.category = id; page.pickFirst() }
                }
              }
              RowLayout {
                id: toolsRow
                Layout.alignment: Qt.AlignVCenter | Qt.AlignRight
                Layout.fillWidth: page.twoRowHeader
                spacing: Theme.space8
                Chips {
                    options: Rulesets.playable().map(r => ({ id: r.id, label: r.label }))
                    value: library.ruleset
                    onPicked: id => { library.ruleset = id; page.pickFirst() }
                }
                Toggle {
                    text: "Favorites"
                    checked: library.favoritesOnly
                    onToggled: library.favoritesOnly = !library.favoritesOnly
                }
                FieldInput {
                    id: search
                    Layout.fillWidth: page.twoRowHeader
                    Layout.preferredWidth: 300
                    Layout.preferredHeight: 38
                    leftPadding: Theme.space7
                    rightPadding: Theme.space6
                    placeholderText: "Search the library"
                    placeholderTextColor: Theme.dim
                    text: library.query
                    color: Theme.text
                    font.pixelSize: Theme.fontEmphasis
                    font.family: Theme.fontUi
                    selectByMouse: true
                    verticalAlignment: TextInput.AlignVCenter
                    background: Rectangle { color: Theme.surface; radius: Theme.radiusLg; border.color: search.activeFocus ? Theme.gold : Theme.border }
                    onTextEdited: library.query = text
                    Keys.onEscapePressed: { library.query = ""; text = "" }
                }
              }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // the list
            ListView {
                id: list
                objectName: "libraryList"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: library.rows
                currentIndex: -1
                C.ScrollBar.vertical: C.ScrollBar { policy: C.ScrollBar.AsNeeded }
                delegate: Rectangle {
                    id: row
                    objectName: "libraryRow"
                    required property var modelData
                    required property int index
                    readonly property int rowIndex: index
                    property alias tap: rowArea
                    readonly property bool on: modelData.id === page.selectedId
                    width: ListView.view.width
                    height: 46
                    color: on ? Theme.surfaceHigh : (rowArea.containsMouse ? Qt.alpha(Theme.text, 0.025) : "transparent")
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
                    // the kind's colour down the left edge: dim at rest, bright on the one picked
                    Rectangle { width: 3; height: parent.height; color: page.accent; opacity: row.on ? 1 : 0.35 }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.space14
                        anchors.rightMargin: Theme.space11
                        spacing: Theme.space7
                        Text { textFormat: Text.PlainText; Layout.preferredWidth: list.width < 620 ? 84 : 128; text: row.modelData.a; color: page.colorA(row.modelData); font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight }
                        Image {
                            objectName: "libraryRowPicture"
                            visible: (row.modelData.imageUri || "").length > 0
                            source: row.modelData.imageUri || ""
                            Layout.preferredWidth: 24; Layout.preferredHeight: 24
                            sourceSize.width: 48; sourceSize.height: 48
                            fillMode: Image.PreserveAspectCrop
                            Accessible.ignored: true   // the name beside it says what it is
                        }
                        Text { textFormat: Text.PlainText; Layout.fillWidth: true; text: row.modelData.name; color: Theme.text; font.family: Theme.fontUi; font.pixelSize: Theme.fontEmphasis; font.weight: Font.Medium; elide: Text.ElideRight }
                        Text { textFormat: Text.PlainText; visible: list.width >= 520; Layout.preferredWidth: 150; text: row.modelData.b; color: page.colorB(row.modelData); font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight }
                        Text { textFormat: Text.PlainText; visible: list.width >= 720; Layout.preferredWidth: 120; text: row.modelData.c; color: Theme.dim; font.family: Theme.fontUi; font.pixelSize: Theme.fontBodyLarge; elide: Text.ElideRight }
                        Text {
                            textFormat: Text.PlainText
                            text: row.modelData.favorite ? "★" : "☆"
                            color: row.modelData.favorite ? Theme.gold : Theme.dim
                            font.pixelSize: Theme.fontTitleSmall
                            Tappable {
                                anchors.fill: parent
                                anchors.margins: -Theme.space3
                                reachedByArrows: true
                                activeFocusOnTab: row.rowIndex === Math.min(page.keyRow, list.count - 1)
                                name: "Favourite " + row.modelData.name
                                checkable: true
                                checked: !!row.modelData.favorite
                                onClicked: library.toggleFavorite(library.category, row.modelData.id)
                            }
                        }
                        Rectangle {
                            visible: list.width >= 440
                            Layout.preferredHeight: 24
                            Layout.preferredWidth: Math.min(190, Math.max(78, Math.ceil(sourceText.implicitWidth) + 20))   // one width for "Homebrew" and "SRD 5.1": the columns before it line up
                            radius: Theme.radiusMd
                            color: row.modelData.homebrew ? Qt.rgba(Theme.homebrew.r, Theme.homebrew.g, Theme.homebrew.b, 0.14) : Theme.surfaceHigh
                            border.color: row.modelData.homebrew ? Theme.homebrew : Theme.border
                            Text { textFormat: Text.PlainText; id: sourceText; anchors.centerIn: parent; width: Math.min(Math.ceil(implicitWidth), parent.width - 20); elide: Text.ElideRight; text: row.modelData.source; color: row.modelData.homebrew ? Theme.homebrew : Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody }
                        }
                    }
                    Tappable { id: rowArea; objectName: "libraryRowTap"; anchors.fill: parent; hoverEnabled: true; reachedByArrows: true; activeFocusOnTab: row.rowIndex === Math.min(page.keyRow, list.count - 1); name: row.modelData.name; checkable: true; checked: page.selectedId === row.modelData.id; onClicked: { page.selectedId = row.modelData.id; page.keyRow = row.rowIndex }
                        // a list of hundreds: Tab reaches only the rows on screen, Down and Up reach every one
                        Keys.onDownPressed: page.focusRow(row.rowIndex + 1)
                        Keys.onUpPressed: page.focusRow(row.rowIndex - 1) }
                }

                Label {
                    visible: library.rows.length === 0
                    anchors.centerIn: parent
                    text: library.query.length > 0 ? "Nothing matches “" + library.query + "”." : "Nothing in this list for this ruleset."
                    color: Theme.dim
                }
            }

            // the record
            Rectangle {
                Layout.preferredWidth: page.narrow ? 360 : 440
                Layout.fillHeight: true
                color: Theme.rail
                Rectangle { anchors.left: parent.left; width: 1; height: parent.height; color: Theme.border }

                RecordDetail {
                    anchors.fill: parent; anchors.leftMargin: Theme.hairline; anchors.topMargin: Theme.space1; detail: page.detail; accent: page.accent
                    onCopyRequested: page.startHomebrewCopy()
                }
                // the kind's colour across the top of the record
                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 3; color: page.accent }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 28
            color: Theme.chrome
            Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.border }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.space8
                anchors.rightMargin: Theme.space8
                Label {
                    text: library.rows.length >= library.limit ? "First " + library.limit + " of " + library.total + ". Search to narrow the list."
                          : (library.query.length > 0 ? library.rows.length + " of " + library.total : library.total + " in this list")
                    color: Theme.dim; font.pixelSize: Theme.fontBody
                }
                Item { Layout.fillWidth: true }
            }
        }
    }
}
