# Revision pinning: what is built, how it behaves, what is not

MIG-018 steps 1 to 4 (ADR-005; CORE-008, VER-001 to VER-003). Written 2026-10-29. The constitution (v1.0) is unchanged; this document describes the
implementation and its limits. Step 5 (the upgrade flow, `Review…` on the sheet) and step 6 (the campaign's ruleset lock, `core/live/Campaign`) are built, with the limits in the plan.

## The idea in one paragraph

A character keeps a **lock** (`pins` in the character file) naming what it was resolved with: the ruleset and its revision, the version of each pack that
serves it, the **exact revision of every definition it uses** (a hash of the definition's text), and the revision of every executable operation. The text
of each pinned revision is kept in an **immutable, content-addressed store**. Opening a pinned character resolves its content against those revisions, not
against whatever is installed now, and the state service refuses an automatic step whose operation revision this build can no longer run. Nothing is
upgraded, and no lock is rewritten, unless the person decides.

## Parts

| Part | Where | Layer |
| --- | --- | --- |
| Revision store (interface, memory implementation, verified read) | `core/state/RevisionStore` | L1, game-independent |
| Lock with `definitions`, operation registry (`automatic` flag), `compareLock`, `checkOperations` | `core/state/DependencyLock` | L1 |
| The execution gate and the finalizer hook | `core/state/StateService` (`setGate`, `addFinalizer`, `run(..., operations)`) | L1 |
| Which definitions a D&D character depends on, the lock builder, resolution, lock extension | `core/rules/DefinitionRevisions`, `core/rules/DependencyLockRules` | L3 |
| Laying a pinned record over a catalog | `ItemCatalog::pinRecord` | content |
| The 27 operations and their revisions | `core/ruleset/dnd5e/Dnd5eOperations` | ruleset |
| The durable store (SQLite table `definition_revisions`, in the character database) | `core/storage/CharacterStore` | application |
| Resolution for an open character (cached), used by the sheet, the campaign and the encounter | `ui/ContentService::resolveFor` | application |
| Which operations each step runs | `ui/CharacterViewModel.cpp` (the `{"dnd5e...."}` lists), checked against the registry by `tools/architecture/check.py` (`operation-id`) | application |

## Content: how it behaves

**Which definitions.** The ones the character names (species, subrace, each class and subclass, background, spells, carried or worn items, feats it took)
and, transitively, those they name (a class's starting equipment, a subrace's parent). Kinds that are not pinned: conditions, monsters, spell lists, beast
forms, standalone features (the catalog cannot place a pinned record of those; they are resolved as installed).

**The hash.** SHA-256 of the definition's canonical JSON (the same text the pack format hashes), written `sha256:` and 64 lowercase hex characters. The same
algorithm the first version of pinning used for the person's own records, so those older locks read as definitions.

**When pinned.** When a character is kept (created, or committed from the Builder) and when the person chooses "pin to installed" (an undoable step). Both
keep the text of every revision they name. A content step on a pinned character (adding an item, taking a spell or feat) names the new definitions in the
same step and keeps them; it adds only what the lock lacks and never changes a revision the lock already names. A character that is not pinned is never
pinned by this. A lock written before definitions were named (no `definitions` member) is not completed behind the person's back.

**Resolving.** If every pinned definition is what is installed, the character is resolved with the installed catalog itself (nothing is copied). If any
differs, a private copy of the catalog is made with the kept revisions laid over it (a record the catalog no longer has, such as a deleted homebrew item, is
put back). The installed catalog and the library are never touched. The result is kept until the installed content or the character's lock changes.

**The three cases the task asked to define:**

| Case | Behavior |
| --- | --- |
| Revision not kept (never stored, or lost) | **Unavailable.** Reported on the sheet ("Unavailable pinned content: item:x (expected sha256:...)") and in the notice. The installed version, where there is one, is shown for inspection only and is marked as not the pinned one. The automatic steps that read the definition are refused (see the content gate below); everything else goes on. |
| Invalid hash (malformed key, stored text does not match its hash, text not readable) | The revision is **refused, never used or handed out**; unavailable in the same way, with its own reason ("damaged"). The store checks the hash on every read; the database also refuses updates and deletes, so damage can come only from outside the application. |
| Incomplete lock (a definition the character uses is not in the lock) | Reported as not pinned, and the steps that read it are refused until the person pins (pin to installed), because nothing exact was recorded to hold it to. A lock that names no definitions at all (one from before they were named) is a legacy lock and does not gate content: it is reported once, as before. |

## The content gate (MIG-018 step 4, second half)

Approved rule: **block automation that depends on unavailable pinned content; do not block the character.** The completion criterion is that no automatic
gameplay operation silently uses installed content as a substitute for a missing pinned revision.

How it decides (`checkOperations` in the kernel, `checkOperationsFor` and `contentProbeFor` in `core/rules/DefinitionRevisions`):

1. Each registered operation declares the kinds of content it **reads** (`OperationInfo::reads`, set once per operation in `Dnd5eOperations.cpp`). A read
   may be narrowed: `item.equipped` (what is worn), `item.carried` (everything carried and worn). An operation that reads nothing (a formula, healing,
   temporary hit points, spell slots, conditions, free edit) is never held back by content.
2. The roots are the definitions the character names of those kinds (from its own file; a definition that is gone is still named).
3. From each root the check follows **what the content names** (a class names the spells it grants; a subrace names its parent), using the pinned text:
   the kept revision, or the installed one when it is the pinned one. It follows only to kinds the operation reads **without** a qualifier, so a sword a
   class once started with does not hold back a long rest, and a spell only matters to the operations that read spells. A reference cycle is harmless.
4. For each definition reached, the lock must name a revision and that revision must be had exactly. Not kept, damaged, or not named by the lock (while
   something installed would be used) refuses the operation. A reference to something that exists nowhere has nothing to substitute and is not a block.
   What a definition that cannot be read would have named is unknown, so it is reported alone and nothing is guessed about its dependencies.
5. Only the operation that reads the definition is refused. The diagnostic names the operation, the definition, the expected revision (shortened) and the
   reason, says that nothing was changed and the pins were left alone, that the installed version can be looked at but is never used in its place, and that
   the sheet can still be viewed and the change made by hand.

Where it applies: every step through `StateService::run` (the same gate as the operation revisions), and the combatant made from a party member who joins an
encounter (`ContentService::checkOperationsFor`, operation `dnd5e.derived_stats`), since that is computed automatically too.

| Operation group | Reads |
| --- | --- |
| derived statistics, damage modifiers, damage, beast-form damage | species, subrace, class, subclass, background, feats, **worn** items |
| rests, dawn and turn recharge, ability score improvement | species, subrace, class, subclass, background, feats |
| level up, choices, spell access | the above and spells |
| equipping, attunement, loadouts | the feature sources and **every item carried** |
| weapon mastery | species, class, subclass, feats, carried items |
| beast form, companion | class, subclass, feats (and species for the beast form) |
| background swap | background, feats |
| formulas, healing, temporary hit points, death saves, spell slots, conditions, point buy, free edit, creation | nothing |

The table is coarse on purpose and errs on the side of refusing: a rest recomputes derived values, but it is not held back by a worn item (the person asked
that a missing weapon not stop a long rest), so an item that gives a hit point bonus is not checked by a rest. Narrow a row by editing it; the tests name
each case.

## Operations: how the gate behaves

`StateService::run` takes the ids of the automatic operations a step runs. Before it runs the step it asks the gate (installed by the application) and, if the
gate says no, the operation is not run, nothing is recorded, and the document is exactly as it was. The gate (`checkOperations`):

| Situation | Result |
| --- | --- |
| Character pinned to the operation's current revision | runs |
| Pinned to an older revision this build still runs (`available`) | runs (as that revision) |
| Pinned to a revision this build cannot run (newer than this build, or dropped) | **refused** with a message naming the operation and revision, saying nothing was changed, the lock was left alone, and that the sheet can still be viewed and the change made by hand |
| Not pinned (a character from before pinning, or from the phone app) | runs the current revision |
| The lock does not mention the operation (added after the character was pinned) | runs the current revision |
| An operation done by hand (`automatic` false: `dnd5e.free_edit`) | never refused |
| A step that names no operation (typing a note, a coin, adding or removing an item, saving a loadout) | manual; never checked |
| An operation id this build does not know | refused (a mistake in the build, not run on a guess); `check.py` fails the build on such an id in the interface layer |

The mapping from each step to its operations is in `ui/CharacterViewModel.cpp` (for example a level up names `level_up`, `hit_point_gain` and
`proficiency_bonus`). All 27 registered operations are revision 1 and available at 1, so today the only way to meet a refusal is a lock written by another
build. The registry already supports several runnable revisions per operation (`available`); running the right *implementation* for an older revision
needs one implementation per revision, which does not exist yet because nothing has been revised.

## Verification of the 27 operations

`tests/test_operation_verification_dnd5e.cpp`: each operation has a **probe** that runs it on fixed characters (the SRD packs and the parity fixtures) and
fingerprints what it did. A probe also requires that its operation really acted. The tests fail when:

- a registered operation, **or any revision it can run**, has no probe (a revision is not verified by having a name and a number);
- a probe has no row, or a row names an operation that is not registered;
- an operation's behavior changes (the fingerprint differs): raise the revision, keep the old one only if it can still be run, and renew the fingerprint on
  purpose;
- a probe is not repeatable, or two operations have the same fingerprint (a probe that shows nothing of its own).

The six fingerprints recorded in steps 1 and 2 are unchanged; the other 21 were recorded 2026-10-29 as the revision-1 baseline.

## Tests

Kernel (invented game): `tests/test_revision_store.cpp`. D&D: `tests/test_pinned_content_dnd5e.cpp`, `tests/test_pinning_dnd5e.cpp`,
`tests/test_operation_verification_dnd5e.cpp`; storage in `tests/test_character_store.cpp`. View model and real window: `ui/tests/test_character_vm.cpp`,
`ui/tests/test_choice_dialog_ui.cpp`. Guards were checked by mutation (13 core, 3 view model): the gate not asked, any revision treated as runnable, the
hash not verified, pinned records not laid over, a class not replaced, no immutability triggers, the lock not extended, a missing revision treated as found,
unpinned definitions never reported, a probe row dropped, free edit gated, the finalizer not run, older fingerprints ignored; and in the view model the gate
returning nothing, the pinned resolution ignored, nothing laid over. Every one failed a test.

## Limits (not hidden)

1. **The sheet still computes from the installed version for display.** When a pinned definition cannot be had, the sheet, the bag and the derived numbers
   shown are worked out with the installed version (marked "pinned version unavailable" in the bag, listed under "Unavailable pinned content"), so the person
   can look at the character. No automatic step uses it: the steps that read it are refused. A display recomputation is not a step; it changes nothing.
   Operations that read no definition (healing, temporary hit points, spell slots) and manual play are unaffected.
2. **Older operation revisions run the current implementation.** A character pinned to a revision the build still lists as available runs the only
   implementation there is. True multi-revision execution needs an implementation per revision; the registry and the gate are ready for it.
3. **Archived revisions are those someone is pinned to.** Updating content does not archive every old revision: an old revision survives if a character
   was pinned to it (or pinned to it before the update). A character pinned before this change has no archive of what it used, so if that content changed
   since, it is reported as not kept; "pin to installed" starts its archive. (The library separately keeps the history of overwritten homebrew.)
4. **Revisions are never deleted** (the database refuses): the store grows with the content characters were pinned to; there is no collection of
   revisions no character uses.
5. **A character on another computer** does not carry the archive: the lock travels with the character file, the revisions stay in the local database.
   Exporting a character with its pinned revisions is not built; importing a pinned character elsewhere reports its revisions as not kept.
6. **Party and encounter views** resolve pinned characters the same way; the DM tool and live play paths that do not go through
   `ContentService::resolveFor` use the installed catalog.
7. **Kinds not pinned**: conditions, monsters, spell lists, beast forms, standalone features, and the contents of campaign packages.
8. The sheet shows the first difference and "(and N more)"; there is no list of all of them yet.
9. Free edit is deliberately never refused, including for a character whose automatic operations are unavailable.
