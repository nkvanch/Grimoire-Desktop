# Page by page: mobile and desktop

*Written 2026-10-15 from the registry, the report and the two code bases. It is a working review, like the other files here: it defines no
requirements. "Verified" means linked, passing evidence in the compliance report. "In the code" means the feature was found by reading the
application and has not been verified here.*

## 1. How close each client is to the rules

### Desktop (native app): measured

The registry maps contract rules to claims, each with evidence. Of the 352 rules in the seven original sections (the 44 decision, lifecycle,
platform and verification rules added on 2026-10-15 are left out), as of the compliance report for commit `0e0746b`:

| State of the rule on the native app | Rules | Share |
|---|---|---|
| A verified claim covers it | 48 | 14% |
| A claim with passing evidence covers part of it | 52 | 15% |
| Claimed as implemented, no evidence linked | 12 | 3% |
| Known gap: claimed as planned | 38 | 11% |
| Deferred, out of scope, or excluded as untestable | 11 | 3% |
| **Not yet classified: nothing is known** | **191** | **54%** |

Two cautions. "A verified claim covers it" means a row that cites the rule is verified for what the row says; it does not mean every
clause of the rule was proven. And the 191 unclassified rules are not failures; they are rules nobody has assessed.

By section (rules: verified / partial evidence / no evidence / planned / deferred or excluded / unclassified):

| Section | Rules | Verified | Partial | No evid. | Planned | Def./excl. | Unclass. |
|---|---|---|---|---|---|---|---|
| PROD | 40 | 1 | 4 | 1 | 1 | 7 | 26 |
| ARCH | 33 | 5 | 8 | 1 | 1 | 1 | 17 |
| CREATE | 35 | 8 | 3 | 1 | 8 | 0 | 15 |
| HB | 48 | 17 | 3 | 0 | 10 | 1 | 17 |
| CAMP | 58 | 6 | 13 | 2 | 7 | 0 | 30 |
| LIB | 63 | 6 | 5 | 2 | 4 | 1 | 45 |
| LIVE | 75 | 5 | 16 | 5 | 7 | 1 | 41 |

No release gate is met: data integrity needs three partial rows finished, solo play needs a correction path, multiplayer needs the live
protocol work.

### Mobile (phone app): not measured

The phone app's engine and content suites run about 2,900 passing tests, but they are not mapped to the rules, so no rule has registry evidence on that platform, and its
rows say "implemented_unverified" at best. What can be said is from reading the code:

| Area | Phone, in the code | Where it falls short of the rules |
|---|---|---|
| Offline, persistence, atomic imports | Yes: local SQLite, one-transaction homebrew import | Not tested against the rules |
| Engine kept apart from the window | Yes: `src/engine` has no window code | Not checked by a repository check |
| Table-first limits (no map, no calendar, no scripting) | Yes, with explicit comments citing the rule | None found |
| Secret data excluded from projections | Yes: a viewer level in the session state | Native: tested in every payload kind, two log-line leaks fixed (SESSION-002); the phone is not |
| Role authority and room security | Reconnect token, DM policy | Same gaps as native: no authentication, no protocol version, unauthenticated peek, no encryption |
| Creation | A guided hub of about twenty screens | Draft behaviour not assessed |
| Correction | Undo, redo, a persistent timeline | Not measured against LIFE-003 |
| Content versions | A character holds a copy of what it took | No version model (LIFE-004) |
| Unknown fields | Mostly by spreading | Two losses found and fixed on 2026-10-15; others not looked for |
| Accessibility, translation | Not audited | PLAT-001 to PLAT-009 |

In short: the phone app has more of the product, and nobody has measured it against the rules. The desktop app has less of the product, and
its gaps are named.

## 2. What is out of the boundaries

**Excluded by the rules, and not found in either app.** I searched both code bases.

| Excluded thing | Rule | Found in phone | Found in native |
|---|---|---|---|
| A battle map, range, line of sight, movement geometry | PROD-003 | No | No |
| A calendar or clock that fires abilities | PROD-024 | No: comments say the app keeps none | No |
| Economy simulation (supply, demand, inflation) | PROD-025 | No; price configuration is not built either | No |
| A scripting language for homebrew | PROD-017, ARCH-014 | No | No |
| Autonomous DM decisions | LIVE-007 | No | No (tracking only, DR-018) |
| Mandatory digital rolling | PROD-004 | No: a dice roller is optional | No: skill rolls only |

