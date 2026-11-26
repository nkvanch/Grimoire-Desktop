# Product boundaries and architecture

*What Grimoire is and is not, and the layering every other part of the document depends on.*

- **Source:** Lines 1–264 of the original `APP RULES.md`, reproduced unchanged below.
- **Rule ids:** PROD-001 to PROD-040 and ARCH-001 to ARCH-033. The same rules, renumbered and cross-referenced, are in [`../GRIMOIRE_CONTRACT.md`](../GRIMOIRE_CONTRACT.md).
- **Status of each rule** (implemented, verified, planned) is not stated here; see [`../compliance/COMPLIANCE_REPORT.md`](../compliance/COMPLIANCE_REPORT.md).

---

Grimoire Product Boundaries
1. Table first, app second.
   Grimoire supports the table; it does not replace it. Physical dice, miniatures, theater-of-the-mind, paper notes, and DM rulings remain valid.
2. Track decisions, don’t simulate the world.
   Grimoire should track state, consequences, resources, effects, ownership, and rules outcomes. It should not simulate politics, economies, calendars, travel, NPC behavior, or world events autonomously.
3. No spatial simulation.
   No battle map, automatic range, line of sight, movement geometry, push/pull pathfinding, or position tracking. If a rule depends on distance or position, the table decides who is affected and Grimoire records the result.
4. No mandatory digital rolling.
   App rolls are optional. A physical roll and an app roll should feed the same consequence system.
5. DM owns the campaign. Player owns the character. Host owns the room.
   These are separate authorities and should remain separate in both UI and protocol.
6. Host is not automatically DM.
   Hosting a live session gives network authority, not campaign authority or access to secrets.
7. Campaigns exist offline.
   Creating, editing, and preparing a campaign must never require LAN or a live session.
8. Live Session is temporary.
   Campaign state persists independently of the current Host, room code, or session.
9. Secret data must actually be secret.
   Unauthorized clients should not receive secret DM data and merely hide it in UI. It should be absent from their projection.
10. Players control what other Players see.
    A Player may hide or falsify public-facing character information. The DM still sees authoritative state needed to run the campaign.
11. Permanent character changes respect ownership.
    Permanent DM changes either require Player approval or apply automatically only if campaign rules explicitly allow it.
12. Temporary consequences are operational.
    Damage, healing, conditions, temporary effects, exhaustion, concentration changes, and similar live consequences may be applied directly by the DM.
13. Campaign rules are defaults, not prison bars.
    Recurring policy belongs in Campaign Rules. One-off exceptions belong in Quick Override.
14. Players may suggest rules; DM activates them.
    Suggestions are on by default, but only the DM can make a campaign-rule change active.
15. Rules may change mid-session.
    A DM can alter campaign rules during play, but past resolved events should not silently rewrite themselves.
16. Prefer general rules primitives over one-off hacks.
    If several classes/features need the same mechanic, add a reusable primitive rather than hardcoding one content entry.
17. But don’t build a universal scripting language.
    Typed primitives are preferred. Rare mechanics can remain table-resolved until a repeated pattern justifies engine support.
18. Table-resolved is acceptable when explicit.
    Grimoire should never pretend a mechanic is automated if it is not. “Tracked,” “manual,” and “table-resolved” are valid states.
19. Per-target state belongs in the engine.
    Marks, effects, accepted challenges, target-specific durations, and similar bookkeeping should be modeled because they are state, not simulation.
20. Short-term history belongs when rules need it.
    Damage since last turn, once-per-turn usage, and similar bounded history should be tracked when required for deterministic rules.
21. Action economy belongs in the engine.
    Action, bonus action, reaction, once-per-turn, riders, feature shutdowns, and resource use are core rules state.
22. Derived mechanics belong in the engine.
    AC, HP, temp HP, saves, movement values, crits, armor interactions, Wild Shape-derived stats, and similar deterministic calculations should be supported.
23. Range-dependent auras are manual-membership, mechanical-effect.
    Grimoire can apply the aura’s effect, but humans decide who is within range.
24. Calendar-dependent mechanics remain reminders.
    “Once per month,” “once per year,” and similar abilities can be tracked as notes/manual resets. Grimoire should not gain a campaign calendar just to automate them.
