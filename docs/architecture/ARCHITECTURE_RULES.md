# Architecture rules

The short, strict form of [`ARCHITECTURE_CONSTITUTION_v1.0.md`](ARCHITECTURE_CONSTITUTION_v1.0.md): what a change must obey, and what refuses it
when it does not. The constitution explains and decides; where the two differ, the constitution is right and this file is wrong.

What the program must do for a person is not here. That is [`../GRIMOIRE_CONTRACT.md`](../GRIMOIRE_CONTRACT.md) (the rules both apps
share, `PROD-`, `ARCH-`, `CREATE-` and so on), with its testable claims in [`../compliance/requirements.json`](../compliance/requirements.json)
and its decisions (`DEC-`, `DR-`) in [`../compliance/DECISIONS.md`](../compliance/DECISIONS.md). A rule below marked "Contract" is that
document's rule, said for this code.

"Checked by" names the check of `tools/architecture/check.py` (in brackets, as its output prints it), the build, or a test. A rule marked
**review** is checked by nobody but the person reading the change.

## The layers

A layer may use the layers below it, never one above it.

| Rank | Layer | What it is | Folder | Library |
|---|---|---|---|---|
| 1 | L1 kernel | Knows no game: documents, schemas, state and undo, dice, packages | `core/schema`, `core/io`, `core/state`, `core/dice`, `core/homebrew` | `grimoire_kernel` |
| 2 | L2 mechanics | Mechanics any game could use, given their policy as an argument | `core/mechanics` | `grimoire_mechanics` |
| 3 | L3 ruleset | D&D 5e: its rules, content lookups, live play, homebrew compilation | `core/ruleset` | `grimoire_dnd5e` |
| 4 | L4 content | Data, not code: the packs | `content/packs` | none |
| 5 | APP | Puts the pieces together: catalogs, storage, backup, and the window | `core/app`, `core/storage`, `ui` | `grimoire_services`, `grimoire_ui_lib` |
| – | PROTO | The early prototype, kept apart (ADR-003) | `core/prototype` | `grimoire_prototype` |

## The rules

