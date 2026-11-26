# Homebrew

*Creating, testing, packaging and sharing custom content.*

- **Source:** Lines 365–531 of the original `APP RULES.md`, reproduced unchanged below.
- **Rule ids:** HB-001 to HB-048. The same rules, renumbered and cross-referenced, are in [`../GRIMOIRE_CONTRACT.md`](../GRIMOIRE_CONTRACT.md).
- **Status of each rule** (implemented, verified, planned) is not stated here; see [`../compliance/COMPLIANCE_REPORT.md`](../compliance/COMPLIANCE_REPORT.md).

---

Grimoire — Homebrew Page Rules
1. Core architectural rules
2. Homebrew is first-class content. Custom content uses the same rules engine, validation system, and character creation mechanisms as installed SRD content.
3. The Homebrew page is an editor, not a separate rules engine. It creates structured content definitions; it does not introduce alternative calculations or special gameplay behavior.
4. Homebrew must be data-driven. All definitions should be represented using versioned content schemas and supported typed mechanics.
5. No programming should be required. A user should be able to create mechanically functional homebrew through graphical editors rather than JavaScript, C++, or JSON editing.
6. No arbitrary executable scripts. Content definitions must not execute unrestricted code. Use supported rules primitives.
7. Ruleset-specific editing. A Pathfinder feat, D&D 5e class, and 2024 species must use the mechanics and structures appropriate to their respective rulesets.
8. Every created entry has a stable identity. Renaming content must not break references from characters, campaigns, or other homebrew entries.
9. Every entry has provenance. Record its creator, source, ruleset compatibility, pack identity, and version where applicable.
10. Homebrew page layout
I would divide the page into four primary areas:
Homebrew
Create, test and manage custom game content

My Creations
Browse, edit, duplicate and organize custom content


Create New
Build classes, feats, items, spells and more


Packages
Import, export, dependencies and versions


Test & Validate
Preview mechanics and check compatibility



Conceptual organization, not a representation of the current UI.
9. Content must be easy to find. Users can filter by content type, ruleset, package, status, and name.
10. Every homebrew entry shows its status. Distinguish draft, valid, warnings, incompatible, and missing dependencies.
11. Editing and managing are separate activities. Browsing content should not inadvertently enter editing mode or modify it.
12. Complexity is revealed progressively. Basic fields come first; advanced resource systems, triggers, and mechanical interactions are available when needed.
13. Desktop and mobile may use different layouts. The C++/Qt desktop page can use multiple panels and persistent previews, while mobile can use focused screens. Both must preserve the same content semantics.
14. Rules for creating homebrew
15. Each content type has a dedicated editor experience. A spell, class, species, or monster should not be forced into one enormous generic form. They can share underlying components.
16. Only relevant properties are displayed. A spell needs casting information; a class needs progression; a monster needs creature statistics and actions.
17. Required fields are clearly distinguished from optional ones. Users must know what prevents saving or using their creation.
18. Creation can remain unfinished. Incomplete drafts can be saved and resumed without being treated as validated, usable content.
19. Mechanical options must be reusable. A class feature, feat, spell, and magic item may reference the same underlying effect or resource primitives.
20. Choices are first-class definitions. Homebrew must support optional choices, repeated selections, mutually exclusive options, prerequisites, and level-dependent selections.
21. Level progression is defined structurally. Classes and subclasses must be able to define grants, replacements, scaling, and unlocks at appropriate levels.
22. Resources use one shared mechanism. Charges, feature uses, spell-related resources, and other counters should use general resource definitions wherever possible.
23. Effects use the existing effect system. Custom features should support available durations, targets, modifiers, conditions, resource costs, and lifecycle behavior.
24. No automatic spatial reasoning. Homebrew may define a 10-foot aura, for example, but the table determines which creatures are in range. Grimoire applies the effect to selected targets.
25. Unsupported mechanics must be explicit. If a custom feature cannot be automated, the editor offers a clearly labeled manual or table-resolved representation. It must not silently substitute incorrect behavior.
Example: creating a custom feature
Feature Editor
Example

