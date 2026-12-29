# Coding rules

These are rules, not advice. Each one says how it is checked:

- **build**: the compiler or the build refuses it.
- **check**: `tools/architecture/check.py --strict` refuses it (run by `ctest` and by `tools/check_all.ps1`).
- **test**: a test in the suites fails.
- **hook**: the commit is refused (`.githooks/commit-msg`).
- **review**: nothing refuses it yet; the person reading the change does. When a review rule can be checked by a tool, move it up.

A change that breaks a rule is not finished. A rule that is wrong is changed here, in a commit of its own, before the code that needs it.
Known places where today's code still breaks a rule are in [`backlog/`](../backlog/README.md), not excused here.

Where the layers and folders are concerned, [architecture/ARCHITECTURE_RULES.md](architecture/ARCHITECTURE_RULES.md) decides.
What the program must do for a person is decided by [GRIMOIRE_CONTRACT.md](GRIMOIRE_CONTRACT.md) and the decisions in
[compliance/DECISIONS.md](compliance/DECISIONS.md); these rules are about how the code that does it is written.
How it looks is decided by [redesign/DESIGN.md](redesign/DESIGN.md).

## F. Files

| Id | Rule | Checked by |
|---|---|---|
| F-01 | A source file lives in the folder of its layer (`core/io`, `core/mechanics`, `core/ruleset/dnd5e/...`, `core/app`, `ui`). No file sits in `core/` itself. | check |
| F-02 | One module is one `Name.h` and one `Name.cpp`, named in PascalCase after what they hold. QML files are PascalCase in `ui/qml/`. | review |
| F-03 | A test file is `test_words_in_snake_case.cpp`, in `tests/` for the engine and `ui/tests/` for the window. | review |
| F-04 | Every `.cpp` is listed by name in the `CMakeLists.txt` of its library. No globbing. | build |
| F-05 | Nothing generated is committed beside the code: no build output, logs, screenshots, or files with paths of one machine. The two exceptions are named in `docs/CONTRACTS.md` (the parity fixtures) and `docs/compliance/README.md` (the compliance report), and each is committed in a commit of its own. | review |
| F-06 | Known work goes in `backlog/`, one file per item, in the shape `backlog/README.md` gives. Not in a `TODO` in the code, not in a log. | check (shape), review (no TODO) |

## C. C++

| Id | Rule | Checked by |
|---|---|---|
| C-01 | The code compiles as C++20 with no warning at `/W4` (MSVC). A warning stops the build. `-Wall -Wextra` on GCC and Clang is not yet an error (backlog: that build has never run). | build |
| C-02 | The engine (`core/`) is in `namespace grimoire`. The window layer (`ui/`) is the app's own Qt classes and stays in the global namespace, where QML and the tests name them. Helpers used by one file are in an anonymous namespace in that file. No `using namespace` in a header. | check (a using-directive in a header), review |
| C-03 | Types are `PascalCase`, functions and variables `camelCase`, constants `kPascalCase`, private members end in `_`. | review |
| C-04 | Headers start with `#pragma once`. Includes go: the file's own header, the project's (by path from the repository root, `"core/io/JsonMembers.h"`), libraries (`<...>`), the standard library. | check (a quoted include not from the root), review |
| C-05 | Every C++ file is as `.clang-format` has it (4 spaces, no tabs, braces on the same line, lines up to 160 columns): run it on a file you change. | check (`tools/check_all.ps1`) |
| C-06 | No macro where a `constexpr`, a function or a template does the job. | review |
| C-07 | No C-style cast, no raw `new`/`delete` outside Qt's parent ownership. One exception: a window service that QML reads as a singleton is made with `new` once in its `instance()` and never freed, because a Qt object must not be destroyed after the application object is gone. | check (`new` in `core/`, `delete` anywhere), review |
| C-08 | A number that limits something has a name (`kMaxOpsHeldAhead`), declared once, with a comment saying what breaks without it. | review |
| C-09 | A value from a fixed set is an `enum class` inside the program. Its word (in a file, on the wire, from QML) is turned into the enum once, where it comes in, and an unknown word is refused there. | review |

## E. Errors

| Id | Rule | Checked by |
|---|---|---|
| E-01 | A rule function that can say no returns a result (`done` or `changed`, and a `note` that says why). It does not throw. An exception means a bug or broken input, and is caught at the edge (a frame handler, a slot called from QML). | review |
| E-02 | A result type that can carry a refusal is `[[nodiscard]]`. Dropping one on purpose is written `(void)`, with the reason beside it. | build |
| E-03 | A function that refuses changes nothing. Either it works on a copy and moves it back on success, or it checks everything before its first write. | test where one exists, else review |
| E-04 | A failure always reaches the person: no `if (ok) {...}` without an `else`, no result dropped between the engine and the page. | review |
| E-05 | A file is written whole or not at all (`QSaveFile`). A file that cannot be read is put aside (`.damaged`) and said; it is never written over. | check (a plain `QFile` opened for writing in `ui/`), review (the rest) |

## D. Data from outside

"Outside" is a file, a pack, another device, the environment, or QML.