| Id | Rule | From | Checked by |
|---|---|---|---|
| A-01 | A file includes only files of its own layer or a lower one. | Law A | check `[direction]`; and the build: each layer is its own library, linked alone by `grimoire_<layer>_links` |
| A-02 | A folder holds files of one layer. A new source file goes in a folder of its layer and is added to that layer's library by name. A file no folder claims is refused. | MIG-012 | check `[placement]`, `[unclassified]`; build |
| A-03 | L1 and L2 contain no word that means a particular game: not in code, not in a string. | CORE-003 | check `[term]` |
| A-04 | `core/` builds and passes its tests without Qt. | UI independence | check `[qt]`; the `core` CI job |
| A-05 | Nothing but the prototype includes the prototype. | ADR-003 | check `[isolation]` |
| A-06 | Every public function of a rules header is classified L1, L2 or L3 in `rules_classification.json`, and no entry is left for a function that is gone. | MIG-014 | check `[classified]` |
| A-07 | A behaviour has one owner. A rule is not written again in a view model or in QML, and not written twice in the engine. | Law B | check `[ui-rule]`, `[duplicate-body]` |
| A-08 | State changes one way: a named operation on a working copy, validated, committed whole, undoable. The window never writes a document directly. The document is the truth: the list of past operations is history for undo, and is never replayed to rebuild a character. | Law C; Contract DEC-014 | check `[ui-mutation]`; the state service tests |
| A-09 | A definition (what a spell is) and runtime state (a spell being cast) are separate things, even where their fields look alike. | Law D | review |
| A-10 | Validation rejects or reports. It never quietly replaces a value with another that plays differently. Unknown members are kept and never run. | Law F | tests (`test_unknown_fields`, the schema tests); review |
| A-11 | A mechanic is done by the engine, or shown as manual, or refused. The app never shows as applied what it only displayed. | Law G | review |
| A-12 | A registered operation has an id and a revision. A change in what it does is a new revision, and a character pinned to an older one is not silently recomputed. Every id the window names is one the ruleset registers. | Law H, ADR-005 | fingerprint tests; check `[operation-id]` |
| A-13 | Homebrew, house rules and DM overrides go through the same layers and the same state service as everything else. There is no side door. | Law I | review |
| A-14 | What two apps exchange (a character file, a pack, a room message) changes together with `docs/CONTRACTS.md` and its fixtures, in one commit. | Contract | parity tests; review |
| A-15 | A feature names its owning layer before code is written. If no layer can own it without breaking a rule above, it is moved, redesigned, or cut. It is not let through as an exception. | Law J | review |
| A-16 | L1, L2 and L3 are given their data and return a result. They open no file, database or socket. In `core/` only `core/storage` opens a file; the network is in `ui`. | Contract ARCH-003, DEC-015 | check `[ui-rule]` (`file-or-socket-outside-storage`) |
| A-17 | A character, monster, spell or item is data. What it does is done by general engine operations that read that data. A content entry carries no code of its own. | Contract ARCH-004 | review (nothing in a pack is run: A-10) |
| A-18 | Engine code names no content: no class, spell, item or monster id in a branch. What the code must know about an entry (its caster kind, its slot table) is a member of the entry's definition, or a fact the ruleset declares (`Dnd5eRulesets.cpp`, read through `Dnd5eFacts`). | Contract ARCH-006 | check `[content-id]` (`contentIds` in layers.json: a string literal in `core/ruleset` that is the id of a shipped record); review |
| A-19 | A rule keeps nothing between calls: no global and no `static` that a call changes. The same character, content and operation give the same result. A die roll comes in as an argument, and so does a new id (an `IdSource`, core/state/IdSource.h). | Contract ARCH-005 | check `[ui-rule]` (`static-state-in-core`: a `static` generator, number or container in core); review; a drift shows in the parity and fingerprint tests |
| A-20 | Where two editions differ, the difference sits in one named place the ruleset declares (ability generation, proficiency, progression, spellcasting). It is not an edition test repeated through the rules. | Contract ARCH-008 | check `[ui-rule]` (`edition-test-in-rules`: an edition id or suffix in `core/ruleset` outside the declarations); review |
| A-21 | What a device may do in a room is decided by the host, from what the host knows of that connection, where the message comes in. A role a message claims for itself is never believed. | Contract ARCH-024 | tests (`test_session.cpp`, `[req-LIVE-AUTH-002]`, `[req-LIVE-SEC-002]`) |
| A-22 | A device is sent only what its role may know. The rest is left out of the payload, the log line and the error text. Hiding it in the window is not enough. | Contract ARCH-025 | tests (`test_session_secrets.cpp`) |
| A-23 | A room message that arrives twice, late, or again after a reconnect changes the state once. | Contract ARCH-027 | tests (`test_session_peer.cpp`, `test_session_faults.cpp`) |
| A-24 | Making and keeping a character, homebrew, preparing a campaign and reading installed content need no internet. The internet is used only when the person asks for it (downloading a pack). | Contract ARCH-029 | review |

## What is not allowed, ever

- An entry added to `tools/architecture/baseline.json`. It is empty and stays empty: `--strict` must pass.
- A per-file exception in `layers.json` to make a check pass.
- A pattern removed or loosened in `layers.json` without a decision recorded in [`DECISIONS.md`](DECISIONS.md).
- `#include` of a higher layer "just for one type". Move the type down, or pass it in.

## Before a change is committed

```
python tools/architecture/check.py --strict
```

must print `0 violation(s)`. `tools/check_all.ps1` runs it with the rest.

## Changing a rule

A rule here changes only after the constitution or a decision in `DECISIONS.md` (an ADR, with its reason) changes. A rule marked
"Contract" changes only after the contract does, by a decision in `../compliance/DECISIONS.md`. The edit to this file and the edit to
`layers.json` go in the same commit as that decision, before the code that needs it.

Known places where today's code breaks a rule above are in the backlog, not excused here.

The rules for the code inside a layer are in [`../CODING_RULES.md`](../CODING_RULES.md); the open work is in [`../../backlog/`](../../backlog/README.md).
