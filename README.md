# Tropic Transform M

**Owner description — dictated 2026-12-15, corrected and completed
2026-12-15 with owner approval. Manifest description (owner-approved):**
"Accessible real-time generative melody and bass transformer with eight parts."

This is the Tropic Transform M. A module plugin for VCV Rack. It takes sequences from a connected melody sequencing module and transforms them in interesting generative ways. You connect it between your sequencing source and an oscillator that you are trying to sequence. And it will transform that sequence generatively in real time into something interesting. It is 100% compatible with the RackAccess accessibility solution and should be 100% usable by those blind users using screen readers. I made this because I wanted to add an interesting flavour to my live sets. It pairs well with the Tropic Transform "D": the two can be linked together by pulses for timing purposes, so transformations on both modules can shift together in time. It was vibe-coded with AI, OpenCode specifically. I am not a software developer, and I do not claim to be one. If you are a user, feel free to enjoy this plugin and report any bugs or errors you may encounter. And if you are a developer and feel that you are able to make a meaningful contribution to this project, then please feel free to submit your contributions for review.

Real-time melody/bass stream processor (Warrior Audio Labs):
8 mono parts, each transforming its incoming pitch-and-gate
stream live — Transpose, Quantise (including Colundi), Invert,
Octave Fold, Random Walk, Turing, Density — with per-part and
global Amount morphing, Retrigger/Follow gate handling, Glide,
Bass/Lead part roles, a bar-counted transform timeline,
optional Timeline Sync with Tropic Transform D, and an
optional Transform Probability gate. No pattern storage, no
sequencer, no clock input: the incoming gates are the steps.

Design/build documents: `TropicTransformM_Design_Spec.md`,
`TropicTransformM_Control_Spec.md`,
`TropicTransformM_Implementation_Plan.md`,
`TropicTransformM_Acceptance_Checklist.md`.
