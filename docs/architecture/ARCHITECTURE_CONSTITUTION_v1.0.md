# Grimoire — Core Architecture Rules

Architecture Constitution v1.0 · Four-Layer Rules System

> **Authoritative. Adopted 2026-10-29.** This is the one architecture specification for Grimoire. There is no v1.1: the architecture defines the
> target, and where the existing code does not meet it the gap is a recorded migration task, not a reason to change the requirement.
>
> Three agreed clarifications are incorporated, and they are marked "(clarified)" where they appear: Layer 2 is a logical boundary first
> (CORE-005, MOD-01, RST-01); the existing built-in content categories are a compatibility path (CNT-08); and a manual rule is complete only when
> its disclosure is verified (GOV-11, section 12). The text as first proposed is in git history (commit `882bcc6`).
>
> Where the code stands against each requirement is in [`CONFORMANCE_AUDIT.md`](CONFORMANCE_AUDIT.md); the migration is in
> [`MIGRATION_PLAN.md`](MIGRATION_PLAN.md); the automated checks are in `tools/architecture/`. **Grimoire does not claim to implement this
> specification until every mandatory conformance check passes with no recorded exceptions.**

I recommend establishing a strict architectural constitution for Grimoire: a set of non-negotiable rules governing where code belongs, how components interact, what each layer is allowed to know, and when a feature must be redesigned or rejected.

This should be more than a design guideline. It should be enforceable through C++ module boundaries, CMake dependencies, automated tests, code reviews, and explicit architectural decisions.

The goal is to prevent Grimoire from gradually becoming a collection of special cases as support expands from D&D 5e to completely original RPGs.

## 1. The four-layer architecture

L4 — Content Definitions

Races · Classes · Spells · Items · Monsters · Arbitrary content

Data, not engine implementations

L3 — Ruleset Definition

D&D 5e 2014 · D&D 5e 2024 · Original RPGs

Selects mechanics and defines their game-specific policies

L2 — Reusable Rules Modules

Point buy · Ability modifiers · Resource recovery · Dice resolution

Versioned, opt-in mechanics

L1 — Universal Kernel

Identity · Schemas · References · Choices · Effects · Validation · State

Game-independent C++ contracts and execution infrastructure

Dependencies flow downward. Higher layers can use lower-layer capabilities; lower layers must never know the details of higher layers.

The kernel is the foundation. Modules provide reusable gameplay mechanisms. Rulesets compose those mechanisms into specific games. Content supplies the actual game objects.

Core architectural law: Every feature, mechanic, definition, and gameplay policy must have one clear owning layer. If it cannot be placed without violating a boundary, its design must change before implementation.

## 2. The universal kernel's responsibilities

The universal kernel is the only layer that must exist for every ruleset. It should contain the minimum infrastructure necessary to represent, validate, and execute ruleset-defined behavior.

### What the kernel MUST own

| Domain            | Kernel responsibility                                                    |
| ----------------- | ------------------------------------------------------------------------ |
| Identity          | Typed identifiers, unique entity identities, stable references           |
| Category registry | Register arbitrary schema-defined content categories                     |
| Schema system     | Data types, constraints, field validation, references                    |
| Choices           | Define, validate, record, and resolve generic selections                 |
| Effects           | Manage effect lifecycle and dispatch registered operations               |
| State             | Entities, state revisions, mutations, transactions                       |
| Validation        | Structural, reference, semantic, and capability checks                   |
| Events            | Dispatch events, coordinate triggers, enforce execution limits           |
| Execution         | Action lifecycle, manual steps, automatic operations, approvals          |
| Serialization     | Versioned formats, compatibility, migrations, unknown-field preservation |
| Provenance        | Record where definitions, rules, and changes originated                  |
| Authority         | Enforce authorization and capability boundaries                          |

The kernel may understand a choice, but it must not understand that a choice is a D&D subclass.

It may understand a resource, but it must not assume that resource is hit points.

It may understand a modifier, but it must not assume the modifier uses D&D's ability-score formula.

### Kernel prohibition

The universal kernel MUST NOT contain hardcoded assumptions about:

