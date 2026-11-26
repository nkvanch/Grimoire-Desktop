# Campaigns and Live Play

*The DM's persistent workspace, and the temporary session that connects it to players.*

- **Source:** Lines 532–708 (Campaigns) and 924–1162 (Live Play) of the original `APP RULES.md`, reproduced unchanged below.
- **Rule ids:** CAMP-001 to CAMP-058 and LIVE-001 to LIVE-075. The same rules, renumbered and cross-referenced, are in [`../GRIMOIRE_CONTRACT.md`](../GRIMOIRE_CONTRACT.md).
- **Status of each rule** (implemented, verified, planned) is not stated here; see [`../compliance/COMPLIANCE_REPORT.md`](../compliance/COMPLIANCE_REPORT.md).

---

## Part A — Campaigns

Grimoire — Campaigns Page Rules
6. Fundamental architectural rules
7. Campaigns are independent of Live Sessions. A campaign exists before, during, and after a Live Session. It must never depend on an active network connection.
8. Creating a campaign must not start hosting. Campaign creation only establishes persistent campaign data. Hosting requires a separate, explicit action.
9. The DM owns the campaign. The DM controls campaign rules, preparation, encounters, permissions, and authoritative campaign decisions.
10. The Player owns their character. Joining a campaign does not transfer character ownership to the DM or Host.
11. The Host owns the temporary network room. The Host manages the connection, not the campaign. Hosting does not automatically grant DM authority.
12. Campaigns are offline-first. The DM must be able to prepare, manage rules, organize encounters, and review campaign information without internet or LAN connectivity.
13. Campaigns are ruleset-aware. Each campaign has an explicit ruleset, compatible content packs, and rules configuration. A campaign must not accidentally mix incompatible edition mechanics.
14. Campaigns reuse existing application systems. Character management, rules evaluation, content packs, effects, and resources should use the same core engine rather than implementing campaign-specific alternatives.
15. Campaigns page structure
I recommend the following structure for both Android and the C++/Qt application.
Campaigns
Persistent campaign library

The Pressure Vault
D&D 5e 2024 · DM-owned campaign4 characters · 3 prepared encounters
Offline


Inside a selected campaign
Overview
Campaign status



Party
Characters and membership



Campaign Rules
Permissions and settings



Encounters
Prepare and manage



Notes
World and session notes



Live Session
Host, join, and play





Proposed organization. The current implementation may not contain all these sections.
9. The campaign library is separate from individual campaign management. Users first see their campaigns, then enter the selected campaign's workspace.
10. Campaign status must be explicit. Distinguish between an offline campaign, one attached to a live room, and an ended session. Never imply a campaign is being hosted merely because it is open.
11. Every campaign has a single coherent management area. Rules, party membership, preparation, notes, and Live Session controls should be reachable from the selected campaign.
12. The overview summarizes rather than duplicates. It should present useful campaign information and navigation without becoming another editor for every system.
13. The interface must adapt to platform size. Mobile can use focused screens; desktop can use navigation panels, wider party tables, and simultaneous preparation views. Their underlying operations remain equivalent.
14. Campaign rules and configuration
15. Campaign Rules are the source of recurring policy. The DM configures character creation restrictions, content permissions, reward behavior, optional rules, and other persistent campaign policies in one place.
16. Ruleset defaults are preserved unless explicitly overridden. Campaign settings modify the selected ruleset; they must not silently change its fundamental behavior.
17. Players can suggest campaign-rule changes. Suggestions should be enabled by default, but only the DM can activate or reject them.
18. Campaign rules can change during a session. A DM may update settings mid-play; changes should ordinarily apply going forward rather than retroactively rewriting resolved events.
19. Content permission is separate from installation. A pack installed on a device is not automatically allowed in every campaign.
20. Support allowed, blocked, and approval-required content. These statuses should apply to compatible packs or specific content where supported.
21. Mechanical eligibility and campaign permission are distinct. A feat can be mechanically legal but prohibited by campaign rules. The UI should explain which restriction applies.
22. Quick Override is not Campaign Rules. A one-time ruling should not permanently modify recurring campaign policy unless the DM intentionally saves it as a rule.
23. Rule changes must not silently invalidate characters. Existing character choices should be preserved, flagged, grandfathered, or explicitly migrated as appropriate.
Campaign economy rules
Grimoire can also support configurable pricing without simulating an economy.
Campaign Price Configuration
Example

