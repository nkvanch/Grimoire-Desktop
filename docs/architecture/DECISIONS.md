# Architecture decisions

Decisions about how [`ARCHITECTURE_CONSTITUTION_v1.0.md`](ARCHITECTURE_CONSTITUTION_v1.0.md) is carried out. They are separate from the product
decisions (`DR-nnn`) in [`../compliance/DECISIONS.md`](../compliance/DECISIONS.md), which stay there. An architecture decision never relaxes a
requirement: it fixes how a requirement is read where it meets another rule, or chooses between ways of meeting it. A decision that would change
the text of a requirement is proposed to the author first and recorded here only once taken.

| Id | Decision | Status |
|---|---|---|
| [ADR-015](#adr-015) | A hard stop in the rules can be overruled by the person, through one mechanic | decided 2026-11-03 |
| [ADR-014](#adr-014) | A second class needs the SRD's abilities when a level is taken; creation tells, and hit points can be recalculated on request | decided 2026-11-03 |
| [ADR-013](#adr-013) | Prepared spells are counted against an allowance that is told, not enforced | decided 2026-11-03 |
| [ADR-012](#adr-012) | New characters begin with no placeholder hit points, and one made so is offered the correction | decided 2026-11-02 |
| [ADR-011](#adr-011) | The missing 5.1 spell choices are filled by a ruleset table until the packs are corrected | decided 2026-11-02 |
| [ADR-001](#adr-001) | Version pinning covers definitions; house-rule policy stays live and goes forward | decided 2026-10-29 |
| [ADR-002](#adr-002) | The single mutation path is a state service, not a command framework | decided 2026-10-29 |
| [ADR-003](#adr-003) | The early typed-entity prototype is kept, documented and isolated from the kernel | decided 2026-10-29 |
| [ADR-004](#adr-004) | Architecture decisions have their own series | decided 2026-10-29 |
| [ADR-005](#adr-005) | Pinning is immutable revisions, including the revision of engine behavior | decided 2026-10-29 |
| [ADR-006](#adr-006) | Visibility is a policy with campaign defaults and live overrides, separate from access | decided 2026-10-29 (designed now, built in the campaign phase) |
| [ADR-007](#adr-007) | Campaign content access is by package permission, not by an official/homebrew switch | decided 2026-10-29 (designed now) |
| [ADR-008](#adr-008) | Authoring has Basic, Advanced and Expert views over one data model | decided 2026-10-29 |
| [ADR-009](#adr-009) | State validation has two boundaries: kernel invariants and ruleset validators | decided 2026-10-29 |
| [ADR-010](#adr-010) | Additions to the v1.0 requirements (UX, CMP, VIS, VER) | decided 2026-10-29, in the text as section 11a |

Each decision was put to the author with its evidence and the alternatives; the choice recorded is the author's.

## ADR-001

**Version pinning covers definitions; house-rule policy stays live and goes forward**

| | |
|---|---|
| Governs | CORE-008, Law H, RST-07, GOV-05 |
| Product rules involved | LIFE-004 (what a character took is not changed silently), the avoid-list entry "automatic retroactive character migration", and the contract's rule that a DM may update settings mid-play and "new operations use the new setting without silent retroactive changes" |
| Evidence | Rule profiles are stored per device and a character names one by id (`customRuleProfileId`); resolution is live by design, so editing a profile changes the policy applied to every character that names it from then on (`core/rules/RuleProfiles.h`). The phone app does the same and embeds the profile in a portable character export. A deleted or incompatible profile falls back to default rules without telling the person. The constitution's own ownership matrix calls campaign house-rule values "campaign configuration of L3 policies", not versions. |
| Question | Does CORE-008 ("ruleset and module versions are explicit and campaign-pinned") require a character to pin one revision of a house-rule profile? |
| Options | **A.** Policy stays live; pinning applies to definitions. **B.** Profiles have revisions; a character pins one and updates by an explicit step. |
| Decision | **A.** CORE-008 and Law H govern the versions of the things that define behavior: the ruleset, the schemas, the content a character took and, once they exist, modules. Those are pinned and upgraded only by an explicit, validated step. A house-rule profile is campaign configuration (RST-07), not a version: its values apply to new operations from the moment they change and never rewrite what was already resolved. |
| What this requires | (1) Every change to a profile leaves a change record (who, when, what changed): the provenance RST-07 asks for. (2) A character whose profile is missing, deleted or incompatible is told so, plainly; the silent fallback ends (GOV-05; MIG-022). (3) A profile's values are validated against the declared house-rule keys on save (already so). (4) When the pinning work starts (MIG-018) it covers the ruleset identity and revision, the schema versions and the content versions a character took; it does not pin profile values. |
| Not decided here | What a ruleset revision is, and how an engine behavior change is gated for existing characters. That is the substance of MIG-018 and gets its own decision when the first such change is proposed. |
| Effect on the plan | MIG-018 is re-scoped to definitions. MIG-022 gains the change record. The open question about live profiles is closed. |
| Status | decided (2026-10-29) |

## ADR-002

**The single mutation path is a state service, not a command framework**

| | |
|---|---|
| Governs | CORE-007, Law C, GOV-04 |
| Product rules involved | ARCH-002 (one authoritative mutation path through the application state layer, which coordinates validation, persistence, history and undo), ARCH-016 and DR-010 (a persistent timeline is permitted; it is not the authoritative state; replay is not required), ARCH-018, the avoid-list entry "universal command/event-sourcing framework", LIFE-002 (atomic), LIFE-003 (a way back through the same authoritative path) |
| Evidence | About 60 declarations in `core/rules` take a mutable `CharacterDocument&`; the view model calls them directly and takes an undo snapshot of the whole serialized document first (`recordMutation`, 50 deep); the timeline (label, time, category) is a table in the SQLite store, outside the character file; `simulate()` already runs an operation on a copy and returns before and after rows; Live Play already has a typed change list (`applyRequestedChanges`). |
| Question | Law C's flow is `Command → Validation → Rule Resolution → Evaluation → Transaction → State Update`. Read literally and universally, "Command" is the framework the contract says to avoid. How is Law C met? |
| Options | **A.** A state service. **B.** Typed command objects per operation, recorded in the timeline. |
| Decision | **A.** "Command" means a named, typed operation requested of the state service, not a serialized command, a message bus or an event log. The service runs an operation on a working copy of the document, validates the result, and commits atomically or leaves the document as it was (LIFE-002). It records history as an undo snapshot plus a change summary (the diff `simulate()` already computes) in the store's timeline. Nothing is replayed, and state is authoritative (DR-010). The portable character file is unchanged. Operations remain the existing functions, wrapped one at a time. |
| What this requires | (1) The view models and QML hold no mutable path to a document except through the service; the architecture check gains a rule for it when the first operations are wrapped. (2) Undo and the timeline move behind the service. (3) The timeline row gains a detail column for the change summary, stored beside the label (the store, not the character file, so the phone app's format is untouched). (4) Provenance for a value is read from recorded grants and the timeline, as Law E allows; nothing stores intermediate values permanently. |
| Rejected | Event sourcing, replay, or a generic command bus: excluded by ARCH-016, ARCH-018, DR-010 and the avoid-list. |
| Effect on the plan | MIG-017 is designed on this basis. The open question about transactions and the portable file is closed. |
| Status | decided (2026-10-29) |

## ADR-003

**The early typed-entity prototype is kept, documented and isolated from the kernel**

| | |
|---|---|
| Governs | CORE-001, CORE-003, CORE-004, Law E |
| Evidence | `core/model/*`, `core/content/ContentRegistry.*`, `core/content/ProofSliceContent.*` and `core/rules/Abilities.*`, `DerivedStats.*`, `EffectResolver.*` form a typed-entity model from the project's first commit (2026-10-12), about 810 lines with the console demo (`app/main.cpp`) and two tests (`test_derived_stats`, `test_second_wind`). Nothing in the shipped application or the real engine includes any of it. Its "resolved value with its contributions" shape resembles Law E provenance. It duplicates some ability and effect logic that the real engine owns. |
| Options | Delete it; keep it as it is, documented; keep it until its idea is used. |
| Decision | Keep it, documented and isolated. It is not part of the kernel and not part of the engine. A source file may include a prototype file only if it is itself part of the prototype, the demo, or a test. The layer map gives the prototype its own classification and the architecture check enforces the isolation. Its README states what it is and that it must not be extended or depended on. |
| Why not delete | The author chose to keep it. It costs a README and one check, and the Law E idea stays available. |
| What this requires | Revisit when Law E provenance work starts: either the idea is migrated into the engine and the prototype deleted, or the prototype is deleted. It is not extended in the meantime. |
| Effect on the plan | MIG-013 becomes "isolate the prototype" and is done with this decision. The prototype no longer counts toward the kernel in the audit. |
| Status | decided (2026-10-29) |

## ADR-004

**Architecture decisions have their own series**

| | |
|---|---|
| Governs | The constitution's rule that architectural evolution needs an explicit decision record |
| Evidence | `docs/compliance/DECISIONS.md` holds product decisions as `DR-001` to `DR-020`, each tied to contract rules and registry rows. |
| Options | Continue the DR series; start a separate ADR series. |
| Decision | A separate series, `ADR-001` onward, in this file. Product decisions stay in `docs/compliance/DECISIONS.md`. An ADR cites the product rules it must be consistent with, as the entries above do. |
| Effect on the plan | The numbering question is closed. The names ADR-015 to ADR-018 that appeared in the withdrawn v1.1 draft are not used. |
| Status | decided (2026-10-29) |

## ADR-005

**Pinning is immutable revisions, including the revision of engine behavior**

| | |
|---|---|
| Governs | CORE-008, Law H, LIFE-004 |
| Builds on | ADR-001 (what is pinned: definitions, not house-rule values) |
| Decision | Characters and campaigns keep the exact ruleset, schema, module behavior and content revisions needed to interpret them. A new version of anything creates a new immutable revision; a revision that something still references is never overwritten. A standalone character has its own dependency lock; a campaign has an authoritative ruleset lock that its characters must be compatible with. Referenced content is resolved against its pinned revision. House-rule values stay live for future operations (ADR-001). An unavailable pinned dependency does not stop a character being viewed, but the automation that depends on it never silently uses a replacement. An upgrade has a preview, an approval, validation and a way back. |
| Engine behavior is versioned too | If Grimoire changes how an operation works (the example: Wild Shape damage), the character's data and packs are unchanged but the outcome could change. Executable operations therefore get stable semantic identifiers and revisions (for example `dnd5e.wild_shape_damage` at revision 2, `dnd5e.ability_modifier` at revision 1), and a lock records the revision a character was last resolved with. The storage form can be tuned later; the requirement is that the application can tell behavior revisions apart. |
| What is not promised | That every historical implementation stays installed forever. If a required behavior revision is unavailable, the affected automation is unavailable until a compatible implementation or an explicit migration exists. |
| Replaces | The earlier recommendation of a metadata-only pin that reports a mismatch and applies the new version. Reporting alone is not enough: a pin must resolve to what it names or say that it cannot. |
| Effect on the plan | MIG-018 is built incrementally (see the plan): operation identifiers first, then the lock on a character, then immutable content storage, then the upgrade flow. |
| Status | decided (2026-10-29) |
| Amended 2026-11-25 | **A campaign's rules version is a notice, not a lock** (the person's decision, for both apps). The campaign still records the ruleset it plays and that ruleset's revision, but a character of another ruleset may join the party; the party, the add list and the character's campaign list say so ("Another rules version: the campaign plays …, this character …", `campaignRulesetNotice`), and in live play a player's character report carries its `rulesetId` so the DM's screen lists such a character under "Needs attention". A character's own dependency lock is unchanged. |
| Amended 2026-11-25 (2) | **Every character plays by the corrected rules** (the person's decision 1, for both apps). A kept character pinned to older revisions of the engine's operations is moved to the current ones: when the sheet opens the store (every kept character), and when one is opened from a file or restored from a backup (`moveToCurrentOperations`; the phone's `withCurrentOperations`). Only operation revisions move, and only upward; the content a character was made with stays pinned and still changes only through the reviewed upgrade. The time a character was last changed is not touched. The ability cap is not frozen at creation: it is read from the character's house rules each time, so a character whose rules are made uncapped, or whose cap is raised, can improve past the cap it was made with; nothing is given back. |

## ADR-006

**Visibility is a policy with campaign defaults and live overrides, separate from access**

| | |
|---|---|
| Governs | RST-02, RST-07, GOV-05, Law H |
| Builds on | Live Play's per-combatant visibility switches (name, HP state, exact HP, AC, conditions) and its campaign default preset |
| Decision | The four monster-visibility settings and the DM's character visibility become one reusable visibility policy. **Monster HP shown to players:** hidden, bloodied state only, percentage, or exact. **Bloodied threshold:** a percentage of maximum hit points (presets 25, 33, 50, 75 or a custom value) or an absolute remaining-hit-point value; bloodied is true at or below it, and what "bloodied" means stays the ruleset's to define. The percentage display has its own presentation and rounding rules; the existing exact-hit-point switch cannot stand for it. **Monster AC:** never reveal automatically, reveal after an attack has hit the monster, or always visible. "After a hit" needs a recorded event that an attack hit that monster; it is not the same thing as the monster having hit someone. **Manual control:** the GM can reveal or conceal a single value during play whatever the default says (a campaign hides monster hit points, the GM shows one boss's exact hit points). **State and display are distinct:** the monster's underlying state, a state the GM declared by hand (a bloodied monster when no automatic calculation exists), and what players may see are three things, and the interface says when a declaration overrides a calculation. **Precedence:** ruleset policy, then campaign default, then per-combatant override, then live GM action; a more specific display setting wins over a default, and none of them can expose data to someone not authorized to have it. |
| DM view of characters | The boolean `dmFullStatVisibility` becomes a visibility profile: which character fields the DM sees by default, with the old switch kept as presets (show all, basic, hide optional). The groups are declared by the ruleset's character-sheet schema (identity, statistics, personal, progression for D&D) and are not hardcoded. The preference for what the DM's screen shows is separate from the permission to fetch the data: hiding a field in the interface does not secure it, and enforcement belongs to the session authority. |
| Timing | The specification is recorded now. Nothing is built until campaign work starts; this is not part of the character builder. |
| Status | decided (2026-10-29) |

## ADR-007

**Campaign content access is by package permission, not by an official/homebrew switch**

| | |
|---|---|
| Governs | RST-05, RST-07, CNT-07, GOV-05 |
| Decision | `allowHomebrew` and `homebrewNeedsApproval` are replaced in the long run by package-level campaign policies. A package carries its owner, version, content categories and dependencies; "official" or "homebrew" is provenance, not the access control. **Modes:** allow all compatible; allowlist; blocklist; approval required (players request, the DM approves); core only. Required packages cannot be disabled. Dependencies and versions are validated before a package is enabled. **Three states:** installed, then campaign-permitted, then selected or approved for a character. Installing a package never authorizes it in a campaign. A player's request records the package, its version and its approval status. A definition keeps its package provenance. Disabling a package never silently deletes characters, spells, items or past grants that reference it, and the policy for previously approved content when a package is later disabled must be defined. A definition-level exception can come later. |
| Relationship with ADR-005 | Pinning says which revision a character uses; permissions say whether it may use it in this campaign. Neither replaces the other. |
| Until it is built | `allowHomebrew` and `homebrewNeedsApproval` are shown on the sheet as table rules and recorded as not enforced. |
| Status | decided (2026-10-29), contracts to be written before the campaign phase |

## ADR-008

**Authoring has Basic, Advanced and Expert views over one data model**

| | |
|---|---|
| Governs | CNT-01 to CNT-08, RST-09 |
| Decision | Grimoire serves casual players and creators of whole systems with progressive disclosure, not two systems. **Basic** (default): guided questions, defaults from the ruleset, simple selections, little jargon. **Advanced:** detailed choices, custom calculations, prerequisites, visibility conditions, resource behavior, approval policies and dependencies, without code. **Expert:** structured schema and JSON editing, exact references, operation configuration, dependency inspection, migration diagnostics, and sandboxed scripting later. All three read and write the same definition and pass the same validation. |
| Rules | (1) Switching from Advanced to Basic never deletes or resets advanced values; hidden controls keep their data and an indicator says hidden settings are active. (2) Basic never falsely simplifies a mechanic that needs Advanced to stay valid: it explains instead of overwriting with defaults. (3) Advanced and Expert do not bypass ruleset validation or campaign permissions; exceeding a limit (for example a maximum ability score) needs a ruleset-supported override or an authorized GM decision, not a mode switch. (4) The levels apply differently by area: character creation (more of what the ruleset allows), homebrew (deepest controls, same engine for a simple sword and an expert one), campaigns (package permissions, visibility, approval, mostly the GM's), Live Play, and the sheet layout. |
| How it starts | Grouping a generic form into Basic and Advanced can be added to the existing generic form at any time, provided the data contracts underneath do not change. |
| Status | decided (2026-10-29) |

## ADR-009

**State validation has two boundaries: kernel invariants and ruleset validators**

| | |
|---|---|
| Governs | CORE-007, Law C, GOV-04 |
| Builds on | ADR-002 (the state service is atomic, but atomic is not valid) |
| Decision | **Kernel state validation** checks what is true of any document: it is structurally valid, references resolve, revision requirements are met, and other universal invariants hold. **Ruleset state validation** checks the gameplay constraints of the ruleset in force. The kernel does not forbid, for example, negative hit points, because another game may use them; a ruleset resource policy decides. The state service takes both as validators and runs them on the result of every step. |
| Priority | Critical, and ahead of adding more automated operations. Today the validator only checks that a result reads back as a document. |
| Status | decided (2026-10-29) |

## ADR-010

**Additions to the v1.0 requirements (UX, CMP, VIS, VER)**

These follow from ADR-005 to ADR-008. They add requirements, so they were put to the author, who confirmed them (2026-10-29). They are in the constitution as section 11a, as amendments to v1.0 and not as a new version.

| Id | Requirement |
|---|---|
| UX-001 | Authoring interfaces use progressive disclosure of complexity. |
| UX-002 | Basic, Advanced and Expert views operate on the same definition and validation system. |
| UX-003 | Hiding advanced controls never erases or resets their saved values. |
| UX-004 | Expert controls do not bypass ruleset validation or campaign permissions. |
| CMP-001 | Installing a package never authorizes its use in a campaign. |
| CMP-002 | Campaigns support package-level permission policies and explicit approvals. |
| CMP-003 | Existing characters are preserved when campaign package permissions change. |
| VIS-001 | Visibility defaults and live GM overrides are separate, auditable policies. |
| VIS-002 | Display visibility and data-access authorization are enforced independently. |
| VIS-003 | Visibility policies can reference ruleset-defined fields, not only built-in D&D attributes. |
| VER-001 | A revision pin resolves to the specified behavior or content, or reports that execution is unavailable. |
| VER-002 | Content and behavior upgrades never silently replace pinned revisions. |

Status: decided (2026-10-29). Added to `ARCHITECTURE_CONSTITUTION_v1.0.md` section 11a, with four acceptance scenarios in section 12a.

## ADR-011

**The SRD 5.1 spell choices the pack leaves out are filled in by a small ruleset table, until the packs are corrected**

| | |
|---|---|
| Governs | CNT (content is data), CORE-008 and ADR-005 (revision pinning), the parity target |
| Evidence | The shipped SRD 5.1 pack gives a cleric and a druid no cantrip choice at any level, a wizard none at the fourth and tenth level, and a warlock no new spell known at levels 11, 13, 15 and 17 (a level 20 warlock ends with 11 spells known, not 15). The 5.2.1 pack matches its class tables at every level. The packs are made, from the phone app's content, and signed by `release/keys/pack-signing.key` in the phone repository; the desktop application skips any bundled pack that fails verification, so a corrected record cannot be written here without the signing step. The phone app has the same gaps and covers only the first level, with a constant of its own (`SPELLS_AT_L1`). |
| Decision | **Both.** A table of the 2014 SRD class spell progression sits in the ruleset (`core/ruleset/dnd5e/SpellProgression`) and queues a spell choice at a class level only when the class record has no spell choice of that kind at that level (judged on the class's own entry, not a subclass's). A record is never overridden, so a corrected pack takes over with nothing to remove. The exact gaps are listed for the phone repository (`docs/phone/PHONE_APP_SRD_SPELL_CHOICE_GAPS.md`), to be fixed there and re-signed. |
| Why it is allowed | It is the one place class data sits in code. It is held to the narrowest reading: it adds only what the SRD table states, never changes what a record says, and is tested against the table at every level of every caster, in both rulesets, from a copy of the tables written apart from the rule. |
| Pinning | The behavior is revision 2 of `dnd5e.level_up` and `dnd5e.character_creation`. Revision 1 is still run, for a character pinned to it, with the fill switched off (`LevelRules::fillSrdSpellGaps`, chosen from the character's pin by `levelRulesFor`), so a pinned character is not changed under it and is not locked out of levelling. Each revision has its own verification row. |
| Parity | The two comparisons with the phone app's own output run with the fill off, since the phone has the gap. |
| Removal | When the pack carries these choices, delete the table and the switch, and retire revision 1 through the upgrade flow (MIG-018 step 5). |
| Status | decided (2026-11-02) |

## ADR-012

**New characters begin with no placeholder hit points, and a character made so is offered the correction**

| | |
|---|---|
| Governs | the parity target, ADR-005 (revision pinning), CHAR-INTEGRITY |
| Evidence | `createCharacter` begins from `hp: {current: 10, maximum: 10}` and adds each level to it, here and in the phone app (`src/content/provider/createCharacter.ts`; its recorded creation fixtures have a level 1 fighter with Constitution 14 at 22 hit points, not 12). The sheet shows `resources.hp.maximum` as it is, so every character made in either app has ten hit points too many. Found by the creation matrix test (every class at levels 1, 5, 11 and 20), which checks the hit points against the class tables. |
| Decision | **Fix it here, and offer the correction to characters already made.** A new character begins from nothing (`LevelRules::startingHitPoints`, 0). A character made so is found only when its maximum, less any bonus an effect gives, is exactly what its classes' levels give at its present Constitution plus ten; the sheet says so once, and the person takes the ten off or keeps them (each an Undo-able step; either settles it for good with `hpPlaceholderReviewed`). A table that rolls, a maximum that differs for any other reason, and a Constitution raised by a feature after the hit points were counted are never claimed, so a character is never wrongly lowered; it can be corrected by hand. |
| Pinning | Revision 3 of `dnd5e.character_creation`. Revisions 1 and 2 are still run with the placeholder of 10, for what was made so and for the two comparisons with the phone app's own output, which run with `startingHitPoints = 10`. Each revision has its own verification row. |
| Upstream | The phone app has the same fault: `docs/phone/PHONE_APP_CREATION_HIT_POINTS.md`. |
| Status | decided (2026-11-02) |

## ADR-013

**Prepared spells are counted against an allowance that the sheet tells, and the dialog keeps to; nothing else enforces it**

| | |
|---|---|
| Governs | CRE-05, the parity target, ADR-005 (revision pinning) |
| Evidence | The engine had no prepared-spell count at all. A cleric, a druid, a 2014 paladin or a wizard could not pick prepared spells at creation, and the sheet's per-spell Prepare switch (`togglePrepared`) turns any number on. The class tables give the number: 2014, the casting ability's modifier plus the class level (the paladin's half, rounded down, none before it casts), at least one; 2024, the Prepared Spells column of the class table. |
| Decision | `preparedAllowances` / `preparedStatus` (core/rules/PreparedSpells) work the number out for every class that prepares, per class level for a multiclass character; a spell a subclass always prepares and a cantrip do not count. `setPreparedFromClassList` takes a class's whole choice as one operation (a list caster from its class list, a wizard from the spellbook it has learned), refuses more than the allowance, a repeat, or a spell not on the list at a level the character can cast, and replaces only what was prepared from that class. The sheet shows "Prepared N of M" and opens the Prepare dialog; the Builder's spells step explains known versus prepared and offers the same dialog. **The count is not enforced on the sheet's own switch or on a hand-edited character**: it is told in red when over, because tables differ and a feature may raise the number; the dialog refuses to save more. |
| Pinning | No new operation revision: preparing is a new operation (`dnd5e.spell_access`), and the count reads the ruleset's own class records. |
| Disclosed | A class the pack gives its prepared spells as ordinary choices has no allowance here. A class that is neither a 2014 nor a known 2024 one gets the 2014 sum. The sheet's per-spell switch stays free. |
| Status | decided (2026-11-03) |

## ADR-014

**A second class needs the abilities the SRD asks for when a level is taken in it; creation tells and does not refuse; hit points can be recalculated when asked**

| | |
|---|---|
| Governs | CRE-01, the parity target, ADR-005 (revision pinning), ADR-012 |
| Evidence | The SRD asks for 13 in the key ability of the class a character leaves and the class it enters (a fighter: Strength or Dexterity; a monk or ranger: Dexterity and Wisdom; a paladin: Strength and Charisma). Neither application checked it: the phone app has only an on/off `allowMulticlass`, and the packs carry no such data. The automatic finding of the ten placeholder hit points (ADR-012) is exact on purpose, so it never claims a level 20 barbarian (a feature raised its Constitution after the hit points were counted), a homebrew class that differs, or a maximum set by hand. |
| Decision | (1) The requirement is a ruleset table (`core/ruleset/dnd5e/MulticlassPrerequisites`; a class it does not know, such as a homebrew class, asks for nothing), checked by `multiclassLacks` against the character's own scores, species and effects, for **every class involved**. (2) It is a table rule, the profile's top-level `multiclassPrerequisites` (on unless the table says otherwise; editor toggle), beside `allowMulticlass`; neither is in the phone-mirrored house-rule catalog. (3) `levelUpClass` refuses a **new** class whose requirement the character does not meet, naming what is short; the class the character has goes on. (4) **Creation tells and does not refuse**: a character begun with a second class is made, the Builder says what is short, and the sheet holds to it when a later level is taken in a new class. (5) Hit points: `checkHitPoints` / `recalculateHitPoints` are available on request from the sheet's More menu for any character whose levels can be worked out (not a rolling table, not a class that is not installed): they set the maximum to what the levels give at the present Constitution, keep a bonus an effect gives, and are one Undo-able step. They claim nothing on their own. |
| Pinning | `dnd5e.level_up` revision 3 (`kMulticlassPrerequisiteRevision`); revisions 1 and 2 still run without the requirement, so a character pinned earlier is not refused for something it was never held to. A new verification row. The phone comparisons run with the requirement off. |
| Amended 2026-11-03 | (6) **Overrule**: when a new class asks for abilities the character lacks, the Level up dialog names what is short and offers Overrule, which takes the class anyway (`levelUpOverruling`; the step is labelled "requirements overruled"; it overrules only the abilities, never a table without multiclassing). The ordinary button waits. (7) **A homebrew class declares its own requirement**: the class builder's "Abilities needed" (which abilities, at least how many, all or any one) compiles to `multiclassPrerequisites` on the class record, which `multiclassLacks` reads before the ruleset table; the Builder's heads-up and the sheet use it like any other. A draft that names none compiles exactly as before, so the phone parity fixtures are unchanged. |
| Disclosed | A profile may turn the requirement off. Creation not refusing is a choice: a table that wants a refusal at creation does not have one. Recalculation uses the present Constitution, which for the level 20 barbarian is the right figure in the book (a Constitution rise adds hit points for every level). |
| Status | decided (2026-11-03) |

## ADR-015

**A hard stop in the rules can be overruled by the person, through one mechanic that every such stop uses**

| | |
|---|---|
| Governs | CORE-004 (no duplicated gameplay logic), MIG-015 (one authoritative interface per mechanic), GOV-05 (disclosed manual rules), ADR-014 |
| Evidence | Several places had their own way of letting a person go ahead: two flags on a card use ("Cast anyway", "Use anyway"), a rules flag for the multiclass requirement, and nothing at all for a spell with no slot, an ability whose resource is spent, a turn's action already used, or an attunement over the limit. Each new one would have meant another flag, another dialog and another test. |
| Decision | **One game-independent mechanic** (`core/mechanics/Overrule`, layer 2, tested on an invented game): a rule that stops an attempt names a `Restriction` (a stable id and the reason in words); the person's decision is an `OverruleSet` of those ids and no others; the attempt passes each restriction through a `Gate`, which lets through only what was named, records what it let through, and reports every restriction that stands at once. **The 5e meaning of "anyway" is the ruleset's** (`core/ruleset/dnd5e/Restrictions.h`, each id with its meaning): a spell with no slot is cast and no slot is spent; a spent resource is used and what is left is spent, never below none; a turn's action already used stays used; a spell that is not prepared is cast and still spends its slot; an ability at 0 hit points is used; one more item is attuned; the Attack action has one more attack; a class whose abilities are short is taken. Results carry `blockedBy` (what stands and may be overruled; empty when something stands that cannot be, such as a dead character or a resource that does not exist) and `overruled` (what was set aside); cards list `blockedBy` too. The older card flags and the multiclass rules flag are the same decision and still work, so the phone comparisons are unchanged. **Interface**: a card that cannot be used shows an **Overrule** button instead of Use/Cast, whose dialog names every restriction that stands; any other refused action (attunement) offers Overrule beside the message and goes ahead as one step labelled as overruled; the Level up dialog offers it for a new class. A table rule is not a stop to overrule: a table that bans multiclassing refuses whatever is overruled. |
| Pinning | Nothing a pinned character did changes: the refusals are the same; what is new is only what a person may choose. No operation revision. |
| Added 2026-11-03 | Three more stops, each with the meaning the person gave it. **An option whose prerequisites are not met** (`dnd5e.prerequisites`): the option is taken; this covers the feature-pool options that carry a structured requirement (invocations, maneuvers, fighting styles), at the moment they are taken and when one is swapped for another. **A beast form chosen while in one** (`dnd5e.already_in_form`): the new form replaces the one being worn, the beast's own hit points go with the old form and the druid's wait underneath as at any end of a form, and the use of Wild Shape is spent as for any form. **A hit die when none is left** (`dnd5e.no_hit_dice`): the die is spent anyway, the heal is rolled, and the count stays at none, never below; with several kinds of die the person still says which. Pending options and swap candidates carry `blockedBy` like cards do. |
| Added 2026-11-15 | **More spells prepared than the class's allowance** (`dnd5e.prepared_limit`), the person's decision ("Prepare anyway", as the phone app warns rather than refuses): they are all prepared, and the count shows over. Before, the desktop refused outright. |
| Disclosed | Not wired, by decision: **a feat's own prerequisite** is a line of text in the packs (and the phone app) that nothing enforces, so there is no stop to overrule (the picker shows it as "Requires ..."); **the ability score cap** is the table's own setting (`maxAbilityScore`), not a rule of the book, so it is changed in the profile and not overruled. A swap that would leave another held option without its prerequisite is not overrulable (something holds on to it). The swap candidates' unmet list is read before the old option is removed, so a prerequisite that the swap itself takes away is told when it is tried (the dialog then offers Overrule). The history records an overruled step by its label ("Used X (overruled)") and the message says what was set aside; it is not a separate field of the portable character. |
| Status | decided (2026-11-03) |
