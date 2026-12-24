import QtQuick
import Grimoire

// Text in which the names of the campaign's pages are links. `words` is text as it was typed; `drawn` is a page's own text, Markdown the view model has
// made and escaped. A click on a name is the mouse's short way: the keyboard reaches the same pages through PageLinks, the list of pages and Ctrl+K.
Text {
    id: root
    required property CampaignPagesModel pages
    property string words: ""
    property string drawn: ""
    signal opened(string id)
    textFormat: drawn.length > 0 ? Text.MarkdownText : Text.StyledText
    text: redraw ? "" : drawn.length > 0 ? drawn : (pages.revision, pages.linked(words))
    // Markdown takes the colour of its links once, when it is laid out: laid out again when the theme changes
    property bool redraw: false
    onLinkColorChanged: { redraw = true; Qt.callLater(() => redraw = false) }
    color: Theme.text
    linkColor: Theme.gold
    font.family: Theme.fontUi
    font.pixelSize: Theme.fontEmphasis
    wrapMode: Text.Wrap
    onLinkActivated: link => { const id = pages.pageOfLink(link); if (id.length > 0) root.opened(id) }
    HoverHandler { cursorShape: root.hoveredLink.length > 0 ? Qt.PointingHandCursor : Qt.ArrowCursor }
}
