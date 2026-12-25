# Campaign pages, table screen and board

What a campaign holds beside its house rules since 0.1.5, and why it works as it does. The phone app has the same pages, search and Markdown
since 0.2.17; the table screen and the board are this app's only.

## What it adds

1. **Pages.** A campaign holds pages for people, places, things and notes: a name, other names it goes by, the DM's text (Markdown), one picture,
   and a separate text of what the players may know. A page's name written in another page, a quest, the log or the notes is a link by itself.
   `[[Name]]` works too. A page lists where it is mentioned.
   Since 0.1.6 the DM makes folders for them, such as "Session 5" or "Factions": a page is in one folder or in none.
2. **Markdown.** Import splits a document into pages at its headings, after a list where each can be left out. Several files at once: a page for each.
   Export writes a folder with one `.md` file per page, its links as `[[Name]]`, and the pictures beside them, which Obsidian opens.
   It asks what to call that folder, then where to put it; a folder of pages is a folder inside it.
3. **Table screen.** A second window for a TV: the turn order, and the page or picture the DM chose to show.
4. **Pictures.** A page's picture can be put on the table screen by itself. It is a picture: no tokens, no distances (product boundaries).
5. **Search.** Ctrl+K also finds the campaign's pages, quests, log entries and prepared fights.
6. **Board.** A free surface per campaign: pages, pictures, notes, the party, the fight, quests and the log as windows to move, size and stack.
   An added view; the pages that exist keep their layout.

Left out: calendar, weather, battle map, graph view, shop generators, sounds, and sending a page to players' own devices (below).

## Choices

- **The table screen is fed from the room's own player view.** The tracker's fight goes through `encounterOps` into a room nobody joins, and the
  screen reads `projectState` for a viewer with no rights. What players may know is decided in the one place it already is; the window never
  holds what they may not see.
- **What players may know is its own text**, not a switch on the page. A switch would put the DM's notes on the television with one press. The
  screen gets the page's name, picture and that text, never the DM's text; "Show picture" gives the picture alone, for a name that is a secret.
- **When a name is a link.** Whole words only, the longest name first, never a page's link to itself. People, places and things match in any
  capitals. A page of the kind "note" matches only as it is written, because headings such as "Goal" or "Methods" are ordinary words.
- **A folder is a name**, on the page (`folder`) and in the campaign's list (`pageFolders`), which keeps the empty ones. Names that differ only in
  capitals are the same folder. Deleting a folder leaves its pages, in no folder. One level: a folder holds pages, not folders.
- **A file's folder is also written in the file** (`folder: "Session 5"` in its properties), because an import is given files, not their folders.
- **Pictures are files** in `campaign-pictures` beside `campaigns.json`, named by their content, long side at most 2560 px. The campaigns file is
  written whole at every edit, so it must not carry megabytes. A backup carries them.
- **Older versions keep pages, board and folders.** They are new members of a campaign, and a version that does not know a member writes it back.
  The phone 0.2.17 keeps the folder a page names; an empty folder is lost when it restores a backup.
- **Text from outside is not trusted.** Imported Markdown is drawn without HTML and without loading any picture it names; only links to pages open.

## Not in it

- Sending a page or a picture to the players' own phones: a new packet in the room, on both apps. Not decided yet.
- A session prep file does not carry pages.
