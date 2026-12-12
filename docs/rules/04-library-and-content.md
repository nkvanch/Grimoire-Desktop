# Library and content packs

*Reference browsing, search and the way installed content is presented.*

- **Source:** Lines 709–923 of the original `APP RULES.md`, reproduced unchanged below.
- **Rule ids:** LIB-001 to LIB-063. The same rules, renumbered and cross-referenced, are in [`../GRIMOIRE_CONTRACT.md`](../GRIMOIRE_CONTRACT.md).
- **Status of each rule** (implemented, verified, planned) is not stated here; see [`../compliance/COMPLIANCE_REPORT.md`](../compliance/COMPLIANCE_REPORT.md).

---

Grimoire — Library Page Rules
19. Fundamental architectural rules
20. The Library is a view of the content registry. It must not maintain its own independent copies of spells, items, classes, or monsters.
21. Installed content packs are the source of definitions. SRD, homebrew, and other authorized content should be displayed using the same registry and resolution mechanisms.
22. The Library is ruleset-aware. D&D 5e 2014, 5.5e 2024, Pathfinder, and future rulesets must retain their own content identities and mechanical interpretations.
23. Library content is read-only by default. Viewing a spell, item, or monster must never modify its canonical definition.
24. Library, Homebrew, and Pack Management have separate responsibilities.
- Library: search, browse, inspect, compare, and reference content.
- Homebrew: create, duplicate, modify, and validate custom definitions.
- Pack Management: install, update, enable, disable, and remove content packs.
6. One content definition, multiple consumers. Character creation, character sheets, DM encounters, and Homebrew should all resolve the same definition rather than copying it into separate application-specific catalogs.
7. The Library must work entirely offline. Installed content must remain searchable and readable without internet access or LAN connectivity.
8. The UI must not invent mechanics. Mechanical values and calculated examples come from the rules engine or stored definitions, not from separate Library-specific calculations.
9. Library page structure
I would recommend this conceptual layout for the C++/Qt desktop application:
Library
Game content and rules reference

Search spells, feats, items, monsters...

Ctrl+K

Classes


Species


Spells


Feats


Equipment


Monsters


Backgrounds


Conditions


All Content




Example results
2024 · All allowed sources

Shield
Spell · Abjuration
SRD 5.2.1


Magic Missile
Spell · Evocation
SRD 5.2.1


Illustrative layout, not a representation of the current implementation.
9. The Library has a unified search interface. Users shouldn't need to know which pack contains something before finding it.
10. Categories provide focused browsing. Users can browse by content type without constructing search queries.
11. Content detail pages use category-specific presentations. A spell should look like a spell, a monster like a stat block, and a class like a progression reference.
12. Desktop layouts should use available screen space. The Qt version can use filters on the left, results in the middle, and a detail/preview panel on the right.
13. Mobile layouts remain compact. Android can use full-screen results and detail views while preserving the same functionality and data.
14. Navigation preserves context. Opening a detail and returning should preserve the user's search, filters, sorting, and scroll position.
15. Content identity, sources, and compatibility
16. Every entry has a stable semantic identity. Display names are not identifiers. Renaming or translating an entry must not break references.
17. Every entry exposes its source. A user should be able to see which ruleset, pack, and version supplied the definition.
18. Different edition versions remain distinguishable. For example, the 2014 and 2024 definitions of the same spell must not be silently merged if their rules differ.
19. Duplicate content is resolved deterministically. The existing content-resolution system determines the active definition using ruleset compatibility and explicit source precedence.
20. Users can inspect alternative definitions when available. If multiple compatible sources supply the same semantic entry, the Library should make the source distinction understandable.
21. Homebrew is searchable alongside SRD content. Valid installed custom content should not be relegated to an entirely separate reference system.
22. Content provenance is preserved. Importing or displaying homebrew must not mislabel it as official, SRD, or Grimoire-original material.
23. Missing dependencies are visible. An entry that references an unavailable feature, spell, or pack should show the unresolved dependency rather than display misleading complete functionality.
24. Unsupported ruleset content must not be silently interpreted under another edition. If compatibility is missing, display that limitation explicitly.
25. Search and filtering
The search system is one of the most important features of the Library. It should support both quick lookup during a session and detailed research while building characters or preparing campaigns.
26. Search works across all installed, visible content. Names, appropriate descriptive text, categories, tags, and supported aliases should be indexed.
27. Exact matches take priority. Searching for a specific spell should not bury that spell under loosely related entries.
28. Partial and tolerant matching are supported. Users should be able to find entries with incomplete names or minor spelling mistakes, without letting fuzzy matches dominate exact results.
29. Search results can be filtered by ruleset, source, and category.
30. Each category supports meaningful filters. A universal filter panel is not sufficient by itself.
Category	Useful filters
Spells	Level, school, class list, casting time, concentration, ritual, components
Monsters	CR/level, creature type, size, source
Items	Equipment type, rarity, attunement, price, source
Classes	Ruleset, source, supported progression
Subclasses	Parent class, minimum level, source
Feats	Prerequisites, feat category, source
Species	Ruleset, size, movement traits
Backgrounds	Proficiencies, granted features, source
Conditions	Ruleset, source
31. Filtering never changes the underlying content. It only changes what the user sees.
32. Sorting is predictable. Name, level, CR, price, and other relevant sorting modes should produce stable, understandable results.
33. Search must remain responsive with large content libraries. Indexing and caching should be used where appropriate, without turning the search index into a second authoritative database.
34. Search state survives navigation. A user researching several spells should not have to repeatedly reapply the same filters.
35. Global quick search should be available. On PC, Ctrl+K should open a quick-search interface from appropriate screens, with keyboard navigation and Enter to open a result.
36. Content detail rules
The detail page should be a trustworthy reference, not merely a plain-text dump of JSON.
Fireball
3rd-level Evocation · Example spell reference
SRD