- Particular character attributes, such as Strength or Dexterity.
- Classes, ancestries, races, spellcasting, or spell slots.
- Character levels, proficiency bonuses, or hit dice.
- D&D action economy, death saves, resting, or initiative.
- Specific dice conventions as mandatory gameplay behavior.
- Edition-specific defaults.
- Names or IDs of particular rulesets.

A generic dice operation such as rolling a configured die is acceptable in the kernel if it is a universal primitive. A D&D-specific advantage rule is not.

The kernel supplies mechanisms, never the rules of a particular game.

## 3. Reusable rules modules

This layer is where Grimoire should place mechanics that may be reused across compatible RPG systems.

A rules module should implement one clearly defined behavior or a tightly cohesive family of behaviors.

Examples:

| Module                       | Responsibility                                          |
| ---------------------------- | ------------------------------------------------------- |
| `allocation.point_budget`    | Select values within a configured budget and cost table |
| `roll.d20_check`             | Evaluate a configured d20-based check                   |
| `attribute.derived_modifier` | Derive a modifier using a supplied formula              |
| `resource.recovery`          | Restore resources under specified conditions            |
| `effect.concentration`       | Manage an exclusivity or sustained-effect policy        |
| `progression.level_based`    | Apply advancement at defined levels                     |
| `choice.prerequisite`        | Evaluate prerequisites for available choices            |
| `damage.typed`               | Apply typed damage through defined mitigation rules     |

These are examples of module contracts, not claims that Grimoire currently implements them.

### Layer 2 is a logical boundary first (clarified)

Extracting every piece of reusable behavior into independent C++ modules before there is a real consumer could produce abstractions that do not
correspond to actual reuse. Therefore:

- The four conceptual layers are mandatory.
- Layer 2 may initially be represented by clearly separated functions, services, or namespaces within existing build targets.
- Ruleset-specific behavior must remain identifiable and cannot leak into kernel contracts.
- When a second ruleset needs a mechanic, compare its actual semantics before extracting it. If two similar mechanics differ meaningfully, keep
  separate implementations instead of inventing artificial generality.
- A second consumer is not an absolute prerequisite. A module may be extracted earlier if it needs independent versioning, independent testing,
  or a security boundary.

Physical reuse is optional initially. Correct ownership is not.

### Rules for reusable modules

MOD-01 — Explicit selection (clarified). Every gameplay mechanic a ruleset uses must be identifiable as owned by a module or by a logical module
boundary. Once a module is physically extracted, a ruleset must explicitly declare every module it uses; modules do not become active merely because
they are installed.

MOD-02 — No implicit ruleset identity. A module cannot assume its caller is D&D 5e, Pathfinder, or another particular game.

MOD-03 — Explicit configuration. Every gameplay-affecting parameter must be declared by the module's contract, supplied by the ruleset, or have an explicit documented default.

MOD-04 — No direct persistent mutation. A module evaluates behavior and produces proposed changes through kernel interfaces. It must not directly update character documents, databases, or QML state.

MOD-05 — Independent testing. Every module must have tests for its inputs, outputs, validation, edge cases, and failure behavior.

MOD-06 — Versioned semantics. Behavior changes that break existing meaning require an appropriately versioned contract. Existing campaigns must not silently change behavior.

MOD-07 — Explicit dependencies. A module may depend on the kernel and explicitly declared compatible modules. It must not depend on a ruleset or content definition package.

MOD-08 — No fake generalization. A mechanic used by only one ruleset may still be a module. Reusability does not require being applicable to every RPG.

This last rule matters. Do not force every mechanic into an overly abstract design merely because Grimoire supports many games.

A specific D&D-style ability modifier formula is a valid module if its behavior and assumptions are clearly documented and it is selected only by compatible rulesets.

## 4. Ruleset definitions

A ruleset definition describes one game system or edition by selecting modules and configuring their behavior.

It also defines the schemas, terminology, relationships, and policies that give the game its identity.

For example:

| Rule                  | D&D 5e 2014                       | D&D 5e 2024                              |
| --------------------- | --------------------------------- | ---------------------------------------- |
| Ability modifiers     | Can reuse the same formula module | Can reuse the same formula module        |
| Character advancement | Configured progression policy     | Configured progression policy            |
| Character origin      | 2014 character-creation policies  | 2024 character-creation policies         |
| Class features        | Edition-specific definitions      | Edition-specific definitions             |
| Spellcasting          | Selected compatible modules       | Selected compatible modules and policies |