Global price modifier
×1.5


Food and lodging
×2.0

Weapons
×1.0

Armor
×1.25


Individual item override
Optional


Illustrative settings. The combination and precedence of modifiers must be defined unambiguously.
23. Price configuration changes prices, not the world. Global, category, and specific-item modifiers are appropriate. Automated supply-and-demand, calendar-driven inflation, or NPC economic simulation is outside Grimoire's scope.
24. Canonical item prices remain unchanged. Campaign-modified prices should be calculated separately from the content pack's base prices.
25. Price precedence must be deterministic. Global/category modifiers and per-item overrides must follow a documented order, with the final price explainable to the DM.
26. Party and character management
27. A campaign references characters without taking ownership of them. Linking a character to a campaign must not destructively replace its standalone character data.
28. The DM sees authoritative campaign character information. During authorized campaign play, the DM needs accurate statistics, HP, resources, conditions, and relevant effects.
29. Players control their public projections. They may conceal or falsify selected information presented to other Players. The DM's authoritative view must remain accurate.
30. Permanent character changes respect the campaign approval policy. Proposed changes normally require the Player to Accept, Modify, or Reject them unless the campaign explicitly allows automatic DM grants or rewards.
31. Requests preserve decision history. Keep the original requested change, the modified version if any, the decision, and its outcome. Do not overwrite the original request.
32. Temporary effects and permanent changes are distinct. The DM should be able to apply live damage, healing, conditions, and temporary effects without using the permanent-change approval workflow.
33. Campaign-specific character restrictions must be understandable. If a character uses disallowed content, the interface should identify the issue without silently deleting selections or features.
34. Campaign preparation and encounters
35. Preparation is persistent and offline. The DM can prepare monsters, encounters, notes, environmental effects, and other information before starting a session.
36. Prepared encounters remain inactive. Attaching a campaign to a Live Session does not automatically activate every prepared encounter.
37. Encounter activation is explicit. The DM chooses when an encounter begins, which prepared creatures participate, and when the encounter ends.
38. Secret and public information are separate. Monster details, hidden objectives, undiscovered threats, DM notes, and unrevealed consequences must have explicit visibility rules.
39. The DM controls what Players discover. The app can track revelations and public encounter state, but must not automatically reveal concealed information because a battle or session started.
40. Campaign notes are not an autonomous world engine. The DM records locations, NPCs, factions, rumors, discoveries, and events. Grimoire does not independently simulate their behavior.
41. Narrative history and technical audit history are different. A campaign log records meaningful story events; an audit history records technical state changes and decisions. Every resource expenditure does not need to become part of the story.
42. Live Session rules
This is the most important architectural boundary on the Campaigns page.
Persistent Campaign
Rules · Party · Notes · Prepared Encounters · History
Explicitly attach/start

Temporary Live Session
Host connection · DM controls · Player synchronization
End session and preserve campaign

Campaign remains available offline


40. Live Session controls belong inside the campaign workspace. Start, join, disconnect, and end-session actions should not be scattered across unrelated screens.
41. Campaign ownership and Host authority remain separate. A DM can prepare a campaign offline and attach it to Host A today and Host B later without transferring ownership.
42. Live Session initiation requires explicit intent. Viewing, restoring, switching, or editing campaigns must not automatically create a LAN room.
43. The room code is for discovery, not authorization. A seven-character room code and QR connection flow should help Players connect, but neither should grant DM authority.
44. Live protocol security must be designed and verified. Versioning, authenticated role grants, confidentiality, and permission enforcement are requirements for secure cross-platform Live Play—not capabilities that should be assumed already implemented.
45. Reconnect must be idempotent. Returning Players must receive the correct state without duplicated effects, requests, resources, rewards, or secret information.
46. Ending Live Play does not delete the campaign. Durable campaign changes are saved appropriately; temporary network/session details expire or are cleared according to their lifecycle.
47. DM and Player Live Play
48. The DM Live Play screen prioritizes awareness. It should make important party statistics and consequences immediately visible, rather than primarily presenting campaign editing tools.
The DM should be able to inspect current/max HP, temporary HP, AC, passive Perception/Insight/Investigation, resistance, vulnerability, immunity, conditions, exhaustion, concentration, death state, major effects, and relevant resource status.
49. Hidden checks remain hidden. The DM should be able to compare a DC or stealth result against passive character statistics without notifying Players or exposing the check.
50. Damage preview informs the DM, not overrides them. Previewing expected HP loss, temporary HP absorption, resistances, or death risk should help prevent accidental mistakes while preserving DM authority.
51. Player Live Play remains their normal sheet. Provide a lightweight Allies, Enemies, and Now view instead of constructing a separate complicated interface.
52. Only permitted information reaches each client. Public projections must not contain hidden DM data. Information should be excluded from unauthorized payloads rather than merely hidden in the UI.
53. No VTT mechanics are required. Encounters do not need maps, movement geometry, automatic range calculations, or line-of-sight simulation. Humans determine affected targets; Grimoire tracks their state and consequences.