Casting Time
1 action


Range
150 ft.


Components
V, S, M


Duration
Instantaneous



Description
The spell's source description and mechanically relevant effects appear here, including saving throw, damage, and higher-level casting where applicable.


Referenced conditions and rules


Conceptual reference card. Edition-dependent details must come from the selected source.
34. Content details must be faithful to their source. The Library must not silently rewrite or blend definitions from different editions.
35. Structured mechanics and descriptive text remain distinguishable. A spell description can contain mechanics that the engine does not yet automate. The Library must not imply full automation solely because text is present.
36. Mechanical automation status is visible. Where relevant, distinguish:
- Automated by the engine.
- Tracked by Grimoire but manually resolved.
- Table-resolved.
- Unsupported by the current client.
37. Cross-references are navigable. Clicking a referenced condition, spell, feature, or other installed definition should open that entry.
38. Class progression should be browsable by level. Class and subclass references should show their level-based features, resources, and available choices.
39. Monster stat blocks are reference material, not live creatures. Opening a monster does not create an encounter participant or modify campaign state.
40. Derived explanations belong to the rules engine. Where a detail page shows a calculated example, its value and explanation should come from engine logic.
41. Source and compatibility information should remain accessible. Even a compact detail panel should allow users to inspect the precise content origin.
42. Interaction with characters and campaigns
43. Browsing content never modifies characters. Viewing a feat or spell does not automatically grant it.
44. Applying content uses the appropriate workflow. Adding spells, granting feats, equipping items, or selecting subclasses should pass through character creation, leveling, authorized editing, or another validated application operation.
45. Campaign permission and content availability are separate. An installed spell may exist in the Library while a specific campaign disallows it.
46. Campaign restrictions are clearly indicated. For example, an entry can be marked Allowed, Approval Required, or Blocked for the active campaign.
47. Changing campaign context changes the Library view, not the definitions. The same item can be allowed in one campaign and blocked in another without altering its source data.
48. The Library respects secret campaign data. DM-created secret entries or encounter-specific hidden details must not be transmitted to unauthorized Players merely because a Library UI exists.
49. Publicly installed rules content is not automatically a DM secret. A Player's local SRD monster reference and the DM's undisclosed encounter information are different things. Campaign privacy must protect the latter without pretending that public reference material is inaccessible.
50. Copying a definition for homebrew creates a new identity. An authorized duplicate can be edited through Homebrew, while the original remains unchanged and its source is retained for attribution where needed.
51. Library references must survive unrelated campaign changes. A bookmarked or referenced entry should remain identifiable even when users switch campaigns or screens.
52. Content packs and data integrity
53. Pack installation is an explicit operation. Browsing Library results should not silently install, remove, or modify packs.
54. Pack versions and signatures follow the existing Grimoire format. For first-party signed packs, the C++ loader must match the TypeScript canonical JSON and Ed25519 verification behavior exactly.
55. Unsigned homebrew remains supported under the existing trust policy. It must remain distinguishable from authenticated first-party content.
56. Pack removal never silently destroys dependent user data. References from characters, campaigns, and homebrew should remain recoverable and show the missing dependency.
57. The Library should not rely on a hardcoded SRD catalog. Content added through supported packages must become discoverable without modifying the Library's source code.
58. Indexes and caches are disposable. If a search index becomes corrupted, it should be rebuildable from installed content without losing definitions or user-created material.
59. Content updates must invalidate stale references and previews safely. The UI should not continue displaying an outdated calculated interpretation after its underlying definition changes.
60. Cross-platform architectural rules
61. Android and C++ desktop must resolve content consistently. Given the same pack versions, ruleset, and source precedence, both applications should identify the same active definition.
62. The platforms can use different search implementations. Qt may use a local SQLite full-text index while Android uses its existing search infrastructure. Their user-visible content semantics should agree.
63. Unknown fields must be preserved. A C++ client that does not understand a newer pack field must not rewrite or discard it during compatible import/export or package-management operations.
64. Unsupported mechanics must not produce invented results. The desktop Library may still display a valid definition even when its native rules engine cannot execute every effect, provided the limitation is clear.
65. Reference tests must compare both platforms. Test entry identity, chosen source, compatible ruleset, filtering, and relevant structured detail fields against shared content fixtures.
66. The Library must remain useful without character or campaign data. A fresh installation with only supported content packs should still provide a functional reference library.

