# Rules, split by subject

`APP RULES.md` split into logical parts. Each part keeps the original text unchanged, then lists the problems found in it and the
differences between the mobile and PC versions. For the rules as a single numbered, cross-referenced list, see
[`../GRIMOIRE_CONTRACT.md`](../GRIMOIRE_CONTRACT.md); for what the code does about them, see
[`../compliance/COMPLIANCE_REPORT.md`](../compliance/COMPLIANCE_REPORT.md).

| File | Subject | Original lines | Rule ids |
|---|---|---|---|
| [01-product-and-architecture.md](01-product-and-architecture.md) | What Grimoire is and is not; layering and authority | 1–264 | PROD, ARCH |
| [02-character-creation.md](02-character-creation.md) | Creating and keeping a character | 265–364 | CREATE |
| [03-homebrew.md](03-homebrew.md) | Authoring, testing and packaging custom content | 365–531 | HB |
| [04-library-and-content.md](04-library-and-content.md) | Browsing, search and installed packs | 709–923 | LIB |
| [05-campaigns-and-live-play.md](05-campaigns-and-live-play.md) | The DM's workspace and the live session | 532–708, 924–1162 | CAMP, LIVE |
| [06-mobile-vs-pc.md](06-mobile-vs-pc.md) | Where the two versions' boundaries differ (new) | n/a | all |
| [07-page-by-page.md](07-page-by-page.md) | How close each client is, what is out of bounds, page-by-page comparison (new) | n/a | all |

**These files are working reviews.** They keep the original wording and the implementation-gap analysis; they do not define
requirements. The canonical specification is `../GRIMOIRE_CONTRACT.md`, the testable claims are `../compliance/requirements.json`, and
the decisions that resolve the problems found here are in `../compliance/DECISIONS.md`. Each subject file ends its problem list with
a table of where each problem stands.

`../APP RULES.md` is retained unchanged until the contradictions are resolved; it is then replaced by a short pointer to the contract
and to this index, and Git history keeps the original. The copies of these files in the phone repository are identical and temporary; they
are to be generated from this directory, not edited there.
