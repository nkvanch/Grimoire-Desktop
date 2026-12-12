import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// The sheet's header: portrait, name, hit points and the four numbers beside them, and what can be done to the character.
Rectangle {
    id: header
    objectName: "sheetHeader"
    // what it uses from the page it sits in
    property var addFeatureDialog
    property var auditDialog
    property var campaignMembershipDialog
    property var changeBackgroundDialog
    property var character
    property var diagnosticsDialog
    property var exportChoice
    property var freeEditDialog
    property var historyDialog
    property var hitPointRecalcDialog
    property var hpDialog
    property var infoDialog
    property var levelDialog
    property var plannerDialog
    property var portraitDialog
    property var renameDialog
    property var replacePoolOptionDialog
    property var root
    property var ruleProfileDialog
    property var rulesetDialog
    property var rulingDialog
    // as tall as what it holds: the rows wrap at a narrow window, and a fixed height let the line below cross the hit points (2026-11-19)
    height: Math.max(104, headerGrid.implicitHeight + headerGrid.anchors.topMargin + headerGrid.anchors.bottomMargin)
    color: "transparent"
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }

    GridLayout {
        id: headerGrid
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(parent.width - 56, root.contentMax)
        anchors.topMargin: root.narrowHeader ? Theme.space6 : 0
        anchors.bottomMargin: root.narrowHeader ? Theme.space6 : 0
        columns: root.narrowHeader ? 2 : 3
        columnSpacing: Theme.space7
        rowSpacing: Theme.space6

        RowLayout {
            Layout.row: 0
            Layout.column: 0
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: Theme.space7
        // the portrait, when the character has one (photos plan)
        Avatar {
            objectName: "sheetPortrait"
            visible: character.loaded && character.portraitUri.length > 0
            size: 64
            label: character.name
            tint: Theme.gold
            imageUri: character.portraitUri
        }
        ColumnLayout {
            objectName: "identityColumn"
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: Theme.space3
            Text {
                textFormat: Text.PlainText
                id: backLink
                text: "‹  All characters"
                color: backArea.containsMouse ? Theme.gold : Theme.dim
                font.family: Theme.fontUi
                font.pixelSize: Theme.fontBody
                Tappable { id: backArea; anchors.fill: parent; hoverEnabled: true; name: "All characters"; onClicked: root.backRequested() }
            }
            Text {
                textFormat: Text.PlainText
                id: nameText
                objectName: "sheetName"
                text: character.loaded ? character.name : "Grimoire"
                color: nameArea.containsMouse ? Theme.gold : Theme.text
                font.family: Theme.fontSerif
                font.pixelSize: Theme.fontDisplayLarge
                font.weight: Font.DemiBold
                Tappable { id: nameArea; anchors.fill: parent; hoverEnabled: true; enabled: character.loaded && !character.drafting; name: "Rename " + character.name; onClicked: renameDialog.openDialog() }
            }
            Label {
                objectName: "sheetSubtitle"
                text: character.loaded ? character.subtitle : ""
                color: subtitleArea.containsMouse ? Theme.gold : Theme.muted
                font.pixelSize: Theme.fontBodyLarge
                Tappable { id: subtitleArea; anchors.fill: parent; hoverEnabled: true; enabled: character.loaded; name: "Character info"; onClicked: infoDialog.openDialog() }
            }
            Label {
                visible: root.portraitProblem.length > 0
                text: root.portraitProblem
                color: Theme.red
                font.pixelSize: Theme.fontBody
            }
        }
        }
        // the hit points and the four numbers beside them
        RowLayout {
            objectName: "hitPointsRow"
            Layout.row: root.narrowHeader ? 1 : 0
            Layout.column: root.narrowHeader ? 0 : 1
            Layout.columnSpan: root.narrowHeader ? 2 : 1
            Layout.fillWidth: true   // it gives way before the actions run off the window, and never grows past its size
            Layout.preferredWidth: 760
            Layout.maximumWidth: root.narrowHeader ? 100000 : 760
            Layout.alignment: Qt.AlignVCenter
            spacing: Theme.space7

        Card {
            visible: character.loaded
            Layout.minimumWidth: root.narrowHeader ? 240 : 340
            Layout.preferredWidth: 400
            Layout.fillWidth: true
            Layout.maximumWidth: root.narrowHeader ? 100000 : 400
            Layout.preferredHeight: 72
            RowLayout {
                anchors.fill: parent
                anchors.margins: Theme.space8
                spacing: Theme.space8
                ColumnLayout {
                    spacing: 0
                    Label { text: "HIT POINTS"; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Row {
                        spacing: Theme.space3
                        Text { textFormat: Text.PlainText; text: character.hp; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontDisplay }
                        Text { textFormat: Text.PlainText; text: "/ " + character.maxHp; color: Theme.dim; font.family: Theme.fontMono; font.pixelSize: Theme.fontTitleSmall; anchors.bottom: parent.bottom; anchors.bottomMargin: Theme.space3 }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.space4
                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 8; radius: Theme.radiusFull; color: Theme.surfaceHigh
                        Rectangle {
                            height: parent.height; radius: Theme.radiusSm
                            width: character.maxHp > 0 ? parent.width * character.hp / character.maxHp : 0
                            color: character.hp * 4 > character.maxHp ? Theme.green : Theme.red
                            Behavior on width { NumberAnimation { duration: Theme.durationQuick } }
                        }
                    }
                    Row {
                        spacing: Theme.space4
                        PushButton { objectName: "actHp"; text: "Damage or heal…"; implicitHeight: 28; onClicked: hpDialog.openDialog() }
                        Label {
                            visible: character.tempHp > 0
                            anchors.verticalCenter: parent.verticalCenter
                            text: "+" + character.tempHp + " temp"
                            color: Theme.blue
                            font.pixelSize: Theme.fontBody
                        }
                    }
                }
            }
        }

        Repeater {
            model: character.loaded ? [
                { k: "AC", v: String(character.armorClass), stat: "ac" },
                { k: "INIT", v: character.initiative, stat: "initiative" },
                { k: "SPEED", v: String(character.speed), stat: "speed" },
                { k: "PROF", v: "+" + character.proficiency, stat: "" }
            ] : []
            delegate: Card {
                required property var modelData
                Layout.preferredWidth: 76
                Layout.preferredHeight: 72
                Column {
                    anchors.centerIn: parent
                    spacing: Theme.space1
                    Label { anchors.horizontalCenter: parent.horizontalCenter; text: modelData.k; color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1 }
                    Text {
                        textFormat: Text.PlainText
                        anchors.horizontalCenter: parent.horizontalCenter; text: modelData.v; color: Theme.text; font.family: Theme.fontMono; font.pixelSize: Theme.fontHeadline
                        Tappable { objectName: "explainTop_" + modelData.k; anchors.fill: parent; anchors.margins: -Theme.space3; enabled: modelData.stat.length > 0; name: "Why " + modelData.k + " is " + modelData.v; onClicked: auditDialog.openFor(modelData.stat, modelData.k) }
                    }
                }
            }
        }

        }

        // what can be done to this character, by purpose: the one main action, the history, the table's settings, and the rest in a menu
        ColumnLayout {
            objectName: "headerActions"
            Layout.row: 0
            Layout.column: root.narrowHeader ? 1 : 2
            Layout.alignment: Qt.AlignVCenter | Qt.AlignRight
            spacing: Theme.space4
            visible: character.loaded

            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: Theme.space4
                PushButton {
                    objectName: "actLevelUp"
                    text: "Level up…"
                    primary: character.loaded && character.progression.pendingChoices.length === 0
                    onClicked: levelDialog.openDialog()
                }
                // History: take a step back or forward, or read what happened
                Rectangle {
                    objectName: "historyGroup"
                    implicitWidth: historyRow.implicitWidth + 8
                    implicitHeight: historyRow.implicitHeight + 8
                    radius: Theme.radiusXl
                    color: Theme.surface
                    border.color: Theme.border
                    Row {
                        id: historyRow
                        anchors.centerIn: parent
                        spacing: Theme.space2
                        PushButton { objectName: "actUndo"; text: "Undo"; enabled: character.canUndo; onClicked: character.undo() }
                        PushButton { objectName: "actRedo"; text: "Redo"; enabled: character.canRedo; onClicked: character.redo() }
                        PushButton { objectName: "actHistory"; text: "History…"; onClicked: historyDialog.openFor(character.timeline()) }
                    }
                }
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: Theme.space4
                // Table: what the table's rules and campaigns decide about this character
                Rectangle {
                    objectName: "tableGroup"
                    implicitWidth: tableRow.implicitWidth + 8
                    implicitHeight: tableRow.implicitHeight + 8
                    radius: Theme.radiusXl
                    color: Theme.surface
                    border.color: Theme.border
                    Row {
                        id: tableRow
                        anchors.centerIn: parent
                        spacing: Theme.space2
                        PushButton { objectName: "actFreeEdit"; text: "Free Edit…"; enabled: !character.rules.freeEditLocked; onClicked: freeEditDialog.openDialog() }
                        PushButton {
                            objectName: "actRules"
                            text: character.rules.activeRuleProfileName.length > 0 ? "Rules: " + character.rules.activeRuleProfileName : "Rules…"
                            width: Math.min(implicitWidth, 190)
                            onClicked: ruleProfileDialog.openDialog()
                        }
                        PushButton {
                            objectName: "actCampaigns"
                            text: "Campaigns…"
                            visible: !character.drafting
                            onClicked: campaignMembershipDialog.openFor(character.currentId(), character.name)
                        }
                    }
                }
                PushButton {
                    objectName: "actMore"
                    text: "More"
                    implicitWidth: 78
                    onClicked: moreMenu.open()
                    // a chevron, drawn: the UI font has no arrow glyph
                    Canvas {
                        anchors.right: parent.right
                        anchors.rightMargin: Theme.space6
                        anchors.verticalCenter: parent.verticalCenter
                        width: 10
                        height: 6
                        onPaint: {
                            const ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            ctx.strokeStyle = String(Theme.muted)
                            ctx.lineWidth = 1.6
                            ctx.beginPath()
                            ctx.moveTo(1, 1)
                            ctx.lineTo(5, 5)
                            ctx.lineTo(9, 1)
                            ctx.stroke()
                        }
                    }
                    C.Menu {
                        id: moreMenu
                        x: parent.width - width
                        y: parent.height + 4
                        width: 210
                        padding: Theme.space2
                        background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radiusXl; border.color: Theme.borderStrong }
                        MenuAction { objectName: "menuCharacterInfo"; text: "Character info…"; onTriggered: infoDialog.openDialog() }
                        MenuAction { objectName: "menuRename"; text: "Rename…"; visible: !character.drafting; onTriggered: renameDialog.openDialog() }
                        MenuAction {
                            objectName: "menuChangeBackground"
                            text: "Change background…"
                            onTriggered: changeBackgroundDialog.openDialog()
                        }
                        MenuAction {
                            objectName: "menuReplaceOption"
                            text: "Replace option…"
                            visible: character.progression.pendingChoices.length >= 0 && character.progression.replaceablePoolOptions().length > 0   // the first part is what re-reads it when a choice is made
                            onTriggered: replacePoolOptionDialog.openDialog()
                        }
                        MenuAction {
                            objectName: "menuRecalculateHitPoints"
                            text: "Recalculate hit points…"
                            visible: !character.drafting
                            onTriggered: hitPointRecalcDialog.openDialog()
                        }
                        C.MenuSeparator { contentItem: Rectangle { implicitHeight: 1; color: Theme.border } }
                        MenuAction { objectName: "menuPlanLevels"; text: "Plan levels…"; onTriggered: plannerDialog.openDialog() }
                        MenuAction {
                            objectName: "menuAddFeature"
                            text: "Add a feature by hand…"
                            enabled: !character.rules.freeEditLocked
                            onTriggered: addFeatureDialog.openDialog()
                        }
                        MenuAction { objectName: "menuChangeRuleset"; text: "Change ruleset\u2026"; enabled: !character.rules.freeEditLocked; onTriggered: rulesetDialog.openDialog() }
                        MenuAction { objectName: "menuDmRuling"; text: "DM ruling…"; onTriggered: rulingDialog.openDialog() }
                        MenuAction { objectName: "menuSetPortrait"; text: character.portraitUri.length > 0 ? "Change portrait…" : "Set portrait…"; onTriggered: portraitDialog.open() }
                        MenuAction { objectName: "menuRemovePortrait"; text: "Remove portrait"; visible: character.portraitUri.length > 0; onTriggered: character.setPortrait("") }
                        MenuAction {
                            objectName: "menuDiagnostics"
                            visible: character.versions.issues.length > 0
                            text: (character.versions.issues.some(i => i.severity === "error") ? "\u26D4 " : character.versions.issues.some(i => i.severity === "warning") ? "\u26A0 " : "\u2139 ") + "Diagnostics (" + character.versions.issues.length + ")…"
                            onTriggered: diagnosticsDialog.open()
                        }
                        MenuAction { objectName: "menuExport"; text: "Export…"; onTriggered: exportChoice.openChoice() }
                        MenuAction { objectName: "menuDelete"; text: "Delete…"; danger: true; onTriggered: root.deleteRequested() }
                    }
                }
            }
        }
    }
}