The goal is to reuse identical mechanics while keeping edition-specific policies independent.

### Rules for rulesets

RST-01 — Explicit module selection (clarified). A ruleset must declare which reusable modules and versions it requires; read together with
CORE-005, logical module ownership comes first and explicit declarations apply once modules are physically extracted.

RST-02 — Ruleset-owned policy. Gameplay parameters that differ between games or editions belong to the ruleset, not the kernel.

RST-03 — Ruleset-owned terminology. Display names and game-specific concepts are provided by the ruleset or its content, not embedded in universal systems.

RST-04 — No mandatory D&D structure. A ruleset may omit classes, levels, HP, spells, abilities, or any other non-universal concept.

RST-05 — Explicit compatibility. Rulesets cannot assume two modules are compatible simply because they expose similarly named fields.

RST-06 — Version independence. A change to one edition must not silently alter another edition.

RST-07 — Explicit override contracts. A campaign may change a ruleset's policy only at declared extension points, with validation and provenance.

RST-08 — Full manual support. Every ruleset may define mechanics requiring human adjudication rather than automation.

RST-09 — Declarative creation. A ruleset using existing kernel capabilities and registered modules must be creatable without recompiling Grimoire.

This preserves our original ARCH-02 commitment.

## 5. Content definitions

Content definitions are the actual things that exist within a ruleset.

Examples include a Fighter class, an Elf ancestry, a Fireball spell, a monster, a spaceship, a playbook, or a completely original content type.

### Content rules

CNT-01 — Data-driven. Ordinary content must be represented as schema-validated data, not a dedicated C++ subclass.

CNT-02 — Ruleset compatibility. A definition must declare or resolve the schemas and rule contracts it uses.

CNT-03 — No embedded native code. Content cannot directly introduce unrestricted C++ code, filesystem access, or arbitrary executable behavior.

CNT-04 — References, not duplication. Shared definitions should be referenced through stable identifiers unless intentional embedding is part of the schema contract.

CNT-05 — No silent ruleset changes. Content must not alter the ruleset's global policies merely by being loaded.

CNT-06 — Unknown is not executable. Unknown fields may be preserved for compatibility, but cannot acquire mechanic authority without validation.

CNT-07 — Explicit source tracking. Definitions must retain package, version, and provenance information.

CNT-08 — No mandatory built-in category vocabulary. Completely new categories must be representable without adding new C++ classes or category-specific QML code.

Dual-path compatibility (clarified): the existing twelve built-in categories remain supported for compatibility, while every new category uses the
generic definition path. This is an intentional compatibility strategy, not permission to close the universal content system, and the built-in
twelve are migration tasks in the audit, not an exemption.

For example, a homebrew `cybernetic_implant` should be a valid content category even if the Grimoire developers have never encountered that concept.

If a content definition needs behavior not supported by existing operations, it can declare a manual instruction or require a future approved extension. It cannot bypass the engine.

# 6. Non-negotiable engineering laws

These rules apply across all four layers. They are the actual boundaries I would enforce in Grimoire's codebase.

## Law A — Dependency direction is absolute

Allowed dependency graph

L4 — Content

L3 — Ruleset

L2 — Rules Modules

L1 — Universal Kernel

A higher layer may call lower-layer public contracts. A lower layer must never import, reference, or specialize itself around a higher layer.

In C++ terms:

- Kernel code cannot include headers belonging to a rules module, ruleset, or content package.
- Rules modules cannot include ruleset-specific or content-specific implementations.
- Rulesets select and configure available module interfaces.
- Content references the ruleset's declared schemas and capabilities.

The kernel may invoke a registered module through a kernel-owned interface. That is dependency inversion, not a reverse dependency.

Any reverse dependency is an architectural failure.

## Law B — One authoritative owner per behavior

A gameplay rule cannot have independently maintained implementations scattered across the ViewModel, QML, rule resolver, and content loader.