54. Persistence and cross-platform rules
55. Campaign data uses versioned, portable contracts. Persist campaign identity, ruleset, dependencies, participants, notes, encounters, decisions, and other durable state with explicit schema versions.
56. Import/export must preserve unknown information. An older C++ desktop client must not silently discard campaign fields it does not yet understand.
57. Campaign operations must be recoverable. Interrupted saves, failed imports, and application crashes should not leave partially updated campaign data.
58. Content dependencies must be explicit. If a campaign references a missing pack, preserve its data and report the unresolved references rather than deleting monsters, items, or features.
59. Desktop and Android use compatible campaign semantics. They can have different UI layouts and storage implementations but must agree on the meaning of rules, state, ownership, and operations.
60. Unsupported desktop features must be visible. If the C++ version cannot yet execute a rule or operation supported on Android, it must preserve the data and indicate the limitation, not silently reinterpret it.
61. Mandatory acceptance tests
Scenario	Expected result
Create a campaign offline	Campaign is created without a server or room code
Restart the application	Campaign, rules, notes, and prepared encounters remain
Create multiple campaigns	Each has independent rules and preparation
Change a campaign rule	New operations use the new setting without silent retroactive changes
Block a content pack	Existing character data is preserved and restrictions are shown
Attach campaign to Host	No campaign ownership transfer or automatic prepared-encounter activation
Start and end Live Play	Persistent campaign survives; temporary room ends
Propose a permanent character change	Accept/Modify/Reject follows campaign policy
Apply temporary damage/effect	Correct state changes without permanent-change approval
Use a hidden check	DM sees result; Player receives no secret notification
Reconnect a Player	No duplicate changes or secret information leakage
Change campaign prices	Modified prices are explainable; canonical prices stay unchanged
Import campaign on desktop	Compatible data is preserved, including unknown fields
Open campaign with a missing pack	No destructive data loss; dependency problem reported
These are proposed acceptance requirements, not claims that the present Android or C++ application has already passed them.
10. The most important rules to give Codex
If we reduce everything to eight architectural principles:
11. A Campaign is persistent; a Live Session is temporary.
12. The DM owns the Campaign, the Player owns the Character, and the Host owns the Room.
13. Campaign creation, preparation, and configuration must work offline without starting networking.
14. Campaign Rules control recurring policy; Quick Override handles one-off exceptions.
15. Prepared encounters remain inactive until explicitly activated.
16. The DM sees authoritative information; Players receive only authorized public projections.
17. The Campaigns page organizes preparation and ownership; Live Play concentrates on DM awareness and actual play.
18. All campaign state must be portable, recoverable, versioned, and protected against silent data loss.
The governing rule for Grimoire's Campaigns page:
The Campaigns page is the DM's persistent workspace for organizing a tabletop campaign: its rules, party, content, preparation, encounters, and history. Live Sessions temporarily connect that campaign to Players without changing ownership. Grimoire tracks state and consequences, while the DM and Players retain control over the story, decisions, and physical game.

---

## Part B — Live Play