25. Economy is configuration, not simulation.
    Campaign-wide or category-based price multipliers fit Grimoire. Dynamic supply/demand simulation does not.
26. Content and engine are separate.
    Grimoire is the rules/content engine. SRD and homebrew should be packs, not assumptions baked throughout the app.
27. Installed does not mean campaign-legal.
    Campaigns decide what content is allowed, blocked, or approval-required.
28. Existing characters should not be silently destroyed by rule/content changes.
    Grandfather, flag, or migrate explicitly.
29. Rulesets may share infrastructure, not forced workflows.
    5e, 5.5e, 3.5e, PF1e, PF2e, 4e, AD&D, etc. can share engine primitives, but character creation and rules behavior should follow the actual system.
30. Live Play exists to improve DM awareness.
    Its core purpose is to help the DM avoid missing passive scores, hidden information, important effects, dangerous HP states, and encounter consequences—not to turn Grimoire into a VTT.
31. Player Live Play stays simple.
    The Player primarily gets their normal character sheet plus ally/enemy/current-state information.
32. DM Live Play is operational, not encyclopedic.
    The DM gets party state, hidden checks, damage awareness, effects, encounters, and fast actions—not a world-control simulator.
33. Session logs are selective.
    Log major events and DM-decided events, not every roll or state mutation.
34. Audit history and narrative history are separate.
    Technical provenance/change history should not become the campaign story log.
35. Offline-first remains a hard requirement.
    Core character, campaign, homebrew, and preparation workflows should continue to function without internet access.
36. Networking must be idempotent and recoverable.
    Reconnect must not duplicate effects, resources, requests, or permanent changes.
37. Correctness beats breadth.
    A smaller set of accurately implemented mechanics is better than claiming broad ruleset support with silent fallbacks or wrong behavior.
38. No hidden legal/content shortcuts.
    Public distributed content must have clear provenance. Private or non-distributable content must not leak into public artifacts.
39. UI should expose tasks, not architecture.
    Users should think in terms of Character, Campaign, Live Session, Homebrew, and Compendium—not stores, projections, transports, or internal rule systems.
40. If a feature does not help play, preparation, correctness, or ownership, question whether it belongs.
    That is the final scope filter.

Grimoire — Architectural Rules
1. Fundamental architecture
Presentation Layer
Character Sheet · Campaign · DM · Homebrew · Compendium

Application / State Layer
Operations · Validation · Transactions · Undo · Session coordination

Pure Rules Engine
Derivation · Effects · Choices · Resources · Actions · Consequences

Content / Rulesets
SRD packs · Homebrew · Edition definitions

Infrastructure
SQLite · Files · LAN · Platform adapters