For example, if the ability score maximum is configured by the ruleset, the character builder, level-up process, and character validation must all read the same resolved policy.

They must not each hardcode their own maximum.

This is particularly relevant to your current `EffectiveRules` migration.

## Law C — Every mutable value has a controlled mutation path

No content definition, UI component, or rules module may directly mutate authoritative game state.

The permitted flow is:

`Command → Validation → Rule Resolution → Evaluation → Transaction → State Update`

Manual gameplay uses the same transaction system.

This protects undo, auditability, multiplayer synchronization, and consistency between automatic and manual mechanics.

## Law D — Definitions and runtime state never become interchangeable

A spell definition describes what the spell is. A spell currently being cast is runtime state.

An item definition describes an item. A particular equipped item is an entity or inventory instance.

An effect definition describes potential behavior. An active effect instance tracks duration, targets, source, and current status.

These are separate concepts even when they share serialized fields.

## Law E — Every gameplay-affecting value has provenance

When a character has 18 Strength, Grimoire should eventually be able to explain why.

For example:

Strength

# 18

Base score

14

Origin bonus

+2

Level advancement

+2

Illustrative provenance, not a universal ability-score calculation.

This doesn't mean every calculation must permanently store all intermediate values. Provenance may be derived from recorded grants, source references, and transaction history.

## Law F — Validation never silently changes meaning

A schema validator may reject invalid data or produce diagnostics. It must not quietly substitute an arbitrary value that changes gameplay semantics.

Normalization and migration must be separately defined and observable.

Unknown preserved data cannot be executed.

## Law G — Automation is optional, correctness is not

Every mechanic is either supported by an available executor, explicitly represented as manual, or rejected as unsupported executable content.

The engine must never pretend a mechanic was applied when it was merely displayed.

A ruleset may be completely playable without automation.

## Law H — Every ruleset and module is versioned

A campaign must use an explicit, resolved set of ruleset/module versions.

A module update cannot change an existing campaign's behavior without a validated upgrade.

Content migrations must be explicit, and destructive or lossy migrations require refusal or informed authorization.

## Law I — Customization does not bypass the architecture

Homebrew, house rules, extensions, custom UI, and GM controls all use the same boundaries.

There is no special "homebrew exception" that permits direct state mutation or unvalidated executable logic.

## Law J — A feature without a valid owner cannot ship

When a feature doesn't fit the existing boundaries, the team must choose one of three actions:

1. Relocate: Move the behavior to the layer that actually owns it.
2. Restructure: Introduce a more general contract or correctly separated components.
3. Cut or defer: Remove the feature from the current scope if it cannot be implemented correctly.

Do not bypass the boundary with an exception merely to finish the feature faster.

# 7. Ownership decision matrix

This should become a standard reference during development and code review.

| Feature or responsibility            | Owner                                 | Forbidden location              |
| ------------------------------------ | ------------------------------------- | ------------------------------- |
| Identifier generation and validation | L1 Kernel                             | Ruleset-specific code           |
| Generic schema validation            | L1 Kernel                             | Individual content editors      |
| Choice lifecycle                     | L1 Kernel                             | Individual class implementation |
| Choice options and restrictions      | L3/L4                                 | Kernel hardcoding               |
| Effect execution coordination        | L1 Kernel                             | QML                             |
| Specific ability modifier formula    | L2 Module                             | Kernel                          |
| D&D point-buy configuration          | L3 Ruleset                            | Kernel                          |
| Fighter class definition             | L4 Content                            | Engine source                   |
| D&D resting policy                   | L3, using L2 mechanics                | Kernel                          |
| Generic resource tracking            | L1 Kernel                             | D&D ruleset                     |
| Resource recovery mechanic           | L2 Module                             | Individual content records      |
| Spell slot progression table         | L3/L4, according to schema            | Kernel                          |
| Campaign house-rule values           | Campaign configuration of L3 policies | Kernel defaults                 |
| Character inventory values           | Runtime state through L1              | Content definitions             |
| Actual weapon damage specification   | L4 Content                            | Generic engine                  |
| UI component behavior                | Application UI adapter                | Ruleset mechanics               |
| UI layout definition                 | Ruleset/content data                  | Dedicated hardcoded screen      |