Grimoire — Live Play Rules
20. Fundamental architectural rules
21. Live Play is an extension of a campaign, not a separate campaign system. It uses the campaign's existing rules, characters, encounters, permissions, and content.
22. A Live Session is temporary; the campaign is persistent. Ending or disconnecting from a session must not destroy characters, campaign preparation, history, or durable game state.
23. Live Play must not start automatically. Opening a campaign, viewing a character, or restoring the app cannot implicitly start hosting or joining a room.
24. Live Play is table-first. Physical dice, verbal communication, miniatures, written notes, and DM rulings remain fully supported.
25. Digital dice are optional. No gameplay operation should require a roll to be made inside Grimoire when an externally rolled result can be entered.
26. Live Play tracks outcomes, not physical battlefields. Grimoire handles HP, effects, resources, initiative, conditions, requests, and other state changes. It does not calculate movement, range, positioning, or line of sight.
27. No autonomous DM decisions. The application may calculate and warn, but it must not independently decide enemy actions, player choices, encounter outcomes, or narrative consequences.
28. The existing rules engine remains authoritative for mechanics. Live Play must not implement independent combat, damage, resource, or condition calculations.
29. Live Play page structure
I recommend separating the operational interface by role while retaining one underlying session system.
Campaign Live Session
Room · Participants · Shared authoritative state
Host
Connection and room management


DM
Party awareness and game operations


Player
Character sheet and public session state



Host, DM, and Player are permissions, not mutually exclusive device types. A person may hold Host+DM when explicitly authorized.
9. Each role has an appropriate interface. Host controls networking, DM controls gameplay operations, and Players primarily use their normal character sheets.
10. Do not make Live Play a second character sheet. Reuse existing character presentation and operations rather than duplicating the whole character system inside Live Play.
11. Information density follows role needs. The DM needs a compact overview of many characters; a Player needs an understandable view of their own character and permitted public state.
12. The interface must remain functional offline when disconnected. Existing local character and campaign functionality must not become inaccessible merely because a network connection ends.
13. Connection state must be explicit. Show whether a user is connected, reconnecting, disconnected, hosting, or no longer participating in an active room.
14. DM Live Play — the highest priority
The primary objective of DM Live Play is situational awareness.
The DM should be able to understand the current condition of the party without repeatedly asking Players for their statistics.
DM — Party Overview
Illustrative desktop design
Round 4

Fighter — Level 5
Concentrating: No

HP
12 / 44


Temp HP
5


AC
18


Exhaustion
0



Passive Perception / Insight / Investigation
16 / 12 / 11


Poisoned
Resists Fire
Second Wind 1/2


Damage / Heal

Effects

Hidden Check


Example values and layout only; not a representation of the current application.
14. The DM sees authoritative character statistics. Public-facing character disguises or hidden information must not compromise the DM's operational view.
15. Critical statistics are visible without opening every sheet. HP, maximum HP, temporary HP, AC, conditions, exhaustion, concentration, and important status should be immediately accessible.
16. Passive scores are first-class information. Passive Perception, Insight, and Investigation must be visible or accessible directly from the DM overview.
17. Defensive properties are accessible during damage resolution. Resistances, immunities, vulnerabilities, and relevant active effects must be easy to inspect.
18. Important resources are not arbitrarily truncated. If a character has numerous resource pools, the DM must be able to inspect all relevant ones, with sensible prioritization rather than hiding everything after the first three.
19. The DM can identify vulnerable characters immediately. Low HP, zero HP, death-save status, major conditions, and other dangerous situations should be apparent without extensive navigation.
20. Warnings provide information, not decisions. Grimoire can highlight risk, but it must not block a valid DM decision or secretly adjust an encounter's difficulty.
21. Fast operations matter more than decorative dashboards. Damage, healing, effects, conditions, and resource adjustments should require minimal interaction.
22. Hidden checks and surprise
23. The DM can perform hidden passive checks without Player involvement. The interface should allow comparison of a DC or opposing result against appropriate passive scores.
24. Hidden checks do not notify Players by default. Players should not receive messages, animations, or network signals indicating that a secret check occurred.
25. Checks use authoritative statistics. Character disguises visible to other Players must not affect what the DM uses for these calculations.
26. Results are understandable. The DM should see who satisfies the relevant comparison and why, including modifiers or special rules when supported.
27. The DM controls disclosure. Passing a passive check does not force Grimoire to narrate a discovery or reveal a concealed monster, trap, or plot detail.
For example, if the DM enters a stealth result of 15, Grimoire can privately compare it with each party member's passive Perception. The DM then decides what that means in the scene.
28. Damage preview and consequences
29. Damage can be previewed before commitment. The DM should see the expected outcome on the target's state without modifying it yet.
30. Damage preview uses actual engine mechanics. Temporary HP, resistance, vulnerability, immunity, and applicable effects must be accounted for where supported.
31. Potentially lethal outcomes must be understandable. The preview should indicate when a target may drop to zero HP, suffer relevant zero-HP consequences, or face death-related risks.
32. Preview is not automatic encounter balancing. Grimoire must never secretly reduce damage to protect a character.
33. A confirmed operation changes state once. Repeated clicks, reconnects, or duplicate messages must not apply the same damage twice.
34. The result should be explainable. For example, 20 fire damage reduced to 10 by resistance, 5 absorbed by temporary HP, and 5 removed from current HP.
35. Player Live Play
Players should not need to learn an entirely new interface just because they joined a session.
Their primary interface should remain their Character Sheet, supplemented by a small live information area.
Player — Live Play
Character sheet with shared session information

