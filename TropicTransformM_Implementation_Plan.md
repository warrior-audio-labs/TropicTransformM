# Tropic Transform M — Implementation Plan

Phased build with checkpoints between phases (session-resume
from disk: specs + MemoryWrites + git). Build only on owner
go-ahead; packaging blocked until owner descriptions supplied.
Default suite publish rule: install + test-build copy after
sweeps; GitHub publish / live-machine copy only on explicit
owner go-ahead. No factory presets ship. Reuses Quant8 scale
tables (read-only reference: Quant8 `src/ScaleData.hpp`).

## Phase 0 — verification
Confirm Quant8 factory scale list (27 entries, Colundi index
26) + quantizeAbsoluteCents reference handling to reuse
verbatim. Confirm shared timeline/sync/probability wording
identical to Tropic Transform D spec §7–§8. Pin exact
utility-jack coordinates plan.

## Phase 1 — scaffold, data model, JSON
plugin.json (slug TropicTransformM, version 2.0.0, owner
description = owner-approved manifest line in README.md), Makefile, plugin.cpp/hpp, skeleton:
27 params / 20 inputs / 17 outputs (append-only enums from
day one), PartSettings[8] (transform, params, gate mode/
length/glide, role, amount, timeline), generative runtime
state, JSON with strict sanitising, defaults per spec.
Checkpoint: clean compile.

## Phase 2 — Editor (focused) + status + roles
Part/Section selectors, 11-slot pool mappings (Transform per
transform incl. Quantise/Turing scale selectors speaking
Quant8 names; Part Settings incl. Role seeding Bass/Lead;
Timeline), dynamic quantities, load/store/sync, Transform
Status readout, Reset Part/All (history-wrapped). Checkpoint.

## Phase 3 — Engine: pitch + gate transforms
Onset-driven stepwise transforms (Walk anchor/range, Turing
lock/window/change, Density thin/echo), continuous transforms
(Transpose/Invert/Fold targets), Quantise incl. Colundi
absolute path, Amount pitch morph interpolation, Glide
one-pole, gate engine (Retrigger with 8 ms gap + min pulse,
Follow with Length % shaping, Density repeat gates).
Standalone replicas: quantise morph, invert/fold math,
walk clamp, turing lock advance, gate length scaling.
Checkpoint.

## Phase 4 — Timeline, sync, probability, trigger, mutes
Bar counting (16 onsets), Duration/On Expiry (+Specific),
generative re-roll moments, Transform Trigger re-rolls
(Turing/Walk/generative currents, never Amounts), Timeline
Sync Lead/Follow, Transform Probability latch, Bypass
precedence, 8 Mutes. Replica checks: expiry sequences,
sync advance, probability latch/dry bit-exactness. Checkpoint.

## Phase 5 — Panel, artwork, audit
720×380 SVG from frozen bands (exact coords pinned), labels
for all jacks/controls, creation = panel order, audit script
(27p/20i/17o = 64 widgets), spot-check script. Rack Scanner
audit; document heuristics per precedent. Checkpoint.

## Phase 6 — Sweeps, packaging, install
Mandatory cycle: bug sweep + fixes; behaviour-preserving
cleanup + clean rebuild; accessibility/stability/reliability
sweep; safe refinements. Manifest ABI-major check. Package,
hash-verified install, test-build copy. Publish/live copy
only on owner go-ahead. MemoryWrites updates. Owner ear
tests per checklist (incl. Quant8-parity quantise checks,
ADSR retrigger/follow behaviour with suite envelopes).
