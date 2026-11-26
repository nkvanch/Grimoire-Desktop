# core/prototype: the early typed-entity prototype

**This is a prototype. Do not extend it, and do not depend on it.** Decision: [ADR-003](../../docs/architecture/DECISIONS.md#adr-003).

It is the first model the project tried (typed `Entity`, `Feature`, `Grant`, a resolved value that carries its contributions), built in the first
commit and proved on one case (a Human Fighter's Second Wind). The shipped application and the real engine use a different model, the portable
character document (`core/io/CharacterDocument`) with the rules in `core/ruleset/dnd5e/rules`, and nothing in them uses this.

What belongs to the prototype:

- everything in this folder: the model, `ContentRegistry`, `ProofSliceContent`, `Abilities`, `DerivedStats`, `EffectResolver`, and `demo.cpp`
  (a console demo, built as `grimoire_prototype_demo`)
- the tests `tests/test_derived_stats.cpp` and `tests/test_second_wind.cpp`

Until 2026-11-16 these files were spread over `core/model`, `core/content`, `core/rules` and `app/`.

It is its own library (`grimoire_prototype`), linked only by the demo and the tests. The architecture check (`tools/architecture`) classifies this
folder as the isolated `PROTO` layer: its files may include anything, but only they and tests may include them. It is outside the four layers of
the architecture and is not counted as kernel.

It is kept because its "value with its contributions" shape resembles the provenance the architecture asks for (Law E). When that work starts, the
idea is either moved into the engine and this directory deleted, or this directory is deleted. Until then it stays as it is.
