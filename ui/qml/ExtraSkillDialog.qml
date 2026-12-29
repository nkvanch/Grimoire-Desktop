import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C
import Grimoire

// Another skill (D9): a feature added by hand, as on the sheet.
C.Popup {
    id: extraSkillDialog
    // what it uses from the page it sits in
    property var builder
    modal: true
    focus: true
    anchors.centerIn: C.Overlay.overlay
    width: 560
    padding: Theme.space11
    property string skill: ""
    background: Rectangle { color: Theme.surfaceHigh; radius: Theme.radius3xl; border.color: Theme.borderStrong; border.width: 1 }
    C.Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.55) }
    contentItem: DialogBody {
        spacing: Theme.space6
        Text { textFormat: Text.PlainText; text: "Add another skill"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontTitleLarge; font.weight: Font.DemiBold }
        Chips {
            objectName: "extraSkillChoice"
            Layout.fillWidth: true; pills: true
            options: builder.character.skills.filter(s => !s.trained).map(s => ({ id: s.id, label: s.name + " (" + s.ability + ")" }))
            value: extraSkillDialog.skill
            onPicked: id => extraSkillDialog.skill = id
        }
        Label { visible: builder.extraError.length > 0; Layout.fillWidth: true; text: builder.extraError; textFormat: Text.PlainText; color: Theme.red; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.space4
            PushButton { Layout.fillWidth: true; text: "Cancel"; onClicked: extraSkillDialog.close() }
            PushButton {
                objectName: "extraSkillSave"
                Layout.fillWidth: true; primary: true; text: "Add"
                enabled: extraSkillDialog.skill.length > 0
                onClicked: {
                    const row = builder.character.skills.find(s => s.id === extraSkillDialog.skill)
                    const t = builder.character.edits.newCustomTrait()
                    t.name = "Extra skill: " + (row ? row.name : extraSkillDialog.skill)
                    t.effectKind = "skill_proficiency"
                    t.skillTarget = extraSkillDialog.skill
                    if (builder.addExtra(t)) extraSkillDialog.close()
                }
            }
        }
    }
}
