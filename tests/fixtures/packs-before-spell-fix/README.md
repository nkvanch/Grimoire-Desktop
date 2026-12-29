# The SRD packs before the spell choices were added

These are `grimoire.srd.5.1.json` and `grimoire.srd.5.2.1.json` as the phone app shipped them until 2026-11-04. The 5.1 pack lacked the cleric and druid
cantrips, the wizard's cantrips at levels 4 and 10, and the warlock's spells at levels 11, 13, 15 and 17 (`docs/phone/PHONE_APP_SRD_SPELL_CHOICE_GAPS.md`).
They are kept for two tests that need a pack with those gaps:

- the ruleset's table that fills the gaps (`core/ruleset/dnd5e/SpellProgression`, ADR-011), which exists for packs like this one, and
- the operation fingerprints (`tests/test_operation_verification_dnd5e.cpp`), which run on a fixed pack so that a fingerprint changes only when an
  operation does, not when the shipped content does.

The current packs are in `content/packs`. Do not edit these. One exception so far: on 2026-12-29 the half-elf's six traits that are not in the SRD
were taken out of the 5.1 pack (and its signature with them, which no longer fits), because this repository's public copy holds SRD content only.