There is an important nuance here: an individual feature may involve multiple layers, but each responsibility must still have exactly one owner.

For example, a spell belongs to content, its casting policy comes from the ruleset, the resource-cost implementation may come from a reusable module, and the kernel coordinates the transaction.

That's valid composition, not a boundary violation.

# 8. How this applies to Grimoire's existing systems

Let's use several mechanics you've already been developing.

Example A — Point buy

Kernel: Generic choice validation, transactions, and expressions.

Module: Budget-based allocation with a validated cost schedule.

Ruleset: D&D 5e supplies its starting budget, allowable scores, and costs.

Content/state: Character creation selections and saved ability scores.

A hardcoded `27` in QML would violate the architecture.

Example B — Death saves

Kernel: Counters, events, state transactions, and condition evaluation.

Module: A reusable threshold-based success/failure tracker, if its behavior is genuinely reusable.

Ruleset: D&D's death-save mechanics and house-rule policy.

Content/state: A character's current successes and failures.

Healing and regeneration must resolve the same death-save policy instead of maintaining contradictory rules.

Example C — Ability Score Improvement

Kernel: Choices, grant provenance, prerequisite validation.

Module: Attribute allocation and optional feature selection.

Ruleset: `asiMode`, allowed paths, ability caps, and edition-specific rules.

Content: Class progression that grants an advancement opportunity.

The class must not directly control QML dialog tabs.

Example D — Three-turn custom spellcasting

Kernel: Persistent action execution, events, interruptions, and transactions.

Module: Configurable multi-stage action sequencing.

Ruleset: Requirements for turns, concentration, interruptions, and resource payment.

Content: A particular spell requiring three stages.

A specific content definition must not introduce its own independent action-state engine.

# 9. Enforcing the boundaries in code

Written rules aren't enough. Grimoire should make violations difficult to introduce.

## Recommended source organization

```
core/
    kernel/
        identity/
        schema/
        references/
        choices/
        effects/
        events/
        state/
        execution/
        validation/
        serialization/

    modules/
        point_budget/
        attribute_modifiers/
        resource_recovery/
        dice_resolution/
        advancement/

rulesets/
    dnd5e_2014/
        manifest.json
        policies/
        schemas/
        terminology/

    dnd5e_2024/
        manifest.json
        policies/
        schemas/
        terminology/

content/
    dnd5e_2014_srd/
    dnd5e_2024_srd/
    custom_rulesets/

app/
    services/
    ui/
    persistence/
    platform/
```

This is a target organization, not a recommendation to immediately move all existing source files.

The four layers define rules ownership. Application services, QML renderers, SQLite adapters, and platform infrastructure sit outside that rules hierarchy. They are supporting adapters, not a fifth source of gameplay rules.

An application service may coordinate the layers, but it must not independently define new game mechanics.

## CMake boundaries

I'd establish separate CMake targets where they provide real compile-time enforcement.

```
add_library(grimoire_kernel ...)

add_library(grimoire_point_budget ...)
target_link_libraries(
    grimoire_point_budget
    PUBLIC grimoire_kernel
)

add_library(grimoire_resource_recovery ...)
target_link_libraries(
    grimoire_resource_recovery
    PUBLIC grimoire_kernel
)
```

The kernel target must never link against `grimoire_point_budget` or a D&D-specific implementation.

The application composition root registers the selected modules with the kernel-owned interfaces.

The ruleset then chooses which registered capabilities to use.

### Automated architecture checks

| Check                    | Enforcement                                                     |
| ------------------------ | --------------------------------------------------------------- |
| Dependency direction     | CMake target dependency validation                              |
| Forbidden includes       | Automated source dependency checks                              |
| Kernel game independence | Tests and forbidden-symbol checks for game-specific identifiers |
| Schema correctness       | Registry validation and negative tests                          |
| Module compatibility     | Version and capability resolution tests                         |
| State ownership          | Transaction API and restricted mutation interfaces              |
| Ruleset isolation        | Cross-edition regression tests                                  |
| Content extensibility    | Test an unknown RPG category without recompilation              |
| Version safety           | Campaign lock and migration tests                               |
| UI independence          | Generic form and real-window tests                              |

