# Character creation

*How a character is made, kept and carried between platforms.*

- **Source:** Lines 265–364 of the original `APP RULES.md`, reproduced unchanged below.
- **Rule ids:** CREATE-001 to CREATE-035. The same rules, renumbered and cross-referenced, are in [`../GRIMOIRE_CONTRACT.md`](../GRIMOIRE_CONTRACT.md).
- **Status of each rule** (implemented, verified, planned) is not stated here; see [`../compliance/COMPLIANCE_REPORT.md`](../compliance/COMPLIANCE_REPORT.md).

---

Grimoire — Character Creation Rules
1. Core design principles
2. Ruleset determines creation, not the UI. The window must adapt to D&D 5e 2014, 5.5e 2024, Pathfinder, and other future supported systems. Never force every ruleset through identical steps.
3. Content is data-driven. Classes, species, backgrounds, feats, spells, and equipment are loaded from compatible content packs, not hardcoded UI selections.
4. The rules engine is the single source of truth. The UI may display previews, but it must not independently calculate authoritative HP, AC, proficiency, spell slots, or feature eligibility.
5. Homebrew is a first-class option. Valid installed homebrew content should work through the same creation system as official or SRD content, including its required choices and mechanics.
6. Character creation does not require a campaign. Players must be able to create standalone characters offline and optionally associate them with a campaign later.
7. Player choice takes precedence over automatic convenience. Never automatically choose a feat, proficiency, spell, subclass, or other meaningful option merely to complete character creation.
8. Navigation and interaction
9. Creation is guided but reversible. Users can move backward, revise earlier choices, and return to later steps without unnecessarily starting over.
10. Only relevant choices are presented. For example, 2024 backgrounds may grant Origin feats, while 2014 races have different mechanics. The window should adapt accordingly.
11. Every requirement has a visible completion state. The user can always see whether a section is complete, incomplete, invalid, or optional.
12. Repeated choices show required, selected, and remaining counts. A character with three available proficiencies should clearly show 2 of 3 selected.
13. Earlier changes update dependent options. If the user changes their class, invalid class-dependent options should be identified and reconciled. Unrelated valid selections should remain intact.
14. Never silently discard a choice. When changing a class, species, background, or ruleset invalidates earlier selections, explain which choices are affected before discarding or replacing them.
15. Character creation supports drafts. Closing the window must not automatically destroy an unfinished character.
16. Creation is finalized explicitly. A character becomes a completed character only when the user confirms it and all mandatory requirements are satisfied or explicitly overridden.
17. Character mechanics and validation
18. Every selection is validated against the active ruleset. Prerequisites, proficiency limits, ability score generation, subclass eligibility, spell selections, and similar restrictions must be checked by the engine.
19. No silent mechanical corrections. If a selected option is illegal, Grimoire should show why, rather than silently replacing it.
20. Campaign restrictions are distinct from mechanical restrictions. A feat may be mechanically valid but disallowed by the DM's campaign policy. The interface must distinguish these cases.
21. Explicit overrides are permitted where authorized. Grimoire should support deliberate exceptions, without pretending those exceptions are standard rules.
22. All mechanical grants must have traceable sources. For example, if proficiency in Stealth comes from a background, users should be able to identify that source.
23. Duplicate benefits follow actual ruleset behavior. If two sources grant the same proficiency, apply that ruleset's replacement or stacking rules rather than automatically granting the benefit twice.
24. Ability generation is ruleset-specific. Standard array, point buy, rolling, and other permitted methods should be supported according to the chosen ruleset or campaign configuration.
25. Required decisions cannot remain accidentally unresolved. A class requiring a fighting style, spell choices, or subclass selection must identify those outstanding decisions before completion.
26. Manual and physical dice remain supported. If a creation process involves rolling, users may enter externally rolled values instead of using the app's dice.
27. Calculations must be reproducible. The same inputs, content, choices, and rules configuration must produce identical character results.
28. Character creation preview
The window should continuously show the character being assembled.
Character preview
Illustrative interface
Level 1

