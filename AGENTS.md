# Tropic Transform M — project notes

Final owner name/slug (2026-12-15): **Tropic Transform M**
(`TropicTransformM`). Real-time melody/bass pitch-and-gate
stream processor: 8 mono parts, each with its own stored
transform (Transpose, Quantise incl. Colundi, Invert, Octave
Fold, Random Walk, Turing, Density), per-part Amount times
global Amount, generative variation re-rolled by the Transform
Trigger and by the per-part Duration/Expiry timeline, gate
handling (Retrigger default / Follow, Gate Length %, Glide),
Bass/Lead part roles, and optional cross-module Timeline Sync
+ Transform Probability gate. Original suite design
(owner-locked 2026-12-15). Scale tables reused from Quant8
(same project family). Design contract:
`TropicTransformM_Design_Spec.md`; frozen controls:
`TropicTransformM_Control_Spec.md`; build phases:
`TropicTransformM_Implementation_Plan.md`; owner ear tests:
`TropicTransformM_Acceptance_Checklist.md`.

**Owner description supplied:** owner-dictated 2026-12-15,
corrected/completed with owner approval, in README.md;
manifest line: "Accessible real-time generative melody and
bass transformer with eight parts." Never alter locked
wording beyond approved corrections.

Suite rules in the workspace root AGENTS.md apply in full
(RackAccess first, standard widgets, creation order = panel
order, real-unit spoken values, append-only enums, manifest
ABI-major gate, mandatory per-build completion cycle). Build
procedure: default suite rule — GitHub publish and live-machine
copy only on the owner's explicit go-ahead. No factory presets
ship with this module (owner decision); both modules power up
at defaults and users configure their own setups. Patches
carry all per-part settings across machines.

Sibling module: Tropic Transform D (drums) — shared
timeline/sync/probability semantics must stay identical.

## Mandatory build completion cycle
After every build, without exception: bug sweep + fixes;
behaviour-preserving cleanup with clean rebuild;
accessibility/stability/reliability sweep; safe refinements
re-verified. Only when all pass: manifest ABI-major check,
hash-verified clean install, plain package to default
test-build location; GitHub publish and live-machine copy
only on owner explicit go-ahead/request. Full rule: suite
AGENTS.md `## Mandatory per-build completion cycle`.
