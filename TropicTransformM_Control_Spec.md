# Tropic Transform M — Control Spec (frozen build contract)

Frozen 2026-12-15 from owner-locked design session. Manifest
version 2.0.0 (Rack ABI major gate) at first build. Owner
owner descriptions supplied and approved 2026-12-15 (README.md).
Sibling Tropic Transform D shares every timeline/sync/
probability rule in §7–§8 verbatim. Scale tables (incl. the
Colundi absolute set) reused from Quant8 `ScaleData.hpp`.

## Panel format

Focused editor, 720 × 380 (SVG 243.8 × 128.5 mm). Creation
order = strict (y, x). Knobs/selectors r14, switches/buttons/
jacks r11. Exact utility-jack x pinned Phase 5 under audit;
bands binding.

## Parameters (27, config order = enum order, append-only forever)

1. BYPASS_SWITCH (CKSS, "Bypass", default Off = live)
2. GLOBAL_AMOUNT_KNOB (0–100%, default 100)
3. TRANSFORM_TRIGGER (VCVButton, "Transform Trigger")
4. PROB_ENABLE_SWITCH (CKSS, default Off)
5. SYNC_MODE_SELECTOR (Off/Lead/Follow, default Off)
6. STATUS (locked, "Transform Status", § Status readout)
7. PART_SELECTOR (snap 0–7, Part 1–8)
8. SECTION_SELECTOR (Transform / Part Settings / Timeline)
Pool (11): EDITOR_SELECT_1..3, EDITOR_SWITCH_1, EDITOR_KNOB_1..7.
MUTE_1..8 switches (panel row, "Part N Mute").

## Inputs (20) / Outputs (17)

Inputs: PART1..8_PITCH_INPUT, PART1..8_GATE_INPUT,
AMOUNT_CV_INPUT, TRIGGER_CV_INPUT, PROBABILITY_CV_INPUT,
SYNC_INPUT. Outputs: PART1..8_PITCH_OUTPUT,
PART1..8_GATE_OUTPUT, SYNC_OUTPUT. No lights.
Poly pitch/gate inputs: channel 1 only (mono freeze).
Gate patched without pitch: pitch output holds last pitch.

## Panel bands

- Strip y=38: Bypass x40; Amount x95; Trigger x150;
  Prob Enable x205; Sync Mode x260; Status x330.
- Editor row y=82: Part x60; Section x140.
- Pool y=125: x=55+i·53.
- Mutes y=168: x=35+i·40 (8), labels M1–M8.
- Inputs y=205: Pitch ins x=30+i·34 (8); Gate ins x=310+i·34
  (8); utility CV ins right side y=205 (Amount, Trigger,
  Probability, Sync In ascending).
- Pitch outputs y=285: x=30+i·34 (8). Gate outputs y=330:
  x=30+i·34 (8); Sync Out x=680 y=330.

## Editor pool mapping

Section 0 Transform — Sel1 always selects the active transform
(Off/Transpose/Quantise/Invert/Octave Fold/Random Walk/Turing/
Density); remaining fields vary by transform (unused slots
speak "Not applicable" and are inert):
- Off: none.
- Transpose: K1 Semitones (−12…+12), K2 Variation ± (0…12).
- Quantise: Sel1 Scale (Quant8 factory list 0–26 incl.
  Colundi 26; spoken names as Quant8), Sel2 Root (12 notes),
  K1 Variation ±degrees (0…3, generative degree offset).
- Invert: Sel1 Root Pitch (note-name selector C2–C6),
  K1 Variation ±semitones (0…12, generative root shift).
- Octave Fold: K1 Centre note (MIDI 24–96 spoken as note),
  K2 Range semitones (12–48), K3 Variation ±centre (0…12).
- Random Walk: K1 Max Step (1–12 semitones), K2 Range ±
  (2–24 semitones clamp around anchor; anchor = first pitch
  after Trigger/load/expiry-into-transform).
- Turing: Sel1 Scale, K1 Window degrees (3–15), K2 Lock
  Length steps (2–16), K3 Change % (0–100 probability a
  locked step re-rolls melody otherwise repeats).
- Density: K1 Density (−100…+100 %, 0 = pass), K2 Repeats
  (1–7, add side), K3 Repeat Transpose (−12…+12 semis per
  repeat), K4 Decay % (repeat firing probability decay).
Generative currents re-rolled from base ± variation on
Trigger/expiry-into-transform/load.