Feature nameBattle Cry

Effect typeModifier to Saving Throws

Value+2


TargetsSelected allies



Mechanically supported: modifier and selected targets

Distance eligibility is resolved by the table

Illustration of how the editor should distinguish automated effects from manual targeting.
4. Validation and testing
5. Validation operates at multiple levels. The editor must distinguish schema validity, ruleset compatibility, mechanically supported behavior, and campaign permission.
6. An entry can be valid but not campaign-allowed. A homebrew class may be correctly defined while the DM has not permitted it in their campaign.
7. Validation explains errors. Do not simply say “Invalid feature.” Explain which field, rule, dependency, or prerequisite caused the problem.
8. Mechanical previews use the actual rules engine. Do not invent preview-only rules calculations.
9. Users can test content before installing or activating it. A preview/test character or isolated test context should allow users to inspect grants, derived values, actions, and resource effects without modifying real characters.
10. Test both successful and invalid cases. A feature should demonstrate its intended behavior and how it responds to missing resources, prerequisites, or conflicting effects.
11. Warnings are not always errors. A narrative-only feature can be valid, provided the UI clearly identifies which parts have no mechanical automation.
12. Cross-platform capability must be visible. If Android supports a homebrew primitive that the current C++ engine has not yet ported, desktop must warn that it cannot evaluate it correctly. It may preserve the definition without silently pretending full support.
13. Packages, references and dependencies
14. Homebrew can exist independently of campaigns. Content may be created offline, then added to one or more campaigns.
15. Packages are the unit of distribution. Users should be able to bundle related classes, feats, monsters, spells, and other definitions into portable .grimoire-pack files.
16. Dependencies must be declared. If a class uses a feature, spell, or condition supplied by another pack, that dependency should be identifiable before installation.
17. Imported content must never silently replace existing content. Conflicts should provide appropriate options such as Skip, Replace, or Import as Copy, while protecting dependent references.
18. Pack removal must not destroy characters. Characters referring to missing content retain their state and show unresolved dependencies until the content is restored or migrated.
19. Editing shared definitions must account for existing users. Changing an item or class already referenced by characters should not silently rewrite their history or invalidate existing selections. Use explicit versioning or migration where necessary.
20. Published/installed content must be distinguishable from drafts. Unsaved experiments should not unexpectedly change campaigns or existing characters.
21. Unsigned user-created homebrew remains supported. First-party signed packs use the existing Ed25519 verification format, but ordinary user homebrew should not require an official signature.
22. Exported content should round-trip faithfully. Android and C++ must preserve supported structures and unknown fields, including nested definitions. An older client must not silently discard mechanics it cannot interpret.
23. Content licensing and attribution are explicit. A user-authored pack should be able to identify its author, sources, and redistribution permissions. Grimoire should not misrepresent unverified copyrighted content as SRD material.
24. UX safety rules
25. Deleting and disabling are different. Disabling content in a campaign should not delete its definition from the user's library.
26. Save, discard, duplicate, and delete have distinct behavior. Destructive operations require appropriate confirmation, particularly when other content depends on the entry.
27. Never lose unsaved changes silently. Navigating away from an editor should offer preservation of the draft or an explicit discard.
28. Complex definitions should remain understandable. Users should see a human-readable summary of what their feature actually does, not merely a list of internal properties.
29. The editor must not expose internal engine architecture unnecessarily. Users create “regain 2 uses after a short rest,” not a sequence of internal mutation commands.
30. Editing should never modify authoritative live-session state unintentionally. Installing or editing homebrew during a session should not retroactively change active characters or encounters without an explicit application decision.

31. Recommended Homebrew creation workflow
32. Choose ruleset and content type
   D&D 5e 2014, 5.5e 2024, or another supported ruleset, then Class, Spell, Item, etc.
