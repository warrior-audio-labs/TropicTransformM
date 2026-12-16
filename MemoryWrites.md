# Tropic Transform M — MemoryWrites

- DESIGN LOCKED verbally 2026-12-15 (owner session): two-module
  real-time stream-transformer pair (M = this melody/bass
  module, D = drum sibling). Naming journey: Thunder/Lightning
  names proposed then dropped by owner in favour of
  Tropic Transform M / Tropic Transform D (slugs
  `TropicTransformM` / `TropicTransformD`).
- Owner decisions: 8 mono parts; per-part independent stored
  transforms; seven active transforms + Off (Transpose,
  Quantise incl. Colundi via Quant8 tables, Invert, Octave
  Fold, Random Walk, Turing, Density bipolar add/thin);
  generative parameter movement within transforms;
  per-part Amount (editor, default 100%) x global Amount
  (knob+CV); Transform Trigger re-rolls variation only;
  gate handling locked: Retrigger default (fresh gate per
  transformed onset, ~8 ms gap, 10 ms min pulse) / Follow
  per part, Gate Length % per part; Glide per part;
  Bass/Lead/Unset role per part seeds defaults; per-part
  Mute switches; Transform Status readout; NO dry outputs;
  NO factory presets; minimal context menu (Reset Part/All).
  Behaviour Loop feature REJECTED by owner — do not resurrect.
- Timeline (identical both modules): per-part Duration bars
  (0=forever default), On Expiry Next/Random/Cycle/Bypass/
  Specific(+Target), bars = 16 incoming gates. Timeline Sync
  Off/Lead/Follow + pulse jacks. Transform Probability:
  activation switch, CV voltage = %, edge roll latched.
- 2026-12-15: design documents written. Owner description
  PENDING dictation — packaging/publishing blocked until
  supplied. Nothing built yet; build needs separate go-ahead.
- OWNER DESCRIPTION DICTATED 2026-12-15 (Tropic Transform M): placed verbatim in README.md pending owner approval of spelling/punctuation corrections ("trophic" -> "Tropic", missing spaces after full stops x4, "one.." double full stop). Short manifest one-liner still to be agreed. Do not alter locked wording beyond approved corrections.
- CORRECTIONS APPLIED 2026-12-15 (owner-approved): mechanical list + pulses-linking clause integrated into the "pairs well with Tropic Transform D" sentence. Accessible-compatibility sentence addition and D wording nuance NOT applied pending further word.
- OPTIONAL ADDITION APPLIED 2026-12-15 (owner go-ahead): RackAccess compatibility sentence added matching Tropic Transform D wording.
- MANIFEST DESCRIPTION APPROVED 2026-12-15 (owner, "for RackAccess" dropped): "Accessible real-time generative melody and bass transformer with eight parts."
- BUILD COMPLETE (local) 2026-12-15 (owner go-ahead local build+install+test-build+live; GitHub publish NOT requested): Tropic Transform M v2.0.0. Clean build no warnings; audit clean (64 widgets); spotchecks pass; scanner 0 warnings (3 false-positive suggestions). Installed hash-verified; copies test-build + live-machine (TropicTransformM/). Restart Rack; owner ear tests pending per checklist.