Now
Round 4

Current turn: Goblin Captain
Visible environmental effect: Heavy fog

Allies

Fighter · Injured
Cleric · Healthy
Rogue · Unknown


Enemies

Goblin Captain
Unknown Creature
Only revealed data



Conceptual Player interface. The exact public information depends on campaign visibility permissions.
33. Players retain their normal Character Sheet. Live Play adds session awareness, not an entirely separate character-management experience.
34. Allies shows authorized public information. A Player sees only what each other Player is permitted to share.
35. Enemies shows DM-disclosed information. Names, portraits, conditions, and approximate HP state may appear when revealed. Exact statistics remain hidden unless the DM permits them.
36. Now shows current shared state. Round, current turn, public environmental effects, and connection information belong here.
37. Players may hide or falsify public-facing character information. Other Players can receive the chosen projection without being told that a private value differs.
38. Public projections never replace authoritative state. The DM and rules engine must still operate on the actual permitted character data.
39. Unrevealed monsters remain unrevealed everywhere. Initiative banners, notifications, logs, status updates, and reconnect payloads must not accidentally expose hidden creature names.
40. A Player sees only authorized information about effects. A secret DM effect may influence their character mechanically without disclosing the hidden source or explanation.
41. Host, DM, and Player authority
42. Host, DM, and Player are independent roles. A Host manages the room; the DM owns campaign decisions; a Player owns their character.
43. Hosting does not automatically grant DM permissions. Host-only, DM-only, Host+DM, and Player configurations must be supported according to explicit authorization.
44. A room code is not authentication. A seven-character code, QR code, or direct IP address should enable discovery/connection, not grant campaign or DM authority.
45. Role authorization must be enforced at the protocol boundary. Hiding a button is not sufficient protection against an unauthorized operation.
46. The Host must not automatically receive DM secrets. Network coordination and game authority are distinct. The protocol must be designed accordingly.
47. A Player cannot promote themselves to DM or Host. Joining, reconnecting, or modifying a local message must not create authority.
48. Campaign ownership survives Host changes. A DM can use one Host today and another later without transferring the underlying campaign.
49. Permanent character changes follow campaign policy. DM-proposed permanent changes use Accept, Modify, or Reject unless an explicitly enabled automatic-grant policy applies.
50. Temporary live consequences do not require the permanent-change workflow. Damage, healing, conditions, and other authorized operational effects can be applied by the DM.
51. Encounters, initiative, and effects
52. Prepared encounters are inactive until activated. Starting Live Play must not automatically spawn or activate prepared monsters.
53. Initiative and turns are tracked, not simulated. Grimoire identifies whose turn it is and maintains round/turn-based state, but does not choose actions.
54. Effects have explicit lifecycle states. Active, Due to End, and Ended must remain distinguishable.
55. Multi-target effects retain individual target state. The DM must be able to end an effect on one target without necessarily ending it for all targets.
56. Public and secret effects remain separate. The effect system must support visibility rules without duplicating its underlying mechanical implementation.
57. Per-turn and per-target history is supported where rules require it. For example, damage taken since the previous turn or whether a once-per-turn feature has already triggered.
58. Manual target membership is valid. The table determines who is within an aura or spell area; Grimoire tracks and applies the associated effects to selected targets.
59. Resource use and action costs follow the rules engine. Action, bonus action, reaction, spell-slot expenditure, feature charges, and other costs must not be independently handled by Live Play UI.
60. Encounter completion is explicit. Ending an encounter must resolve or preserve effects according to their actual lifecycle rather than blindly deleting every active consequence.
61. LAN synchronization and security
This area needs particular care because the current TypeScript LAN implementation, as previously described, does not yet have a complete authenticated and encrypted protocol.
The following are target architectural requirements, not claims of current functionality.
62. The live protocol is versioned. Android and C++ must know whether they can safely communicate before exchanging game state.
63. The protocol authenticates participants and authority. Reconnect tokens, role grants, and privileged operations must have appropriate validation.
64. Sensitive session data requires confidentiality protection. LAN access alone must not be treated as sufficient security.
65. Every participant receives an authorized projection. Clients must not receive the full campaign state and merely hide secret portions in their interface.
66. Mutations are applied through the authoritative state pathway. The network must not create a second, inconsistent method of changing character and campaign state.
67. Reconnect is idempotent. Duplicate, delayed, stale, or replayed messages cannot duplicate resource spending, damage, effects, grants, or decisions.
68. Reconnection restores the correct visible state. Pending requests, active effects, initiative, public enemy states, and other relevant information must reappear consistently.
69. Unstable connections do not cause silent data loss. The UI must distinguish locally pending operations from accepted authoritative changes.
70. Session secrets do not leak through logs, errors, or synchronization metadata. Security must be tested below the presentation layer as well as through the UI.
71. Cross-platform parity is required. Android Players must be able to join a C++ Windows/Linux Host when the clients support compatible versions of the same protocol.
72. Logging, persistence, and usability
73. Narrative logs and technical audit records are separate. A campaign log should contain meaningful events, while technical records track state changes and decisions.
74. Not every dice roll belongs in campaign history. The DM decides which events are narratively important.
75. Undo and correction operations must be safe. Corrections should use the authoritative state system and remain consistent across connected clients.
76. Session closure preserves durable state. Characters, campaign changes, appropriate active effects, and other persistent consequences must survive. Temporary room credentials and connections do not.
77. Desktop and mobile interfaces should be role-optimized. The Windows/Linux DM view can use dense party tables and side-by-side encounter controls. Android Players should have a focused, touch-friendly experience.
78. Live Play must remain usable under real tabletop conditions. Important operations should require few interactions, information should be legible, and the UI should avoid unnecessary animations or interruptions.
79. Every important state change must have an identifiable origin. Grimoire should distinguish Player actions, DM operations, rules-engine consequences, and corrections for debugging and accountability.

