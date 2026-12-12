import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic as C

// About & legal: what Grimoire is, which version this is, and the attribution the CC-BY-4.0 licence of the SRD content requires. The two attribution
// statements are the phone app's (app/about.tsx), word for word: the licence asks for the statement, so it is not reworded here.
Rectangle {
    id: page
    objectName: "aboutPage"
    color: Theme.bg

    component Heading: Label { color: Theme.dim; font.pixelSize: Theme.fontLabel; font.letterSpacing: 1.2; Layout.topMargin: Theme.space5 }
    component Body: Label {
        Layout.fillWidth: true
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        elide: Text.ElideNone
        color: Theme.text
        font.pixelSize: Theme.fontEmphasis
        lineHeight: 1.2
    }
    component Link: Text {
        textFormat: Text.PlainText
        required property string url
        property string what: ""            // what a screen reader says, instead of the web address read out letter by letter
        text: url
        color: Theme.blue
        font.family: Theme.fontUi
        font.pixelSize: Theme.fontBodyLarge
        font.underline: linkArea.containsMouse
        Tappable { id: linkArea; anchors.fill: parent; hoverEnabled: true; name: (parent.what.length > 0 ? parent.what : parent.url) + " (opens in your browser)"; role: Accessible.Link; ringRadius: 4; onClicked: Qt.openUrlExternally(parent.url) }
    }

    C.ScrollView {
        id: scroll
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true
        C.ScrollBar.horizontal.policy: C.ScrollBar.AlwaysOff

        ColumnLayout {
            width: Math.min(scroll.availableWidth, 760)
            x: (scroll.availableWidth - width) / 2
            spacing: Theme.space5

            Item { Layout.preferredHeight: 18 }
            Text { textFormat: Text.PlainText; text: "About & Legal"; color: Theme.text; font.family: Theme.fontSerif; font.pixelSize: Theme.fontDisplay; font.weight: Font.DemiBold; Layout.leftMargin: Theme.space12 }
            Label {
                objectName: "aboutVersion"
                Layout.leftMargin: Theme.space12
                text: "Grimoire for desktop, version " + appVersion
                color: Theme.muted; font.pixelSize: Theme.fontBodyLarge
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.space12
                Layout.rightMargin: Theme.space12
                spacing: Theme.space5

                Heading { text: "ABOUT GRIMOIRE" }
                Body {
                    text: "Grimoire is a table companion app for 5th-edition-compatible tabletop roleplaying games, built for personal use at a physical table. Character sheets, homebrew content and campaigns stay on this computer; live play sends what the table needs only to the devices in the room. Nothing is collected or sent anywhere else."
                }

                Heading { text: "CONTENT LICENSE" }
                Body {
                    objectName: "srdAttribution"
                    text: "This work includes material taken from the System Reference Document 5.1 (\"SRD 5.1\") by Wizards of the Coast LLC and available at https://dnd.wizards.com/resources/systems-reference-document. The SRD 5.1 is licensed under the Creative Commons Attribution 4.0 International License, available at https://creativecommons.org/licenses/by/4.0/legalcode."
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: Theme.space7
                    Link { objectName: "aboutLink_0"; what: "The System Reference Document 5.1"; url: "https://dnd.wizards.com/resources/systems-reference-document" }
                    Link { objectName: "aboutLink_1"; what: "The Creative Commons Attribution 4.0 licence"; url: "https://creativecommons.org/licenses/by/4.0/legalcode" }
                }
                Body {
                    objectName: "srdAttribution"
                    Layout.topMargin: Theme.space3
                    text: "This work also includes material taken from the System Reference Document 5.2.1 (\"SRD 5.2.1\") by Wizards of the Coast LLC (the 2024 rules' classes, species, backgrounds, Origin feats and Weapon Mastery) and available at https://www.dndbeyond.com/srd. The SRD 5.2.1 is licensed under the Creative Commons Attribution 4.0 International License, available at https://creativecommons.org/licenses/by/4.0/legalcode."
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: Theme.space7
                    Link { objectName: "aboutLink_2"; what: "The System Reference Document 5.2.1"; url: "https://www.dndbeyond.com/srd" }
                    Link { objectName: "aboutLink_3"; what: "The Creative Commons Attribution 4.0 licence"; url: "https://creativecommons.org/licenses/by/4.0/legalcode" }
                }
                Body {
                    Layout.topMargin: Theme.space3
                    text: "Grimoire is not affiliated with, endorsed by, or sponsored by Wizards of the Coast. Dungeons & Dragons and its logo are trademarks of Wizards of the Coast LLC, and their use here is purely descriptive."
                }

                Heading { text: "YOUR CONTENT" }
                Body {
                    text: "Some content in Grimoire is original homebrew, not derived from any published rulebook. It's provided as-is for your table and is clearly your own creative work, not official game content."
                }
            }
            Item { Layout.preferredHeight: 30 }
        }
    }
}
