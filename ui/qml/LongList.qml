import QtQuick

// What to draw of a list that can hold thousands of rows (a big package of homebrew): the first of them, more when asked (LongListMore), and those a
// search finds (LongListSearch). A Repeater over all of them makes every row with the window, seen or not: 14 seconds for 6,372 records (2026-12-27).
QtObject {
    property var all: []
    property int first: 60
    property var words: null        // row => what the search looks in; null: the page narrows the list itself, and `search` only says by what
    property var isPicked: null     // row => whether it is picked: it is drawn however far down it is
    property string search: ""
    readonly property bool isLong: all.length > first
    readonly property var matching: {
        const wanted = words && isLong ? search.trim().toLowerCase() : ""
        return wanted.length === 0 ? all : all.filter(row => String(words(row)).toLowerCase().includes(wanted))
    }
    readonly property bool hasMore: rows.length < matching.length
    // what "Show more" came to, until the search changes
    property int grown: first
    property string grownFor: ""
    function end() { return grownFor === search ? grown : first }
    function showMore() { const next = end() * 2; grown = next; grownFor = search }
    readonly property var rows: {
        const head = matching.slice(0, end())
        return isPicked ? head.concat(matching.slice(end()).filter(isPicked)) : head
    }
}