Half-Orc Fighter
2014 Rules · Soldier

HP
12


AC
16


Initiative
+2




Choices completed
4 / 5



1 fighting style selection remaining


Numbers, names, and progress are illustrative, not a rendering of the current Grimoire build.
25. Previews update immediately. Selecting armor, abilities, features, or other options should update derived values using the actual rules engine.
26. Every derived statistic should have a “why.” Users should be able to inspect where AC, HP, proficiency, saves, attacks, and other important values originate.
27. Preview provisional values accurately. If HP or AC depends on an unfinished choice, show that the displayed value is provisional rather than presenting it as finalized.
28. Preview must not mutate the saved character. Exploring different choices during creation should remain separate from committing persistent character state.
29. Persistence and architecture
30. The draft is structured data, not UI state alone. Closing, reopening, or switching screens should not cause selected options to disappear.
31. Creating a character is an atomic operation. An error must not leave behind a partially committed character.
32. Character files are portable. Android and desktop should use compatible versioned character formats.
33. Unknown fields must be preserved. In the C++ client, editing or saving a character must never silently remove information its current native engine does not yet understand.
34. Character creation and leveling share mechanics. Eligibility checks, feature grants, choices, prerequisites, and derived calculations should be implemented as reusable engine capabilities—not duplicated separately for each window.
35. Creation must be independently testable. The entire process should be testable through state and operation fixtures, without needing to run Android or Qt UI.
36. A character must survive save, export, import, and restart without mechanical drift. Both platform implementations should produce equivalent authoritative results for the same character data.

Recommended creation flow
The exact flow should be generated by the chosen ruleset, but the interface can follow this general structure:
1. Ruleset and content
   Edition, content sources, optional campaign configuration
2. Character identity
   Name, concept, appearance, narrative details
3. Core character selections
   Class, species/race, background, subclass where applicable
4. Ability scores
   Generation method, allocation, applicable modifiers
5. Features and proficiencies
   Skills, feats, languages, fighting styles, invocations, other choices
6. Spellcasting and equipment
   Starting spells, spell preparation, gear, weapons, armor
7. Review and finalize
   Complete requirement check, mechanical explanation, confirm creation

Some steps may be skipped, merged, or reordered depending on the ruleset. The interface must not require a meaningless step just to preserve a fixed wizard layout.
The five non-negotiable acceptance tests
Test	Required result
Create a normal character	All mandatory choices available, correct derived values
Change an earlier selection	Dependent choices update without losing unrelated data
Close halfway through	Draft can be resumed
Add compatible homebrew	Required options and mechanics work without hardcoded UI
Export Android → C++ → Android	No loss of valid selections, state, or unknown fields
These requirements should guide both the current Android creator and the new Qt character creation window. They are proposed design rules, not a certification that the existing implementation satisfies all 35.
Grimoire's Character Creator must be ruleset-driven, choice-preserving, reversible, explainable, and mechanically authoritative through the shared rules engine. Its purpose is to guide users through valid character creation without restricting legitimate customization or silently changing their decisions.

---

## Problems with this part

1. **The numbering is broken in the source.** Each sub-list restarts, and its first item became a heading ("1. Core design principles"), so
   the file reads 2, 3, … 9, 10, … and again 25, 26, … within one section; "35 rules" cannot be cited. (Fixed in the contract: CREATE-001 to 035.)
2. **It is three documents in one.** Creation behaviour (CREATE-001 to 028), character persistence and portability (CREATE-029 to 032,
   CREATE-035) and engineering process (CREATE-033 to 034: share mechanics with leveling, be testable). The last two belong with the
   architecture and the data contract; here they hide behind a "creation" heading.
3. **Creation and leveling are not separated.** CREATE-033 says they must share mechanics, but the rules above it (reversible steps, drafts,
   completion states) describe only the creation flow. There is no statement of what a level-up must offer (it needs the same completion
   states and "never silently discard" rules) or of editing an existing character.
4. **"Drafts" (CREATE-013) conflict with "atomic" (CREATE-030) without a model.** A draft is stored structured data; a finished character is
   an atomic commit. The document never says what a draft is made of, where it lives, whether a draft can be shared, or when it expires.