80. Required acceptance tests
These are the tests I would require before considering Live Play reliable.
Test	Expected result
Create a campaign offline	No session or server starts
Start a Live Session	Hosting occurs only after explicit action
Join as Host-only	No automatic DM authority
Join as Player	No DM controls or secret data
View DM party overview	Critical character stats are accurate
Perform hidden passive check	DM gets the result; Player receives no notification
Preview potentially lethal damage	Correct consequences shown without applying damage
Apply confirmed damage	Exactly one authoritative mutation
Hide/falsify a Player's public HP	Other Players see projection; DM sees real HP
Reveal an enemy	Only authorized enemy fields appear
Keep monster identity secret	Name absent from banners, logs, and Player payloads
Apply an effect to three targets	Each target maintains independent lifecycle state
Reconnect during an encounter	State restored without duplicates
Disconnect while a request is pending	Request history and state survive correctly
End Live Session	Campaign and character state remain
Windows Host ↔ Android Player	Compatible protocol, correct sync, correct role permissions
Attempt unauthorized operation	Rejected by protocol, not only UI
Lose network connection	No silently accepted or duplicated operations
These tests should combine rules-engine fixtures, network integration tests, Android Maestro tests, and Qt desktop tests. A single-device Maestro pass cannot establish that multi-device LAN synchronization is correct.
12. Recommended implementation priority
Because Live Play has many interconnected systems, I would not try to implement all 75 rules simultaneously.