The diagram is conceptual: the application layer coordinates infrastructure, while the pure rules engine must not depend on infrastructure or UI.
2. The architectural rules
A. Separation of responsibilities
Rule 1 — UI never owns game rules.
The UI displays state and requests operations. It must not independently calculate authoritative HP, AC, spell slots, damage modifiers, or eligibility.
Rule 2 — One authoritative mutation path.
Persistent character/campaign changes pass through the application state layer, which coordinates validation, persistence, history, undo, and synchronization.
Avoid unrelated screens changing authoritative state independently.
Rule 3 — Rules engine is pure.
Given the same character, ruleset, content, and operation, the engine produces the same result.
It must not directly access:
- React components
- SQLite
- network sockets
- device storage
- platform-specific APIs
Rule 4 — Entities are data, not behavior.
A character, monster, spell, or item is represented as structured data. General engine operations interpret it.
Do not put custom executable behavior into every content entry.
Rule 5 — No global mutable rules state.
Calculations receive their required inputs explicitly. This improves deterministic testing, reproducibility, and cross-platform portability.
B. Rulesets and content
Rule 6 — Engine and content are independent.
Fighter, Fireball, Goblin, and other entries belong in content packs, not hardcoded into UI or engine branches.
Rule 7 — Ruleset is not the same thing as content pack.
A ruleset defines game behavior and character structure.
A pack supplies classes, species, spells, monsters, feats, and other definitions.
For example:
Ruleset	Content pack
D&D 5e 2014	SRD 5.1
D&D 5.5e 2024	SRD 5.2.1
D&D 5.5e 2024	a homebrew class
Rule 8 — Ruleset differences use narrow strategies.
Don't create a completely separate engine for every edition, and don't fill the engine with checks like if (edition === ...) everywhere.
Use specific variation points for ability generation, proficiency, action economy, class progression, spellcasting, etc., where the rules genuinely differ.
Rule 9 — Never force identical character creation across editions.
The UI framework can be shared, but each ruleset defines its own stages, required choices, prerequisites, and validators.
Rule 10 — Content identity and provenance are explicit.
Each content entry needs stable semantic identity and traceable origin. The app must distinguish SRD 5.1, SRD 5.2.1, Grimoire-original, authorized, and unknown content.
Rule 11 — Content resolution is deterministic.
Resolve according to:
1. Ruleset compatibility/specificity.
2. Semantic content identity.
3. Explicit source precedence.
4. Conflict reporting when unresolved.
Homebrew overriding a definition is content precedence, not a runtime DM override.
Rule 12 — Pack dependencies and conflicts are explicit.
Pack installation should support dependency closure, duplicate detection, Replace/Import as Copy/Skip, stable references, and safe removal.
C. Rules primitives
Rule 13 — Prefer reusable typed mechanics.
Examples:
- modifiers
- resource pools
- triggers
- conditions
- effects
- mode groups
- action costs
- choice definitions
- per-target lifecycle
- damage history
A feature should be built from reusable engine capabilities wherever practical.
Rule 14 — Do not build a universal scripting language.
Grimoire's rules engine should use a controlled vocabulary of typed operations, not arbitrary executable scripts inside homebrew packages.
Rule 15 — Generalize repeated patterns, not every exception.
When several different features need the same mechanic, add a primitive.
When a single unusual feature requires substantial machinery, prefer a manual/table-resolved representation until that complexity is justified.
Rule 16 — Track only relevant bounded history.
Examples include damage since a creature's last turn, once-per-turn usage, or a pending change request.
Do not turn every mutation into a permanently retained event-sourcing system.
Rule 17 — Timeline entries and trigger signals differ.
A timeline entry is persistent history.
A trigger signal is a transient mechanical event used to evaluate consequences.
They should not be conflated.
Rule 18 — State synchronization, not universal commands.
The LAN design synchronizes authoritative state/projections and their changes, without requiring every game operation to become a universal network command/event-log architecture.
D. Character and campaign authority
Rule 19 — Player, DM, and Host have independent authority.
Role	Authority
Player	Character ownership, authorized edits, public persona
DM	Campaign, rules, encounters, secret information
Host	Temporary room, networking, authoritative live-session coordination
Host authority never automatically grants DM authority.
Rule 20 — Campaign state and live state are distinct.
Campaigns persist offline. A live session is temporary.
Creating/restoring a campaign must not start a server or generate a room code.
Rule 21 — Prepared content requires explicit activation.
Attaching a campaign to a live session must not automatically activate monsters, encounters, or prepared effects.
Rule 22 — Permanent and temporary character operations differ.
Permanent structural changes follow the campaign's approval/automatic reward policy.
Temporary consequences can be applied operationally during play.
Rule 23 — Rules defaults, Free Edit, and Quick Override are distinct.
- Campaign Rules define recurring table policy.
- Free Edit/custom profile handles persistent character customization.
- Quick Override handles one-off exceptions.
Avoid a global “ignore all rules” switch.
E. Security and LAN
Rule 24 — Never trust client-declared authority.
Host/DM/Player operations must be authorized at the protocol boundary, not just hidden behind UI controls.
Rule 25 — Unauthorized data is excluded, not hidden.
A Player's network projection must not contain DM-only notes, secret effect identities, unrevealed content, or other unauthorized information.
Rule 26 — Player-to-player views use public projections.
Players can hide or falsify their public-facing character information without revealing to other Players that it differs from their real character.
The authoritative character state remains separate.
Rule 27 — Reconnect must be idempotent.
Duplicate, delayed, replayed, or retried network messages must not cause effects, rewards, resources, or requests to be applied twice.
Rule 28 — Campaigns are reusable across Hosts.
A DM can prepare offline, attach to Host A, disconnect, and later attach the same campaign to Host B without transferring campaign ownership.
F. Persistence and portability
Rule 29 — Offline-first is non-negotiable.
Character creation, sheets, homebrew, campaign preparation, and content browsing from installed packs must work without internet.
Rule 30 — Persistent state survives process restarts.
Character state, spent resources, campaign rules, installed content references, and durable histories must survive normal shutdown/restart.
Rule 31 — Imports are validated and atomic.
Invalid content must not leave partially imported characters or packs.
Rule 32 — Missing content must not destroy user data.
Uninstalling a pack should preserve character/campaign records and clearly mark unresolved dependencies.
Rule 33 — Keep the core portable.
Platform-specific persistence, file access, and networking should sit behind interfaces so Android, iOS, Windows, and eventually C++/Qt clients can reuse the same semantics.
This does not imply that TypeScript code automatically compiles to C++; it means keeping rules and data contracts independent from presentation and platform details.