| Id | Rule | Checked by |
|---|---|---|
| D-01 | Outside data is checked where it comes in: kind, size, range. What follows may trust it. | review |
| D-02 | A JSON member from outside is read with `textMember`, `intMember`, `longMember`, `numberMember` or `flagMember`. nlohmann's typed `value("key", default)` throws on a member of another kind and is not used in `core/` or `ui/`. | check |
| D-03 | Those readers exist once, in `core/io/JsonMembers.h`. A file does not write its own. | check |
| D-04 | A number is range-checked before it is turned into a narrower type. | review |
| D-05 | Everything another device can make this program keep has a limit: frame size, queue length, how far ahead a sequence number may be. | test |
| D-06 | Members this version does not know are kept as they were and written back, and are never run. | test |
| D-07 | A `GRIMOIRE_DEBUG_*` switch is read only through `debugEnv()`, which gives nothing in the program built for people. | check |
| D-08 | A secret (key, token) is never logged or shown, is compared in constant time, and is wiped when no longer needed. | review |
| D-09 | JSON text is read with `parseJson` or `tryParseJson` (`core/io/JsonParse.h`), which refuse text nested deeper than 64 levels: copying a deeply nested value ends the program. `OrderedJson::parse` is called only on text written in the source. | check |

## R. The rules engine

| Id | Rule | Checked by |
|---|---|---|
| R-01 | One rule is written once. Two functions with the same body are one rule written twice. | check |
| R-02 | A fact about a character that several rules need (its level, a modifier, whether its class is of a kind) has one function that reads it. | review |
| R-03 | Changing what a registered operation does changes its fingerprint; the fingerprint test then fails until the revision is raised (`docs/architecture/REVISION_PINNING.md`). | test |
| R-04 | Behaviour the phone app shares is pinned by the parity fixtures. A deliberate difference is written in `docs/CONTRACTS.md` in the same commit. | test |
| R-05 | A departure from the published rules is either a bug or a named decision in a comment beside it. | review |

## W. The window

| Id | Rule | Checked by |
|---|---|---|
| W-01 | A view model changes a character only inside `step(...)`, on the working copy. | check |
| W-02 | QML holds no game formula and no ruleset id. It asks the view model. | check |
| W-03 | QML uses `===`, `const`/`let`, arrow functions, and `required property` in delegates. | check (`==`, `var`, an unnamed `function`, a delegate that reads `modelData` or `index` without declaring it) |
| W-04 | Colours come from `Theme.qml`. Controls are the house ones (`PushButton`, `Tappable`, `Toggle`, `FieldText`, `FieldInput`, `FieldArea`, `Label`, `Chips`, `Card`), which carry the accessibility. | test (contrast, accessibility audit), check (a colour outside the theme, a raw text field), review |
| W-05 | A control or text a test finds has an `objectName` (a test finds by visible text only where the text is what it tests). What a screen reader says comes from `Accessible.name` or the text, which the house controls set; a control nothing looks for needs no `objectName`. | test (a test that cannot find its control fails) |
| W-06 | Text that can be long wraps or is cut short with `elide`; it never decides the width of its panel. | test (layout cases) |
| W-07 | A list that can hold a homebrew library's records (thousands) is a `ListView`, or goes through `LongList` with its search and "Show more". A `Repeater` makes every row at once, also on a page or in a dialog nobody has opened. | test (`[long-lists]`: a big library makes no more rows than a small one) |

## T. Tests

| Id | Rule | Checked by |
|---|---|---|
| T-01 | A bug fix comes with a test that fails without the fix. New logic with a branch comes with a test of each side. | review |
| T-02 | A test's name is a whole sentence in lower case that says what holds. It carries a tag for its area and, where there is one, its requirement (`[req-LIVE-SEC-003]`). No two tests share a name. Under `ui/tests/`, a file of window tests ends in `_ui` and one of view-model tests in `_vm`. | review (the compliance report lists a repeated name) |
| T-03 | Helpers shared by tests are in `tests/TestSupport.h`, `ui/tests/AppHarness.h`, `ui/tests/UiSupport.h` (what the view-model tests share with the window tests), `ui/tests/EnvFor.h`, `ui/tests/BrowserStandIn.h` (in place of the web browser) or `ui/tests/TestRoom.h`. A test file does not carry its own copy. | review |
| T-04 | A test touches nothing of the person's own: every store is a throwaway set up by the test program's `main`. A test that changes the environment uses `EnvFor`, so the change is undone however the test ends. | review |
| T-05 | A test does not skip what it can arrange for itself. A skipped case is counted and shown, and is not evidence. | review |
| T-06 | A positive check waits for its condition (`waitFor`), not for a number of milliseconds. | review |
| T-07 | `tools/check_all.ps1` says "all passed" before code is committed. | review |

## M. Comments

| Id | Rule | Checked by |
|---|---|---|
| M-01 | A comment says why, or what cannot be seen from the code. It sits directly above what it is about. | review |
| M-02 | When code changes, the comments about it change in the same commit. | review |
| M-03 | No `TODO`, `FIXME`, commented-out code or debug print is committed. | review |

## G. Commits

| Id | Rule | Checked by |
|---|---|---|
| G-01 | One topic per commit. The subject is at most 72 characters; an empty line; then the body says why. | hook |
| G-02 | Work is done on a branch. `main` gets only work that passed T-07. | review |
| G-03 | What is finished is pushed the same day. | review |
| G-04 | A commit that fixes a backlog item deletes its file. | review |

## Turning the checks on

```
git config core.hooksPath .githooks
```

once per clone, for the commit hook. Everything else runs with:

```
powershell -File tools\check_all.ps1
```
