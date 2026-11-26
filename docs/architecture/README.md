# Architecture

| File | What it is |
|---|---|
| [`ARCHITECTURE_CONSTITUTION_v1.0.md`](ARCHITECTURE_CONSTITUTION_v1.0.md) | **The architecture specification.** Authoritative. There is no v1.1. |
| [`ARCHITECTURE_RULES.md`](ARCHITECTURE_RULES.md) | The specification as a short list of rules, each with the check that refuses a change which breaks it. Read this before changing code. |
| [`CONFORMANCE_AUDIT.md`](CONFORMANCE_AUDIT.md) | Where the code stands against each requirement: violations, affected files, migrations. |
| [`DECISIONS.md`](DECISIONS.md) | Architecture decisions (ADR-001 to ADR-015) on how the specification is read and carried out. Product decisions stay in `../compliance/DECISIONS.md`. |
| [`MIGRATION_PLAN.md`](MIGRATION_PLAN.md) | The phased plan that moves the code to full compliance, and the conformance suite that must pass first. |
| [`../../tools/architecture/`](../../tools/architecture/) | The automated checks (`check.py`), the layer map (`layers.json`), the known violations (`baseline.json`) and the checker's tests. |

Run the checks:

```
python tools/architecture/check.py            # fails on a new violation, or on a fixed one still listed
python tools/architecture/check.py --strict   # fails on any violation: the conformance gate
python tools/architecture/check.py --summary  # files and lines per layer
python -m unittest discover -s tools/architecture
```

They also run under `ctest` (`architecture_check`, `architecture_check_tests`).

## Where the code is

One folder per layer, and one library per layer (`core/CMakeLists.txt`):

| Folder | Layer | Library |
|---|---|---|
| `core/schema`, `core/io`, `core/state`, `core/dice`, `core/homebrew` | L1 kernel | `grimoire_kernel` |
| `core/mechanics` | L2 reusable mechanics | `grimoire_mechanics` |
| `core/ruleset/dnd5e` (`rules/`, `content/`, `live/`, `homebrew/`) and `core/ruleset/KnownRulesets` | L3 ruleset | `grimoire_dnd5e` |
| `core/app`, `core/storage` | application services without a window | `grimoire_services` |
| `ui/` | the window | `grimoire_ui_lib`, `grimoire_ui` |
| `core/prototype` | the isolated prototype (ADR-003) | `grimoire_prototype` |

The files were moved here on 2026-11-16. Dated entries in the audit, the plan, the decisions and the logs keep the paths of their day:

| Path before 2026-11-16 | Path now |
|---|---|
| `core/rules/*` | `core/ruleset/dnd5e/rules/*` (`Abilities`, `DerivedStats`, `EffectResolver`: `core/prototype/`) |
| `core/content/Items`, `Registries` | `core/ruleset/dnd5e/content/` |
| `core/content/ContentRegistry`, `ProofSliceContent`; `core/model/*` | `core/prototype/` |
| `app/main.cpp` | `core/prototype/demo.cpp` |
| `core/live/*` | `core/ruleset/dnd5e/live/*` (`Recharge` is now `MonsterRecharge`; `UnknownMembers.h`: `core/io/`; `CampaignContent`: `core/app/`) |
| `core/homebrew/Homebrew`, `BuiltInCategories`, `Preview` | `core/ruleset/dnd5e/homebrew/` |
| `core/homebrew/HomebrewLibrary`, `HomebrewStoreRegistry` | `core/storage/` |
| `core/homebrew/PackManagement`, `Backup`; `core/schema/AppRulesets`, `AppSchemas` | `core/app/` |
| `core/ruleset/Ruleset5e` | `core/ruleset/dnd5e/Ruleset5e` |
| `ui/Pictures` | `ui/PreparedPicture` |
| `docs/*_LOG*.md`, `docs/PHONE_APP_*.md` | `docs/logs/`, `docs/phone/` |

The early Obsidian drafts that were kept beside the repository are in [`../design-notes/`](../design-notes/README.md). They are not the
specification; the constitution above is.

The constitution is about how the code is organised. What the product must do is in [`../GRIMOIRE_CONTRACT.md`](../GRIMOIRE_CONTRACT.md) and the
compliance files under [`../compliance/`](../compliance/).