Simple string scans are useful for catching obvious violations, but they should not be the sole enforcement mechanism. Compile boundaries, API design, and behavioral tests are more reliable.

# 10. Feature admission rules

Every new feature must pass this architectural review before implementation.

Architecture gate — new feature

0/10

Does the feature have exactly one owning layer for each responsibility?

Does it respect downward-only dependencies?

Does it avoid introducing game-specific assumptions into the kernel?

Can the relevant behavior be expressed through an existing contract?

Are ruleset-specific values configurable rather than hardcoded?

Can it be validated without relying on the UI?

Are state changes routed through the transaction system?

Does it preserve provenance and version compatibility?

Can its behavior be tested independently?

Does it preserve the ability to support arbitrary custom rulesets?

The checklist is a design gate, not proof that code satisfies the rules. Implementation and CI checks must independently verify compliance.

## What happens when a feature violates a boundary?

Boundary violation detected

Can the responsibility move to its correct layer?

Yes

Relocate

Use the correct owner and existing contracts

No

Restructure

Introduce a valid abstraction or split responsibilities

Still cannot meet the contract?

Cut or defer the feature. Do not hide the violation behind an adapter, exception flag, or duplicate implementation.

A genuine architectural evolution is allowed, but it requires an explicit architecture decision record (ADR), updated dependency contracts, and migration tests. The boundaries should be strict, not permanently frozen against legitimate improvements.

# 11. Additional rules for long-term maintainability

These requirements are especially important for Grimoire because it's transitioning from a working D&D-focused application to a universal platform.

| ID     | Rule                                                                                                               |
| ------ | ------------------------------------------------------------------------------------------------------------------ |
| GOV-01 | Existing functionality must not be rewritten solely to match a proposed directory structure.                       |
| GOV-02 | Every migration must preserve existing supported behavior unless a deliberate behavior change is approved.         |
| GOV-03 | No new gameplay behavior may be implemented exclusively in QML or ViewModels.                                      |
| GOV-04 | No module may bypass the kernel's validation or transaction APIs.                                                  |
| GOV-05 | No hidden fallback may change gameplay behavior when a dependency is missing.                                      |
| GOV-06 | Every new rule must declare its inputs, outputs, configuration, and failure behavior.                              |
| GOV-07 | Every gameplay module must have an explicit compatibility and version contract.                                    |
| GOV-08 | Duplicate implementations of the same mechanic must be consolidated or explicitly justified as distinct semantics. |
| GOV-09 | Generic customization must not grant untrusted content unrestricted execution authority.                           |
| GOV-10 | New engine functionality must come with tests demonstrating that it works independently of a particular ruleset.   |
| GOV-11 | A gameplay rule is complete only when its intended resolution mode (section 12) is fulfilled and verified (clarified).|
| GOV-12 | Existing cross-platform serialization must not silently discard unsupported content.                               |

For your current codebase, I would particularly enforce GOV-03, GOV-08, and GOV-11. They directly address the kinds of issues encountered with point buy, ability caps, healing, regeneration, and `EffectiveRules`.

# 11a. Authoring, campaigns, visibility and versions (amendment, 2026-10-29)

Added to v1.0 by the author's decision (ADR-005 to ADR-008, confirmed as requirements in ADR-010). These are amendments to the same version, not a
new one. The decisions behind them are in [`DECISIONS.md`](DECISIONS.md).

| ID      | Rule |
| ------- | ---- |
| UX-001  | Grimoire uses progressive disclosure of complexity in authoring interfaces. |
| UX-002  | Basic, Advanced and Expert views operate on the same underlying definition and validation system. |
| UX-003  | Hiding advanced controls never erases or resets their saved values. |
| UX-004  | Expert controls do not bypass ruleset validation or campaign permissions. |
| CMP-001 | Installing a package never automatically authorizes its use in a campaign. |
| CMP-002 | Campaigns support package-level permission policies and explicit approvals. |
| CMP-003 | Existing characters are preserved when campaign package permissions change. |
| VIS-001 | Visibility defaults and live GM overrides are separate, auditable policies. |
| VIS-002 | Display visibility and data-access authorization are enforced independently. |
| VIS-003 | Visibility policies can reference ruleset-defined fields, not only built-in D&D attributes. |
| VER-001 | A revision pin resolves to the specified behavior or content, or reports that execution is unavailable. |
| VER-002 | Content and behavior upgrades never silently replace pinned revisions. |

