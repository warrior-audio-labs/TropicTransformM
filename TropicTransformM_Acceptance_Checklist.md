# Tropic Transform M — Acceptance Checklist (owner ear tests)

Restart Rack after install. Test with sequencer melody/bass
streams plus a keyboard line; use suite Quad ADSR / AmazerQuad
voices to judge envelope behaviour.

## Pitch transforms (Section = Transform)
- [ ] Transpose: Amount morph glides pitch; variation
      re-rolls on Trigger (audible shift change).
- [ ] Quantise: pitches snap to scale degrees; Colundi
      matches Quant8 behaviour at same settings; partial
      Amount leaves pitch between dry and degree.
- [ ] Invert: pitch mirrors around root on both sides.
- [ ] Octave Fold: wide-ranging line folds into window,
      pitch classes preserved.
- [ ] Random Walk: onset steps wander within Max Step and
      clamp range; Trigger resets anchor.
- [ ] Turing: generates locked melody, repeats until
      Trigger re-rolls; Change % occasionally varies steps.
- [ ] Density negative: deterministic note thinning;
      positive: echo repeats (same pitch or stepping by
      Repeat Transpose), each repeat re-gated.

## Gates, glide, roles
- [ ] Retrigger: each transformed note re-attacks ADSR
      (audible gap + new attack), incl. Density repeats.
- [ ] Follow: held gate glides pitch changes through
      sustain without re-attack.
- [ ] Gate Length 50%: notes staccato (early release);
      150%: sustain extends past note-off.
- [ ] Glide 200 ms smooths Transpose/Walk steps audibly.
- [ ] Role Bass seeds Follow/100%/small walk; Role Lead
      seeds Retrigger/75%; further edits remain free.

## Timeline / Sync / Probability (shared with Tropic Transform D)
- [ ] Duration bars + Next/Random/Cycle/Bypass/Specific as
      on D; changes land at onsets with clean re-roll.
- [ ] Sync Follow: drum-module expiries advance timed melody
      parts in step; unpatched/Off = independent.
- [ ] Probability: CV% edge rolls latch transform/dry;
      Bypass switch always wins.

## Performance surface
- [ ] Per-part Amount 0% part stays dry while global Amount
      sweeps others; Mutes silence parts (timeline frozen).
- [ ] Transform Status speaks selected part transform +
      effective amount; patch reload on another machine
      reproduces settings.
