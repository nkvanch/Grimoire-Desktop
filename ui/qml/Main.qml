import QtQuick
import QtQuick.Window
import QtQuick.Layouts
import QtQuick.Dialogs
import QtQuick.Controls.Basic as C
import Grimoire

// The window: its own title bar (the design draws one), the section rail, and the page of the section picked.
Window {
    id: window
    width: 1360
    height: 820
    minimumWidth: 880
    minimumHeight: 540
    visible: true
    title: "Grimoire"
    color: Theme.bg
    flags: Qt.Window | Qt.FramelessWindowHint

    // a half-made homebrew is not lost to closing the window unasked (found 2026-11-15); the character Builder keeps its own draft in a file
    property bool closeAnyway: false
    onClosing: close => {
        if (closeAnyway || !homebrewPage.unsaved) { tableScreen.close(); return }   // the table screen alone would keep the program running
        close.accepted = false
        unsavedClose.open()
    }
    C.Popup {
        id: unsavedClose
        modal: true
        anchors.centerIn: C.Overlay.overlay
        width: Math.min(460, window.width - 48)
        padding: Theme.space11
        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
        C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
        contentItem: ColumnLayout {
            objectName: "unsavedCloseAsk"
            spacing: Theme.space6
            Label {
                Layout.fillWidth: true
                text: "“" + (homebrewPage.draft.name || "This homebrew") + "” is not saved. Close Grimoire and lose it?"
                textFormat: Text.PlainText
                color: Theme.text; wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.space5
                PushButton { objectName: "unsavedKeepEditing"; Layout.fillWidth: true; text: "Keep editing"; primary: true; onClicked: { unsavedClose.close(); rail.current = window.homebrew } }
                PushButton { objectName: "unsavedCloseAnyway"; Layout.fillWidth: true; text: "Close without saving"; onClicked: { unsavedClose.close(); window.closeAnyway = true; window.close() } }
            }
        }
    }

    // The keyboard's focus, for the whole window (PLAT-FOCUS-001):
    // - whatever Tab reaches is scrolled into view, in every scroll area around it;
    // - a dialog that opens takes the keyboard to its primary button, else its first control: Qt gives the focus to the dialog's frame,
    //   where Tab would have to be pressed once more. The primary button first, so Enter does what the dialog's gold button says (on
    //   "Resume character creation?" the first control is "Start new", which throws the unfinished character away). The ring shows when
    //   the dialog was opened from the keyboard: no press of the mouse just before. Closing it gives the focus back to what had it (Qt does that).
    //   Done a moment later, once the dialog has finished building or rebuilding its rows: moving the focus in the middle of that crashed.
    property real lastPointerPress: 0
    function revealFocus(item) {
        for (let p = item.parent; p; p = p.parent) {
            if (p.contentY === undefined || p.contentItem === undefined || p.flickableDirection === undefined) continue
            const top = item.mapToItem(p.contentItem, 0, 0).y - 12
            const bottom = top + item.height + 24
            let y = p.contentY
            if (top < y) y = top
            else if (bottom > y + p.height) y = bottom - p.height
            y = Math.max(p.originY, Math.min(y, p.originY + p.contentHeight - p.height))
            if (y !== p.contentY) p.contentY = y
        }
    }
    onActiveFocusItemChanged: {
        const frame = activeFocusItem
        if (!frame) return
        // a house item never takes the focus from a click, so focus arriving just after a press (a dialog reopened with the mouse gets its
        // last focused control back) did not come from the keyboard
        if (frame.quietFocus !== undefined && Date.now() - lastPointerPress < 500) frame.quietFocus = true
        if (frame.parent !== C.Overlay.overlay || frame.activeFocusOnTab) {
            // a Control says why it has the focus; the house items (Tappable, Toggle, Chips) only take it from the keyboard or from this rule
            const byKeyboard = frame.focusReason !== undefined ? frame.focusReason === Qt.TabFocusReason || frame.focusReason === Qt.BacktabFocusReason
                                                               : frame.quietFocus !== true
            if (byKeyboard) revealFocus(frame)
            return
        }
        const reason = Date.now() - lastPointerPress > 500 ? Qt.TabFocusReason : Qt.OtherFocusReason
        Qt.callLater(() => {
            if (!frame || window.activeFocusItem !== frame) return
            const inside = item => { for (let p = item; p; p = p.parent) if (p === frame) return true; return false }
            let first = null
            for (let next = frame.nextItemInFocusChain(true), n = 0; next && next !== frame && inside(next) && n < 300; next = next.nextItemInFocusChain(true), ++n) {
                if (!first) first = next
                if (next.primary === true) { first = next; break }
            }
            if (!first) return
            if (reason !== Qt.TabFocusReason && first.quietFocus !== undefined) first.quietFocus = true
            first.forceActiveFocus(reason)
        })
    }
    // watches presses without taking them (a pointer handler's grab is passive), for the rule above
    Item {
        anchors.fill: parent
        z: 10000
        PointHandler { acceptedButtons: Qt.AllButtons; onActiveChanged: if (active) window.lastPointerPress = Date.now() }
    }

    // the sections, in the order of the rail, then About and Settings (numbered below)
    readonly property var sectionNames: ["Home", "Characters", "Builder", "Campaigns", "Homebrew", "Library", "Live play", "About", "Settings"]
    readonly property int home: 0
    readonly property int characters: 1
    readonly property int builder: 2
    readonly property int campaignsSection: 3
    readonly property int homebrew: 4
    readonly property int library: 5
    readonly property int livePlay: 6
    readonly property int about: 7
    readonly property int settings: 8
    // the Characters section shows the list, or the sheet of the one opened from it
    property bool viewingSheet: false
    // where a "create and return" trip to Homebrew comes back to: the choice waiting on the sheet (true) or the Builder
    property bool createReturnsToSheet: false
    readonly property bool sheetShown: viewingSheet
    Component.onCompleted: {
        // asked for from the start: a file on the command line, or a screenshot of the sheet
        if (debugOpen.length > 0 || debugPage === "sheet" || startupCharacter.toString().length > 0) viewingSheet = true
        // the welcome (D5) is for a first launch: not seen yet, nothing kept, and not started to open something
        else if (!appSettings.welcomeDone && debugPage.length === 0 && sheet.viewModel.kept.storedCharacters().length === 0) welcomeDialog.openWelcome()
    }
    WelcomeDialog {
        id: welcomeDialog
        onSampleRequested: {
            const why = sheet.viewModel.creation.createSampleCharacter()
            if (why.length > 0) { error = why; return }
            finish()
            window.showSheet()
        }
        onCreateRequested: rail.current = window.builder
    }
    function showSheet() { viewingSheet = true; rail.current = characters }
    function showList() { viewingSheet = false; rail.current = characters }
    function openCharacter(id) { sheet.viewModel.openStored(id); showSheet() }
    // from the file dialog, or from a second start of the program with a character file (OneCopy)
    function openCharacterFile(url) {
        sheet.viewModel.openFile(url)
        if (sheet.viewModel.loaded) showSheet()
    }
    // a character file, from Home or from the list
    FileDialog {
        id: openFileDialog
        title: "Open a Grimoire character"
        nameFilters: ["Grimoire character (*.json)", "All files (*)"]
        onAccepted: window.openCharacterFile(selectedFile)
    }
    readonly property bool maximized: visibility === Window.Maximized
    function toggleMaximized() { window.visibility = maximized ? Window.Windowed : Window.Maximized }

    // ── the title bar ────────────────────────────────────────────────────────────────────────────────────────────────────
    Rectangle {
        id: titleBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 36
        color: Theme.chrome

        // drag it to move the window; double-click to maximize or restore
        DragHandler {
            target: null
            acceptedButtons: Qt.LeftButton
            onActiveChanged: if (active) window.startSystemMove()
        }
        TapHandler {
            acceptedButtons: Qt.LeftButton
            gesturePolicy: TapHandler.DragThreshold
            onDoubleTapped: window.toggleMaximized()
        }

        Row {
            anchors.left: parent.left
            anchors.leftMargin: Theme.space6
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.space5
            Rectangle { width: 16; height: 16; radius: Theme.radiusSm; color: Theme.gold; anchors.verticalCenter: parent.verticalCenter }
            Text { textFormat: Text.PlainText; text: "Grimoire"; color: Theme.muted; font.family: Theme.fontUi; font.pixelSize: Theme.fontBody; anchors.verticalCenter: parent.verticalCenter }
        }
        Text {
            textFormat: Text.PlainText
            objectName: "sectionTitle"
            anchors.centerIn: parent
            text: window.sectionNames[rail.current]
            color: Theme.dim
            font.family: Theme.fontUi
            font.pixelSize: Theme.fontBody
        }

        Row {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom

            // minimize
            Rectangle {
                width: 46; height: parent.height
                color: minArea.containsMouse ? Qt.alpha(Theme.text, 0.07) : "transparent"
                Rectangle { anchors.centerIn: parent; width: 12; height: 1.5; color: Theme.muted }
                Tappable { id: minArea; anchors.fill: parent; hoverEnabled: true; name: "Minimize"; ringRadius: 0; onClicked: window.showMinimized() }
            }
            // maximize / restore
            Rectangle {
                width: 46; height: parent.height
                color: maxArea.containsMouse ? Qt.alpha(Theme.text, 0.07) : "transparent"
                Rectangle {
                    visible: !window.maximized
                    anchors.centerIn: parent
                    width: 11; height: 11
                    color: "transparent"
                    border.color: Theme.muted
                    border.width: 1.5
                }
                Item {
                    visible: window.maximized
                    anchors.centerIn: parent
                    width: 12; height: 12
                    Rectangle { x: 3; y: 0; width: 9; height: 9; color: "transparent"; border.color: Theme.muted; border.width: 1.5 }
                    Rectangle { x: 0; y: 3; width: 9; height: 9; color: Theme.chrome; border.color: Theme.muted; border.width: 1.5 }
                }
                Tappable { id: maxArea; anchors.fill: parent; hoverEnabled: true; name: window.maximized ? "Restore" : "Maximize"; ringRadius: 0; onClicked: window.toggleMaximized() }
            }
            // close
            Rectangle {
                width: 46; height: parent.height
                color: closeArea.containsMouse ? Theme.closeHover : "transparent"
                Item {
                    anchors.centerIn: parent
                    width: 14; height: 14
                    Rectangle { anchors.centerIn: parent; width: 16; height: 1.5; rotation: 45; color: closeArea.containsMouse ? Theme.closeHoverInk : Theme.muted }
                    Rectangle { anchors.centerIn: parent; width: 16; height: 1.5; rotation: -45; color: closeArea.containsMouse ? Theme.closeHoverInk : Theme.muted }
                }
                Tappable { id: closeArea; anchors.fill: parent; hoverEnabled: true; name: "Close"; ringRadius: 0; onClicked: window.close() }
            }
        }
    }

    // ── the pages ────────────────────────────────────────────────────────────────────────────────────────────────────────
    Item {
        id: body
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: titleBar.bottom
        anchors.bottom: parent.bottom

        NavRail {
            id: rail
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            // the app opens on Home; the debug switches (screenshots, tests) and a file given on the command line open what they name
            current: debugPage === "campaigns" ? window.campaignsSection : debugPage === "homebrew" ? window.homebrew
                     : debugPage === "library" ? window.library : debugPage === "live" ? window.livePlay
                     : debugPage === "about" ? window.about
                     : debugPage === "settings" ? window.settings
                     : debugPage === "builder" ? window.builder
                     : (debugPage === "sheet" || debugPage === "characters" || debugOpen.length > 0 || startupCharacter.toString().length > 0) ? window.characters
                     : window.home
            onPicked: index => {
                // picking Characters from the rail always shows the list, even from a sheet
                if (index === window.characters) window.viewingSheet = false
                rail.current = index
            }
        }

        HomePage {
            visible: rail.current === window.home
            anchors.left: rail.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            character: sheet.viewModel
            campaigns: campaignsPage.viewModel
            onOpenRequested: id => window.openCharacter(id)
            onBuilderRequested: rail.current = window.builder
            onImportRequested: openFileDialog.open()
            onCharactersRequested: window.showList()
            onCampaignsRequested: rail.current = window.campaignsSection
            onLiveRequested: rail.current = window.livePlay
            onHomebrewRequested: rail.current = window.homebrew
            onLibraryRequested: rail.current = window.library
        }

        CharactersPage {
            visible: rail.current === window.characters && !window.sheetShown
            anchors.left: rail.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            character: sheet.viewModel
            deleter: deleteDialog
            onOpenRequested: id => window.openCharacter(id)
            onBuilderRequested: rail.current = window.builder
            onImportRequested: openFileDialog.open()
        }

        BuilderPage {
            id: builderPage
            objectName: "builderPage"
            visible: rail.current === window.builder
            anchors.left: rail.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            character: sheet.viewModel
            campaigns: campaignsPage.viewModel
            onCreated: window.showSheet()
            // "create and return" (C05/C06/C07/C08/C09): the builder asks Homebrew to author something, then the
            // rail switches there; HomebrewPage.onCreatedFor below switches back once it's done or discarded
            onRequestHomebrewCreate: (type, prefill) => {
                window.createReturnsToSheet = false
                rail.current = window.homebrew
                homebrewPage.createAndReturn(type, prefill, "the character builder")
            }
            onRequestPackImport: {
                rail.current = window.homebrew
                homebrewPage.importAndReturn()
            }
        }

        CharacterSheet {
            id: sheet
            // the same trip from a choice waiting on the sheet: Homebrew, and back to that choice
            onRequestHomebrewCreate: (type, prefill) => {
                window.createReturnsToSheet = true
                rail.current = window.homebrew
                homebrewPage.createAndReturn(type, prefill, "the character sheet")
            }
            visible: rail.current === window.characters && window.sheetShown
            anchors.left: rail.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            campaigns: campaignsPage.viewModel
            onBackRequested: window.showList()
            onDeleteRequested: deleteDialog.openFor(viewModel.currentId(), viewModel.name, viewModel.subtitle)
        }

        CampaignsPage {
            id: campaignsPage
            visible: rail.current === window.campaignsSection
            anchors.left: rail.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            onOpenCharacter: id => window.openCharacter(id)
            onFightStarted: rail.current = window.livePlay
            table: tableScreen
            fight: livePlayPage.fight
        }

        HomebrewPage {
            id: homebrewPage
            objectName: "homebrewPage"
            visible: rail.current === window.homebrew
            anchors.left: rail.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            onCreatedFor: (type, id) => {
                if (window.createReturnsToSheet) {
                    rail.current = window.characters
                    sheet.receiveCreated(type, id)
                } else {
                    rail.current = window.builder
                    builderPage.flow.receiveCreated(type, id)
                }
            }
            onImportEnded: {
                rail.current = window.builder
                builderPage.flow.refreshContent()
            }
        }

        AboutPage {
            visible: rail.current === window.about
            anchors.left: rail.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
        }

        SettingsPage {
            visible: rail.current === window.settings
            anchors.left: rail.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            character: sheet.viewModel
            campaigns: campaignsPage.viewModel
            onAboutRequested: rail.current = window.about
            onWelcomeRequested: welcomeDialog.openWelcome()
        }

        LibraryPage {
            id: libraryPage
            visible: rail.current === window.library
            anchors.left: rail.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            // "Start a homebrew copy of this" (Phase 5): switches to Homebrew with a prefilled draft, but unlike the
            // builder's own onRequestHomebrewCreate above, nothing is waiting for a result -- createFromCopy, not
            // createAndReturn, so the "saving or discarding returns you there" banner doesn't show a false promise
            onRequestHomebrewCreate: (type, prefill) => {
                rail.current = window.homebrew
                homebrewPage.createFromCopy(type, prefill)
            }
        }

        LivePlayPage {
            id: livePlayPage
            table: tableScreen
            visible: rail.current === window.livePlay
            campaigns: campaignsPage.viewModel
            anchors.left: rail.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
        }
    }

    // ── the edges: drag to resize ────────────────────────────────────────────────────────────────────────────────────────
    Repeater {
        model: [
            { edges: Qt.TopEdge, cursor: Qt.SizeVerCursor, l: 8, r: 8, t: 0, b: -1, w: -1, h: 4 },
            { edges: Qt.BottomEdge, cursor: Qt.SizeVerCursor, l: 8, r: 8, t: -1, b: 0, w: -1, h: 5 },
            { edges: Qt.LeftEdge, cursor: Qt.SizeHorCursor, l: 0, r: -1, t: 8, b: 8, w: 5, h: -1 },
            { edges: Qt.RightEdge, cursor: Qt.SizeHorCursor, l: -1, r: 0, t: 8, b: 8, w: 5, h: -1 },
            { edges: Qt.TopEdge | Qt.LeftEdge, cursor: Qt.SizeFDiagCursor, l: 0, r: -1, t: 0, b: -1, w: 8, h: 8 },
            { edges: Qt.TopEdge | Qt.RightEdge, cursor: Qt.SizeBDiagCursor, l: -1, r: 0, t: 0, b: -1, w: 8, h: 8 },
            { edges: Qt.BottomEdge | Qt.LeftEdge, cursor: Qt.SizeBDiagCursor, l: 0, r: -1, t: -1, b: 0, w: 8, h: 8 },
            { edges: Qt.BottomEdge | Qt.RightEdge, cursor: Qt.SizeFDiagCursor, l: -1, r: 0, t: -1, b: 0, w: 8, h: 8 }
        ]
        delegate: MouseArea {
            required property var modelData
            objectName: "pointerOnly"   // resizing by the edge; the system's keyboard resize (Alt+Space) does the same
            visible: !window.maximized
            z: 100
            hoverEnabled: true
            cursorShape: modelData.cursor
            x: modelData.l >= 0 ? modelData.l : (modelData.r >= 0 ? window.width - width - modelData.r : 0)
            y: modelData.t >= 0 ? modelData.t : (modelData.b >= 0 ? window.height - height - modelData.b : 0)
            width: modelData.w >= 0 ? modelData.w : window.width - (modelData.l >= 0 ? modelData.l : 0) - (modelData.r >= 0 ? modelData.r : 0)
            height: modelData.h >= 0 ? modelData.h : window.height - (modelData.t >= 0 ? modelData.t : 0) - (modelData.b >= 0 ? modelData.b : 0)
            onPressed: window.startSystemResize(modelData.edges)
        }
    }

    // deleting a character: confirmed here, whichever page asked
    DeleteCharacterDialog {
        id: deleteDialog
        character: sheet.viewModel
        campaigns: campaignsPage.viewModel
        // the deleted character's sheet is gone: back to the list, where it can be undone
        onDeleted: window.showList()
    }

    // screenshots: GRIMOIRE_DEBUG_OPEN=delete asks to delete the character that is open
    Timer {
        running: debugOpen === "delete"
        interval: 700
        onTriggered: deleteDialog.openFor(sheet.viewModel.currentId(), sheet.viewModel.name, sheet.viewModel.subtitle)
    }

    Binding { target: Theme; property: "theme"; value: debugTheme || appSettings.theme }
    readonly property color linkColour: Theme.gold
    onLinkColourChanged: appSettings.setLinkColour(linkColour)

    // the players' own screen, opened from Campaigns or Live play. A fight run in a room is shown by the room's rules, any other by the campaign's
    TableScreen {
        id: tableScreen
        pages: campaignsPage.viewModel.pages
        campaignName: campaignsPage.viewModel.selected.name || ""
        rules: RoomService.running && !!RoomService.campaign.campaignId ? RoomService.campaign : campaignsPage.viewModel.selected.rules || {}
        homeScreen: window.screen ? window.screen.name : ""
    }

    // Ctrl+K: search the whole library from anywhere
    CommandPalette {
        id: palette
        character: sheet.viewModel
        campaigns: campaignsPage.viewModel.pages
        onOpenInCampaign: (campaignId, kind, id) => {
            rail.current = window.campaignsSection
            campaignsPage.openHit(campaignId, kind, id)
        }
        onOpenInLibrary: (category, ruleset, id, name) => {
            rail.current = window.library
            libraryPage.show(category, ruleset, id, name)
        }
        onOpenCharacter: id => window.openCharacter(id)
        onCastSpell: card => {
            window.showSheet()
            sheet.cast(card)
        }
    }
    Shortcut { sequences: ["Ctrl+K"]; onActivated: palette.show() }
    // screenshots: open the quick search once the startup character has loaded
    Timer {
        running: debugPalette.length > 0
        interval: 400
        onTriggered: { palette.show(); palette.setSearch(debugPalette) }
    }
}