Notes that bind the rules above:

- UX-001 to UX-004: the three views are presentations of one data model. A Basic view must say so instead of overwriting a mechanic that needs
  Advanced to stay valid, and a hidden setting that is active is indicated.
- CMP-001 and CMP-002: content is in one of three states, installed, campaign-permitted, then selected or approved for a character. Required
  packages cannot be disabled, and dependencies and versions are validated before a package is enabled.
- VIS-001 and VIS-002: precedence is ruleset policy, campaign default, per-combatant override, live GM action; none can expose data to someone
  who is not authorized to have it.
- VER-001 and VER-002: executable operations carry stable identifiers and revisions, so a change in behavior is a new revision; an unavailable
  pinned dependency leaves a character viewable and leaves its dependent automation off.

# 12. Rule resolution mode and implementation state (clarified)

A single "enforced or not" status is insufficient. Two independent dimensions describe every gameplay rule.

**Intended resolution mode**

| Mode | Meaning |
|---|---|
| Automatic | Grimoire must evaluate and apply the rule |
| Assisted | Grimoire handles part of the rule and requests input |
| ManualDisclosed | Grimoire displays the rule and leaves resolution to the table |

**Implementation state**

| State | Meaning |
|---|---|
| Declared | The policy exists in the ruleset |
| Resolved | The effective value can be determined |
| Connected | The intended application consumer receives the value |
| Verified | Tests prove the intended behavior or disclosure |

GOV-11 in full: a gameplay rule is complete only when its intended resolution mode is fulfilled and verified. For automatic rules, tests must
prove actual enforcement. For assisted rules, tests must prove both the automated behavior and the input or approval workflow. For manual rules,
tests must prove that the rule is displayed or otherwise disclosed at the appropriate time and never misrepresented as automated. A manual rule is
therefore a legitimate, complete rule; but an unimplemented automatic rule cannot be relabeled as manual after the fact.

# 12a. Formal architecture acceptance criteria

The architecture is working as intended when these scenarios pass.

| Test                    | Required result                                                              |
| ----------------------- | ---------------------------------------------------------------------------- |
| Completely new RPG      | Define it using supported schemas/modules without recompilation              |
| No character levels     | Character creation and gameplay still function                               |
| No hit points           | Core engine remains functional                                               |
| Custom resource system  | Uses generic state and registered operations                                 |
| Two 5e editions         | Different policies coexist without interfering                               |
| Unsupported mechanic    | Clearly manual or explicitly rejected; never silently executed               |
| New content category    | Import, edit, validate, and export without new category-specific code        |
| Module unavailable      | Produce a capability diagnostic without corrupting data                      |
| Ruleset update          | Existing campaigns remain pinned                                             |
| UI override attempt     | Cannot bypass game-state authorization or validation                         |
| Cross-platform transfer | Unknown compatible data is preserved or explicitly blocked from lossy export |
| Rule calculation        | Provenance, selected policy, and outcome are inspectable                     |
| Mode switch (UX-003)    | Switching an authoring view from Advanced to Basic and back loses no value   |
| Pinned revision gone    | The character opens; dependent automation reports unavailable, not replaced  |
| Package not permitted   | An installed package a campaign does not permit cannot be used in it         |
| Hidden by default       | A value hidden by policy is not delivered to a participant not authorized    |

## 13. What I would freeze immediately

I would adopt these as the first ten non-negotiable architectural requirements.

CORE-001

Exactly four game-rules ownership layers.

CORE-002

Dependencies flow downward only.

CORE-003

Kernel code contains no game-specific mechanics.

CORE-004

Gameplay mechanics have one authoritative implementation.

CORE-005 (clarified)

Gameplay mechanics must have clear ownership and explicit contracts. Physical extraction into reusable modules is required when justified by
actual consumers, version isolation, or independent deployment, not simply because the architecture contains a module layer. Rulesets explicitly
select and configure the mechanics they use.

