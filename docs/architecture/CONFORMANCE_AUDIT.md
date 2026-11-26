# Conformance audit

Measures the code against [`ARCHITECTURE_CONSTITUTION_v1.0.md`](ARCHITECTURE_CONSTITUTION_v1.0.md). It does not change the requirements. Where the
code falls short, the gap is a migration task (`MIG-nnn`) in [`MIGRATION_PLAN.md`](MIGRATION_PLAN.md).

**Audit date:** 2026-10-29. **Commit audited:** the working tree on top of `a99e5d5`.

## How this audit was done, and its limits

- **Automated** (`tools/architecture/check.py`): include directions between layers, game-specific words in universal-kernel files, Qt in `core/`,
  gameplay formulas re-implemented in QML or the view models, and the isolation of the early prototype (ADR-003). These findings are exact and repeatable. Run
  `python tools/architecture/check.py --strict`.
- **Targeted inspection**: the include graph between directories, the files named in the checks, the view models' mutation paths, the catalog of
  house-rule settings, and the code paths I changed in October 2026.
- **Not done**: a line-by-line review of the roughly 210 source files. Where a requirement needs that and it has not been done, the audit says
  "Not audited" instead of guessing. Those gaps are audit tasks (MIG-020).

Statuses: **Conformant**, **Partially conformant**, **Non-conformant**, **N/A yet** (the thing the rule governs does not exist), **Not audited**.

## The layer map and its size

The source files are classified in `tools/architecture/layers.json`, one folder per layer since 2026-11-16 (before that the map was file by file and
several folders held two or three layers). Totals (`check.py --summary`, 2026-11-16; tests are counted separately and `tests/` is not scanned):

| Layer | Files | Lines | Folders | Library |
|---|---|---|---|---|
| L1 Universal kernel | 54 | 6,471 | `core/schema`, `core/io`, `core/state`, `core/dice`, `core/homebrew` (packages, import review, generic definitions) | `grimoire_kernel` |
| L2 Reusable modules | 16 | 926 | `core/mechanics` (MIG-015) | `grimoire_mechanics` |
| L3 Ruleset | 145 | 28,468 | `core/ruleset/dnd5e` with `rules/`, `content/`, `live/`, `homebrew/`; `core/ruleset/KnownRulesets` | `grimoire_dnd5e` |
| L4 Content | 0 | 0 | content is data (`content/packs/`), not source | |
| Application | 128 | 38,990 | `ui/` (view models and QML), `core/app` (composition roots), `core/storage` (SQLite stores) | `grimoire_services`, `grimoire_ui_lib` |
| Prototype (isolated, ADR-003) | 20 | 736 | `core/prototype`, with its console demo; outside the four layers | `grimoire_prototype` |

Each library links only the layers below it (`core/CMakeLists.txt`), and three empty programs (`grimoire_kernel_links`, `grimoire_mechanics_links`,
`grimoire_dnd5e_links`) link one layer whole on top of the layers below it, so a call upward is an unresolved symbol at build time, not only a
finding of the include check.

L3 is the largest engine layer and holds everything D&D. Some of it is really L2 (see CORE-005 and MIG-014), but that separation has not been made.

## The ten core requirements