5. **CREATE-006 ("never automatically choose a feat, proficiency, spell…") has a quiet exception it does not name.** Hit points on level-up
   use a mode (fixed, rolled, maximum). That is a player choice too, and the native level-up currently takes the fixed value unless a roll
   is supplied.
6. **CREATE-021 (ability generation is ruleset-specific) lists methods but not the rulesets.** "Standard array, point buy, rolling" is
   2014/2024 wording. For the rulesets the registry already names (3.5e, PF1e, PF2e, AD&D, OSE) the document gives no direction, so the
   rule cannot be checked for them.
7. **"Every derived statistic should have a why" (CREATE-026) is a design wish with no acceptance test.** The five acceptance tests do not
   include it, and "should" is not enforceable. It is also where the phone and the native app can silently differ (see below).
8. **The five acceptance tests are not all about creation.** "Export Android → C++ → Android" is a portability test; "Add compatible
   homebrew" is a homebrew test. "Close halfway through" requires the draft model from point 4 first.
9. **Illustrative numbers are embedded.** The "Half-Orc Fighter … HP 12, AC 16" mock-up is marked illustrative but sits among rules; a
   tool that extracts requirements will pick it up.
10. **Missing:** starting above level 1 (the native creator accepts levels 1 to 20; the document is silent), multiclass at creation, how
    optional rules from the campaign enter creation, and languages/tools handling.

## Where these problems stand

*As of 2026-10-15. The problems above are the working review; the decisions are in [`../compliance/DECISIONS.md`](../compliance/DECISIONS.md) and the rules they change are in [`../GRIMOIRE_CONTRACT.md`](../GRIMOIRE_CONTRACT.md). This file does not define requirements.*

| # | Standing | Where | Note |
|---|---|---|---|
| 1 | Resolved | contract | CREATE-001 to CREATE-035. |
| 2 | Open | - | The persistence and engineering rules remain under "creation" in the contract. |
| 3 | Open | DR-001 | The guided flow is required for the native client; what a level-up must offer is not yet stated. |
| 4 | Decided, not yet implemented | DR-009, LIFE-001, LIFE-002 | A draft is persisted structured data promoted explicitly; creation commits atomically. The draft model is not written yet. |
| 5 | Decided, not yet implemented | DR-019, DEC-022 | The player picks among the methods the campaign permits (LEVEL-HP-001). |
| 6 | Open | - | Ability generation per ruleset beyond 2014 and 2024 is unspecified. |
| 7 | Open | - | No acceptance test for derived-value explanations. |
| 8 | Open | - | Acceptance tests are not yet regrouped by subject. |
| 9 | Open | - | Illustrative blocks still sit among rules in the original text. |
| 10 | Open | - | Starting above level 1, multiclass at creation and campaign options are unspecified. |

## Mobile and PC

- **The creation experience is the largest boundary difference in the whole document.** The phone app has a guided hub and about twenty
  screens (ruleset, class, species, background, scores, skills, feats, equipment, spells, review) with a level-up screen; CREATE-007 to
  CREATE-014 describe that. The native app has one dialog that makes the character at once and leaves what is still to choose as pending
  choices on the sheet. It has no back/forward, no per-step completion state (CREATE-009, CREATE-010), no draft (CREATE-013) and no review
  step (CREATE-014). The document states these rules for "both the current Android creator and the new Qt character creation window"
  without saying which are the minimum for the first release of the second.
- **The engine side agrees.** Fifty-five creation scenarios produced by the phone app's creation path are reproduced by the native
  `createCharacter` (compliance row PARITY-007). What is not equal is the flow around it.
- **CREATE-032 and CREATE-035 are the C++-specific promises** (unknown fields preserved; Android → C++ → Android without loss). They are
  now tested for the operations the native app performs (compliance row DATA-007) and not yet for creation itself.
- **Pre-existing difference:** the phone app's creator can resume; the native dialog cannot, so a closed dialog loses its entries.
