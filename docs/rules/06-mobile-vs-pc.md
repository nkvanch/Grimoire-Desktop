# Mobile and PC: where the boundaries differ

*This file is new. It collects what the original `APP RULES.md` leaves implicit: which statements are about one platform, and where
the two implementations stand.*

## Which "PC"?

The document says "desktop", "PC", "Windows/Linux", "C++" and "Qt" interchangeably, and once "React Native desktop". Three different things
exist, and the rules apply to them differently:

| Target | What it is | Shares code with the phone app? | Rules that apply |
|---|---|---|---|
| **Native app** (`grimoire`) | C++20 core plus Qt 6 Quick window; the engine is a second implementation checked against the phone's by fixtures | No: same contracts and file formats, different code | All "C++" and "Qt" rules (CREATE-032, LIB-059, LIB-060, HB-013, LIVE-073…) |
| **Electron wrapper** (`desktop/` in the phone repo) | The phone app's web build in a desktop shell, wide layout from 1000 px | Yes, entirely | The phone's status, plus layout rules |
| **PC web prototype** | The phone app on the web | Yes | Same as the phone |

The rules about "an older C++ client must preserve unknown fields" and "the C++ loader must match the TypeScript canonical JSON" are only
meaningful for the native app. Everything else in the document that says "desktop" can be satisfied by the Electron wrapper for free, which is
probably not what was meant. The contract should name the native app wherever it means it.

## Where the boundaries are drawn today

| Area | Mobile (phone app, TypeScript / React Native) | PC (native app, C++ / Qt) | Rules |
|---|---|---|---|
| Engine | Reference implementation | Second implementation, equal on the fixtures; refuses an input it does not handle | ARCH-003, LIB-061, PARITY-* |
| Character creation | Guided hub of about 20 screens, drafts, review, level-up screen | One dialog that creates at once; pending choices on the sheet; no draft, no back, no review | CREATE-007 to CREATE-014 |
| Level-up | Dedicated screen | Dialog; hit points fixed unless a roll is entered | CREATE-006 |
| Character sheet | Tabs | Three-column sheet that reflows below 1240 / 1100 px | LIB-012, HB-013, CAMP-013 |
| Homebrew authoring | Builders for each type; update-an-installed-pack on import | Same types, plus feature pools and per-option level gates; import review with an update mode (what a newer version dropped is kept) | HB-013, HB-032, HB-036 |
| Packs | Installed-pack registry, official-pack installer (install / update / same), removal with "still referenced" check | SRD packs ship with the program and are verified; imported packs have a registry (list, switch off and on, check, remove with a report of what stopped resolving); an installed pack imported or downloaded again is an update; no official-pack installer | LIB-051, LIB-054, HB-037 |
| Library | Compendium tab | Library page with category chips, ruleset toggle, Ctrl+K palette | LIB-033 |
| Campaigns | Campaign tab and DM section; rules, banned and required packs, quests, session log, join-time compatibility check | Campaign book: party, saved fights, notes; the campaign's rules are set in the room when it is linked | CAMP-014 to CAMP-025; pricing in neither |
| Live Play | Host, DM, player, prepare; LAN server, client, discovery, sync manager | Host and DM fight tracker; no player screen found | LIVE-068, LIVE-073 |
| Correction | Undo, redo, persistent timeline | None | LIVE-071, DEC-004 |
| Backup / restore | Personal backup (characters and homebrew) | Homebrew packages; characters are single files | CREATE-031, HB-033 |
| Security of the LAN | No authentication, no encryption, no versioning | Same protocol answers; binds all IPv4 interfaces; same gaps | LIVE-059 to LIVE-062 |
| Accessibility / i18n | Not audited | Not audited; no `qsTr`, no accessible names | PLAT-001 to PLAT-009 |
| Distribution | APK builds for testers; store release not done | A build folder; no installer, no signing, built on Windows only so far | not in the document |