| Requirement | Status | Violations | Migration |
|---|---|---|---|
| CORE-001 Four ownership layers | Partially conformant | The layers exist as a classification and are now checked, but `core/` mixes three kinds of code under one name, and L2 is empty | MIG-012, MIG-014 |
| CORE-002 Dependencies flow downward | Conformant as measured | The 4 upward includes found by the first audit are gone (MIG-001 to MIG-003); `check.py --strict` finds none. The check covers includes only | |
| CORE-003 Game-independent kernel | Conformant as measured (and the D&D schema files now sit in their own folder) | The game-specific word and the 21 term hits found in `PackageImport.cpp` moved to the L3 provider (MIG-003, MIG-004); `--strict` finds none. D&D schema files are still physically inside `core/schema/` | MIG-012 (optional) |
| CORE-004 One authoritative implementation | Partially conformant | The duplicates found by the first audit are fixed (point buy, ability modifier, hit points, skill padding, death-save policy). Since 2026-11-06 the architecture check also fails on two functions with the same body (200 characters or more, blanks ignored): it found and fixed the JavaScript-truthiness helper written five times in `core/rules` and the spell-casting decision written twice in the sheet's QML. It cannot see a rule written twice in a different form, so that part still needs behavior tests or review | MIG-020 |
| CORE-005 Clear ownership, explicit contracts | Partially conformant | Ownership of every rules function is now recorded and checked (MIG-014); the reusable mechanics still have no interface of their own that separates them from the D&D code around them | MIG-015 |
| CORE-006 Content is schema-defined | Partially conformant | Generic path works; 12 built-in categories remain compiled shapes | MIG-016 |
| CORE-007 Controlled state transactions | Largely conformant: every change to the open character is an atomic step (MIG-017), validated by kernel invariants and D&D constraints (MIG-024). Remaining: the validators do not yet see the table's rules; steps outside the character view model (campaign and Live Play documents) are not yet through the service | about 60 functions mutate a `CharacterDocument&` in place; undo lives in a view model | MIG-017 |
| CORE-008 Campaign-pinned versions | Partially conformant | A character is pinned to its ruleset revision, pack versions, the exact revision of every definition it uses and the operation revisions, and resolves against them (MIG-018 steps 1 to 4). A campaign has no lock yet. (House-rule profile values resolving live is not a violation: ADR-001) | MIG-018 step 6 |
| CORE-009 No recompilation for new rulesets and categories | Partially conformant | New categories: yes (proven by the real-window test). New mechanics and whole rulesets: no | MIG-019 |
| CORE-010 Boundary violations resolved before merge | Partially conformant | The automated gate now exists and runs under `ctest`; it covers six kinds of violation (upward includes, game words in the kernel, Qt in core, duplicated formulas in the UI, prototype isolation, identical function bodies), not all of Law A to J | MIG-020 |

None of these is excused by the status: each remains a requirement.

## CORE-002: the four upward includes (all fixed, 2026-10-29)

All four were in the part of `core/homebrew` and `core/schema` that is meant to be game-independent. Each is listed with how it was removed.

| File | Includes | Why it is wrong | Task |
|---|---|---|---|
| `core/homebrew/GenericPackage.h` | `core/schema/AppSchemas.h` | A kernel file depended on the application's composition root, because the `SchemaBundle` container lived in the same header as the code that builds the D&D bundle. Fixed: the container is `SchemaBundle.h`, the D&D set is handed in | MIG-001 |
| `core/schema/FormDocument.h` | `core/schema/AppSchemas.h` | Same cause. Fixed the same way | MIG-001 |
| `core/homebrew/ImportReview.cpp` | `core/homebrew/HomebrewLibrary.h` | `ImportReview` already had a storage interface (`ImportRegistry`); the SQLite-backed implementation was filed inside it. Fixed: `HomebrewStoreRegistry` is an application file | MIG-002 |
| `core/homebrew/PackageImport.cpp` | `core/homebrew/Homebrew.h` | The package importer called the D&D draft compiler's `validateContent` directly. Fixed: the engine asks a `PackageCategories`; `BuiltInCategories.*` (L3) answers for D&D | MIG-003 |

The directory-level include graph also showed a cycle between `core/rules` and `core/homebrew`. MIG-003 removed the L1-to-L3 half, which breaks it.

## CORE-003: game-specific assumptions in the kernel

- `core/homebrew/PackageImport.cpp:317` hardcoded the reserved schema namespaces `std.`, `grimoire.` and `dnd5e.` (fixed, MIG-004: the engine asks
  `PackageCategories::isBuiltInSchema`). A sharper scan of that file then found that all twelve D&D content type names, their order, their per-type
  reference walks and their rewrites were also in the engine; they now live in `BuiltInCategories.cpp` (L3), and the kernel term list forbids those type
  names in quotes so they cannot return.
- The kernel files `core/schema/Schema.h` and `AppSchemas.h` mention `dnd5e` only in comments and examples, which the check ignores by design.
- `Dnd5eSchemas.*`, `Dnd5eSchemasV2.*` and `Migration.*` are D&D-specific. They were classified L3 and the kernel did not include them, but they sat
  in the kernel's directory and made the boundary hard to see. Moved to `core/ruleset/dnd5e/` (MIG-012), and a `placement` check now fails if a
  non-kernel file appears in `core/schema`, `core/io` or `core/dice`.
