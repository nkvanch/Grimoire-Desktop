import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import QtQuick.Dialogs
import Grimoire

// The pages of a campaign: the list, and the page being read or written. Names in the text are links by themselves.
RowLayout {
    id: root
    objectName: "campaignPagesView"
    required property CampaignPagesModel pages
    required property var table                // the TableScreen
    signal openHit(string kind, string id)     // something of the campaign that names this page
    signal putOnBoard(string id)
    property bool editing: false
    property string kind: ""                   // the kind listed, "" for all
    property string folder: ""                 // the folder looked into, "" for every page
    readonly property string openFolder: pages.folders.indexOf(folder) >= 0 ? folder : ""     // it may be gone, or another campaign's
    property string note: ""
    readonly property var page: pages.page
    readonly property bool has: !!page.id
    readonly property var kinds: [{ id: "person", label: "Person" }, { id: "place", label: "Place" }, { id: "thing", label: "Thing" }, { id: "note", label: "Note" }]
    readonly property var rows: {
        const q = search.text.trim().toLowerCase()
        return pages.pages.filter(p => (kind === "" || p.kind === kind) && (openFolder === "" || p.folder === openFolder) && (q === "" || p.name.toLowerCase().indexOf(q) >= 0 || p.also.toLowerCase().indexOf(q) >= 0))
    }
    spacing: 0

    // the box being typed in is left first, so what it holds goes to its own page and not to the next one
    function leave() {
        root.forceActiveFocus()
        if (editing) { editing = false; pages.refresh() }
        note = ""
    }
    function show(id) { leave(); pages.pageId = id; pageScroll.contentItem.contentY = 0 }
    function addPage() { leave(); newPage.openDialog() }
    function labelOf(id) { for (const k of kinds) if (k.id === id) return k.label; return "" }

    AskDialog { id: ask }
    NameDialog { id: nameFolder }
    FileDialog {
        id: picturePicker
        title: "A picture for this page"
        fileMode: FileDialog.OpenFile
        nameFilters: ["Pictures (*.png *.jpg *.jpeg *.webp *.gif *.bmp)"]
        onAccepted: root.note = root.pages.setPicture(root.pages.pageId, selectedFile)
    }

    // ── the list ────────────────────────────────────────────────────────────────────────────────────────────────────────
    ColumnLayout {
        Layout.preferredWidth: 280
        Layout.maximumWidth: 280
        Layout.fillHeight: true
        Layout.margins: Theme.space6
        spacing: Theme.space5
        FieldInput { id: search; objectName: "pageSearch"; Layout.fillWidth: true; Layout.preferredHeight: 34; leftPadding: Theme.space5; placeholderText: "Find a page" }
        Chips {
            Layout.fillWidth: true
            tabs: true
            label: "Which pages"
            value: root.kind
            options: [{ id: "", label: "All" }, { id: "person", label: "People" }, { id: "place", label: "Places" }, { id: "thing", label: "Things" }, { id: "note", label: "Notes" }]
            onPicked: id => root.kind = id
        }
        ListView {
            id: list
            objectName: "pageList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.rows
            // the folders scroll with the list, however many there are
            header: ColumnLayout {
                width: ListView.view.width
                spacing: Theme.space4
                Chips {
                    objectName: "folderList"
                    visible: root.pages.folders.length > 0
                    pills: true
                    label: "Folder"
                    value: root.openFolder
                    options: [{ id: "", label: "All pages" }].concat(root.pages.folders.map(f => ({ id: f, label: f })))
                    onPicked: id => root.folder = id
                }
                Flow {
                    Layout.fillWidth: true
                    Layout.bottomMargin: Theme.space4
                    spacing: Theme.space3
                    PushButton {
                        objectName: "newFolder"
                        text: "New folder"
                        onClicked: nameFolder.openFor("New folder", "", "Create", name => { root.folder = root.pages.addFolder(name); return "" })
                    }
                    PushButton {
                        objectName: "renameFolder"
                        visible: root.openFolder !== ""
                        text: "Rename folder"
                        onClicked: nameFolder.openFor("Rename folder", root.openFolder, "Save", name => {
                            const why = root.pages.renameFolder(root.openFolder, name)
                            if (why === "") root.folder = name.trim()
                            return why
                        })
                    }
                    PushButton {
                        objectName: "deleteFolder"
                        visible: root.openFolder !== ""
                        text: "Delete folder"
                        onClicked: {
                            const name = root.openFolder
                            const inside = root.pages.pages.filter(p => p.folder === name).length
                            const kept = inside === 0 ? "There is nothing in it." : inside === 1 ? "The page in it stays, in no folder."
                                                                                                 : "The " + inside + " pages in it stay, in no folder."
                            ask.openFor("Delete the folder “" + name + "”? " + kept, "Delete", () => root.pages.removeFolder(name))
                        }
                    }
                }
            }
            C.ScrollBar.vertical: C.ScrollBar { policy: C.ScrollBar.AsNeeded }
            property int keyRow: 0
            function focusRow(i) {
                if (i < 0 || i >= count) return
                keyRow = i
                positionViewAtIndex(i, ListView.Contain)
                const target = itemAtIndex(i)
                if (target) target.tap.forceActiveFocus(Qt.TabFocusReason)
            }
            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                property alias tap: rowTap
                readonly property bool on: modelData.id === root.pages.pageId
                width: ListView.view.width
                height: 36
                radius: Theme.radiusMd
                color: on ? Theme.picked : (rowTap.containsMouse ? Qt.alpha(Theme.text, 0.04) : "transparent")
                Label {
                    anchors.left: parent.left; anchors.leftMargin: Theme.space5
                    anchors.right: what.left; anchors.rightMargin: Theme.space4
                    anchors.verticalCenter: parent.verticalCenter
                    text: row.modelData.name
                    color: row.on ? Theme.pickedInk : Theme.text
                }
                Label {
                    id: what
                    width: Math.min(implicitWidth, parent.width * 0.5)      // a long folder's name leaves room for the page's
                    anchors.right: parent.right; anchors.rightMargin: Theme.space5
                    anchors.verticalCenter: parent.verticalCenter
                    readonly property string folder: root.openFolder === "" && row.modelData.folder ? "in " + row.modelData.folder : ""
                    text: [root.kind === "" ? root.labelOf(row.modelData.kind) : "", folder].filter(s => s).join(", ")
                    color: row.on ? Theme.pickedInk : Theme.dim
                    font.pixelSize: Theme.fontBody
                }
                Tappable {
                    id: rowTap
                    objectName: "pageRow"
                    anchors.fill: parent
                    hoverEnabled: true
                    reachedByArrows: true
                    activeFocusOnTab: row.index === Math.min(list.keyRow, list.count - 1)   // one tab stop: Down and Up reach every row
                    name: row.modelData.name
                    checkable: true
                    checked: row.on
                    onClicked: root.show(row.modelData.id)
                    Keys.onDownPressed: list.focusRow(row.index + 1)
                    Keys.onUpPressed: list.focusRow(row.index - 1)
                }
            }
            Label {
                visible: list.count === 0
                y: list.headerItem ? list.headerItem.y + list.headerItem.height - list.contentY + Theme.space3 : 0   // under the search and the folder buttons
                width: parent.width
                text: root.openFolder !== "" && root.kind === "" && search.text.trim() === "" ? "Nothing in this folder yet." : root.pages.pages.length === 0 ? "No pages yet." : "No such page here."
                color: Theme.dim
            }
        }
    }
    Rectangle { Layout.preferredWidth: 1; Layout.fillHeight: true; color: Theme.border }

    // ── the page ────────────────────────────────────────────────────────────────────────────────────────────────────────
    C.ScrollView {
        id: pageScroll
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentWidth: availableWidth
        clip: true
        C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

        ColumnLayout {
            width: Math.min(pageScroll.availableWidth, 860)     // a line of text no longer than is easy to read
            spacing: Theme.space8

            // nothing picked
            ColumnLayout {
                visible: !root.has
                Layout.fillWidth: true
                Layout.margins: Theme.space16
                spacing: Theme.space6
                SectionTitle { text: root.pages.pages.length === 0 ? "A page for each person, place and thing" : "Pick a page from the list"; font.pixelSize: Theme.fontHeadlineSmall }
                Label {
                    visible: root.pages.pages.length === 0
                    Layout.fillWidth: true
                    text: "Write its name in a quest, the session log or another page, and the name is a link by itself. Only you see pages, until you show one."
                    color: Theme.muted; wrapMode: Text.Wrap; elide: Text.ElideNone
                }
                PushButton { text: "New page"; primary: true; onClicked: root.addPage() }
            }

            ColumnLayout {
                visible: root.has
                Layout.fillWidth: true
                Layout.margins: Theme.space14
                spacing: Theme.space8

                FieldInput {
                    objectName: "pageName"
                    Layout.fillWidth: true
                    padding: 0
                    leftPadding: 0
                    text: root.page.name || ""
                    font.family: Theme.fontSerif
                    font.pixelSize: Theme.fontDisplay
                    font.weight: Font.DemiBold
                    background: null
                    Accessible.name: "The page's name"
                    onEditingFinished: {
                        if (root.has && text.trim() !== root.page.name) root.pages.rename(root.page.id, text)
                        text = Qt.binding(() => root.page.name || "")      // a name that was refused goes back
                    }
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: Theme.space4
                    PushButton {
                        objectName: "pageEdit"
                        text: root.editing ? "Done" : "Edit"
                        primary: root.editing
                        onClicked: { if (root.editing) root.leave(); else root.editing = true }
                    }
                    PushButton { objectName: "pageShow"; text: "Show to the players"; onClicked: { root.pages.showPage(root.page.id); root.table.start() } }
                    PushButton { objectName: "pageShowPicture"; visible: !!root.page.picture; text: "Show the picture only"; onClicked: { root.pages.showPicture(root.page.id); root.table.start() } }
                    PushButton { objectName: "pageToBoard"; text: "Put on the board"; onClicked: { const id = root.page.id; root.leave(); root.putOnBoard(id) } }
                    PushButton {
                        objectName: "pageDelete"
                        text: "Delete"
                        onClicked: {
                            const id = root.page.id
                            ask.openFor("Delete the page “" + root.page.name + "”? This cannot be undone.", "Delete", () => { root.editing = false; root.pages.remove(id) })
                        }
                    }
                }
                Label { visible: root.note.length > 0; objectName: "pageNote"; Layout.fillWidth: true; text: root.note; color: Theme.red; wrapMode: Text.Wrap; elide: Text.ElideNone }

                Chips { visible: root.editing; objectName: "pageKind"; label: "Kind"; options: root.kinds; value: root.page.kind || ""; onPicked: id => root.pages.setKind(root.page.id, id) }
                ColumnLayout {
                    visible: root.editing
                    Layout.fillWidth: true
                    spacing: Theme.space3
                    Label { text: "Folder"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                    Chips {
                        objectName: "pageFolder"
                        pills: true
                        label: "Folder"
                        value: root.page.folder || ""
                        options: [{ id: "", label: "No folder" }].concat(root.pages.folders.map(f => ({ id: f, label: f })))
                        onPicked: id => root.pages.setFolder(root.page.id, id)
                    }
                    PushButton {
                        objectName: "pageNewFolder"
                        text: "New folder"
                        onClicked: nameFolder.openFor("New folder", "", "Create", name => { root.pages.setFolder(root.page.id, name); return "" })
                    }
                }
                ColumnLayout {
                    visible: root.editing
                    Layout.fillWidth: true
                    spacing: Theme.space3
                    Label { text: "Other names, with commas between"; color: Theme.muted; font.pixelSize: Theme.fontBody; font.weight: Font.DemiBold }
                    FieldInput {
                        objectName: "pageAlso"
                        Layout.fillWidth: true
                        Layout.preferredHeight: 38
                        leftPadding: Theme.space6
                        text: root.page.also || ""
                        Accessible.name: "Other names, with commas between"
                        onEditingFinished: if (root.has && text !== root.page.also) root.pages.setAlso(root.page.id, text)
                    }
                }
                Label {
                    readonly property string folder: root.page.folder ? "In " + root.page.folder : ""
                    visible: !root.editing && text.length > 0
                    Layout.fillWidth: true
                    text: root.page.also ? (folder ? folder + ", also " : "Also ") + root.page.also : folder
                    color: Theme.muted; wrapMode: Text.Wrap; elide: Text.ElideNone
                }

                Image {
                    objectName: "pagePicture"
                    visible: !!root.page.picture
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(420, implicitWidth > 0 ? width * implicitHeight / implicitWidth : 0)
                    source: root.page.picture || ""
                    fillMode: Image.PreserveAspectFit
                    horizontalAlignment: Image.AlignLeft
                    asynchronous: true
                    Accessible.role: Accessible.Graphic
                    Accessible.name: "The picture of " + (root.page.name || "")
                }
                Row {
                    visible: root.editing
                    spacing: Theme.space4
                    PushButton { text: root.page.picture ? "Change the picture…" : "Add a picture…"; onClicked: picturePicker.open() }
                    PushButton { visible: !!root.page.picture; text: "Remove the picture"; onClicked: root.pages.clearPicture(root.page.id) }
                }

                FieldText {
                    visible: root.editing
                    objectName: "pageText"
                    Layout.fillWidth: true
                    label: "For you"
                    multiline: true
                    areaHeight: 360
                    placeholder: "Who they are, what they want, what they hide"
                    text: root.page.text || ""
                    onEdited: v => root.pages.setText(root.page.id, v)
                }
                LinkText {
                    visible: !root.editing && !!root.page.text
                    objectName: "pageDrawn"
                    Layout.fillWidth: true
                    pages: root.pages
                    drawn: root.editing ? "" : root.page.drawn || ""
                    onOpened: id => root.show(id)
                }
                Label { visible: !root.editing && !root.page.text; text: "Nothing written yet."; color: Theme.dim }

                FieldText {
                    visible: root.editing
                    objectName: "pageForPlayers"
                    Layout.fillWidth: true
                    label: "What the players may know"
                    multiline: true
                    placeholder: "Shown with the name and the picture when you show this page"
                    text: root.page.forPlayers || ""
                    onEdited: v => root.pages.setForPlayers(root.page.id, v)
                }
                ColumnLayout {
                    visible: !root.editing
                    Layout.fillWidth: true
                    spacing: Theme.space4
                    SectionTitle { text: "What the players may know" }
                    LinkText { visible: !!root.page.forPlayers; Layout.fillWidth: true; pages: root.pages; drawn: root.editing ? "" : root.page.drawnForPlayers || ""; onOpened: id => root.show(id) }
                    Label { visible: !root.page.forPlayers; Layout.fillWidth: true; text: "Only the name and the picture."; color: Theme.dim; wrapMode: Text.Wrap }
                }

                ColumnLayout {
                    visible: !root.editing && (root.page.mentions || []).length > 0
                    Layout.fillWidth: true
                    spacing: Theme.space2
                    SectionTitle { text: "Mentioned in" }
                    Repeater {
                        model: root.page.mentions || []
                        delegate: Item {
                            id: mention
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredHeight: 32
                            Label {
                                anchors.fill: parent
                                verticalAlignment: Text.AlignVCenter
                                text: mention.modelData.title
                                color: Theme.gold
                                font.underline: mentionTap.containsMouse
                            }
                            Tappable { id: mentionTap; objectName: "pageMention"; anchors.fill: parent; hoverEnabled: true; name: "Open " + mention.modelData.title; onClicked: root.openHit(mention.modelData.kind, mention.modelData.id) }
                        }
                    }
                }
                // the pages this one names, for the keyboard
                ColumnLayout {
                    visible: !root.editing && named.rows.length > 0   // not named.visible: a child of what is hidden is never visible
                    Layout.fillWidth: true
                    spacing: Theme.space4
                    SectionTitle { text: "Named here" }
                    PageLinks { id: named; Layout.fillWidth: true; pages: root.pages; words: root.editing ? "" : root.page.text || ""; onOpened: id => root.show(id) }
                }
            }
        }
    }

    C.Popup {
        id: newPage
        modal: true
        focus: true
        anchors.centerIn: C.Overlay.overlay
        width: 420
        padding: Theme.space11
        closePolicy: C.Popup.CloseOnEscape | C.Popup.CloseOnPressOutside
        property string kind: "person"
        function openDialog() { newPageName.text = ""; open(); newPageName.forceActiveFocus() }
        function create() {
            if (root.pages.add(kind, newPageName.text, root.openFolder).length === 0) return
            close()
            root.editing = true
        }
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            spacing: Theme.space7
            SectionTitle { text: "New page"; font.pixelSize: Theme.fontHeadlineSmall }
            FieldInput { id: newPageName; objectName: "newPageName"; Layout.fillWidth: true; Layout.preferredHeight: 38; leftPadding: Theme.space6; placeholderText: "Name"; onAccepted: newPage.create() }
            Chips { objectName: "newPageKind"; Layout.fillWidth: true; label: "Kind"; options: root.kinds; value: newPage.kind; onPicked: id => newPage.kind = id }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space4
                PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: newPage.close() }
                PushButton { objectName: "newPageCreate"; Layout.fillWidth: true; text: "Create"; primary: true; enabled: newPageName.text.trim().length > 0; onClicked: newPage.create() }
            }
        }
    }
}