67. What the Library should not become
Not the Library's responsibility	Correct location
Editing original SRD definitions	Never; duplicate into Homebrew
Creating custom classes, spells, monsters	Homebrew
Installing or uninstalling packs	Pack Manager
Completing character creation choices	Character Creator
Granting permanent character features	Character management / approval workflow
Applying live damage or effects	Character Sheet / Live Play
Activating encounters	Campaign / DM encounter controls
Changing campaign-wide rules	Campaign Rules
Automatically managing battles	Outside Grimoire's scope
Downloading arbitrary internet content	Not a required Library capability
The Library may provide navigation into those systems, but it should not quietly perform their operations.
10. Mandatory acceptance tests
Test	Expected result
Search for a spell by exact name	Correct installed entry appears prominently
Search with a partial name	Relevant results appear
Switch 2014 ↔ 2024	Correct edition-specific definitions are displayed
Install a homebrew pack	Compatible entries become searchable
Disable/remove a pack	Results update without deleting dependent characters
View a class	Correct features and progression appear
View a monster	Full permitted stat block appears without starting an encounter
Apply spell filters	Accurate results for level, school, components, etc.
Change active campaign	Allowed/blocked indicators update appropriately
Open detail, then go back	Search and scroll position are preserved
Use Ctrl+K on Windows	Quick search opens and supports keyboard navigation
Open unsupported mechanic on C++	Definition remains readable; limitation is shown
Compare C++ and TypeScript results	Same content identity and source resolution
Restart without internet	All installed content remains accessible
Browse DM-private campaign content as Player	No unauthorized campaign secrets are disclosed
These are target requirements, not assertions that the current implementations already meet them.
11. The eight non-negotiable Library rules
If you want to give Codex a shorter set of architectural instructions, I would use these:
12. The Library is a read-only view of the shared content registry.
13. All content comes from installed, versioned packs; never from hardcoded Library catalogs.
14. Ruleset compatibility, source precedence, and semantic identity are mandatory.
15. Search must be fast, accurate, filterable, offline, and accessible throughout the application.
16. Each content type gets an appropriate reference presentation, with source, mechanics, and cross-references.
17. Browsing never mutates characters, campaigns, or content.
18. The Library displays campaign permissions and automation limitations without altering the definitions.
19. Android and C++ must interpret the same content consistently while preserving unknown information.
Final governing rule
Grimoire's Library is a unified, offline-first, ruleset-aware reference system built on the application's installed content registry. It must make game content easy to discover, compare, understand, and reference, while preserving the original definitions, source attribution, mechanical correctness, and separation between browsing, editing, and gameplay.

---

## Problems with this part

1. **It is the longest part and the least testable.** Of 63 rules, about a third describe search quality ("responsive", "tolerant",
   "predictable") without a measurable bar, and several repeat the same instruction in different words (LIB-009, LIB-024, LIB-025, LIB-026).
2. **Platform requirements are hidden among generic ones.** LIB-033 is PC-only ("Ctrl+K"), LIB-059 names Qt's SQLite full-text index, LIB-062
   names the test method for both platforms. None is marked.
3. **It specifies campaign behaviour inside a browsing page.** LIB-044 to LIB-048 (allowed, blocked, approval-required; changing campaign
   context changes the Library view) assume the Campaign Rules engine described in the Campaigns part. That engine is not built natively
   (see below), so this block is currently untestable and, for a user, unreachable.
4. **LIB-005's three-way split (Library, Homebrew, Pack Management) has no third page.** Pack Management is where install, update,
   enable, disable and remove live (LIB-051, LIB-054, LIB-056), and it has no specification.