3. What Grimoire explicitly avoids architecturally
These exclusions are just as important as the positive rules.
Avoid	Reason
Universal command/event-sourcing framework	Too much infrastructure for ordinary state changes
Global mutable rules context	Difficult testing and unpredictable behavior
Arbitrary homebrew scripting	Security, portability, and validation complexity
Hardcoded edition-specific content	Prevents reusable rulesets and installable packs
Battle-map and positional simulation	Conflicts with table-first design
Campaign/world simulation	Outside product scope
Automated calendar	Monthly/yearly abilities can be manual reminders
UI-specific rules calculations	Causes disagreement between screens
UI-only authorization	Does not actually protect secret data
Automatic retroactive character migration	Risks corrupting existing characters
4. The architecture's most important test
For any proposed feature, I would ask five questions:
5. Is this data, a reusable rule, an application operation, or a UI concern?
6. Can it work offline and be tested without rendering a screen?
7. Can it coexist with another ruleset without contaminating that ruleset?
8. Can it be persisted, exported, and synchronized without losing meaning?
9. Does it preserve the authority of the Player, DM, Host, and table?
If the implementation cannot answer these clearly, it probably crosses an architectural boundary.
10. How this affects PC and iOS support
These rules make a desktop target substantially easier.
The desired division is:
Android / iOS
Mobile interface and platform adapters



Windows desktop
Desktop interface and platform adapters



Shared game contracts and rules semantics
Models, content format, validation, rules behavior, and protocol



The short-term React Native desktop approach can reuse the existing TypeScript core directly. A future C++ client would reimplement the rules execution but should conform to the same documented behavior and portable data formats.
The most important architectural principle is this:
UI presents. Application coordinates. Rules engine decides deterministic mechanics. Content defines game material. Infrastructure stores and transports. The table decides what happens.

---

## Problems with this part

1. **Two lists say the same things.** The 40 product boundaries and the 33 architectural rules overlap heavily: scripting (PROD-017 and
   ARCH-014), offline (PROD-007, PROD-035 and ARCH-029), secrets (PROD-009 and ARCH-025), DM/Host/Player authority (PROD-005, PROD-006 and
   ARCH-019), idempotent reconnect (PROD-036 and ARCH-027). A change to one will drift from the other. They should be one list, with the
   product boundaries kept as the short "what we refuse to build" and the architecture as "how".
2. **Different kinds of statement share one numbered list.** Hard invariants ("Rules engine is pure", ARCH-003), defaults that may be
   overridden ("Players may suggest rules; DM activates", PROD-014), permissions ("Table-resolved is acceptable when explicit", PROD-018),
   principles ("Correctness beats breadth", PROD-037) and a decision filter (PROD-040) all read as rules. Only the first kind can be tested.
   Each should be tagged invariant, default, permission or principle.
3. **"Must" and "should" are used interchangeably.** "Grimoire should track state…" (PROD-002) is a boundary; "Rules engine is pure" is
   stated flatly. There is no convention, so a reviewer cannot tell what is mandatory. (The contract now states one.)
4. **The layering diagram describes an application layer that does not exist as a layer.** "Operations, Validation, Transactions, Undo,
   Session coordination" (ARCH-001, ARCH-002) is the stated home of the one authoritative mutation path. In the native app, view models call
   engine functions and save directly through the character store; the only transaction is the homebrew `saveAll`; there is no undo. The
   rule is aspirational there, and nothing in the document says so or says where the mutation path is supposed to live.