Priority 1 — DM Awareness
Authoritative party cards, complete critical statistics, passive-check helper, damage preview, and fast damage/healing/effects operations.




Priority 2 — Player Live Experience
Normal character sheet with Allies, Enemies, and Now; correct public projections, monster masking, and session visibility.




Priority 3 — Protocol Correctness and Security
Versioning, authentication, confidentiality, authorization enforcement, reconnect safety, and protection against secret-data leakage.




Priority 4 — Cross-Platform Live Play
C++ Windows/Linux hosting, Android Player joining, compatible state synchronization, and full interoperability testing.



13. The ten non-negotiable Live Play rules
If you need a compact architectural contract for Codex, I would use these:
14. Live Play exists primarily to improve DM awareness, not automate tabletop gameplay.
15. DM, Host, and Player are separate authorities that must be enforced beyond the UI.
16. Live Sessions are temporary; campaigns and durable character state persist independently.
17. The DM receives authoritative state, including passive scores, defenses, effects, and relevant resources.
18. Hidden checks and concealed information must not be revealed to Players accidentally.
19. Damage previews expose consequences without taking decisions away from the DM.
20. Players retain their normal Character Sheets with compact Allies, Enemies, and Now information.
21. All changes use the existing rules engine and authoritative mutation pathway, with idempotent synchronization.
22. Each client receives only its authorized projection; secret information must be absent from unauthorized payloads.
23. Android and C++ desktop must follow the same versioned Live Play contracts, with no silent differences in game state or permissions.
Final governing rule
Grimoire Live Play connects the DM, Players, and Host around a shared game state. It gives the DM the information needed to run encounters accurately, lets Players manage their characters naturally, and tracks rules consequences without replacing human decisions. Every operation must respect ownership, privacy, mechanical correctness, and cross-platform consistency.

---

## Problems with this part

1. **The same authority model is stated four times.** DM owns the campaign, Player owns the character, Host owns the room: PROD-005 and
   PROD-006, ARCH-019, CAMP-003 to CAMP-005, LIVE-041 to LIVE-043. Four statements will diverge; one should be the definition and the
   others should point at it.
2. **Security is specified inside a screen description.** LIVE-059 to LIVE-068 (versioning, authentication, confidentiality, projections,
   idempotence, no leakage) and CAMP-043 and CAMP-044 are protocol requirements, not Live Play page rules. They should live in a protocol
   section that both pages cite. The text itself says they are "target requirements, not claims of current functionality", which is honest
   and also means the page cannot be checked off.
3. **Implementation detail is written as a rule.** "A seven-character room code" (CAMP-043, LIVE-043) fixes a length that belongs to the
   protocol version, and QR is an input method, not a requirement.
4. **LIVE-007 ("no autonomous DM decisions") and the initiative rules need a line drawn.** Skipping a monster at 0, ordering by initiative
   and ending effects when due are automation; the rule does not say which are "tracking" and which are "deciding".
5. **CAMP-044 and ARCH-024 say "never trust client-declared authority"; the shipped protocol has none to trust.** There is no
   authentication, role grants are by name, and the native host listens on all IPv4 interfaces. That is accurate to the document's own
   "planned" status, but nothing in the page states the interim rule (for example "LAN only, trusted table") so a user could host on a
   public network without a warning.
6. **The acceptance lists mix levels.** "Create a campaign offline" is a unit-level check; "Windows Host ↔ Android Player" is an
   interoperability test with no harness in either repository; "Lose network connection: no silently accepted or duplicated operations"
   needs a fault-injection tool nobody has written.
7. **CAMP-023 to CAMP-025 (price configuration) and CAMP-018 to CAMP-021 (content permission) describe a rules engine for campaigns.** The
   section is specified in detail, including precedence. Pricing is built in neither app. Content permission is partly there on the
   phone (pack bans, required packs, a join-time compatibility check) and, natively, only in the room's Campaign rules, not on the campaign record; "approval required" is in neither. This is the
   largest block of specified-but-absent behaviour in the document.