CORE-006

Content is schema-defined and cannot bypass engine contracts.

CORE-007

All gameplay state changes use controlled transactions.

CORE-008

Ruleset and module versions are explicit and campaign-pinned.

CORE-009

New rulesets and content categories require no recompilation when using supported capabilities.

CORE-010

Boundary violations require relocation, restructuring, or removal before merge.

These ten requirements should become the top-level rules for every developer and coding agent working on Grimoire.

They should also be placed in an architecture document referenced by your development instructions, so proposed code changes are evaluated against them automatically during planning and review.

## 14. How to adopt this without destabilizing the existing application

I would not immediately restructure every file into four new folders.

Instead:

1. Declare the boundaries now. New code must comply with them.
2. Classify existing components. Map `EffectiveRules`, `HomebrewLibrary`, `ContentService`, `EffectPipeline`, character state, and QML ViewModels to their real responsibilities.
3. Identify violations. Record existing cross-layer dependencies without treating them as permission to create more.
4. Build the enforcement checks. Add CMake dependency tests, validation tests, and architecture checks.
5. Migrate incrementally. Move behavior when the relevant area is already being modified, preserving parity tests and existing working functionality.

This avoids replacing Grimoire's successful implementation purely to achieve an aesthetically clean architecture.

The target is correct ownership and controlled dependencies, not a perfect folder tree.

## Conformance is measured, never assumed

Every requirement above is mandatory. The code does not satisfy all of them yet. That is recorded, not excused:

- [`CONFORMANCE_AUDIT.md`](CONFORMANCE_AUDIT.md) records, per requirement, the current conformance, the specific violations, the affected files and
  the migration each needs.
- [`MIGRATION_PLAN.md`](MIGRATION_PLAN.md) moves the code toward full compliance in phases without breaking existing behavior.
- The automated checks in `tools/architecture/` fail on any new violation, and their strict mode fails on any violation at all.
- If a requirement proves to be wrong, work stops and an explicit architecture decision is proposed. A requirement is never relaxed in passing to
  fit existing code.

## Recorded decisions

Where this specification meets another rule, or can be met in more than one way, the choice is an explicit architecture decision in
[`DECISIONS.md`](DECISIONS.md). A decision records how a requirement is read or carried out. ADR-001 to ADR-004 did not change the text of a
requirement; ADR-010 added the requirements of section 11a, as amendments to this version.

- **ADR-001**: CORE-008 and Law H pin the versions of what defines behavior (ruleset, schemas, content). House-rule profile values are campaign
  configuration and stay live, applying going forward, with a change record for every edit.
- **ADR-002**: CORE-007 and Law C are met by a state service. "Command" there means a named, typed operation; it is not a serialized command, an
  event log or a replay (the product contract excludes a universal command/event-sourcing framework).
- **ADR-003**: the early typed-entity prototype is kept, documented and isolated; it is not part of the kernel or the engine.
- **ADR-004**: architecture decisions have their own series.
- **ADR-005**: pinning is immutable revisions, and engine behavior has revisions too (VER-001, VER-002).
- **ADR-006**: visibility is a policy with campaign defaults and live overrides, separate from access (VIS-001 to VIS-003).
- **ADR-007**: campaign content access is by package permission, not by an official or homebrew switch (CMP-001 to CMP-003).
- **ADR-008**: authoring has Basic, Advanced and Expert views over one data model (UX-001 to UX-004).
- **ADR-009**: state validation has kernel invariants and ruleset validators (Law C, CORE-007).
- **ADR-010**: the requirements of section 11a.

## Final architectural position

Grimoire's four-layer model is a strong foundation if we treat the boundaries as enforceable contracts.

The central rules should be:

The kernel defines what is possible. Reusable modules define how a mechanism works. Rulesets define which mechanisms apply and under what policies. Content defines what exists in the game.

And above all four:

No feature is allowed to introduce an independent path around the architecture. If it cannot fit within the boundaries, redesign it or remove it from scope.

I would call this Grimoire Architecture Constitution v1.0 and use it as the governing specification for future work, beginning with an audit of the existing C++ and QML components against these boundaries.