5. **"The rules engine must not access SQLite" is true by module, not by library.** The same `core` library holds the rules (`core/rules`),
   the content catalog, and the storage (`HomebrewStore`, `CharacterStore`). ARCH-003 is satisfied only if "engine" means `core/rules`; the
   document does not define the boundary. (The compliance check enforces it for `core/rules` only.)
6. **ARCH-016 and the undo/timeline feature are in tension.** "Track only relevant bounded history… do not build event sourcing" sits beside a
   phone app that keeps a persistent timeline with undo and redo. Either the timeline is bounded history (say how) or the rule needs an exception.
7. **ARCH-023 and CREATE-018 pull against each other.** "Avoid a global ignore-all-rules switch" versus "Explicit overrides are permitted
   where authorized". The intended line is per-field, sourced override; the text never states it.
8. **ARCH-033 and the closing paragraph still plan for a "short-term React Native desktop approach".** The desktop targets today are the native
   Qt app, an Electron wrapper of the phone app and a web prototype. The document names none of them, so "PC" is ambiguous throughout
   (see `06-mobile-vs-pc.md`).
9. **Missing entirely:** a data-migration and schema-versioning policy (HB-038 asks for "versioning or migration" but nothing defines it),
   limits and budgets (file size, record counts, response time), error-handling expectations beyond persistence, and a rule for who may
   delete data and how it is recovered.
10. **PROD-038 ("no hidden legal/content shortcuts") has no mechanism.** It is the rule that protects the public release, and the only
    enforcement is the manual export pipeline. It deserves a stated process (what is checked, by whom, before a public artifact ships).

## Where these problems stand

*As of 2026-10-15. The problems above are the working review; the decisions are in [`../compliance/DECISIONS.md`](../compliance/DECISIONS.md) and the rules they change are in [`../GRIMOIRE_CONTRACT.md`](../GRIMOIRE_CONTRACT.md). This file does not define requirements.*

| # | Standing | Where | Note |
|---|---|---|---|
| 1 | Open | contract: Overlaps to resolve | Listed, not merged. Needs a maintainer pass. |
| 2 | Partly resolved | DR-012; contract Appendix | Implementation choices are separated. Tagging every rule as invariant, default, permission or principle is not done. |
| 3 | Resolved | contract header | One convention for must and should is stated there. |
| 4 | Decided, not yet implemented | DR-009, DR-010, LIFE-001 to LIFE-005 | The lifecycle requirements are defined; the native application layer is still missing (UX-CORRECT-001, DATA-009). |
| 5 | Resolved | DR-011, DEC-015 | A layer is a dependency boundary; the check on core/rules is the enforcement. |
| 6 | Resolved | DR-010, DEC-014 | A timeline is permitted; state, not replay, is authoritative. |
| 7 | Decided, not yet implemented | DR-017, DEC-020 | An override is per field, sourced and visible (OVERRIDE-001, planned). |
| 8 | Resolved | DR-014, DEC-017 | Platforms are phone, native and wrapper. The original text is unchanged until APP RULES.md is replaced. |
| 9 | Partly resolved | DR-009, LIFE-004 | Versioning and migration are required; limits and budgets, error handling and deletion are still missing. |
| 10 | Open | - | No decision yet on the process that protects public artifacts (PROD-038). |

## Mobile and PC

- **PROD-039 and PROD-040** apply to both. The scope filter is the same; the surface differs.
- **ARCH-033 "Keep the core portable"** is the only rule that speaks to platforms, and it names Android, iOS, Windows and "eventually C++/Qt".
  It predates the native app being the second implementation of the engine. The rule that now matters is the one the parity suites enforce:
  the TypeScript engine is the reference, the C++ engine must agree on every fixture, and an input the C++ engine does not handle must be
  refused, not guessed (see `PARITY-*` in the compliance registry). The document does not say this, and says the opposite in places
  ("C++ may preserve the definition without pretending full support" is the only wording).
- **The layering diagram is the same for both** on paper. In practice the phone app has the application layer (Zustand stores, undo,
  timeline, sync manager); the native app does not yet.
