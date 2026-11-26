# Synthetic characters

Generated, never edited by hand. The phone app's `src/engine/__tests__/parityExport.test.ts` writes every file here together with
`../parity/cases.json`; the command is in `docs/CONTRACTS.md`, section "Parity fixtures". Every file is named by at least one case in
`cases.json` (its `character`).

Each file is a character export as the phone app writes it (`format`, `version`, `exportedAt`, `entity`): the real character
`../characters/TEST-Wizard-5.json` with features or a prepared state added, so that one case checks one rule. The first word of the name says
what the case checks:

- `ability-`, `ac-`, `equip-`, `speed-`, `worn-` and the other one-rule names: the derived statistics (`derived` cases);
- `hp-`: damage, healing and temporary hit points (`hp-operation`);
- `rest-`, `hitdie-`, `dawn-`, `recompute-`: rests, hit dice and other changes to the character (`entity-operation`);
- `sheet-`: sheet operations, such as attunement, death saves, flags and beast form (`sheet-operation`);
- `cards-`: the action cards and what using one does (`card-list`, `card-use`);
- `level-`, `hbclass-`: levelling up, with official and homebrew classes (`level-steps`);
- `choices-`: the choices a character makes (`choice-ops`); `choices-5e-<class>-L<level>` are also the starting characters other tests build on;
- `pool-`, `featurepool-`: what a spell pool or a feature pool offers;
- `missing-content`: a character naming content that is not installed (`content-refs`).

To change one, change the scenario in the phone app and generate again; a hand edit is lost the next time, and its case no longer says what
the phone app does.
