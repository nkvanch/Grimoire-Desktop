# Campaign package permissions: the contract (MIG-025)

Written 2026-10-29 from ADR-007 and the requirements CMP-001 to CMP-003 (constitution section 11a). The decision function and the stored form are in
`core/homebrew/PackagePermissions.*` and are tested (`tests/test_package_permissions.cpp`, 19 cases on invented packages). **One campaign flow consults
them since 2026-11-06** (`core/live/CampaignContent`: the add item, add spell and add feat actions of a character in a campaign); the other points below are not built. Until then `allowHomebrew` and `homebrewNeedsApproval` are shown as
table rules and not enforced.

## The three states

Content is in one of three states, and a step from one to the next is always a decision, never a side effect.

1. **Installed**: the package is on this computer. It authorizes nothing (CMP-001).
2. **Campaign-permitted**: the campaign's policy lets it in, at this version.
3. **Selected or approved for a character**: a character takes content from it. Under an approval policy this is the DM's answer, for the campaign or for
   one character.

## What a package says about itself

`PackageInfo`: id, version, name, owner, provenance, the categories of content it carries, its dependencies (a package id and a version constraint
each), and the rulesets it is compatible with (none listed means any). **Provenance** ("official", "homebrew", "third_party") is information shown to
people; it is never how access is decided. Today an installed package records its id, name, version and author; dependencies, compatible rulesets and
provenance are to be read from the package when it is imported (a small addition to the import and to the package record, not yet made).

## A version constraint

Empty means any version; `1.2.3` means exactly that; `1.x` or `1.2.x` means that line. A policy entry and a dependency both use it.

## The policy

| Mode | A package is permitted when |
|---|---|
| `allow_all` | it is compatible and not on the block list |
| `blocklist` | the same; a distinct id so the intent reads in the data (allow-all with a list) |
| `allowlist` | it is on the allow list |
| `approval` | the DM has approved it (see below) |
| `core_only` | it is one of the campaign's designated core packages |

Whatever the mode: a **required** package is always permitted and cannot be disabled; a package on the **block list** is never permitted (a package that
is both required and blocked is a problem in the policy, reported by `policyProblems`); and a package must first be **usable**, which is the next section.

## Usable before permitted

A package is not usable in a campaign, whatever the policy says, when it is written for another ruleset (`IncompatibleRuleset`), when a package it needs is
not installed at an accepted version (`MissingDependency`), or when a package it needs is installed but not itself permitted
(`DependencyNotPermitted`). A loop of dependencies is not a missing package. These are technical reasons; a policy cannot override them.

## Approval

A player asks to use a package; the request records the package, its version and, if it is for one character, that character. The DM approves or denies.
An approval belongs to a **version**: a newer version is asked about again. A request for one character applies to that character only and wins over a
campaign-wide answer for that character. Asking again for the same package, version and character adds nothing. A denial stays a denial until the DM
changes it.

## A package that stops being permitted (CMP-003)

Disabling a package, or blocking it, or taking it off a list, never deletes anything. A character that already holds content from it keeps that content,
and the decision is `Grandfathered`: it stays on the character and is flagged, and nobody else can newly take it. This is the defined policy for
previously approved content. A DM who wants it gone asks for it to be reviewed; the character then shows the content as an unresolved reference to be
replaced, and nothing is removed behind their back. If the package becomes permitted again the flag simply goes. A held package that cannot run for a
technical reason (wrong ruleset, a missing dependency) is not kept as if it could: its content is preserved in the file but its automation is off, as
the pinning decision (ADR-005) requires.

## Relation to version pinning (ADR-005)

Pinning answers which revision a character uses; permission answers whether it may use it in this campaign. Neither replaces the other. A character that
holds a pin is evaluated at its **pinned** version. A policy entry may carry a version constraint, so a campaign can permit one line of a package. An
upgrade of a pin is a new evaluation: it needs the new version to be permitted, and approval if the mode asks for one.

## Relation to what the live-session protocol already carries

The campaign policy blob that the desktop and the phone app exchange already has `bannedPackIds`, `requiredPacks` and `homebrewNeedsApproval`. Those
fields are unchanged. `packagePolicyFromCampaignRules` reads them as a package policy (banned means blocked, required means required,
`homebrewNeedsApproval` means the approval mode), and `writePackagePolicyToCampaignRules` writes the policy into the new member `packagePolicy` of the
same blob and back into the three legacy fields, so a phone that knows only the old fields still sees a consistent campaign. When the new member is
there it wins on reading. The legacy `homebrewNeedsApproval` is broader than the old wording ("homebrew content needs approval"): it becomes approval for
every installed package. Official content that ships with the application is not an installed package and is outside the policy.

## Where the decision will be consulted (not yet built)

The builder's content lists for a campaign character; level-up and the add-an-item, add-a-spell and add-a-feat actions; joining a room (a character
whose content is not permitted is flagged to the DM, not refused outright); the import review (which can say, before a package is installed, what a
campaign would do with it); and the campaign page, where the DM sets the mode and answers requests.

## Acceptance scenarios this contract must pass when built

1. A package that is installed but not permitted in the campaign cannot be taken by a character (CMP-001).
2. An allowlist, a blocklist, an approval and a core-only campaign each admit exactly the packages their mode says.
3. A required package cannot be disabled.
4. Blocking a package a character already uses leaves the character's content in place and flagged (CMP-003).
5. An approval request is recorded with package, version and character, and an approval for one version does not cover the next.
6. A package whose dependency is missing or not permitted is reported with the reason, not silently half-enabled.

## Not decided here

A definition-level exception inside an otherwise blocked package (ADR-007 puts it later). A per-player view of what the DM has approved for others.
Whether a campaign's package settings travel with the room to the phone app beyond the three legacy fields.