- The generic schema machinery (`SchemaRegistry`, `FieldKinds`, `Mechanics`, `Requirements`, `FormDocument`, `Expression`) passed the term scan clean.
- `core/model/` and the other prototype files are not part of the kernel: they are classified as an isolated prototype and nothing but the prototype,
  its console demo and two tests uses them (ADR-003, MIG-013 done).

## CORE-004 and GOV-03/GOV-08: duplicated gameplay logic

| Duplicate | Where | Authoritative version | Task |
|---|---|---|---|
| Point-buy cost lookup, step rules, bounds | `ui/qml/BuilderPage.qml` (`costOf`, `bump`, `scoresValid`, `setMethod`) | `core/rules/PointBuy.cpp` | MIG-005 — **done**, the Builder asks core |
| Ability modifier formula | `ui/qml/BuilderPage.qml` (`modOf`) | `abilityModifier` in `core/rules/EffectPipeline.cpp` | MIG-006 — **done** |
| Fixed hit points per level | `ui/qml/BuilderPage.qml` (`hpEstimate`) | `hitPointGain` / `estimateHitPoints` in `core/rules/Leveling.cpp` | MIG-006 — **done** |
| Which skills fill a smaller pick | `ui/qml/ChoiceDialog.qml` (`confirm`, `heldSkills`) | `resolveChoice` in `core/rules/Choices.cpp` | MIG-007 — **done**, core pads |
| Death-save failures when healing | `core/rules/Cards.cpp` (regeneration healed with no rules context) vs `core/rules/Hitpoints.cpp` | one policy, applied everywhere | MIG-008 — **done**, `CardUse` carries the rule |
| Ability modifier formula | `ui/LibraryViewModel.cpp` | `abilityModifier` | **fixed in this audit's first commit** |

Also found, not yet duplicated formulas but gameplay decisions living outside a rules service (GOV-03). All three are fixed (2026-10-29):

- `ui/qml/BuilderPage.qml` decided which Builder steps exist, including a guess (`level > 1`) at whether improvements are waiting before the draft
  character exists. Fixed (MIG-009): core's `improvementChoicesAhead` answers it.
- `ui/CharacterViewModel.cpp` refused Free Edit when the table locks it. Fixed (MIG-010): `applyFreeEdit` / `cancelFreeEdit` refuse in core.
- `ui/CharacterViewModel.cpp` orchestrated character creation: checked the chosen profile, mapped the hit-point mode, set the point buy. Fixed
  (MIG-011): `createCharacterUnderProfile` and `effectiveRulesFor` in core.

## CORE-005: ownership and contracts

