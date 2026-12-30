# Contracts between the phone app (TypeScript) and the desktop app (C++)

The two apps share files and behaviour, not code. Everything below is a contract: a change to it needs a version bump or a
compatibility fixture, in the TypeScript project and here.

## Formats

| Contract | Identity | Version | Defined by (TypeScript) | Handled here |
|---|---|---|---|---|
| Character file | `"format": "grimoire-character"` | `version: 1` | `src/io/characterPortable.ts` | `core/io/CharacterDocument` |
| Content pack | manifest `manifestVersion` | `1` | `src/engine/contentPackManifest.ts` | `core/io/PackVerifier` |
| Pack signature | `grimoire-pack-signature-v1` | v1 | `src/content/packSigning.ts` | `core/io/PackVerifier` |
| Canonical JSON | sorted keys (UTF-16 order), JavaScript string and number text | n/a | `canonicalJson` in `contentPackManifest.ts` | `core/io/CanonicalJson` |
| Parity fixtures | `fixtureVersion` | `1` | `src/engine/__tests__/parityExport.test.ts` | `tests/test_parity.cpp` |
| Homebrew package | `packType: "content-pack"`, `formatVersion: 1` | `schemaVersion: 1` | `src/engine/backup.ts` (`createPackageContentPack`) | `core/storage/HomebrewLibrary` |
| Backup | `packType: "backup"`, `formatVersion: 1`; campaigns, prepared fights and house rules in a top-level `desktop` member (`formatVersion: 1`) that both apps write. A campaign carries its `pages` (each with the `folder` it is in, if any), `pageFolders` (the folders' names, so an empty one stays), and `campaigns.pictures` the pictures they name (base64 by name); its `board` is the desktop's only, and a phone does not keep it. A phone adds `phoneCampaign` (in a campaign) and `phoneEncounter` (in a fight), kept here and written back, and `looseFights` (fights of no campaign), named after a restore and left in the file | n/a | `src/engine/backup.ts`, `src/engine/desktopBackup.ts` | `core/app/Backup` |
| Homebrew drafts | `DraftTrait`, Feat/Spell/Item drafts | n/a | `src/content/traitCompiler.ts`, `src/content/homebrewCompile.ts` | `core/ruleset/dnd5e/homebrew/Homebrew` |
| Editing a homebrew item, one from a pack included | what an item record says in the words of the form, and the record after the form is saved: what changed in the form changes where the record keeps it, the rest stays (`item-edits.json`, whole record compared). A species, a subrace and a background keep what their saved draft did not make the same way (no shared fixture: each app tests its own form) | `fixtureVersion` `1` | `src/content/itemEdit.ts`; `src/content/homebrewCompile.ts` | `core/ruleset/dnd5e/homebrew/ItemEdit`, `tests/test_item_edit.cpp`; `ui/HomebrewViewModel.cpp` `fromElsewhere` |
| Homebrew Test | a compiled record applied to `makeEmptyEntity` at level 1 (`homebrew-test` fixtures) | n/a | `app/homebrew/*-builder.tsx` (`runTest`), `testAfterEntity` in the parity scenarios | `core/ruleset/dnd5e/homebrew/Preview` |
| Sheet changes (equip, attune, bag, coin, conditions, death saves) | a prepared character plus one sheet handler, then the recompute (`sheet-operation` fixtures, whole entity compared) | n/a | `src/engine/inventory.ts`, `conditions.ts`, `combat.ts` `recordDeathSave`, handlers in `app/sheet/[id].tsx` | `core/ruleset/dnd5e/rules/Sheet`, `ui/CharacterViewModel`, `qml/SheetBag`, `qml/SheetStatus` |
| New character (species, background + Origin feat, class, levels, subclass) | a spec {class, species, background, stats, level, subclass, and what the species and the background let the player pick: `ancestryId`, `speciesAbilities`, `backgroundAbilities` in the order picked} plus the packs (`creation` fixtures, whole entity compared) | n/a | `src/content/provider/createCharacter.ts`, `src/engine/originFeat.ts` | `core/ruleset/dnd5e/rules/Creation`, `ui/CharacterViewModel::createNew`, `qml/NewCharacterDialog` |
| Wild Shape (2014 picker, forms, form hit points, damage; a 2024 form has none of its own, `beastHpMax: 0`, and the character's are used) | a Druid entity plus an op (`sheet-operation` / `card-use` fixtures, whole entity compared); forms are `pack.rules.beastForms.records` | n/a | `src/engine/wildShapeForms.ts`, `combat.ts` startWildShape / endWildShape / applyWildShapeDamage, `pipeline.ts` beast form branches | `core/ruleset/dnd5e/rules/WildShape`, `Hitpoints::applyWildShapeDamage`, `EffectPipeline` (form stats, armor, speeds, senses, defenses), `Cards` (picker, beast attacks) |
| Homebrew condition (builder, Test) | a draft {name, description, traits} compiled to {id, name, description, features, rulesetId} (`homebrew-condition` and `homebrew-test` kind condition fixtures) | n/a | `src/content/homebrewCompile.ts` compileConditionFields, `app/homebrew/condition-builder.tsx` | `core/ruleset/dnd5e/homebrew/Homebrew` compileConditionFields, `Preview`, `ui/HomebrewViewModel`, `qml/HomebrewPage` |
| Spell list (builder) and the spell pool of a choice | a list draft compiled to {id, name, description, classId, spellIds, rulesetId}; the ids a spell choice offers with a list in play (`homebrew-spelllist` and `spell-pool` fixtures) | n/a | `src/content/homebrewCompile.ts` compileSpellListFields, `spellChoiceFilter.ts` spellPickerPool, `app/homebrew/spell-list-builder.tsx`, `SpellChoicePicker.tsx` | `core/ruleset/dnd5e/homebrew/Homebrew`, `core/ruleset/dnd5e/rules/Choices` spellChoiceOptions, `ui/HomebrewViewModel`, `qml/HomebrewPage`, `qml/CharacterSheet` choice dialog |
| Homebrew monster (builder, Test) and spawning a monster | a draft compiled to a stat block {cr, size, type, stats, hp, ac, speed, features, savingThrows, skills, senses, languages, legendaryActions, resources}; a template spawned into a live entity (`homebrew-monster` and `monster-spawn` fixtures) | n/a | `src/content/homebrewCompile.ts` compileMonsterFields, `src/engine/monsterFactory.ts`, `app/homebrew/monster-builder.tsx` | `core/ruleset/dnd5e/homebrew/Homebrew`, `core/ruleset/dnd5e/rules/Monster`, `Preview`, `ui/HomebrewViewModel`, `qml/HomebrewPage` |
| Subrace attached to an existing species (builder, Test) and creating a character with one | a draft {name, abiBonuses, traits, pendingChoices} compiled for a parent species (`homebrew-subrace` and `homebrew-test` kind subrace fixtures); a character made with a species' own or an attached subrace (`creation` fixtures with `subraceId`) | n/a | `src/content/homebrewCompile.ts` compileSubraceFields, `src/content/provider/createCharacter.ts`, `app/homebrew/subrace-builder.tsx`, `app/creation/race-detail.tsx` selectRace | `core/ruleset/dnd5e/homebrew/Homebrew`, `core/ruleset/dnd5e/rules/Creation`, `ItemCatalog::subracesOf`, `qml/HomebrewPage`, `qml/NewCharacterDialog` |
| Multiclass proficiencies of a homebrew class | the class record's `multiclassProficiencies` {armor, weapons, tools, languages, and `choices` the player makes ("one skill of your choice")}, granted when the class is taken after the character's first level (`homebrew-class` and homebrew level fixtures) | n/a | `src/content/homebrewCompile.ts` compileClassFields, `app/homebrew/class-builder.tsx`, `engine/leveling.ts` levelUpClass | `core/ruleset/dnd5e/homebrew/Homebrew`, `core/ruleset/dnd5e/rules/Leveling`, `qml/HomebrewPage` |
| Feature pool of a homebrew thing ("pick N options, each granting a feature") | the choice definition: `kind: feature_pool`, `pool` of {id (the option's feature id), label, value (feature attributed to the owner), requires (minimum class level)}, `replace` {timing, rule}, and `authoredOptions` (the option drafts, so the editor reopens it; ignored by the engine). An option cannot keep a use counter or grant spells of its own (refused in validation). Resolved through `applyPoolChoice` like a pack's pool (`homebrew-featurepool`, `featurepool-resolve` fixtures) | n/a | `src/content/featurePoolChoice.ts`, `engine/leveling.ts` applyPoolChoiceToEntity / replacePoolOption | `core/ruleset/dnd5e/homebrew/Homebrew` (draftChoiceToDefinition and friends take a `ChoiceOwner`), `core/ruleset/dnd5e/rules/Choices`, `qml/ChoiceList`, `qml/TraitEditor` |
| Package import review (a `.grimoire-pack`) | what is checked before anything is saved: envelope and version, unknown content types, entry cap, every record against its builder's validator, duplicate ids, a subrace's `parentId` and a subclass's `classId`; warnings for unknown rulesets and for references that are neither in the package, on the device nor official; each record that matches one on the device is identical (skipped) or a conflict resolved keep_local / replace / copy (a copy gets a new id and every reference to it in the package is rewritten). A skipped record is listed as this package's too when another installed package lists it (so removing one leaves it to the other), and stays the person's own when none does. An update replaces by default what the package brought itself and what it shares only with packages by the same named author; a record another author's package lists too stays as it is. The plan lists what is saved (`package-import` fixtures; copy ids are supplied by the fixture, the apps generate their own) | n/a | `src/engine/packageValidation.ts`, `engine/packageConflicts.ts`, `engine/contentDependencies.ts`, `io/packageIO.ts`, `app/homebrew/import-package.tsx` | `core/homebrew/PackageImport`, `HomebrewStore::saveAll`, `ui/HomebrewViewModel` reviewPackage/confirmImport, `qml/HomebrewPage` review |
| Compliance (requirements and evidence) | `docs/GRIMOIRE_CONTRACT.md` (rules with stable ids), `docs/compliance/requirements.json` (claims, owners, evidence), `tools/compliance/report.py` (the generated report). A claim is verified only when its linked tests ran and passed on this commit and platform | n/a | n/a | `tests/*` tagged `[req-<id>]`, `tools/compliance/` |
| Armor that states its class, fighting styles on weapon attacks, prepared-spell column (2026-11-18) | on a worn item copy `statedAc` (the AC effect of an armor or shield whose definition carries none); in `derived.attackBonuses` `damageDieRule` (`reroll_1_2` or `min_3`, Great Weapon Fighting) and `offHandDamageBonus`; on a weapon card `damageDieRule` and `layer3`, and the off-hand card `<instance id>_offhand_attack`; on a class record `preparedSpellsByLevel` (20 numbers) | n/a | `src/engine/itemMechanics.ts` statedArmorAc, `inventory.ts` equipItem (one armor, one shield), `weaponAttackBonuses.ts`, `actionCards.ts`, `levelingSpells.ts` preparedSpellCount | `core/ruleset/dnd5e/content/Items` statedArmorAc, `rules/Sheet` equipItem, `rules/EffectPipeline`, `rules/Cards`, `rules/PreparedSpells` |
| Live session (the room) | newline-delimited JSON over TCP 7743: `peek`, `hello`/`welcome`, `op`/`result`, `event`, `snapshot`; room code = IPv4 in a 32-letter alphabet | n/a | `src/session/host.ts`, `state.ts`, `roles.ts`, `src/sync/discovery.ts` | `core/ruleset/dnd5e/live/SessionHost` (parity: `tests/fixtures/parity/session.json`), `core/ruleset/dnd5e/live/EncounterBridge`, `ui/SessionService` |
| Live session packets (formats) and the sealed transport | `packets` table in `hello`, `welcome`, `peek` and `peek_result` (no table: format 1 of every baseline packet); packets `secure_hello`, `secure_welcome`, `sealed` | baseline format 1 (the phone app today), `peek_result` format 2, sealed transport 1 | `src/session/host.ts`, `peer.ts`, `types.ts` (baseline) | `core/ruleset/dnd5e/live/Packets`, `SealedTransport`, `SessionHost`, `SessionPeerClient`; vectors `tests/fixtures/parity/session-sealed.json` |

A file with a newer `version` than this app reads is refused with a plain message. It is never half read and written back.

## Live session protocol: packet formats, identity, and the sealed transport

*LIVE-SEC-001, LIVE-SEC-002, LIVE-SEC-003 (2026-11-06). The rule for all three (DR-021, DEC-024): the person is asked for nothing beyond the room code. Everything here is settled by the two devices in the first packets.*

### Compatibility is by packet, not by app version

An app version says little about whether two devices can talk; what matters is whether each can read the packets it is sent. So each kind of packet has its own **format number**.

- The packets both apps spoke before there were numbers are **format 1**, the baseline: `hello`, `welcome`, `error`, `peek`, `peek_result`, `op`, `result`, `event`, `snapshot`, `resync`. A peer that says nothing reads format 1 of each, and is answered with exactly the packets it always got (the scripted-session parity test, `SESSION-001`, pins this).
- A packet that changes gets a higher format; a new kind gets a new type. An **optional member** that a reader may leave unread without
  getting anything wrong is not a change of format: every reader already ignores members it does not know (the room copies only the
  fields it knows of an operation's body). One so far: `player.report_character` may carry `rulesetId` (text, at most 64 characters, else
  the operation is malformed), the character's ruleset, so the DM is told when it is not the campaign's (decision of 2026-11-25: a
  campaign's rules version is a notice, not a lock). It is the DM's only, like the vitals: a peer's view of the party leaves it out. The
  phone sends and reads it (the phone app); the desktop sends it, keeps it in its room and reads it on the DM's screen (2026-11-25).
  A second: `player.report_character` may carry `notAllowed`, at most 64 rows of `{type, id, name}` (each a non-empty text of at most 200
  characters, else the operation is malformed): what the character holds that the room's linked campaign does not allow, worked out by
  the player's app from the campaign policy the room sends (decision 8 of 2026-11-25: a package policy is a notice, never a refusal). The
  DM's and the player's own, like `rulesetId`; another player's view leaves it out. A report that changes only this list is not a no-op.
  Desktop: sends, keeps and shows it (2026-11-25); phone: to build. A member a reader must understand
  to act correctly is a change of format. This app reads `peek_result` formats 1 and 2, and the sealed-transport packets `secure_hello`, `secure_welcome` and `sealed` (format 1).
- `hello` and `peek` may carry `"packets": {"<type>": <highest format read>, ...}`, listing only what the sender reads above the baseline (a higher format of a baseline packet, or a type that is not in it). A table that is not packet types with whole-number formats from 1 is a `malformed hello` (a `peek` with such a table is answered as an old peek). `welcome` and the new `peek_result` carry the room's table back, but only to a peer that sent one.
- **An app is told to update only when a packet it is sent is in a format it cannot read.** A room can list the lowest format of a packet it still sends (`Options::minPacketFormats`); a peer that cannot read it gets `{"type":"error","code":"unsupported-packet","packet":"<type>","needs":N,"has":M,"message":"This app cannot read the room's \"<type>\" packets: the room needs format N and this app reads up to M. Update the app to join this room."}` and the connection is closed; nobody is added. Nothing in it names an app version. Empty today: every baseline packet is readable in format 1.
- `peek_result` format 2: a peek that says it reads `peek_result` format 2 is answered with `sessionId`, `roomName`, `participantCount`, `maxParticipants`, `dmApprovalRequired`, `ended`, `sealed` (`off`, `optional` or `required`) and `packets`, and not the host's name or the campaign. A peek that says nothing, or reads only format 1, gets what the phone app's host sends (`hostNickname` and `campaign` included), because the phone's join screen reads them. That is public information on a network the table trusts, until the phone app sends a table.

### Identity and roles

- A participant is its `participantId` and its token. The room gives the token in `welcome` (never in any other packet, and never in a view or a peek). A `hello` for an existing `participantId` without that token, or with another's, gets `authentication failed` and the connection is closed, unless it is a sealed hello carrying the participant's resume key while it is still held (see "Operations and a connection that fails"). That includes the host's own identity, which has no resume key. The token holder gets back in and replaces the old connection.
- Tokens are 24 random characters (36 letters, about 124 bits) from the system's random source behind a counter, not a seeded generator.
  A token must carry at least about 120 bits: a co-host holds proofs of everyone's tokens (SHA-256) and could test guesses offline
  (raised from 20 characters, about 103 bits, on 2026-11-26 after the phone's review).
- A role is granted by the room's policy or by the host and never by asking: a returning participant may ask for roles and is given none it was not already given (the DM seat waits for the host under the `manual` policy). Every operation is the sender's (the room reads who from the connection, not from the packet). A connection that has not said `hello` has no one to be.
- Tested in `tests/test_session.cpp` (`req-LIVE-SEC-001`, `req-LIVE-SEC-002`, `req-LIVE-AUTH-002`).
- **What a device tells the DM of its character is one list in both apps (2026-12-30).** `player.report_character` carries temporary hit
  points, speed, exhaustion, conditions, concentration, death saves, limited uses, spell slots, passive scores, defenses and running effects.
  Built by `src/session/characterVitals.ts` on the phone and `core/ruleset/dnd5e/live/CharacterVitals` here; `expected.vitals` of the shared
  cases compares them. A list has at most 64 rows and a text of one at most 80 letters: the sender cuts to that, since a room refuses the
  whole report over one that is longer. The desktop room counts bytes and takes 240, so 80 letters of any script fit.
- **One character, one connected player (2026-12-09, audit finding 14).** The DM's tracker follows a report by its `characterId`, and the
  DM's sealed sends go to the player whose `hello` named it, so the desktop room refuses a `player.report_character` whose character a
  connected participant other than the sender holds (by its hello or its last report) with `character-taken`, and turns away a `hello`
  naming one with an `error` ("That character is already in this room on another device.") and a close. One who has left holds nothing, so
  the same character can come back from another device. The report's `hp`, `maxHp` and `ac` (and a persona's) must be whole numbers an
  int holds (`1e300` and `12.5` are malformed). The phone host checks neither yet (`docs/phone/PHONE_APP_TODO.md`).

### What a player is never told (SESSION-002, LIVE-067)

What the DM keeps hidden is kept out of every kind of packet, not only the view: the events, the log lines (`audit`), the snapshots and fresh views, a new join and a reconnect, and the refusals. Tested by giving each hidden thing a marker and reading everything the room sent to each kind of viewer (`tests/test_session_secrets.cpp`).

- A log line the table reads names a monster as the table sees it: **"Unknown Creature" until the DM has shown its name** (found and fixed 2026-11-06: "joined", "left" and "is now bloodied" lines carried the real name to everyone). Lines only the DM reads (`scope: "dm"`) keep the real name.
- A player is told only about what is done to them (requests, rewards, rule suggestions, effects on them); a computer that only hosts is told none of the game.
- An event a viewer may not see is sent as `{"type":"event","revision":N,"event":null}` and nothing else. So a player can tell *that* the room moved on (the phone host does the same, and a gap in revisions is how a device knows to ask for a fresh view), not what, by whom, or to whom.
- The room writes no log of its own, and its error and refusal packets are fixed words, never state.
- **Limits.** (1) The refusals `not-your-request` and `not-your-reward` tell a player that an id they send belongs to someone else's request or reward, which `unknown-request` would not (the phone host answers the same; the ids are made by the DM's app and are not secret). (2) The campaign policy, the session log and every `scope: "all"` line are the table's by design: what the DM writes there, everyone reads. (3) A secret effect's id and what it changes are shown to the player it is on; only its name, description and source are not. (4) The room cannot tell a combatant id that carries a name from any other; the app makes opaque ones ("c1"). (5) The kept room on the host's disk holds everything. (6) Nothing here was checked against the phone app's own screens.

### Operations and a connection that fails (LIVE-FAULT-001)

A connection is TCP, so while it is up packets arrive in order and none is lost or doubled; when it is cut, what was in flight both ways is lost. The guarantees below hold across any number of cuts, a room restarted from what it kept, and an app that is left and joined again or closed and opened again. They are tested by cutting the connection at every point of a session and at random points (`tests/test_session_faults.cpp`).

- **Each action is applied exactly once.** An action is an `op` with an id (`<participantId>:<n>`) and a number `n` (`seq`). The room answers an id it has already answered with the first answer again (`"duplicate": true`) and does not apply it twice; an action whose number comes before the next it expects is refused (`sequence-consumed`); one that comes after is held until the gaps are filled, but only when it is at most 32 ahead: one further ahead is refused (`sequence-gap`), and what is held is dropped at the participant's next `hello`, since the app sends again whatever was not answered (2026-11-16). An app keeps every action until the room has answered it and sends them again, in order, at each welcome.
- **No action is sent before the room has welcomed the app.** It is kept and sent at the welcome, when the app knows where the room's numbering stands. (`wire()` gives nothing for an `op` until then.)
- **An app keeps the number of its last action, by the room's session** (`welcome.sessionId`), between runs, and goes on from it. The room remembers the actions it answered by id: an app that started counting from 1 again (left and joined again, or reopened) would have its new actions taken for old ones and dropped. Actions taken before the app's first welcome of a run are numbered after the kept number. **A room that was sent a `packets` table also says where its numbering stands** (2026-11-16): `welcome.nextSeq` is the number it takes next from that participant, and an app that reads it goes on from there and not from its kept number, which can be ahead of the room (an action built while the connection was down and lost with the last run) and would leave the room waiting for a number that never comes. The phone app neither sends nor reads it; with such a room the kept number is used as before. An id the app gives a thing it makes (a suggestion) carries a part chosen at random for each copy of the app, so that no two copies make the same.
- **A lost welcome does not lock a player out (sealed connections).** If a connection is cut after the room registered a participant and before the welcome arrived, the room holds a token the app never received. The app keeps a secret of its own, chosen once, which is never sent. Inside the **sealed** `hello`, once the room's key is known, it sends `"resumeKey"` (16 to 128 characters): BLAKE2b-256 over `"grimoire-session-resume-1"`, the secret and that room's public key, in base64. So each room sees a different key, and none learns one that opens another; and it is never in a plain hello. The room keeps it with the participant (and in the kept room). A `hello` for a known participant with no, or the wrong, token but the right key is the same participant and is given its token again. **Once the app has authenticated with its token the room forgets the key**: it is for the app that never received the token, and cannot be used afterwards. It opens the same identity and nothing else. **On a plain connection there is no resume key**, so a connection cut in that window cannot be recovered, as with the phone app; the person is told (the room's "authentication failed" is shown), and it does not happen on a sealed connection. A peer that sends none (the phone app) is as before.
- **The person can tell what became of an action.** The app records the room's answer for each (`applied`, `rejected` with the reason, `forbidden`, or `stale` when what it acts on changed first); an action without an answer is waiting, to be sent when the connection is back. The window says how many are waiting and, in words, the room's latest refusal.
- **What the app shows ends up what the room holds**: a view is replaced whole at each welcome, and a gap in the events asks for a fresh one.
- **A room's refusal is an answer, not a fault (2026-12-09).** An `error` before the welcome (the room is full, it holds as many devices as it
  can, the character is held on another device, authentication failed) ends that join: the desktop app shows the room's words with "Press Join to
  try again." and makes no automatic try, and looks for no co-host. Automatic tries are for a connection that drops; their wait (1 s doubling to
  15 s, 40 tries) starts again only once a room has let the app in, not at each TCP connect. The phone app's runtime stops only for
  `unsupported-packet` (`docs/phone/PHONE_APP_TODO.md`).
- **What a room holds is bounded (2026-12-09, audit finding 18).** The log keeps its last 500 lines, trimmed where every copy applies events (the
  phone's `MAX_AUDIT_LINES`). A room remembers 32 devices: a new one past that takes the place of the earliest that is gone and did nothing there
  (the phone's `idleParticipant`, one revision on and every device sent its view again), else it is turned away. A player has at most 20 rule
  suggestions waiting (`too-many-suggestions`), each with words of at most 2,000 characters; the phone has no such limit yet. A desktop room
  closes a connection once 16 MB wait unsent for it.
- **Limits.** The phone app persists its own counter and is not covered here. The room remembers the last 500 answers per participant; an action answered longer ago than that and sent again would be refused as consumed. Nothing was run over a real hotspot.

### Sealed transport (LIVE-SEC-003)

One scheme, written so that the phone app implements the same bytes. Nothing is typed by anyone. All binary values are standard base64 with padding. The primitives are the standard ones (the tests check this app against RFC 7748, RFC 8032 and draft-irtf-cfrg-xchacha): **X25519**, **BLAKE2b-512**, **XChaCha20-Poly1305**, **Ed25519**.

1. **Opening.** The client's first packet is `{"type":"secure_hello","publicKey":"<32 bytes: its fresh X25519 public key>"}`. A room with the transport on answers `{"type":"secure_welcome","publicKey":"<its fresh X25519 public key>","hostKey":"<the room's Ed25519 public key>","signature":"<64 bytes>"}`, in the clear. The signature is Ed25519 by the room's key over `"grimoire-session-secure-1/handshake"` (ASCII) followed by the client's public key and the room's public key.
2. **Keys.** `shared = X25519(own secret, the other's public key)`, refused if all zero. `okm = BLAKE2b-512(shared || clientPublicKey || roomPublicKey || "grimoire-session-secure-1")`. The first 32 bytes are the client-to-room key, the last 32 the room-to-client key.
3. **Packets.** From the client's next packet on, every packet in both directions is `{"type":"sealed","n":<counter>,"c":"<base64 of ciphertext then the 16-byte tag>"}`; the inside is the original JSON line (so the client's first sealed packet is its `hello`, with its token, which therefore never crosses in the clear). Each direction has its own counter starting at 0 and rising by exactly one. The nonce is 24 bytes: the direction (0 client to room, 1 room to client), the counter as 8 bytes little-endian, then zeros. The associated data is `"grimoire-session-secure-1"` followed by the direction byte.
4. **What ends a connection.** A plain packet on a sealed connection, or a `sealed` packet that does not open (changed, repeated, skipped, reordered, wrong direction), ends it, and nothing is said in the clear. A client does the same to a room.
5. **Does the room seal?** A client that seals sends `secure_hello` first, and **nothing else leaves until the room has answered** (an action taken at that moment sends nothing). A room that does not read it answers as the phone app's host does (an `error`, the connection left open), and the client then sends the plain `hello`: joining works with a room that cannot seal. That answer cannot be told from an attacker's, so on a first join, or one to a room that was only ever joined plain, an attacker who answers with an error can keep the connection plain, and the plain `hello` carries the token kept from the earlier plain join. Two things limit this: after one sealed join the room is remembered and a downgrade is refused (item 6); and a joiner may choose to **join only protected rooms**, when it refuses a room that does not seal and sends nothing of itself, no name and no token. The room's `sealed` setting: `off` (as just said), `optional` (a peer that seals is sealed, one that does not is let in plain and counted as not protected: `SessionHost::unprotectedCount`), `required` (a connection that is not sealed is turned away with the `unsupported-packet` error naming the `sealed` packet).
6. **Authenticity without a secret to type.** The room has a long-lived Ed25519 key made the first time it is opened and kept with it (its seed is in the kept room). A client keeps the room's public key against the room's address and port after a successful join (trust on first use), and on later joins: a different key stops the join with "This room's key has changed since you last joined it..." until the person says to trust the new key; a room that no longer seals, when it used to, stops the join the same way. Nothing is asked on the first join.
7. **Mixed rooms.** The host's page says how many connected devices are not protected, and a joiner's page says whether its connection is. A table of copies of this app can set `required`.
8. **What it does and does not do.** It protects against someone listening on the Wi-Fi or hotspot, changing packets in flight, and replaying them. It does not protect against a malicious host, against someone answering in the host's place on the very first join (nor against one that makes a first or previously plain join stay plain, unless the joiner chose to join only protected rooms), or against a participant the host admitted. `peek` and `peek_result` stay in the clear and hold nothing worth hiding.
9. **Test vectors.** `tests/fixtures/parity/session-sealed.json` (generated by `testVectors()` in `core/ruleset/dnd5e/live/SealedTransport.cpp`, never edited) holds fixed secrets and every derived value: the public keys, the handshake signature, both direction keys, three nonces, and three sealed packets. The phone app implements this transport until it reproduces every value and opens every packet; it needs `@noble/curves` (X25519, Ed25519), `@noble/ciphers` (XChaCha20-Poly1305) and `@noble/hashes` (BLAKE2b), which are the same primitives.
10. **Order of work.** (a) Native: done, with the vectors. (b) The phone app, from the vectors. (c) A harness that runs the real phone client against this host and the reverse (`LIVE-INTEROP-001`). Until (b), a phone in a room means a plain connection for the phone, and both pages say so.

### Working with the phone app (LIVE-INTEROP-001)

The two hosts answering one script the same way (`parity/session.json`) is not interoperability. `ui/tests/test_interop_phone_vm.cpp` runs the phone app's **own** session client and host (`src/session/peer.ts`, `host.ts`, its reducers and its TCP framing, unchanged and only read; the phone repo is never written) in Node, through `tools/interop/phone_peers.ts` and `phone_host.ts`, against this app over real sockets:

- a phone **player** at a table this app hosts (this app's DM runs it): joins, is asked for a change and accepts it, suggests a rule, is refused a DM and a Host operation in the words the phone's own host uses, and is told nothing hidden, on the wire or in what it holds; with the connection cut while it answers, the change is made **once**;
- a phone **DM** with a phone player at a table this app hosts (this computer only hosts): the room takes the DM's actions, and the player is told nothing hidden;
- after the phone's own reducers have followed every event, **the phone's view equals the room's view for it, member for member**;
- this app's **client** joins a table the phone app hosts, answers its DM (request, reward, rule suggestion, persona), follows it, and is told nothing hidden.

Needs the phone checkout (`GRIMOIRE_PHONE_REPO`, default: `Grimoire` (the phone app, github.com/nkvanch/Grimoire) two folders above this repository, with `node_modules`) and Node; without them the cases are **skipped** and say so, so a skipped run is not evidence. Run with `grimoire_ui_tests "[interop]"`.

- **Found in the phone app (not changed, its repo is read-only)**: its host writes a monster's real name into the log lines "joined", "left" and "is now ...", for everyone (`host.ts` 541, 551, 562), whatever the DM hid. This app had the same defect and fixed it (SESSION-002). A monster added mid-fight by a phone DM takes the campaign's default visibility, so a room with no campaign default shows the name until the DM hides it; the phone's `addCombatant` cannot carry a visibility.
- **Limits**: the phone cannot seal, so every case is a plain connection; the legacy peek, the DM-approval screens, real devices and a real hotspot were not exercised; only the operations listed above were driven.

### Session prep and device identity (decision 3 of 2026-11-25; D7 Tasks 1, 6 and 7)

The DM's prep can be handed to another device, by either app, through the room or as a file. The shapes below are fixed here first; the
desktop builds them, the phone builds the same bytes. Code: `core/schema/DmSide`, `core/ruleset/dnd5e/live/SessionPrep`, `sealBox` /
`openBox` in `SealedTransport`; tests `tests/test_dm_side.cpp`, `tests/test_session_prep.cpp`.

1. **The DM side** is a ruleset's `dmSide` (`core/schema/DmSide`, the phone's `src/engine/dmSide.ts`, the same checks and words). Its
   `prepParts` say what a prep holds; a ruleset without one cannot send or open a prep.
2. **Device identity.** `hello` may carry two optional members: `deviceId` (text, 1 to 200 characters: the desktop's `session/peerId`, the
   phone's `session.deviceId`) and `devicePublicKey` (base64 of the device's long-lived 32-byte X25519 public key, made once and kept with
   the app's identity). A `hello` that carries either of another kind, or a key that is not base64 of exactly 32 bytes, is a `malformed hello`. Neither is shown to a player or put in a
   peek; the room's view for a participant with `dm` has a member `devices`, `{"<participantId>": "<devicePublicKey>", ...}` (never in
   `participants`, and left out while no device has given a key), so the DM can seal to it; when a device gives a new key, each connected DM is sent a fresh snapshot. An optional
   member: no packet format changes (an older room ignores both).
3. **The envelope** (JSON):
   `{"format":"grimoire-session-prep","version":1,"campaignId","campaignName","rulesetId","rulesetRevision","payloadFormat":1,`
   `"revision":<1 or more>,"view":"full"|"blocked","from":{"deviceId","nickname"},"madeAt":<ms>,"payload":{<part>:<value>,...}}`.
   The payload holds exactly the declared parts (their members in point 3a): `preparedFights`, `quests`, `sessionLog`, `notes`,
   `liveFight` (only while a fight is under way), and `category:<type>` (the records of that category). `revision`
   rises with each Update of the same campaign's prep. A receiver keeps one prep per campaign id: a higher revision replaces it, a lower or
   equal one is ignored. Refused whole, never half loaded, in these words: "This session prep is for <ruleset id>, which this app does not
   have."; "This session prep is in a newer format (<n>) than this app reads (1). Update the app to open it."; "<ruleset label> has no DM
   side in this app, so its session prep cannot be opened."; and for anything else malformed (another `format`, a newer `version`, a
   revision below 1, no `from`, a part the ruleset does not declare): "This is not a session prep this app can read."
   `rulesetRevision` is the ruleset's declared `revision` ("1" for both D&D 5e editions today); a different revision does not refuse a
   prep, the receiver only says which revision made it.
3a. **The parts' members** are the desktop's campaign file's, the same names and units; each app converts its own to and from them and keeps
   any member it does not know, as it came. Times in the parts are **seconds** since the epoch (the envelope's `madeAt` is milliseconds).
   - `notes`: text.
   - `quests`: `[{"id","title","status","notes","updatedAt"}]`. `status` is text; both apps know "active" and "completed"; the desktop
     also writes "abandoned" and the phone "failed", and each shows a value it does not use as written. The phone's `name` is `title`,
     its `description` is `notes`.
   - `sessionLog`: `[{"id","kind","text","at"}]`, `kind` "note" or "milestone". The phone's `summary` is `text` and its `date` is `at`; its
     own other members (`startedAt`, `endedAt`, `attendedCharacterIds`) travel as unknown members.
   - `preparedFights`: `[{"id","name","combatants":<count>,"round","savedAt","prepared"?: true,"notes"?,"data":<fight>}]`.
   - A fight (`data`, and `liveFight`): `{"name","round","activeId","nextNumber","combatants":[<combatant>],"log":[{"round","text",
     "hidden"}],"waves"?}`; a combatant `{"id","name","kind","refId","info","initiative","initBonus","hp","maxHp","tempHp","ac","hideHp",
     "conditions","passives","note"}` plus members only some write (`initiativeRolled`, `spent`, `standIn`). `kind` is "monster" or "player"
     (a receiver shows any other kind as written); `refId` is the monster's or character's id. A receiver must read `name`, `kind`, `refId`, `hp`, `maxHp`, `ac`,
     `initBonus`, `hideHp` and `note`, and keeps the rest.
4. **Sealed from one device to another** (the room relays it and must not read it, and the receiver must know which device sealed it):
   `box = base64(senderPublic[32] || ephemeralPublic[32] || nonce[24] || ciphertext||tag)`. `senderPublic` is the sending device's
   long-lived key (its `devicePublicKey`); `ephemeral` is a fresh X25519 key pair per box. `key = BLAKE2b-256("grimoire-prep-v1" ||
   X25519(ephemeralSecret, receiverPublic) || X25519(senderSecret, receiverPublic) || senderPublic || ephemeralPublic || receiverPublic)`,
   refused if either shared secret is all zero; the nonce is 24 random bytes; XChaCha20-Poly1305 with associated data
   "grimoire-prep-v1", the plain text being the envelope's JSON. The receiver computes both shared secrets with its own secret
   (`X25519(receiverSecret, ephemeralPublic)`, `X25519(receiverSecret, senderPublic)`); a box opens only as sealed by the key it names, so
   the sender is proven. Anything that does not open (another key, a changed byte, a swapped sender key, not base64) is dropped.
   **Test vector** (`tests/test_session_prep.cpp`, "the session prep box has a fixed test vector"): sender secret 32 bytes of 0x01,
   receiver secret 32 bytes of 0x02, ephemeral secret 32 bytes of 0x03, nonce 24 bytes of 0x04, plain text
   `{"format":"grimoire-session-prep"}` → box
   `pOCSkrZRwni5dyxWn1+puxPZBrRqtoyd+dwrRAn4ogld/t07a9R/b6KO4V2WnVuw6lN3TUiL2vnfHG4BJLPvIgQEBAQEBAQEBAQEBAQEBAQEBAQEBAQEBAogcbGUB9gBZdCXzUwEAGdpb17EXEygspY+SD/v1QPgf/rGAoDq2QY36mx9k6dZyd6R`.
   **The receiver keeps the sender's key with the prep** (trust on first use, per campaign): an Update replaces a kept prep only when it
   was sealed by the same device key; one from another key is kept beside it and said to be from another device, never put in its place.
5. **Through the room.** Op `dm.send_prep` `{"to":<participantId>,"sealed":<box>}`. Only a participant with `dm` may send it (else
   `forbidden`); a `to` the room does not know is `unknown-participant`, one with no connection now is `not-connected`, and one that did
   not announce it reads `prep` (`"packets":{"prep":1}` in its hello) is `prep-not-read`. The room sends `{"type":"prep","format":1,
   "from":<sender's participantId>,"sealed":<box>}` to the target's connection and keeps nothing of it: no state, no event, no audit line,
   nothing persisted. A box longer than 3,000,000 characters is `malformed`: sealed in transit a frame grows by about a third, and it must stay under the 4 MB
   frame limit, which is checked before a frame is opened.
6. **As a file.** The envelope's JSON, extension `.grimoire-prep`, not sealed (a file cannot be sealed to a device not known yet), so
   nothing proves who made it: opening one is the person's own choice, and it is kept with no sender key. A blocked export says
   `"view":"blocked"`, and the page says the file is not encrypted. **Update** writes the same file again with the
   revision one higher.
7. **Full and blocked.** Full: the receiver reads it at once, read-only, as a copy of the DM's prep. Blocked: the receiver keeps it and
   shows only "A session prep from <nickname>, locked until this device is this campaign's DM"; when the device is seated DM for that
   campaign it becomes its own. **Seated DM for that campaign** means: holding `dm` in a room whose linked campaign's id is the prep's
   `campaignId`, or opening that campaign on the device as its DM offline.
   **D&D 5e's DM side**, shipped by both apps for `dnd5e-2014` and `dnd5e-2024`, is the d20 template exactly:
   `{"hidden":{"combatant":[{"field":"hp","level":"band","band":0.5},{"field":"ac","level":"hidden"},{"field":"initBonus","level":"hidden"}]},`
   `"standIn":[{"id":"name","label":"Name","kind":"text","constraints":{"default":""}},{"id":"level","label":"Level","kind":"number",`
   `"constraints":{"default":1}},{"id":"hp","label":"Hit points","kind":"number","constraints":{"default":10}},{"id":"ac","label":`
   `"Armor class","kind":"number","constraints":{"default":10}},{"id":"initBonus","label":"Initiative bonus","kind":"number",`
   `"constraints":{"default":0}}],"prepParts":["preparedFights","quests","sessionLog","notes","liveFight"],"initiativeDie":"d20",`
   `"initiativeField":"initBonus","payloadFormat":1}`. Its `hidden` is not yet what a D&D room shows players (that stays the room's own
   projection, per-combatant switches and the campaign's policy) until decision 2's parity work reads it. **An honest limit, said on the page:** blocked is kept out of sight by the app; the receiving device holds
   its own key, and a file is not encrypted, so a determined person could read a blocked copy outside the app.

### The campaign's DM device (decision 2 of 2026-11-25; D7 Task 1)

- A campaign's `dmDeviceId` is the phone's field and meaning: the device of the campaign's DM. A campaign made on a device starts with
  that device's id; the desktop writes it only when set, and keeps it through a round trip.
- **The campaign's DM device asks for DM.** A room linked to a campaign knows its `dmDeviceId`. A `hello` whose `deviceId` equals it is
  marked `requestedDm` (as if it had asked), while no participant holds `dm` and the room's DM policy is not `never`; the host allows it as
  any request. **It is never seated by the claim alone:** a device id is claimed, not proven, and it travels in every session prep a
  device sends (`from.deviceId`), in campaign files and in backups, so anyone who has one could claim it. (Found by a security review on
  2026-11-26; the first version seated it at once.) It is seated at once only on proof of its key, below. A room whose host does not hold
  the campaign cannot do either.
- When the host seats a DM in a room linked to a campaign it holds, that participant's `deviceId` becomes the campaign's `dmDeviceId`, and
  its `devicePublicKey` (when its hello gave one) the campaign's **`dmDeviceKey`**, replacing any earlier one (a device set up again has a
  new key: it fails the proof once, the host allows it, and the proof works again). A campaign made on a device starts with that device's
  own key. `dmDeviceKey` is optional, base64 of 32 bytes, kept through a round trip by the desktop. The phone neither reads nor keeps it.
  A desktop backup restored on a phone makes the phone the campaign's DM device; a campaign in a phone's backup names its DM device only in
  `phoneCampaign` (below), which the desktop keeps and does not read, so it claims nothing here.
- The `deviceId` itself is never shown to other participants (it is not in `participants`, a peek or an event).
- **Seated on proof of its key** (decision of 2026-11-29, desktop and phone). Two packets, format 1 each: `dm_challenge`, which a joining
  device reads (both apps), and `dm_answer`, which a room reads; a room lists `dm_answer` only when it sends challenges. Today only the
  desktop's room does: a phone's room is linked to a campaign only by a DM already seated, normally the phone itself, so it never has a
  free seat to prove. The box is pinned by the test "the DM challenge box for fixed keys and nonces is this one"
  (`tests/test_session_sealed.cpp`), which the phone checks byte for byte.
  1. The room sends a challenge when all of these hold: it is linked to a campaign with a `dmDeviceId` and a `dmDeviceKey`; a `hello` on a
     **sealed** connection gives that `deviceId`; that hello's `packets` read `dm_challenge` 1 or more; no participant holds `dm`; the DM
     policy is not `never`. Right after the `welcome` (the hello is still marked `requestedDm`, so the host can allow it by hand as before):
     `{"type":"dm_challenge","format":1,"box":<sealBox>}`. The box (`sealBox`, the label `grimoire-dm-challenge` in the key and as the
     associated data) is sealed to the campaign's **stored** `dmDeviceKey`, never to the `devicePublicKey` in the same hello, from a key
     pair made for this challenge alone. Its text is `{"nonce":<base64 of 32 random bytes>,"room":<base64 of the room's Ed25519 public
     key, the hostKey of its secure_welcome>}`.
  2. The device answers only on a sealed connection, only a box it can open with its own device secret, and only when `room` is the
     hostKey it verified on this very connection (a room that passed another room's challenge along has another key):
     `{"type":"dm_answer","format":1,"nonce":<the nonce>}`. Anything else it ignores, saying nothing.
  3. The room takes one answer per challenge, on the connection it challenged, compared in constant time. When it matches, and still no
     participant holds `dm` and the policy is not `never`, the participant is given `dm` (keeping what it had), `requestedDm` is cleared,
     and the audit says "<nickname> joined as the campaign's DM". Anything else (a wrong nonce, an answer with no challenge, a second
     answer) changes nothing and ends the challenge. A connection that closes forgets its challenge.
  4. A plain connection, a peer that does not read `dm_challenge`, and a campaign with no `dmDeviceKey` stay on the host's click. On a
     plain connection a device knows nothing that names the room, so a proof there would stop no one the click does not.

### The co-host (decision 2 of 2026-11-25; D7 Task 2)

Every room has at most one co-host: a device ready to take the room over if the host's computer goes (the takeover is Task 4). Being
co-host gives no DM powers and no DM content.

1. **A capability the room decides.** `cohost` is in a participant's `capabilities` when the room's rule picks it or the host assigns it
   (`host.assign_capabilities` with `cohost` in its list makes that participant the host's choice; a list without it leaves the choice as
   it was, so changing someone's `dm` or `player` does not undo it; the host changes it by choosing another). A `hello` cannot ask for it
   (`requestedCapabilities` with `cohost` is ignored). Everyone sees who it is (it is in `participants`, like any capability).
2. **Eligible** means all of: connected; on a sealed connection; holding a role, `dm` or `player` (one still waiting to be let in, for
   example asking for DM under the `manual` policy, is not: it would be sent the replica); its `hello` said it reads `replica` 1 and `cohost` 1
   (`"packets":{"replica":1,"cohost":1}`); and **ready**: it sent the op `cohost.ready` (body `{}`) less than 30 seconds ago and has not
   sent `cohost.unready` since. A device renews it every 10 seconds while it can take over; a phone sends `cohost.unready` when it goes to
   the background. Any participant may send these two ops (answered `applied`; nothing is added to the room's history but the change of
   co-host). A room ready-checks on its own every few seconds, so a ready that lapses moves the co-host without anyone sending anything.
   **A room whose host is the network** (a hotspot the host's computer makes; on a phone's hotspot the phone is the network, not the host)
   has no eligible participant: losing the host loses the network, so no takeover is offered there.
3. **The rule**, re-applied after every join, leave, lost connection, change of `dm`, and change of readiness, takes the first of:
   - the host's choice, while it is eligible (when it is not, the choice is forgotten);
   - the host is not the DM: the participant holding `dm`, if it is eligible;
   - the co-host there is now, while it stays eligible (a co-host is not moved for someone who entered earlier and became ready later);
   - the earliest eligible participant by order of entry.
   The host itself is never co-host.
   When the co-host changes, an audit line `{"kind":"roles","text":"<nickname> is the co-host","scope":"all"}` (or "No one can take over
   the room" when none is eligible).
4. **No DM powers.** A co-host that is a player is a player: a `dm.*` op from it is refused as from any player, and its view is a
   player's.

### The replica (decision 2 of 2026-11-25; D7 Task 3)

What the co-host keeps so it can take the room over. It holds no secret of anyone and no DM content.

1. **The packet**: `{"type":"replica","format":1,"replica":{...}}`, sent only to the co-host and only on its sealed connection. A peer that
   did not say it reads `replica` 1 is never sent one (it can never be co-host).
2. **When**: at once when a participant becomes co-host; after that, when the room has changed, at most once a second (the room's
   host coalesces them). Nothing is sent to a participant that is not co-host, and nothing after it stops being one. A device that stops
   being co-host forgets the replica it kept.
3. **What it holds** (`replica`):
   - `state`: the room exactly as the co-host's own view shows it (the snapshot it is sent), so it carries nothing the co-host may not
     see. A player co-host's replica has no hidden monster, no other player's private effect, ask or reward, and none of the DM's recap.
   - `tokenProofs` `{participantId: hex}`: lowercase SHA-256 over the UTF-8 text of each participant's token (64 hex digits). Never the
     tokens themselves. No resume keys or proofs of them: a resume key is made for one room's key and cannot open the room taken over, and
     a device whose welcome was lost has neither a token nor the announcement, so it could not follow anyway.
   - `deviceIds` `{participantId: deviceId}`: the devices participants said they are in their hellos, except those holding `dm` (the
     co-host has no need of the DM's).
   - `entryOrder` `[participantId]`: who entered, in order (the host first).
   - `nextSeq` `{participantId: n}`: the op number the room takes next from each participant.
   - `answered` `{participantId: [{opId, status, reason?}]}`: the latest answers (up to 50 a participant), ids and outcomes only, never
     results or what an op carried; `reason` only on the co-host's own answers (security review, 2026-11-26). An answer that changed
     nothing (a refusal) counts as a change of the room for when the next replica is sent. The new host answers a re-sent op from these,
     so it is never applied twice.
   - `revision`: the room's revision when it was made.
4. A replica that is not this shape is ignored whole (kept is the one before it).

### The takeover (decision 2 of 2026-11-25; D7 Task 4)

When the host's computer goes, the co-host starts the room again from its replica, and everyone follows it.

1. **Where the co-host can be reached.** `cohost.ready` may carry three optional members: `address` (dotted IPv4), `port` (1 to 65535) and
   `roomPublicKey` (base64, 32 bytes: the Ed25519 public key the room will have if this device takes over). A device that cannot take over
   sends none of them (it can still be co-host; then no one is told where to go, and no takeover follows). A `cohost.ready` whose members
   are malformed is `rejected` `malformed`.
2. **The announcement.** While the co-host has said where it can be reached, the room sends every participant on a sealed connection
   that reads `cohost` 1 `{"type":"cohost","format":1,"sessionId","participantId","address","port","roomPublicKey","signature"}`: the
   signature is the room's Ed25519 key over the UTF-8 bytes of
   `"grimoire-cohost-v2\n" + sessionId + "\n" + participantId + "\n" + address + "\n" + port + "\n" + roomPublicKey` (port in decimal),
   base64. A client accepts it only when `sessionId` is the session it joined and neither `participantId` nor `address` holds a line break
   (one field a line: a field with a break could be read two ways); the room refuses a `cohost.ready` whose address holds one
   (`rejected` `malformed`). Binding the session was asked by the security review of 2026-11-26. It is sent when the co-host or where it can be reached changes, and to a participant right after its welcome.
   When there is no co-host (or it has not said where), `{"type":"cohost","format":1,"participantId":null}`: forget the last one. A
   client keeps the last announcement that checks against the room's key and ignores one that does not.
3. **Taking over.** When the co-host's connection to the host is lost and is not back within the grace period (desktop: 5 seconds), it
   starts a room from its replica on the address and port it announced, with the key it announced:
   - the room's `state`, op numbering (`nextSeq`) and answers (`answered`) are the replica's; its `sessionId` and `revision` go on from
     the replica's;
   - nobody is connected; every participant keeps its capabilities, less `host` and `cohost`; the co-host takes `host` and keeps its own;
   - it takes sealed connections only (as a room set to `required`): the co-host cannot know whether the old room let plain devices in,
     and followers come sealed; a peek is still answered;
   - a `hello` from someone in the room is accepted with its old token when the SHA-256 of the token matches the replica's proof (the room
     then keeps the token); anything else is `authentication failed`. Resume keys are made for one room's key, so the old ones do not open
     the new room;
   - a re-sent op the old room had answered is answered again from `answered`, marked `duplicate`, and not applied again; one the old room
     never answered (or answered after the last replica) is applied once.
     Because the replica can be a second behind what a device was told, a device that follows the co-host also sends again its last
     APPLIED ops (up to 20; a refused one had no effect, and sent again it could be taken after all): the new room answers each from
     `answered` or applies it once. And a participant's first op in a room taken over may be ahead of the replica's `nextSeq` (by at most
     8): the numbers between were answered by the old room and will not come, so the room goes on from it instead of waiting for good;
   - a participant who joined in the second before the host went may not be in the replica: it is let in as new, under the same id, with a
     new token.
4. **Following.** The grace period is the announcement's optional `graceSeconds` (a whole number, 5 to 60; a reader that does not
   know it, or a value outside, uses 5). The host sets it: a desktop host 5, a phone host that may sleep 15. It is not in the signed
   text; the sealed connection carries it. Every other device, when its connection to the host is lost and not back within the grace period, connects to the
   announced address and port, trusts the announced key for that connection (no "key changed" stop), and says `hello` with its token as
   before. A phone or older desktop that does not read `cohost` keeps trying the old host and is told nothing: it joins the new room by its
   room code, which the new host shows.
5. **What the players were never shown.** A room taken over from a player co-host holds only the players' view. The DM's device, once it
   is back in the room (as itself, with its token: a DM that was the old host joins as the participant it was), sends op `dm.restore`
   `{"state": <the room as the DM had it>}`. Only a participant holding `dm` may (others: `forbidden`); `state` must be an object of the
   same `sessionId` (else `rejected` `malformed`). The room takes the members `encounters` and `effects` only, once per participant that
   held `dm` in the replica, in a room started from a replica (else `rejected` `not-restorable`); a record not of its kind (an encounter whose
   `id` is not its key, or without `name`, `active`, `combatants` with `id` and `name`, `turnOrder`, `currentTurnIndex` (a number or null)
   and `round`; an effect whose `definition.id` is not its key, or whose `applications` lack `id`, `effectId`, `targetId` or a known
   `state`), or a result some participant's view cannot be made from, is `rejected` `malformed` and nothing changes. Everything else (the
   room's history, settings, characters, devices, asks, rewards, suggestions) stays the room's own; asks and rewards only the DM saw are not
   put back, the DM sends them again (agreed with the phone after its security review, 2026-11-26). The revision goes up by one and
   everyone is sent a fresh `snapshot` (each sees only its own view).
   A DM's app sends it by itself only from what it knew itself before the takeover: the room is the co-host the old room announced
   (signed), reached with the announced key required on the connection, and that co-host held `dm` in the DM's own view then (an old host
   rejoining judges this from its own room). The new room's view is never what makes it restore; at most it makes it ask (the desktop also
   asks when that view shows a host other than the announced one, more than one, or itself, a guest never being its own host). Otherwise the DM's app keeps what it hid and asks first
   ("Restore anyway"), since that device would then hold it (security review, 2026-11-26, twice). The rule prefers the DM's device as co-host when the host is not the DM, so this is the uncommon case.
6. **The old host.** A computer that was the host and finds the room taken over (its guests gone and the announced co-host answering)
   says so on its page and offers to join the new room as the participant it was; when it was the DM it then sends `dm.restore`. It offers
   at once when someone went on there with the co-host (the peek's `participantCount` is 2 or more). With the co-host alone there, which
   comes back by itself (point 7), it asks once more 25 seconds later and offers then if it is still the room taken over: a co-host that
   does not step down (an older app, or one that cannot reach the old host) is not left apart from its table. Offering at once would let
   both sides move and split the table (agreed with the phone app, 2026-12-06).
7. **The co-host steps down.** A device that took the room over looks every 10 seconds, while no one is connected to its room but itself,
   whether the old host answers again at the address and port it joined. It asks over a sealed connection that must show the room key it
   kept for that address, with a `peek` in place of the `hello` (the session id is no secret: another device answering there with it must
   not move the co-host), and nothing when it kept no key. A `peek_result` naming the same `sessionId`, not `ended`, means that host was
   only away: the device closes its room and joins the old one as the participant it was (its id and token there). What was changed in its
   room alone stays behind. Someone connected to its room, it goes on as the host.
8. **The room left behind.** A device that joins the room taken over (point 6) or steps down (point 7) closes its room and forgets it:
   its saved copy is deleted after it is closed, so it is not offered to be opened again as it was left; the room goes on elsewhere.

## Pictures (photos, 2026-11-09)

- **Where they live**: inside the record, as `data:image/...;base64,` URIs, so packs, backups and live play carry them with no change.
  - `imageUri` on any content record: the icon, a square crop, at most 512 px, at most 300 KB encoded. Items had it before; its meaning is unchanged.
  - `imageDetailUri` on any content record: the detail picture, not cropped, long side at most 1024 px, at most 600 KB encoded.
  - `identity.portraitUri` on a character: an icon-sized portrait.
- **Formats**: JPEG at quality 70, PNG when the picture has transparency; over its cap a picture is saved again as JPEG at lower quality (transparency flattened), or refused (`ui/Pictures.cpp`).
- **Reading**: a member that is not a `data:image/` string is treated as no picture, never an error (`pictureIn`).
- **Size**: past 25 MB of pictures an export, a backup or a review says so; nothing is refused for it (`core/homebrew/Pictures`).
- **The phone**: its validators (`src/engine/homebrewValidator.ts`, checked 2026-11-09) look only at `id`, `name`, `features` and type-specific members, so pictures on any record travel through the phone. It shows `imageUri` on items only; it keeps `imageDetailUri` and `portraitUri` as unknown members.

## Rules the desktop app keeps

1. **No silent data loss.** A character is held as the original JSON document. The engine updates the fields it understands in
   place; every other member, at any depth, is carried through untouched. `tests/test_character_document.cpp` proves it.
2. **Pack trust matches the phone app.** A pack is trusted only when its content hash matches and a key in
   `trustedPackKeys()` (same list as `src/content/trustedKeys.ts`) verifies its signature. Unsigned homebrew stays installable
   after confirmation, as on the phone.
3. **TypeScript is a reference, not the truth.** Parity says "same as the phone app today". Correctness against the SRD is tested
   separately, and a bug found in either engine is fixed in both.

### Where the two differ on purpose

- **Great Weapon Fighting (2026-11-18).** Both apps put `damageDieRule` on the attack and its card. The phone's dice roller applies it; the desktop
  rolls no dice, so it states the rule on the attack row and on the card.
- **Which edition's monsters a list shows (2026-12-27).** Both apps start a fight's monster list on the edition of the campaign. The desktop then
  shows one edition at a time, with a switch, as its library does; the phone's filter can also show both at once, each row with its edition. A
  monster is found by its id in both, whatever its edition.
- **A monster out of a text, a PDF or another tool's file is read by the same file in both apps (2026-12-28), and is the one part that is not
  written twice.** The reader is the phone's (`src/content/monsters/importMonsters.ts`, `src/content/pdf/`); `ui/js/monsterReader.js` is made from it by the phone repository's
  `scripts/build-stat-block-reader.mjs` and run by Qt's engine (`ui/MonsterText`). Why: it is some 2,000 lines of rules about how books print, how
  PDFs keep text and how other tools name things, with nothing of this app in it, and two copies would drift with every book somebody tries. Change it in the phone repository and run the
  script with both paths, which also writes `tests/fixtures/parity/monster-text.json` and `monster-book.txt`. `core` stays free of it: it takes the finished feature.
- **Matched since (2026-12-09).** Five rules the desktop corrected by revision now read the same on the phone: a 2024 half caster's levels rounded
  up for multiclass slots (level_up 4), a flat damage reduction before resistance (apply_damage and wild_shape_damage 2), an improvement's limits
  (ability_score_improvement 2), all phone `a336a20b` (2026-11-24); one casting class's own slot table (level_up 5) and a 2024 long rest's hit dice
  (long_rest 2), phone `8bd37898` and `0c18c795` (2026-12-09). A class with no Spellcasting yet (a 2014 Ranger 1) does not count as casting, as on
  the phone. A character pinned to an earlier revision keeps the earlier rule in both apps; the parity comparison runs the current ones (fixtures
  re-exported 2026-12-09). A hit die heals with `hp.conModApplied`, the modifier the hit point maximum follows (short_rest 2), as the phone reads it.
- **The two apps have every operation at the same revision (2026-12-29).** The phone had taken over level_up 5, long_rest 2 and
  ability_score_improvement 3 without raising its own numbers, so it refused those three steps to every character pinned by the desktop.
  `parity/operations.json` (written by the phone's export) lists the phone's revisions and `test_pinning_dnd5e.cpp` compares them: raise a revision in both.

## Parity fixtures

`tests/fixtures/parity/cases.json` is generated, never edited:

```
cd <the phone checkout>
set GRIMOIRE_PARITY_OUT=<this repository>/tests/fixtures
npx jest src/engine/__tests__/parityExport
```

Each case has the character exactly as the phone app exports it, the operation with any supplied dice, and the state the
TypeScript engine produced. `derived` cases compare computed statistics; `operation` cases compare the state after a change.

The native derived-stat pipeline (`core/ruleset/dnd5e/rules/EffectPipeline`) reproduces the whole `derived` block for every case. It reports inputs it
does not handle yet in `NativeDerived::unsupported` (equipped items when no item catalog is loaded; an active Wild Shape; active DM overrides of derived numbers; maximum-hit-point
bonuses) and the tests check that it says so. `src/engine/__tests__/parityScenarios.ts` builds 23 synthetic characters that exercise the
effect pipeline one rule at a time; add a scenario there for every rule that is ported.

## Round trip

```
build-ui\tests\grimoire_tests.exe                  # writes build-ui\roundtrip-out\{changed,unchanged}
cd <the phone checkout>
set GRIMOIRE_NATIVE_ROUNDTRIP_DIR=<this repository>/build-ui/roundtrip-out
npx jest src/io/__tests__/nativeRoundTrip           # the phone app's real import reads them
```

## Compatibility gate for the TypeScript project

A change to the TypeScript app that alters portable character semantics, content-pack interpretation or live-session behaviour
must add or regenerate a parity fixture, or bump the contract version above. The desktop app targets a documented baseline
(`tests/fixtures/BASELINE.md`) and need not gain a feature on the day the phone app does.