## Rules that are platform-specific but not marked

| Rule | Applies to | Note |
|---|---|---|
| CREATE-032, LIB-060, CAMP-054 | Native app | Unknown-field preservation "in the C++ client"; the phone app's engine had two losses of the same kind (fixed) |
| LIB-033 | PC | Ctrl+K |
| LIB-059 | Native app | "Qt may use a local SQLite full-text index" |
| HB-013, CAMP-013, LIVE-073, LIB-012, LIB-013 | Both, differently | Layout intent |
| LIVE-068 | Both | Android player to Windows/Linux host |
| LIVE-acceptance "Android Maestro tests" | Phone | Test tooling |
| LIB-052 | Native app | "C++ loader must match canonical JSON and Ed25519" |
| ARCH-033 | Both | Portability of the core |

## The boundary questions, decided 2026-10-15

| Question | Decision | Contract | Log |
|---|---|---|---|
| Is the native creation dialog the final product? | No. It is transitional. The native client supports guided, ruleset-aware creation with drafts, choices, validation and review; it need not reproduce the phone's twenty screens. | DEC-007, LIFE-001 | DR-001 |
| Does the PC have pack management? | Yes. Install, update, disable, remove and validate, as on the phone. The verified loader is a foundation. | DEC-008 | DR-002 |
| Where does DM authority live? | With the campaign and its authorized DM identity, never implicitly with the Host. A campaign's DM may also host, explicitly. | DEC-009 | DR-003 |
| What is the reference for workflows? | The contract defines behaviour. The phone supplies workflow examples; native may interact differently. TypeScript is the mechanical parity reference, not an authority on the rules. | DEC-010 | DR-004 |
| What is the minimum for real play? | Single player: a persistent usable character, correct operations, spells, resources and rests, safe correction, no silent data loss. Multiplayer also needs verified role authorization, privacy and synchronization. | DEC-011 | DR-005 |

The native C++ application is a full Grimoire client, not a limited DM companion (DEC-012, DR-006).

## "Which PC?" is answered by the platform vocabulary

Requirements and registry rows name the platform they apply to: **phone**, **native**, or **wrapper** (the Electron and web builds of the
phone app, which inherit the phone's status and carry no separate claims). A status is recorded for each platform, and a feature one
client has is not recorded as satisfied, or as intentionally platform-specific, on another (DEC-017, DR-014). Where the table above shows a
difference, the registry row says "missing" for the client that lacks it.

## Differences that remain gaps

These stay recorded as gaps; none is accepted as a platform difference.

| Gap | Registry row |
|---|---|
| Guided creation, drafts and review in the native app | CREATE-FLOW-001, CREATE-DRAFT-001 |
| Pack install, update, disable and remove in the native app | PACK-MGMT-001, CONTENT-REMOVE-001 |
| A DM identity on the native campaign; a host-only configuration | CAMP-DMID-001, LIVE-AUTH-001 |
| A correction path in the native app | UX-CORRECT-001 |
| Campaign content policy in the native app | CAMP-POLICY-001, CAMP-POLICY-002 (decided: DR-016) |
| Feature pools authorable on the phone | HB-CAP-001 |
| Per-field overrides; the player's hit point method at level-up | OVERRIDE-001, LEVEL-HP-001 |
| Unsigned packs labelled unverified | TRUST-001 |
| Interoperability and fault tolerance of the live protocol | LIVE-INTEROP-001, LIVE-FAULT-001 |
| The window states that live play is for trusted networks only | LIVE-TRUST-001 |
| Joining a room as a player and the player's own live view | LIVE-PLAYER-001 |
| Backup and restore of characters, homebrew and campaigns together | BACKUP-001 |
| Library: species, subraces, classes, subclasses, backgrounds, conditions | LIB-BROWSE-001 |
| Deleting a character | CHAR-DELETE-001 |
| A dice roller and entering a physical roll | DICE-001 |