- **Classified (MIG-014, 2026-10-29).** Every public function of `core/rules` (157 of them in 20 headers; the three prototype files are separate)
  is now listed in `tools/architecture/rules_classification.json` by the layer it belongs in, and the checker fails on a new function that is not
  listed and on an entry whose function is gone. The result: **3 universal (L1), 41 reusable (L2), 113 D&D policy or content (L3)** (after MIG-015's first two extractions, below). The
  remaining L1 and L2 entries are still implemented with D&D data shapes, in the same files as the L3 ones; giving each its own interface is
  MIG-015, which has begun: **point allocation and manual overrides are now real layer-2 mechanics** (`core/mechanics/PointAllocation` and
  `ManualOverrides`, namespace `grimoire::mechanics`), tested on an invented game, and `core/rules/PointBuy` and `Overrides` are only the D&D adapters over them. The reusable mechanics, grouped, are:
  - *grants and their owners*: `applyGrant`, `removeFeature`, `removeFeaturesFromSource`, `queueChoice`, `grantEntitlement`
  - *choices*: `resolveChoice`, `applyPoolChoice`, `dependentsOf`, `replacePoolOption`, `poolOptionCandidates`, `describePendingChoices`
  - *stat stacking and explanation*: `activeEffectsOf`, `activeEffectsOfEntity`, `resolveTargetBreakdown`, `explainStat`
  - *manual overrides* (extracted, MIG-015): `applyOverride`, `cancelOverride`, `activeOverrides`
  - *point allocation* (extracted, MIG-015): `allocationCost`, `validateAllocation`, `adjustAllocation`, `lowestAllocation`, `normalizeAllocation`, `allocationPolicyFromJson`
  - *resource recharge*: `recomputeResourceMaximums`, `takeDawn`, `tickTurnRecharge`
  - *conditions, flags, durations*: `applyCondition`, `removeCondition`, `tickDurations`, `setFlag`, `applyConditionTo`, `removeConditionFrom`
  - *inventory and loadouts*: `equipItem`, `unequipItem`, `addItem`, `removeItem`, `adjustQuantity`, `setQuantity`, `captureLoadout`, `applyLoadout`, `deleteLoadout`
  - *notes*, *rule-profile attachment* (`isPresetProfileId`, `isRuleProfileCompatible`, `setCharacterRuleProfile`, `clearCharacterRuleProfile`),
    *dice text* (`doubleDice`) and *previewing a change on a copy* (`simulate`)
  - L1: `makeItemInstanceId`, `contentReferencesOf`, `unresolvedReferences`
- `core/rules` is 46 files of D&D rules and, until MIG-015, has no physical separation between universal mechanics (budget allocation, threshold trackers,
  typed damage) and D&D policy (what the budget is, what a death save is). The `EffectiveRules` struct is a good start: it is the resolved policy
  handed to the rules (CORE-005's "explicit contracts"), but it is D&D-specific (a list of D&D house rules), so it belongs to L3 with a future
  universal resolution contract in L1.
- Rules functions take the policy they need as arguments (`takeRest(..., restoreAllHitDice)`, `applyDamage(..., deathSavesPersist)`), which keeps
  them testable and independent of how the policy was found. That is a convention, not an enforced contract.

## CORE-006 and CNT: content

- Conformant: a category defined as data (a schema record) is created, edited, saved, reopened, exported and imported through the real window with no
  category-specific C++ or QML (the real-window test). Unknown members are preserved and are not executable (CNT-06, tests exist). Content carries
  no native code (CNT-03); no scripting layer exists.
- Partially conformant: the 12 built-in categories (`item`, `spell`, `feat`, `race`, `subrace`, `class`, `subclass`, `background`, `feature`,
  `monster`, `condition`, `spellList`) are compiled shapes with hand-written UI. This is the dual-path compatibility strategy, which the constitution
  accepts as a compatibility path while requiring migration: MIG-016.
- `genericDefinitions[]` is the carriage for new categories; the phone app drops it on its own re-export (GOV-12, MIG-021).

## CORE-007: state changes

- About 60 declarations in `core/rules/*.h` take a mutable `CharacterDocument&` and change it in place (`applyDamage`, `takeRest`, `levelUpClass`,
  `resolveChoice`, ...). There is no command, validation or transaction boundary around them.
- Undo was a snapshot stack in `ui/CharacterViewModel` (`recordMutation`), called from about 40 places. It now runs on `core/state/StateService` (MIG-017, steps 1 and 2); the 39 call sites still change the document themselves after asking for a snapshot, except Free Edit, which is the first operation run through the service (atomic: a refused or failing operation leaves the document untouched).
- Strength worth keeping: the engine functions are deterministic and take everything they need as arguments, so wrapping them in commands is a
  mechanical change and the parity fixtures protect it.

## CORE-008: versions

- A character names its ruleset (`rulesetId`) and its rule profile (`customRuleProfileId`). Nothing records which version of the ruleset, a pack or
  a module a character or campaign was built with.
- Rule profiles resolve **live**: editing a profile changes the policy applied to every character that names it, from then on
  (`core/rules/RuleProfiles.h`). ADR-001 decides this is correct: a profile is campaign configuration, not a version, and the product contract says
  settings changes apply going forward. ADR-001's two requirements are now met (MIG-022, 2026-10-29): each profile edit leaves a change record
  (`recordProfileEdit`, kept in the profile and shown in its editor), and a character whose profile is missing or for another game is told so on its
  sheet (`ruleProfileStatus`). The rules it is played under are still the book's in that case, as the phone app does; the difference is that it says so.

## Applicable GOV, MOD, RST and CNT rules

| Rule | Status | Notes |
|---|---|---|
| GOV-01 No rewrite for structure's sake | Conformant | No functionality was rewritten for structure. On 2026-11-16 files were moved, unchanged apart from their `#include` lines, so that a folder holds one layer (the path map is in `README.md`) |
| GOV-02 Migrations preserve behavior | Conformant so far | The parity fixtures and the full suites run on every change; they remain the gate |
| GOV-03 No gameplay only in QML/view models | Partially conformant | The duplicate formulas are gone, and so are the three gameplay decisions the first audit found in QML and the view model (MIG-009 to MIG-011). The audit cannot prove there are no others: MIG-020 |
| GOV-04 Modules do not bypass validation/transaction | N/A yet | No modules; CORE-007 is open |
| GOV-05 No hidden fallbacks that change gameplay | Partially conformant | The rule profile fallback is now disclosed (MIG-022). Other fallbacks have not been audited (MIG-020) |
| GOV-06 New rules declare inputs, outputs, configuration, failure | Partially conformant | True of the rules added in October 2026; older rules are Not audited |
| GOV-07 Modules have version contracts | N/A yet | |
| GOV-08 No duplicate mechanics | Partially conformant | The table above is closed, and identical copies are now caught by the check (see CORE-004); rules written twice in a different form cannot be ruled out |
| GOV-09 No unrestricted execution authority for content | Conformant | There is no scripting or native extension point; requirement predicates run only if registered |
| GOV-10 New engine functionality tested independently of a ruleset | Partially conformant | The kernel's tests use invented categories; the D&D engine's tests are D&D by nature |
| GOV-11 A rule is complete when its mode is verified | Partially conformant | See the house-rule table below |
| GOV-12 No silent lossy interchange | Partially conformant | The desktop now warns when an export carries custom categories (MIG-021). The phone app still drops them silently on import and re-export; that is the phone app's defect, tracked in `docs/phone/PHONE_APP_GENERIC_DEFINITIONS_RISK.md` |
| MOD-01 to MOD-08 | N/A yet | No module is physically extracted (CORE-005). MOD-08 (no fake generalization) is being respected by not extracting |
| RST-01 Explicit module selection | N/A yet | Follows CORE-005 |
| RST-02 Ruleset-owned policy | Partially conformant | `EffectiveRules` holds the policies and the catalog defaults; some defaults (Builder score range 3 to 20) are still in QML |
| RST-03 Ruleset-owned terminology | Partially conformant | The Builder's origin word, creation steps and wording, and every ruleset list in the interface now come from the ruleset's declaration (MIG-019), and a check forbids ruleset ids in QML. Other words remain in the interface (for example the homebrew editor's "Species" label and record kind names) |
| RST-04 No mandatory D&D structure | Conformant (2026-11-05) | An invented game with no levels, no hit points and custom resources runs through the state service, the validators and the reusable mechanics (`tests/test_acceptance_invented_game.cpp`, mutation-checked); the generic path was also shown with a Call of Cthulhu occupation |
| RST-05 Explicit compatibility | N/A yet | |
| RST-06 Version independence | Partially conformant | 2014 and 2024 coexist and have separate content; a cross-edition test now shows an item for one edition changes neither character nor the other's lists (`tests/test_acceptance_invented_game.cpp`); a full cross-edition regression sweep is still Not audited |
| RST-07 Explicit override contracts | Partially conformant | A campaign's changes go through the house-rule catalog (declared keys, validated); no provenance is recorded for them |
| RST-08 Full manual support | Partially conformant | Manual requirement predicates and `grimoire.manual_instruction` exist; manual disclosure of house rules is partial (below) |
| RST-09 Declarative creation | Partially conformant | See CORE-009 |
| UX-001 to UX-004 | Non-conformant | Authoring has one level. The generic form and the builders show every control; no Basic or Advanced split, and nothing records hidden values | MIG-026 |
| CMP-001 to CMP-003 | Non-conformant (contract written and tested) | The decision function and stored form exist (`PackagePermissions`, MIG-025) but no campaign flow consults them: installed content is still usable by any character, and `allowHomebrew` and `homebrewNeedsApproval` are shown as table rules and not enforced | MIG-025, then the campaign work |
| VIS-001 to VIS-003 | Partially conformant (monsters, 2026-11-06) | Live Play has per-combatant switches and a campaign default preset; the four monster-visibility settings and `dmFullStatVisibility` are saved and unused; no policy, no precedence, no hit event | MIG-027 |
| VER-001 to VER-002 | Partially conformant | Operations have identifiers and revisions; a lock is kept in each newly kept character; definitions are stored by hash and a pinned character resolves to the exact recorded revisions; an automatic step the pinned operation revisions cannot run is refused at the state service, the sheet stays viewable and playable by hand, and every operation at every runnable revision has a behavior fingerprint (MIG-018 steps 1 to 4). The automatic operations that read content whose pinned revision is not kept, is damaged or is not named by the lock are refused (and only those), with a diagnostic; the installed version is shown for inspection and marked. Not yet: a character that is not pinned or pinned before definitions were named is only reported, content kinds not pinned (conditions, monsters, spell lists, beast forms) are not gated, archives do not travel with a character, there is no upgrade flow, and a campaign has no lock | MIG-018 steps 5 and 6 and the remaining work listed in the plan |
| CNT-01 to CNT-08 | See CORE-006 | CNT-07 (source tracking): records carry provenance in packs; consistency across the 12 built-in categories is Not audited |

## House-rule completion (GOV-11, constitution section 12)

Applies the mode-and-state model to every setting in the house-rule catalog.

| Setting | Intended mode | State | Gap |
|---|---|---|---|
| hit point mode, minimum half die, bonus feat every level | Automatic | Verified | |
| ability score cap | Automatic | Verified | The Builder's Manual score method still allows 3 to 20, ignoring it |
| `asiMode`, `featsEnabled`, `featAtCreation` | Automatic | Verified | The Builder's offer only; core still accepts a feat added by call |
| point-buy budget, minimum, maximum | Automatic | Verified | The Builder asks core |
| `skillOverlapMode` | Assisted | Verified | |
| `fullHitDiceOnLongRest` | Automatic | Verified | |
| `deathSavesPersist` | Automatic | Verified | Damage, healing and regeneration agree |
| `lockPlayerFreeEdit` | Automatic | Verified | Enforced in core, in `applyFreeEdit` / `cancelFreeEdit` (MIG-010) |
| `largeCreatureWeaponDice` | Assisted | Verified | Dice are shown doubled; the table rolls |
| `flankingMode`, `shortRestMinutes`, `longRestHours` | ManualDisclosed | Verified | |
| `monsterHpDisplay`, `bloodiedThreshold`, `revealMonsterAc` | Automatic (Live Play) | Verified (2026-11-06) | Read from the linked campaign by the room's bridge (MIG-027); percent is sent as bloodied-or-not; "after a hit" waits for the DM's own reveal |
| `dmFullStatVisibility` | Automatic (Live Play) | Resolved | No consumer yet (MIG-027) |
| `allowHomebrew`, `homebrewNeedsApproval` | Not decided | Resolved | The intended mode needs the campaign design first (MIG-023) |
| `critMaxPlusRoll` and four table reminders | ManualDisclosed | Verified | Shown on the sheet as "Table rule: ..." (MIG-023) |

## The automated checks themselves

`tools/architecture/` holds the layer map, the checker, a baseline of the known violations (each tied to a migration task) and the checker's own tests
(34 cases). `ctest` runs `architecture_check` (fails on new debt, and on a baseline entry that no longer occurs) and `architecture_check_tests`.
`check.py --strict` ignores the baseline and is the conformance gate: it must report zero violations. At the time of this audit it reported 9; it now reports none. That is the state of the measured checks only: the architecture is not implemented (see the plan's conformance suite).

What the checks cannot see, and which therefore need behavior tests or review rather than a scan: duplicated rules written in a different form
(MIG-005 to MIG-008 list the known ones), mutation outside a transaction (CORE-007), missing version pins, and whether a manual rule is disclosed.
