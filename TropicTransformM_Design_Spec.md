# Tropic Transform M — Design Spec

Owner name/slug: **Tropic Transform M** (`TropicTransformM`).
Owner description: supplied by dictation 2026-12-15, corrected
and completed with owner approval; full text in `README.md`.
Locked wording must not be altered beyond approved corrections.
Manifest description: "Accessible real-time generative melody
and bass transformer with eight parts." 

Real-time melody/bass pitch-and-gate stream processor for
RackAccess: eight independent mono lanes (Part 1–8), inserted
between a player/sequencer and voices. No pattern storage, no
sequencer, no loop buffer, no Clock input — incoming gates
are the steps. Sibling: Tropic Transform D (drums), with
identical timeline/sync/probability semantics. Scale tables
(including Colundi) reused from Quant8 in this suite.

## Structure (owner decisions 2026-12-15)

- 8 mono parts. Each part: Pitch CV Input + Gate Input →
  Pitch CV Output + Gate Output. Polyphonic inputs use
  channel 1 only (mono-lane builder freeze, documented).
  A gate with no pitch patched holds the last pitch.
- One active transform per part, stored per part, from a
  predefined named list (suite DSQ/MSQ pattern):
  1. Off (dry pass-through)
  2. Transpose (semitones ±12 + generative variation range)
  3. Quantise (Quant8 scale list incl. Colundi + root;
     Amount morphs pitch toward nearest degree; generative
     degree-offset variation)
  4. Invert (mirror around per-part root; generative root
     variation)
  5. Octave Fold (fold into per-part centre/range window;
     generative centre variation)
  6. Random Walk (bounded stepwise wandering at onsets)
  7. Turing (locked random scale melody stepped by gates;
     re-rolled by Trigger/expiry)
  8. Density (bipolar −100…+100%: below centre thins notes
     deterministically, above centre adds echo repeats with
     optional per-repeat transpose)
- **Generative variation:** transform parameters carry
  variation ranges re-rolled at Transform Trigger and at
  timeline expiry. Input supplies pitch and timing; generation
  shapes behaviour. Amount/Bypass remain manual override.
- **Amounts:** per-part Amount (editor, 0–100%, default 100%)
  × global Amount (panel knob + CV). **Transform Trigger**
  (panel button + CV input) re-rolls generative variation in
  all parts; never touches Amounts/Durations/choices.
- **Gate handling (locked):** per part Gate Mode —
  **Retrigger** (default; fresh gate per transformed onset,
  ~8 ms gate-low gap before re-attack so ADSRs re-articulate,
  10 ms minimum pulse) or **Follow** (gate mirrors input;
  pitch moves glide legato through sustain). **Gate Length %**
  per part scales measured input gate duration (below 100%
  staccato-expiry, above 100% extends past note-off; one pulse
  per input onset). Density repeats always emit gates; dropped
  (thinned) notes emit neither pitch change nor gate.
- **Glide:** per-part pitch smoothing 0–500 ms (one-pole),
  for portamento leads and acid-style bass glides.
- **Roles:** per-part Role selector (Unset / Bass / Lead)
  seeds defaults in one move — Bass: Follow, Length 100%,
  small walk range, low fold/Turing registers; Lead:
  Retrigger, Length ~75%, wider ranges, upper registers.
  Role never locks anything; every setting stays editable;
  transform choice is untouched by role. Bass and lead
  handling otherwise share the same register-agnostic,
  interval-based machinery — no separate bass mode.
- **Timeline (identical on Tropic Transform D):** per part
  Duration bars (0 = forever, default), On Expiry Next /
  Random / Cycle / Bypass / Specific (+ Target Transform).
  Bars = 16 incoming gates; changes at note onsets.
  **Rejected feature (owner):** same-transform repeating
  Behaviour Loop — dropped by owner, do not resurrect.
- **Timeline Sync + Transform Probability:** identical
  semantics to Tropic Transform D (mode Off/Lead/Follow +
  pulse jacks; probability activation switch + CV% edge-roll
  latch). Panel Bypass always overrides to dry.
- **Panel always-lives:** Bypass, global Amount, Transform
  Trigger, Probability Enable, Timeline Sync Mode, Transform
  Status readout, 8 Mute switches (muted part: silent, timeline
  frozen for that part).

## Accessible translations

- Focused-editor pattern (720 × 380): master strip + Mute row
  always live; Part/Section selectors (Transform / Part
  Settings / Timeline) drive an 11-slot pool with dynamic
  spoken names and real-unit values. Creation order = panel
  order. Transform Status speaks selected part's transform +
  effective amount. Context menu: Reset Part / Reset All Parts
  only (history-wrapped).

## Persistence and presets

- All per-part settings persist in module JSON (patch-carried,
  cross-machine). RNG/timeline/probability runtime state
  resets on load by design.
- **No factory presets ship** (owner decision).
- No dry outputs (owner decision): simultaneous dry+wet split
  from one input is explicitly out of scope.