5. **LIB-056 ("indexes and caches are disposable") describes an index the apps may not have.** If search is a scan of the in-memory
   catalog there is nothing to rebuild, and the rule is vacuous; if an index is added, the rule needs a rebuild test.
6. **LIB-047 and LIB-048 are the same sentence from two angles** ("the Library respects secret campaign data" and "public SRD content is not
   a DM secret"). The second is the clarification the first needs; they should be one rule with the example.
7. **LIB-036 ("mechanical automation status is visible") has four states and no source of truth.** Automated, tracked, table-resolved and
   unsupported-by-this-client are listed, but no data field carries them, so a detail page cannot show them without guessing.
8. **LIB-016 and LIB-018 depend on "the existing content-resolution system"** which is specified only as a four-line precedence (ARCH-011).
   Source precedence between two homebrew records, or between two packs of one ruleset, is not defined.
9. **Missing:** the library as a source for printing/exporting a reference, and a statement of how large a library must stay fast.

## Where these problems stand

*As of 2026-10-15. The problems above are the working review; the decisions are in [`../compliance/DECISIONS.md`](../compliance/DECISIONS.md) and the rules they change are in [`../GRIMOIRE_CONTRACT.md`](../GRIMOIRE_CONTRACT.md). This file does not define requirements.*

| # | Standing | Where | Note |
|---|---|---|---|
| 1 | Open | - | No measurable bar for search responsiveness or tolerance yet. |
| 2 | Resolved | DR-012; contract Appendix | Ctrl+K, the Qt full-text index and the test tool are listed as implementation choices. |
| 3 | Decided, not yet implemented | DR-016, DEC-019 | Pack-level policy is the baseline (CAMP-POLICY-001); per-entry is CAMP-POLICY-002. |
| 4 | Partly implemented | DR-002, PACK-MGMT-001, CONTENT-REMOVE-001 | Imported packs can be switched off and on, checked and removed, with a report of what stopped resolving; an installed pack imported or downloaded again is an update (what a newer version dropped is listed, not removed); no official-pack installer, and the page is still not specified. |
| 5 | Resolved | registry excluded_rules | LIB-056 is excluded: it applies when an index exists. |
| 6 | Open | - | LIB-047 and LIB-048 are not merged. |
| 7 | Decided, not yet implemented | DR-013, HB-CAP-001 | The automation status needs a data field; HB-CAP-001 is planned. |
| 8 | Open | - | Precedence between two homebrew records or two packs of one ruleset is not defined. |
| 9 | Open | - | Export of a reference and library size budgets are unspecified. |

## Mobile and PC

- **LIB-012 / LIB-013** state the layout difference: three panes on desktop (filters, results, detail), full-screen results and detail on
  mobile. The native Library is two panes (list and detail) with category chips, a ruleset toggle and the search box.
- **LIB-033 (Ctrl+K)** is desktop only, and implemented natively as a command palette.
- **Search implementation may differ** (LIB-059). Behaviour is not yet compared across the apps: the parity fixtures compare the engine
  and homebrew compilation, not library queries or ranking (LIB-062 is therefore not met as written).
- **Pack management differs most.** The phone app has an installed-pack registry, an official-pack installer with install / update /
  same-version states, a "stillReferenced" check before removing content, and a per-pack item list. The native app ships its SRD packs
  with the program and verifies them (those cannot be switched off or removed). Packs the person imports are in a registry (2026-11-06):
  the Installed packages dialog lists them, switches them off and on (the records stay stored and are not offered), checks them, and
  removes them, saying first what goes and which characters and campaigns could no longer find what, and afterwards what did. Removal
  deletes only the records no other installed package carries. A pack whose id is installed, imported again or got from a link or a
  catalog (2026-11-11), is offered as an update: Update replaces the records that pack owns, Keep both makes copies, and what a newer
  version dropped is listed but left in place, where the phone removes it. There is no official-pack installer (LIB-051, LIB-054,
  HB-037; PACK-MGMT-001, CONTENT-REMOVE-001).
- **Campaign content policy (LIB-044 to LIB-046) exists on the phone only, and below what the rules describe.** A phone campaign can ban
  whole homebrew packs and list the packs it requires, and a joining player's character is checked against that (a report that never
  blocks). The native app sets the same kind of policy in the room (Room tools, Campaign rules) and publishes it to players, but its campaign record holds none of it. "Approval required" is not modelled at all (bans are per pack, not per entry),
  and I found no allowed/blocked indicator in either Library.
- **Unsigned content:** the pack verifier distinguishes unsigned and unknown-key packs (compliance CONTENT-002); how the window presents
  that distinction to the person is not specified or tested.
