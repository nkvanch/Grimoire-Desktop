pragma Singleton
import QtQuick

// The graphite and brass palette of the desktop design preview.
QtObject {
    readonly property color bg: "#121316"
    readonly property color chrome: "#0d0e11"
    readonly property color rail: "#0f1013"
    readonly property color surface: "#1a1c21"
    readonly property color surfaceHigh: "#22252d"
    readonly property color border: "#2d313c"
    readonly property color borderStrong: "#454b5b"
    readonly property color gold: "#d6a64f"
    readonly property color goldDim: "#5a4a26"
    readonly property color goldInk: "#1b1407"
    readonly property color text: "#ebe8e1"
    readonly property color muted: "#a1a6b4"
    readonly property color dim: "#878d9b"      // 4.5:1 on every background (PLAT-CONTRAST-001); was #737a8b
    readonly property color green: "#62bd90"
    readonly property color red: "#e46c5f"
    readonly property color blue: "#6fa8e8"
    readonly property color focus: "#8fc2ff"   // the keyboard focus ring (PLAT-FOCUS-001): drawn only for keyboard focus

    // ── colours the pages used to write out (backlog 3/05) ───────────────────────────────────────────────────────────────────
    readonly property color field: "#14161a"          // the inside of a text field, a shade below the surface it sits on
    readonly property color borderRaised: "#3a4050"   // the edge of a panel drawn over the page (the command palette)
    readonly property color inkOnAccent: "#14110a"    // dark text on a filled gold or coloured button, or a coloured badge
    readonly property color greenInk: "#0b1a12"       // dark text on green: a step or choice that is done
    readonly property color redInk: "#1a0b0b"         // dark text on red: a step with a problem
    readonly property color goldWash: "#1e1b13"       // a row or card brushed with gold: the combatant whose turn it is
    readonly property color goldWashDim: "#1b1912"    // the same, quieter: the homebrew test card
    readonly property color closeHover: "#c0392b"     // the window's close button under the pointer
    readonly property color closeHoverInk: "#ffffff"  // its cross then

    // ── the type scale (backlog 3/05): every font size on a page is one of these ──────────────────────────────────────────────
    readonly property int fontFine: 10              // fine print: footnotes, tags, counters
    readonly property int fontLabel: 11             // labels, captions, section names
    readonly property int fontBody: 12              // body text
    readonly property int fontBodyLarge: 13         // body text that leads a row
    readonly property int fontEmphasis: 14          // buttons, card titles, numbers in a row
    readonly property int fontTitleSmall: 16        // a small title
    readonly property int fontTitle: 18             // a title
    readonly property int fontTitleLarge: 20        // a large title
    readonly property int fontHeadlineSmall: 22     // a dialog or panel heading
    readonly property int fontHeadline: 24          // a heading, a big number
    readonly property int fontHeadlineLarge: 26     // a page title, an icon glyph
    readonly property int fontDisplaySmall: 28      // a large page title
    readonly property int fontDisplay: 30           // a page title, the big number of a card
    readonly property int fontDisplayLarge: 32      // the largest page titles
    readonly property int fontHero: 34              // the welcome line of the home page

    // ── spacing (backlog 3/05): every gap, margin and padding on a page is one of these; spaceN is N steps of 2 pixels ─────────
    readonly property int hairline: 1                 // one pixel: a gap or inset that keeps clear of a border
    readonly property int space1: 2
    readonly property int space2: 4
    readonly property int space3: 6
    readonly property int space4: 8
    readonly property int space5: 10
    readonly property int space6: 12
    readonly property int space7: 14
    readonly property int space8: 16
    readonly property int space9: 18
    readonly property int space10: 20
    readonly property int space11: 22
    readonly property int space12: 24
    readonly property int space13: 26
    readonly property int space14: 28
    readonly property int space16: 32

    // ── corner radii (backlog 3/05) ────────────────────────────────────────────────────────────────────────────────────────────
    readonly property int radiusXs: 2
    readonly property int radiusSm: 4
    readonly property int radiusMd: 6
    readonly property int radiusLg: 8
    readonly property int radiusXl: 10
    readonly property int radius2xl: 12
    readonly property int radius3xl: 14
    readonly property int radius4xl: 16
    readonly property int radiusFull: 9999            // a pill or a circle at any size: a radius over half the shorter side is drawn as half of it

    // ── motion (backlog 3/05) ──────────────────────────────────────────────────────────────────────────────────────────────────
    readonly property int durationQuick: 160          // a bar that grows or shrinks to a new value
    readonly property int durationScroll: 180         // a form scrolling to the field asked for

    // ── a colour for every kind of content, so a list can be read at a glance ───────────────────────────────────────────────
    // library categories
    readonly property color spells: "#a08cf5"
    readonly property color items: "#ee8f45"
    readonly property color monsters: "#e65f71"   // 4.5:1 on raised cards; was #e5586b
    readonly property color feats: "#62bd90"
    readonly property color rules: "#6fa8e8"
    // species, subspecies, classes, subclasses and backgrounds (G15): one token for every character-build category,
    // which don't need the same at-a-glance distinctions spell schools or monster CRs do
    readonly property color lore: "#d4a373"
    // what makes the homebrew of one's own different from the packs
    readonly property color homebrew: "#4fc1b0"

    // the colour for a token a ruleset's declaration names (RulesetDeclaration accent)
    function accent(token) {
        switch (token) {
        case "green": return green
        case "orange": return items
        case "violet": return spells
        case "rules": return rules
        case "gold": return gold
        }
        return gold
    }
    function categoryColor(category) {
        switch (category) {
        case "spells": return spells
        case "items": return items
        case "monsters": return monsters
        case "feats": return feats
        case "rules": return rules
        case "conditions": return monsters
        case "races": case "subraces": case "classes": case "subclasses": case "backgrounds": return lore
        }
        return muted
    }
    // homebrew types, as the builders name them
    function typeColor(type) {
        switch (type) {
        case "feat": return feats
        case "feature": return feats
        case "spell": return spells
        case "item": return items
        case "monster": return monsters
        case "class": return "#e6c04f"
        case "subclass": return "#f0a0cc"
        case "race": return "#4fc1b0"
        case "subrace": return "#7fd4e0"
        case "background": return "#bda17c"
        case "condition": return "#c97bd8"
        case "spellList": return "#7f86f2"
        case "ruleProfile": return rules
        }
        return muted
    }
    // the eight schools of magic
    function schoolColor(school) {
        switch ((school || "").toLowerCase()) {
        case "abjuration": return "#6fa8e8"
        case "conjuration": return "#e6c04f"
        case "divination": return "#8fd0ee"
        case "enchantment": return "#f0a0cc"
        case "evocation": return "#ee7a4d"
        case "illusion": return "#b48ef0"
        case "necromancy": return "#7bb86a"
        case "transmutation": return "#d9b26a"
        }
        return muted
    }
    function rarityColor(rarity) {
        switch ((rarity || "").toLowerCase()) {
        case "common": return "#b9bfcc"
        case "uncommon": return "#62bd90"
        case "rare": return "#6fa8e8"
        case "very rare": return "#a08cf5"
        case "legendary": return "#ee8f45"
        case "artifact": return "#e65f71"
        }
        return muted
    }
    // what an item is (the kind as the list words it: "Martial weapon", "Wondrous item", "Gear")
    function itemKindColor(kind) {
        const k = (kind || "").toLowerCase()
        if (k.indexOf("weapon") >= 0 || k.indexOf("ammunition") >= 0) return "#ee7a4d"
        if (k.indexOf("armor") >= 0 || k.indexOf("shield") >= 0) return "#8fa6c4"
        if (k.indexOf("potion") >= 0) return "#f0a0cc"
        if (k.indexOf("scroll") >= 0) return "#d9b26a"
        if (k.indexOf("ring") >= 0) return "#e6c04f"
        if (k.indexOf("wand") >= 0 || k.indexOf("staff") >= 0 || k.indexOf("rod") >= 0) return "#4fc1b0"
        if (k.indexOf("wondrous") >= 0) return "#a08cf5"
        if (k.indexOf("tool") >= 0 || k.indexOf("kit") >= 0) return "#bda17c"
        return items
    }
    // a species, so the cards of a list can be told apart; one of a ruleset's own suffix is the same species
    function speciesColor(speciesId) {
        const key = String(speciesId || "").toLowerCase().replace(/_?(2014|2024)$/, "")
        switch (key) {
        case "human": return "#e6c04f"
        case "elf": return "#62bd90"
        case "dwarf": return "#ee8f45"
        case "halfling": return "#9fd06a"
        case "dragonborn": return "#e65f71"
        case "gnome": return "#4fc1b0"
        case "half_elf": case "halfelf": return "#7fd4e0"
        case "half_orc": case "halforc": return "#ba8462"
        case "tiefling": return "#c97bd8"
        case "aasimar": return "#f0e0a0"
        case "goliath": return "#8fa6c4"
        case "orc": return "#6f9a4a"
        }
        return key.length > 0 ? nameColor(key) : muted
    }
    // a class, for the avatar of a character and its card
    function classColor(classId) {
        // "wizard_2024" is the wizard; a class of one's own gets a colour of its own from its name
        const key = String(classId || "").toLowerCase().replace(/_?(2014|2024)$/, "")
        switch (key) {
        case "barbarian": return "#e65f71"
        case "bard": return "#f0a0cc"
        case "cleric": return "#e8e0c4"
        case "druid": return "#62bd90"
        case "fighter": return "#ee8f45"
        case "monk": return "#4fc1b0"
        case "paladin": return "#e6c04f"
        case "ranger": return "#7bb86a"
        case "rogue": return "#8fa6c4"
        case "sorcerer": return "#d96c8c"
        case "warlock": return "#a08cf5"
        case "wizard": return "#6fa8e8"
        }
        return key.length > 0 ? nameColor(key) : muted
    }
    // a colour that stays the same for the same word, for things that have no kind (a campaign)
    function nameColor(text) {
        const palette = ["#6fa8e8", "#a08cf5", "#62bd90", "#ee8f45", "#e65f71", "#4fc1b0", "#e6c04f", "#f0a0cc"]
        let h = 0
        const s = String(text || "")
        for (let i = 0; i < s.length; ++i) h = (h * 31 + s.charCodeAt(i)) % 997
        return palette[h % palette.length]
    }
    // the die a class rolls for hit points: the bigger, the warmer
    function hitDieColor(die) {
        if (die >= 12) return "#e65f71"
        if (die >= 10) return "#ee8f45"
        if (die >= 8) return "#62bd90"
        if (die > 0) return "#6fa8e8"
        return muted
    }
    // a class's role group (spellcaster, frontline, ...) and an ability (str, dex, ...): each is the same colour wherever it is shown
    function roleGroupColor(group) {
        switch (group) {
        case "spellcaster": return "#6fa8e8"
        case "frontline": return "#ee8f45"
        case "damage": return "#e65f71"
        case "support": return "#62bd90"
        case "control": return "#a08cf5"
        case "utility": return "#4fc1b0"
        }
        return muted
    }
    function abilityColor(key) {
        switch (key) {
        case "str": return "#e46c5f"
        case "dex": return "#62bd90"
        case "con": return "#ee8f45"
        case "int": return "#6fa8e8"
        case "wis": return "#4fc1b0"
        case "cha": return "#a08cf5"
        }
        return muted
    }
    // how dangerous a monster is, by challenge rating
    function crColor(cr) {
        if (cr < 1) return "#62bd90"
        if (cr <= 4) return "#9fd06a"
        if (cr <= 10) return "#e6c04f"
        if (cr <= 16) return "#ee8f45"
        return "#e65f71"
    }

    // The design's typefaces when they are installed or bundled; otherwise the system ones.
    readonly property var families: Qt.fontFamilies()
    function pick(wanted) {
        for (const name of wanted) {
            if (families.indexOf(name) >= 0) return name
        }
        return wanted[wanted.length - 1]
    }
    readonly property string fontUi: pick(["IBM Plex Sans", "Segoe UI"])
    readonly property string fontSerif: pick(["Newsreader", "Georgia"])
    readonly property string fontMono: pick(["IBM Plex Mono", "Consolas"])
}