Section 1 Part Settings: K1 Amount % (0–100, default 100);
Sel1 Role (Unset/Bass/Lead — seeds §6 defaults on change,
never locks); Switch Gate Mode (Follow/Retrigger);
K2 Gate Length % (10–200, default 100); K3 Glide ms
(0–500, default 0).
Role seeds: Bass → Follow, Length 100, Walk MaxStep 2,
Fold centre low (MIDI 36), Turing window low octave offset;
Lead → Retrigger, Length 75, Walk MaxStep 4, Fold centre
MIDI 72. Transform selection untouched by role.

Section 2 Timeline (identical both modules): K1 Duration
bars (0–64, default 0); Sel1 On Expiry (Stay/Next/Random/
Cycle/Bypass/Specific); Sel2 Target Transform (8-entry list).

## Engine rules (builder freezes)

- Sanitise/clamp all I/O (±10 V outputs); allocation-free
  audio path. Effective amount e = partAmount × globalAmount.
- Pitch transforms produce target pitch (volts); output pitch
  = dry + (target − dry) × e, then Glide one-pole
  (τ = Glide ms; 0 = instant). Amount morphs therefore glide.
- Stepwise transforms (Walk/Turing/Density repeats) decide
  only at note onsets (input gate rising edges, or repeat
  scheduling). Quantise target = nearest degree (repeating
  scales; Colundi absolute via Quant8 quantizeAbsoluteCents
  with its reference handling; ties choose higher, Quant8 rule).
- **Gates:** Follow = output mirrors input gate level,
  modified only by Length % pulse shaping below. Retrigger:
  each transformed onset emits fresh gate with an 8 ms low
  gap before re-attack; pulse width = measured input gate
  duration × Length %, min 10 ms; one pulse per input onset
  (max() with previous if retriggered early). Length % in
  Follow: gate falls at scaled duration (staccato) or extends
  past input fall (stretch), min pulse 10 ms.
  Density repeats always emit Retrigger-style gates;
  thinned notes emit no gate and no pitch change.
- **Density:** below 0: deterministic hash thinning vs
  |Density| (Amount scales acceptance: threshold =
  100 − (100−|Density|)×e… at e=1 full thinning).
  Above 0: repeats at measured inter-onset interval ÷ 2
  (fallback 120 ms), repeat k pitch = note + k×RepeatTranspose
  (morphed by e toward dry for k≥1 blend-in), firing
  probability Decay^k × e-blend.
- **Turing:** locked degree sequence over Sel1 scale window
  generated at (re)roll; each input onset consumes next
  locked degree (wrap); Change % steps re-roll lock.
  Output pitch morphs dry↔generated by e. Walk: onset steps
  current pitch by uniform int in [−MaxStep,+MaxStep]
  re-rolled each onset, clamped anchor ±Range, then morphed.
- Muted part: pitch holds last, gate 0, timeline frozen.
  Probability-dry/Bypass: pure pass-through (Glide still
  applies? No — bypass is bit-exact pass-through freeze).

## Timeline / Sync / Probability (shared, verbatim with D)

- Bar = 16 counted input gate onsets per part. Expiry at
  onset boundaries per Duration/On Expiry (+Specific target;
  Specific=current re-rolls in place). New transform starts
  clean (fresh Walk anchor/Turing lock/generative re-roll).
- Sync Lead pulses Sync Out on timed expiries; Follow
  advances all Duration>0 parts on Sync In edge + resets
  counters. Probability: activation switch + CV% edge-roll
  latch to next edge. Panel Bypass overrides all.
- Transform Trigger (button/CV edge): re-roll generative
  currents + Turing locks + Walk anchors, all parts; never
  Amounts/Durations/transform choices/counters.

## Status readout

STATUS speaks: "Part <sel>: <TransformName>, amount <eff>%"
+ ", probability dry" when latch dry. Locked quantity.

## JSON persistence

`parts[8]`: {transform, params{...}, amount, gateMode,
gateLengthPct, glideMs, role, durationBars, onExpiry,
targetTransform}. Scale indices reference Quant8 factory
list order (append-only there; stored by index+name guard).
Runtime state not persisted. Strict sanitise on load.
Context menu: Reset Part / Reset All Parts only.

## Defaults

All parts: Off, amount 100, Retrigger, length 100, glide 0,
role Unset, duration 0, expiry Next, target Transpose.
Globals: amount 100, bypass/probability/sync Off.