33. Define identity and description
   Name, source, tags, prerequisites, narrative text and applicable rules.
34. Define mechanics
   Choose typed effects, resources, grants, scaling, triggers, and selectable options.
35. Preview and validate
   Run mechanics through the actual engine, inspect results, resolve errors and acknowledge manual limitations.
36. Save to library or package
   Save as a draft, validate for use, or package for installation and sharing.
37. Use in character creation or campaigns
   Apply the content subject to ruleset compatibility and the campaign's allowed-content policy.

38. Mandatory acceptance tests
Before considering the Homebrew page complete, I would require these tests:
Test	Expected result
Create a custom class	Progression, resources, features, and choices work in character creation
Create a custom subclass	Correct eligibility and level-based grants
Create a custom spell	Correct cost, damage/effects, and scaling where supported
Create a custom item	Equipment modifiers and charges work and persist
Create a complex feature	Prerequisites, selected targets, and resource costs behave correctly
Export and reimport a package	No content, reference, or mechanical data loss
Remove a required pack	Referencing characters remain intact and dependencies are reported
Open content in older C++ client	Unsupported mechanics are preserved and clearly identified
Modify content used by a character	No silent destructive or retroactive changes
Save an unfinished draft	All selections remain available when the editor is reopened
9. Important distinction for the C++ version
The Qt Homebrew page should not simply become a JSON editor with a nicer interface.
It should be a visual editor backed by the same versioned content schema and rule semantics as Android.
A desktop-specific advantage is a three-panel interface:
STRUCTURE

Class Details
Progression
Features
Resources
Choices


EDITOR

Feature name
Protective Ward

Mechanics
Temporary HP



LIVE PREVIEW

Level 3
Ward HP: 8
Valid effect
1 warning



Conceptual desktop arrangement: structure on the left, properties in the center, rule-engine preview on the right.
The actual editor would be much larger than this schematic, but the important idea is that users shouldn't have to keep switching pages just to see what their changes accomplish.

The five most important Homebrew rules
If I had to reduce all 48 rules to five governing principles, they would be:
1. Everything mechanically supported by the engine should be authorable without code.
2. Homebrew must behave like normal content, not second-class custom content.
3. Users must always know what is automated, what is merely tracked, and what requires table resolution.
4. Editing, installing, exporting, or removing homebrew must never silently corrupt characters or campaigns.
5. One portable content format must work consistently across Android and C++ desktop, even while their implementations have different levels of feature support.

---

## Problems with this part

1. **The count is wrong inside the text.** "If I had to reduce all 48 rules to five governing principles" is correct (48), but the closing
   list repeats five rules in new words, which doubles the surface a reader must reconcile.
2. **"Homebrew page rules" mix three things:** the editor (HB-009 to HB-024), validation and testing (HB-025 to HB-032) and packaging
   (HB-033 to HB-043). Packaging overlaps with the Library's "Pack Management" and with ARCH-012, and the Pack Manager is named but has no
   page of its own. Installing, updating, enabling, disabling and removing packs are specified nowhere in full.