8. **LIVE-071 ("undo and correction") conflicts with the decision that undo must not be assumed.** The contract now says a correction path is
   required and undo is one way (DEC-004); the page still reads as if undo exists.
9. **CAMP-030 (requests preserve decision history: original, modified, decision, outcome) specifies a data shape that is not defined
   elsewhere.** It matters for audit (LIVE-069) and for LIVE-064 (reconnect must not duplicate a decision), and no schema exists.
10. **Roles are per device in places and per person in others.** "A person may hold Host+DM when explicitly authorized" (LIVE-041 area)
    versus "Host-only, DM-only, Host+DM and Player configurations must be supported" implies four configurations with different screens;
    only the DM's single-device case is built natively.

## Where these problems stand

*As of 2026-10-15. The problems above are the working review; the decisions are in [`../compliance/DECISIONS.md`](../compliance/DECISIONS.md) and the rules they change are in [`../GRIMOIRE_CONTRACT.md`](../GRIMOIRE_CONTRACT.md). This file does not define requirements.*

| # | Standing | Where | Note |
|---|---|---|---|
| 1 | Decided, not yet implemented | DR-003, DEC-009 | DM authority lives with the campaign; the other statements refer to it. |
| 2 | Decided, not yet implemented | DR-007, DEC-018 | Protocol requirements are separate from the screens; the current implementation is trusted-network testing only. |
| 3 | Resolved | DR-008, DEC-013 | The code format is an implementation choice. |
| 4 | Decided, not yet implemented | DR-018, DEC-021 | Tracking is allowed, deciding is not (ENC-TRACK-001). |
| 5 | Decided, not yet implemented | DR-007, LIVE-TRUST-001 | The behaviour is documented; the window does not yet say it (planned). |
| 6 | Decided, not yet implemented | DR-015 | LIVE-INTEROP-001 and LIVE-FAULT-001 added (planned). |
| 7 | Decided, not yet implemented | DR-016, DEC-019 | Pricing is in neither app; content policy baseline decided (CAMP-POLICY-001). |
| 8 | Resolved | DEC-004, LIFE-003 | A correction path is required; undo is one mechanism. |
| 9 | Open | - | The data shape of a request with history (CAMP-030) is undefined. |
| 10 | Decided, not yet implemented | DR-003 | Roles are assigned explicitly; a host-only configuration is LIVE-AUTH-001 (partial). |

## Mobile and PC

- **LIVE-073 names the difference directly:** the Windows/Linux DM view can use dense party tables and side-by-side controls; Android
  players get a focused, touch-friendly view. CAMP-013 says the same for campaigns.
- **Who can do what today.** The phone app has both sides: a DM section (dashboard, encounters, monsters, encounter builder), a live
  area (host, DM, player, prepare), a LAN server, client and discovery, and a sync manager. Its campaign record also carries rules,
  banned and required packs, quests and a session log. The native app has the DM side: a campaign book (party, saved fights, notes), a
  fight tracker in initiative order, and a room it can host. I found no player-side live screen in it; players are expected to use the
  phone app.
- **Interoperability is claimed and not tested.** LIVE-068 ("Android players must be able to join a C++ Windows/Linux Host") rests on the
  native host answering a scripted session exactly as the phone's host does (compliance SESSION-001). There is no test with a real phone
  client and the native host.
- **Reconnect is persistence-based on the PC.** A kept room restores its players with their tokens when the DM opens it again
  (PERSIST-005); delayed or replayed messages are not tested.
- **The DM's phone vitals card is built natively but was never seen with a real report from a device** (no real-phone test has been run).
- **Correction path:** the phone has undo/redo and a persistent timeline; the native app has neither (UX-CORRECT-001).
- **Campaign rules, permissions, pricing and suggestions** (CAMP-014 to CAMP-025): the phone's campaign has a rules object and pack-level
  content policy; the native campaign record has none, though the room's Campaign rules set it when a campaign is linked; pricing is in neither; player suggestions I did not find in either. The request approval
  flow (CAMP-029) lives in the session layer on both, and the native side is tested for the stale-request case.
- **Join code:** the comment on the phone app's `Campaign` type still describes a 6-digit code; the rules say seven characters; the native
  room code encodes the host's address. The three should be reconciled in the protocol definition.
