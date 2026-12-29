pragma Singleton
import QtQuick

// The look (docs/redesign/DESIGN.md): near-black or bone, one strong colour, gold, small corners, no outlines or shadows on cards. Every colour, size,
// gap and corner on a page comes from this file. "gold" is what to do or what is picked; red only warns.
QtObject {
    // Set by the palette trial (a test tool of the private builds): a website palette's dark set by the site's role names; empty, these
    // colours are Grimoire's own. A colour below takes its role's; a shade the site has no role for is made from the nearest one. The colours that
    // mean something (green, red, blue, the content colours) keep their own.
    property var trial: ({})
    readonly property bool trialOn: trial.base !== undefined
    function from(role, own) { return trial[role] !== undefined ? "#" + trial[role] : own }

    // The theme picked in Settings (Main.qml sets it from appSettings): "light", "dark", or "system" for the computer's own.
    property string theme: "dark"
    readonly property bool light: !trialOn && (theme === "light" || (theme === "system" && Qt.styleHints.colorScheme === Qt.Light))
    function own(dark, paper) { return light ? paper : dark }

    // A colour picked for the dark page, readable on this one: on paper it keeps its hue and gets as dark as small text needs (4.5:1 on
    // surfaceHigh, the darkest background). Give it every colour that does not come from this file.
    function onPage(colour) {
        const c = Qt.tint(Qt.color(String(colour)), Qt.rgba(0.94, 0.92, 0.86, 0.3))   // quieter, so that gold stays the one strong colour
        if (!light) return c
        const luminance = q => [q.r, q.g, q.b].map(x => x <= 0.03928 ? x / 12.92 : Math.pow((x + 0.055) / 1.055, 2.4)).reduce((sum, x, i) => sum + x * [0.2126, 0.7152, 0.0722][i], 0)
        let out = c
        for (let l = c.hslLightness; l > 0 && (luminance(surfaceHigh) + 0.05) / (luminance(out) + 0.05) < 4.55; l -= 0.02) out = Qt.hsla(Math.max(0, c.hslHue), c.hslSaturation, l, 1)
        return out
    }
    function onPageHtml(html) { return html.replace(/#[0-9a-f]{6}/g, onPage) }   // the same for the colours in a feature's highlighted words

    readonly property color bg: from("base", own("#131210", "#e9e6dd"))
    readonly property color chrome: trialOn ? Qt.darker(bg, 1.3) : own("#0c0b0a", "#dcd8cc")
    readonly property color rail: trialOn ? Qt.darker(bg, 1.15) : own("#131210", "#e9e6dd")
    readonly property color surface: from("surface", own("#1f1d19", "#f7f5ee"))
    readonly property color surfaceHigh: trialOn ? Qt.lighter(surface, 1.2) : own("#2e2b25", "#dad5c7")
    readonly property color border: from("line", own("#38342c", "#cbc5b4"))
    readonly property color borderStrong: trialOn ? Qt.lighter(border, 1.45) : own("#686050", "#9c947f")
    readonly property color gold: from("primary", own("#d2b06a", "#694f1c"))
    readonly property color goldDim: trialOn ? Qt.tint(bg, Qt.alpha(gold, 0.35)) : own("#51442a", "#c9b98f")
    readonly property color goldInk: from("on-primary", own("#17130a", "#ffffff"))
    readonly property color text: from("text", own("#f0eadc", "#1b1915"))
    readonly property color muted: from("muted", own("#c5bcaa", "#474236"))
    readonly property color dim: from("muted", own("#ada491", "#544e40"))      // 4.5:1 on every background (PLAT-CONTRAST-001)
    readonly property color green: own("#9fc79a", "#355a36")
    readonly property color red: own("#e5a08c", "#8f3823")
    readonly property color blue: own("#9ab9d8", "#33587f")
    readonly property color focus: from("focus", own("#f0eadc", "#1b1915"))   // the keyboard focus ring (PLAT-FOCUS-001): drawn only for keyboard focus

    // ── what is picked of a choice: a tint of the main colour, outlined in it, so the one solid colour on a page stays the thing to do ──────
    readonly property color picked: own("#443922", "#e0d2ad")
    readonly property color pickedInk: own("#f5e6c1", "#3a2d0f")
    readonly property color die: own("#80683a", "#7a5f2b")            // the filled part of the hit point die, and its empty part
    readonly property color dieLow: own("#9c4a3a", "#96402e")         // the filled part when a quarter or less is left
    readonly property color dieEmpty: own("#0c0b0a", "#6d6655")
    readonly property color dieInk: "#ffffff"

    // ── colours the pages used to write out (backlog 3/05) ───────────────────────────────────────────────────────────────────
    readonly property color field: trialOn ? Qt.darker(surface, 1.25) : own("#0f0e0c", "#ffffff")   // the inside of a text field, a shade below the surface it sits on
    readonly property color borderRaised: trialOn ? Qt.lighter(border, 1.25) : own("#686050", "#9c947f")   // the edge of a panel drawn over the page (the command palette)
    readonly property color inkOnAccent: from("on-primary", own("#17130a", "#ffffff"))   // dark text on a filled gold or coloured button, or a coloured badge
    readonly property color greenInk: own("#0b1a12", "#ffffff")       // dark text on green: a step or choice that is done
    readonly property color redInk: own("#1a0b0b", "#ffffff")         // dark text on red: a step with a problem
    readonly property color goldWash: trialOn ? Qt.tint(surface, Qt.alpha(gold, 0.06)) : own("#29251c", "#f1ecdc")   // a row or card brushed with gold: the combatant whose turn it is
    readonly property color goldWashDim: trialOn ? Qt.tint(surface, Qt.alpha(gold, 0.04)) : own("#25221b", "#f4f0e4")   // the same, quieter: the homebrew test card
    readonly property color closeHover: "#a8503e"     // the window's close button under the pointer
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
    readonly property int radiusSm: 3
    readonly property int radiusMd: 3
    readonly property int radiusLg: 4
    readonly property int radiusXl: 4
    readonly property int radius2xl: 4
    readonly property int radius3xl: 4
    readonly property int radius4xl: 4
    readonly property int radiusFull: 9999            // a circle at any size; what is wider than tall takes radiusMd

    // ── motion (backlog 3/05) ──────────────────────────────────────────────────────────────────────────────────────────────────
    readonly property int durationQuick: 160          // a bar that grows or shrinks to a new value
    readonly property int durationPress: 90           // a button or tile going down under the finger
    readonly property int durationMove: 240           // a piece sliding to another place, the die filling or draining
    readonly property int durationScroll: 180         // a form scrolling to the field asked for

    // ── a colour for every kind of content, so a list can be read at a glance ───────────────────────────────────────────────
    // library categories
    readonly property color spells: onPage("#af9ef7")
    readonly property color items: onPage("#ef954e")
    readonly property color monsters: onPage("#eba3a6")   // 4.5:1 on raised cards
    readonly property color feats: onPage("#7fd0a4")
    readonly property color rules: onPage("#79aeea")
    // species, subspecies, classes, subclasses and backgrounds (G15): one token for every character-build category,
    // which don't need the same at-a-glance distinctions spell schools or monster CRs do
    readonly property color lore: onPage("#d4a373")
    // what makes the homebrew of one's own different from the packs
    readonly property color homebrew: onPage("#4fc1b0")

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
        case "feature": case "dnd5e.option": return feats
        case "spell": return spells
        case "item": case "dnd5e.infusion": return items
        case "monster": return monsters
        case "class": return onPage("#e6c04f")
        case "subclass": return onPage("#f0a0cc")
        case "race": return onPage("#4fc1b0")
        case "subrace": return onPage("#7fd4e0")
        case "background": return onPage("#c0a683")
        case "condition": return onPage("#d394df")
        case "spellList": return onPage("#9fa4f5")
        case "ruleProfile": return rules
        }
        return muted
    }
    // the eight schools of magic
    function schoolColor(school) {
        switch ((school || "").toLowerCase()) {
        case "abjuration": return onPage("#79aeea")
        case "conjuration": return onPage("#e6c04f")
        case "divination": return onPage("#8fd0ee")
        case "enchantment": return onPage("#f0a0cc")
        case "evocation": return onPage("#f1926d")
        case "illusion": return onPage("#bc9af2")
        case "necromancy": return onPage("#7eb96d")
        case "transmutation": return onPage("#d9b26a")
        }
        return muted
    }
    function rarityColor(rarity) {
        switch ((rarity || "").toLowerCase()) {
        case "common": return onPage("#b9bfcc")
        case "uncommon": return onPage("#7fd0a4")
        case "rare": return onPage("#79aeea")
        case "very rare": return onPage("#af9ef7")
        case "legendary": return onPage("#ef954e")
        case "artifact": return onPage("#eba3a6")
        }
        return muted
    }
    // what an item is (the kind as the list words it: "Martial weapon", "Wondrous item", "Gear")
    function itemKindColor(kind) {
        const k = (kind || "").toLowerCase()
        if (k.indexOf("weapon") >= 0 || k.indexOf("ammunition") >= 0) return onPage("#f1926d")
        if (k.indexOf("armor") >= 0 || k.indexOf("shield") >= 0) return onPage("#97acc8")
        if (k.indexOf("potion") >= 0) return onPage("#f0a0cc")
        if (k.indexOf("scroll") >= 0) return onPage("#d9b26a")
        if (k.indexOf("ring") >= 0) return onPage("#e6c04f")
        if (k.indexOf("wand") >= 0 || k.indexOf("staff") >= 0 || k.indexOf("rod") >= 0) return onPage("#4fc1b0")
        if (k.indexOf("wondrous") >= 0) return onPage("#af9ef7")
        if (k.indexOf("tool") >= 0 || k.indexOf("kit") >= 0) return onPage("#c0a683")
        return items
    }
    // a species, so the cards of a list can be told apart; one of a ruleset's own suffix is the same species
    function speciesColor(speciesId) {
        const key = String(speciesId || "").toLowerCase().replace(/_?(2014|2024)$/, "")
        switch (key) {
        case "human": return onPage("#e6c04f")
        case "elf": return onPage("#7fd0a4")
        case "dwarf": return onPage("#ef954e")
        case "halfling": return onPage("#9fd06a")
        case "dragonborn": return onPage("#eba3a6")
        case "gnome": return onPage("#4fc1b0")
        case "half_elf": case "halfelf": return onPage("#7fd4e0")
        case "half_orc": case "halforc": return onPage("#cba288")
        case "tiefling": return onPage("#d394df")
        case "aasimar": return onPage("#f0e0a0")
        case "goliath": return onPage("#97acc8")
        case "orc": return onPage("#94b479")
        }
        return key.length > 0 ? nameColor(key) : muted
    }
    // a class, for the avatar of a character and its card
    function classColor(classId) {
        // "wizard_2024" is the wizard; a class of one's own gets a colour of its own from its name
        const key = String(classId || "").toLowerCase().replace(/_?(2014|2024)$/, "")
        switch (key) {
        case "barbarian": return onPage("#eba3a6")
        case "bard": return onPage("#f0a0cc")
        case "cleric": return onPage("#e8e0c4")
        case "druid": return onPage("#7fd0a4")
        case "fighter": return onPage("#ef954e")
        case "monk": return onPage("#4fc1b0")
        case "paladin": return onPage("#e6c04f")
        case "ranger": return onPage("#7eb96d")
        case "rogue": return onPage("#97acc8")
        case "sorcerer": return onPage("#e394ab")
        case "warlock": return onPage("#af9ef7")
        case "wizard": return onPage("#79aeea")
        }
        return key.length > 0 ? nameColor(key) : muted
    }
    // a colour that stays the same for the same word, for things that have no kind (a campaign)
    function nameColor(text) {
        const palette = ["#79aeea", "#af9ef7", "#7fd0a4", "#ef954e", "#eba3a6", "#4fc1b0", "#e6c04f", "#f0a0cc"]
        let h = 0
        const s = String(text || "")
        for (let i = 0; i < s.length; ++i) h = (h * 31 + s.charCodeAt(i)) % 997
        return onPage(palette[h % palette.length])
    }
    // the die a class rolls for hit points: the bigger, the warmer
    function hitDieColor(die) {
        if (die >= 12) return onPage("#eba3a6")
        if (die >= 10) return onPage("#ef954e")
        if (die >= 8) return onPage("#7fd0a4")
        if (die > 0) return onPage("#79aeea")
        return muted
    }
    // a class's role group (spellcaster, frontline, ...) and an ability (str, dex, ...): each is the same colour wherever it is shown
    function roleGroupColor(group) {
        switch (group) {
        case "spellcaster": return onPage("#79aeea")
        case "frontline": return onPage("#ef954e")
        case "damage": return onPage("#eba3a6")
        case "support": return onPage("#7fd0a4")
        case "control": return onPage("#af9ef7")
        case "utility": return onPage("#4fc1b0")
        }
        return muted
    }
    function abilityColor(key) {
        switch (key) {
        case "str": return onPage("#f0a48f")
        case "dex": return onPage("#7fd0a4")
        case "con": return onPage("#ef954e")
        case "int": return onPage("#79aeea")
        case "wis": return onPage("#4fc1b0")
        case "cha": return onPage("#af9ef7")
        }
        return muted
    }
    // how dangerous a monster is, by challenge rating
    function crColor(cr) {
        if (cr < 1) return onPage("#7fd0a4")
        if (cr <= 4) return onPage("#9fd06a")
        if (cr <= 10) return onPage("#e6c04f")
        if (cr <= 16) return onPage("#ef954e")
        return onPage("#eba3a6")
    }

    // The design's typefaces when they are installed or bundled; otherwise the system ones.
    readonly property var families: Qt.fontFamilies()
    function pick(wanted) {
        for (const name of wanted) {
            if (families.indexOf(name) >= 0) return name
        }
        return wanted[wanted.length - 1]
    }
    readonly property string fontUi: pick(["Grimoire Text", "Segoe UI"])           // text, and the icons (tools/look/build_fonts.py)
    readonly property string fontSerif: pick(["Grimoire Display", "Georgia"])      // names, titles and big numbers
}