**Outside the first release by decision.** Translated locales (PLAT-I18N-002); signing for creators (TRUST-002); per-entry and
approval-required campaign permission beyond the pack-level baseline (CAMP-POLICY-002).

**Rules that apply to one platform.** Ctrl+K (desktop), unknown-field preservation "in the C++ client" and canonical-JSON/Ed25519
matching (native), Android Maestro tests (phone), the touch layout (phone) and the multi-panel layout (desktop). Each is an implementation
choice (contract appendix) or a native-only duty; none is a reason to leave a feature out of the other client (DEC-017).

**Present in the apps, governed by no rule.** The phone app has companions, heroic inspiration, weapon mastery panels, mode groups,
a rules reference, backup and restore, a dice roller, a progression planner and an audit view. The rules neither require nor forbid them.
Whether the native app needs any of them is a product question that the rules cannot answer; nothing here treats them as boundary
violations.

## 3. Page by page

"Phone" is the React Native app and its Electron/web wrappers, which show the same pages. "Desktop" is the native app. A cell says
what exists; it does not say how well.

| Page | Phone | Desktop | Difference |
|---|---|---|---|
| **Home** | Continue the last character, create, join a campaign, active campaign, quick actions, dice roller | Home (since 2026-10-15): continue the last character, create, import, run a game, recent characters, campaigns and homebrew | No join a campaign, no active-campaign card, no dice roller on desktop |
| **Characters** (list) | List, filter, delete, import a character file | A list of cards (HP, last played); open, export or delete from a card, with the impact on parties and fights shown and an undo (CHAR-DELETE-001); import a file | No filter or sort on the list; import is "open file" |
| **Creation** | Hub of about 20 steps: ruleset, class, species, background, scores, skills, feats, equipment, spells, review, level-up screen | Builder (its own section): ten steps in the phone app's order: name and rules, species, class, background and ability scores as colour cards with a Details page each, then skills, equipment, spells, class features and feats decided on a draft that is kept nowhere until Create; a live summary of the character is always beside it | A hub of about twenty screens on the phone; desktop groups them in ten; the draft does not survive leaving the builder (CREATE-FLOW-001, partial) |
| **Sheet: abilities, skills, saves** | Abilities tab | Header and skills panel, with skill rolls | Equivalent for derived values (verified against the phone) |
| **Sheet: actions and attacks** | Actions tab, action cards, spell payment chooser | Action cards, attacks, using a card, paying with a slot | Equivalent engine (verified); fewer panels |
| **Sheet: spells** | Spells tab: add spell, replace spell, concentration, ritual, prepared | Spell cards, slots, prepare, add a spell, stop concentrating | No replace-spell flow |
| **Sheet: features** | Features tab, choices, replace a choice, remove a feature, custom feature, mode groups, weapon mastery | Pending choices dialog (skills, ASI, feat, subclass, pool, spell, expertise, tool, language), Wild Shape picker | No replace-choice, no custom features, no mode groups, no weapon mastery |
| **Sheet: inventory** | Inventory tab, equipment preview | Bag: equip, attune (cap), add/remove, quantity, coins | No equipment preview |
| **Sheet: status** | Conditions, exhaustion, death saves, HP modal, combat panel | Conditions with rounds, exhaustion, death saves, damage/heal/temp HP, end turn | Equivalent for the operations that exist |
| **Sheet: rests** | Rest preview, hit dice allocation | Short rest, long rest with allocation, new day, spend hit die | No preview of a rest |
| **Sheet: level-up** | Level-up screen and preview, progression and multiclass planners | Level-up dialog (class, HP mode, roll), choices afterwards | No preview, no planner |
| **Sheet: notes** | Notes tab | Notes tab (three notes with times) | Equivalent |
| **Sheet: other** | Exploration tab, companions, heroic inspiration, free edit, change background or ruleset, history and audit, DM override and ruling, grant reward, issues, missing-packs banner | None of these | Large: see section 2 and the registry (UX-CORRECT-001, OVERRIDE-001, DATA-008) |
| **Compendium / Library** | Ten content types: species, subraces, classes, subclasses, backgrounds, feats, spells, items, monsters, conditions; filters per type; rules reference | Five categories, each in its own colour (spell school, item kind, monster challenge, homebrew source); ruleset toggle; Ctrl+K palette | No classes, species, subraces, subclasses, backgrounds or conditions on desktop |
| **Homebrew: builders** | Feat, spell, item, class, subclass, species, background, condition, monster, spell list, subrace, a standalone feature editor, custom rule profile, rare items | Same eleven types except the feature editor, rule profile and rare items; plus feature pools, per-option level gates, a live Test at a chosen level | Desktop lacks three screens; phone lacks feature pools (HB-CAP-001) |
| **Homebrew: the hub** | A "Create" grid of cards, shortcuts to the Compendium for what was made | A hub (2026-10-15): cards by purpose (characters, spells and gear, the table) with what each makes and how many exist; what was made below, filterable and colour-coded; delete asks first | Equivalent entry; the desktop list of what was made is on the same page |
| **Homebrew: packages** | Package builder (select, dependency closure), import with update-installed-pack mode, installed packs | Export all, import with review (identical / conflicts / copy / replace, acknowledgement for records in use), an installed pack's update (Update or Keep both), Get a pack from a link or a catalog | Installed packages: switch off and on, check, remove with a report (PACK-MGMT-001, CONTENT-REMOVE-001). An update leaves what a newer version dropped in place (the phone removes it) |
| **Campaigns** | Create (name, ruleset, max level, rule profile), join by code, party, quests, session log, allowed packs, permanent rewards, reconnect | Campaign book: create, description, notes, party of kept characters, saved fights; "run a game from here" links it to a room, where its rules are set | No join, no quests, no session log on the record; rules live in the room (CAMP-POLICY-001) |
| **DM: encounters** | Encounter builder, prepared encounters, run, reinforcements, recharge, monster library | Live play: fight tracker with initiative, monsters and characters, damage/heal with preview and area saves, conditions, notes log; saved fights belong to a campaign | No separate builder or prepared list; the library page is the monster list |
| **DM: awareness** | Dashboard, DM view of a character | Passive scores of the party, hidden checks, vitals from players' phones | Comparable; the DM's full view of a player's sheet is not on desktop |
| **Live: host** | Host, room code, end session, prepare | Open and close a room, room code, resume a kept room, end session, allow or remove DM for a participant | Equivalent; both are plain TCP (LIVE-SEC rows) |
| **Live: DM tools** | Effects, requests, rewards, session log, rule suggestions | Room tools: effects, ask a player, rewards, recap, suggestions from players, campaign rules | Comparable |
| **Live: player** | Player view with allies, enemies and now | None | Desktop cannot join as a player |
| **Backup and restore** | Personal backup and restore of characters and homebrew | None | Absent on desktop |
| **Settings, onboarding, about** | Present | None | Absent on desktop |
| **Rules reference** | Page | Library, Rules category | Present on both |
| **Command palette** | None | Ctrl+K quick search | Desktop only |
| **Window sizes** | Phone and tablet, touch | 880x540 upwards, responsive, mouse wheel scrolling | Different by design |

## 4. What this says

1. **Desktop is closer to the contract than the table suggests where it matters most (data integrity), and further than it suggests
   where it matters least to a table (breadth).** Portable files, atomic reviewed imports, unknown-field preservation and parity of
   the engine are verified; creation flow, correction, pack management and the player side are not there.
2. **Mobile has the breadth and no measurement.** It is likely the better match for most rules and is the reference for the
   mechanics, but nothing ties its behaviour to the contract, and it has the same live-protocol gaps.
3. **Neither app crosses the product boundaries.** No gap in section 3 is an out-of-boundary feature; each is missing function.
4. **The first decision the page table asks for is a scope one.** Of the rows marked "None" on desktop, which are required for the
   native client to be a full client (DEC-012): the player live view, backup and restore, classes and species in the Library, character
   deletion, and the dice roller. They were added to the registry on 2026-10-15 as `LIVE-PLAYER-001`, `BACKUP-001`, `LIB-BROWSE-001`,
   `CHAR-DELETE-001` and `DICE-001`, each with a status per platform.