3. **HB-017 ("incomplete drafts can be saved") contradicts how the native builders work.** A record that fails validation is refused
   (Save is blocked with the reasons) and there is no draft store; I did not check the phone builders for one. HB-045 ("never lose unsaved
   changes silently") is then satisfied only by not leaving the editor. The rule needs either a draft mechanism or an honest exception.
4. **HB-010 ("every entry shows its status": draft, valid, warnings, incompatible, missing dependencies) assumes states the data does not
   have.** A saved record is valid or it is not saved. "Incompatible" and "missing dependency" need a resolution step the library list
   does not run.
5. **HB-038 (editing shared definitions must not rewrite existing characters) has no mechanism.** Neither app versions a record; a
   character that took a homebrew feat holds a copy of its feature, which is the only reason editing is safe today. The rule says
   "explicit versioning or migration" without defining either.
6. **HB-030 ("test both successful and invalid cases") has no support in the Test.** The Test applies content to a scratch character; it has
   no way to attempt the content with a missing prerequisite or resource and show the refusal.
7. **HB-040 (unsigned homebrew is supported) leaves the trust model open.** Signed first-party packs are verified; everything else is
   "unsigned". There is nothing between (a creator's key, a pack's author claim), though outreach and sharing depend on it.
8. **HB-024 and HB-032 are strong but only some rows can be shown.** "If a custom feature cannot be automated, the editor offers a clearly
   labeled manual or table-resolved representation" requires the editor to know what the engine supports. The validator does not return
   that: today a trait either compiles or the kind is not offered.
9. **Acceptance tests that cannot be run as written:** "Remove a required pack" (neither app has pack removal that reports dependents
   from characters), "Open content in older C++ client" (there is no "older client" artifact to open it in).
10. **Rules that are properties of the data format, not of a page** (HB-007 stable identity, HB-008 provenance, HB-041 round trip) are
    stated only here, so the Library and the Campaigns pages restate them.

## Where these problems stand

*As of 2026-10-15. The problems above are the working review; the decisions are in [`../compliance/DECISIONS.md`](../compliance/DECISIONS.md) and the rules they change are in [`../GRIMOIRE_CONTRACT.md`](../GRIMOIRE_CONTRACT.md). This file does not define requirements.*

| # | Standing | Where | Note |
|---|---|---|---|
| 1 | Open | - | Cosmetic: the closing principle list is not in the contract. |
| 2 | Decided, not yet implemented | DR-002, DEC-008 | Pack management is a native requirement; the Pack Manager still has no page specification. |
| 3 | Decided, not yet implemented | DR-009, DR-013, LIFE-001 | Drafts are required; the native builders still refuse invalid records. HB-DRAFT-001 is planned. |
| 4 | Decided, not yet implemented | DR-013, DEC-016 | Statuses need the draft model and a capability record before they can be shown. |
| 5 | Decided, not yet implemented | DR-009, LIFE-004 | Versioning is required; the model is not decided. HB-VERSION-001 is planned and blocked on it. |
| 6 | Decided, not yet implemented | DR-013 | HB-TEST-001 added (planned). |
| 7 | Decided, not yet implemented | DR-020, DEC-023 | Unverified with a stated author and source; creator signing deferred (TRUST-001, TRUST-002). |
| 8 | Decided, not yet implemented | DR-013, DEC-016 | HB-CAP-001 added (planned): a capability matrix with automation status. |
| 9 | Decided, not yet implemented | DR-015 | Recorded as requirements without a harness (planned). |
| 10 | Open | - | The format-level rules (identity, provenance, round trip) are still stated on this page only. |

## Mobile and PC

- **HB-013 states the intended difference** (desktop: structure, editor and live preview side by side; mobile: focused screens). It is
  the only place the document says the two surfaces may differ, and it limits itself to layout.
- **In practice authoring is not symmetric.** The native builders author things the phone builders do not: feature pools (a pick-N choice
  whose options are each a feature, with a minimum level and a swap rule). The phone app keeps a pool untouched when it edits the
  record, but cannot create one, and its editor does not say a pool exists, so HB-032 ("cross-platform capability must be visible") is
  not met in that direction. (The second-class proficiency set of a class is authorable in both.)
- **Import is closer to symmetric.** Both review a package before saving, with Keep / Replace / Copy per conflict and reference rewriting
  (compliance row IMPORT-001). The phone app additionally recognises an installed pack by its id and offers "Update pack", removing
  content a newer version dropped. The native app has an installed-pack registry (a re-import under the same package id updates its row), but
  no update mode: "Replace" for all is the update path, and what a newer version dropped stays as it is (HB-036, HB-037).
- **Pictures:** both store an item picture as a data URI; the native chooser crops to a square and re-encodes small, as the phone does.
- **Where the Test runs:** against a scratch character in both, with the same result on the Test fixtures (PARITY-009).
