#!/usr/bin/env python3
"""Replica spot-checks for TropicTransformM frozen maths."""
import math
fails = []
def chk(name, cond):
    print(("PASS " if cond else "FAIL ") + name)
    if not cond: fails.append(name)

# Octave fold replica
def fold(volts, centre_midi, range_semis):
    c = (centre_midi - 60) / 12
    half = range_semis / 24
    v = volts
    for _ in range(32):
        if v > c + half: v -= 1
        elif v < c - half: v += 1
        else: break
    return v
chk("fold keeps in-window", abs(fold(0.2, 60, 24) - 0.2) < 1e-9)
chk("fold +2.5V into 1-oct window -> 0.5V", abs(fold(2.5, 60, 12) - 0.5) < 1e-9)
chk("fold -1.7V into 1-oct window -> -0.7V? (centre 0 half .5 -> +1 = -.7 wraps? second pass -> 0.3)", abs(fold(-1.7, 60, 12) - 0.3) < 1e-9)

# Invert replica
def invert(v, root_midi): return 2 * ((root_midi - 60) / 12) - v
chk("invert around C4 mirrors", abs(invert(2/12, 60) - (-2/12)) < 1e-9)
chk("invert root fixed point", abs(invert(0.25, 63) - 0.25) < 1e-9)

# Walk clamp replica
def walk_step(cur, anchor, rng_semis, step_semis):
    return max(anchor - rng_semis/12, min(anchor + rng_semis/12, cur + step_semis/12))
chk("walk clamps high", abs(walk_step(0.9, 0, 12, 6) - 1.0) < 1e-9)
chk("walk clamps low", abs(walk_step(-0.9, 0, 12, -6) - (-1.0)) < 1e-9)

# Quantise morph: dry + (q-dry)*eff
chk("quantise morph eff0 = dry", abs(0.3 + (0.25-0.3)*0 - 0.3) < 1e-9)
chk("quantise morph eff1 = degree", abs(0.3 + (0.25-0.3)*1 - 0.25) < 1e-9)
chk("quantise morph eff.5 midway", abs(0.3 + (0.25-0.3)*0.5 - 0.275) < 1e-9)

# Gate length scaling
def pulse_w(last_dur_samp, pct, sr):
    return max(round(0.010*sr), round(last_dur_samp * pct/100))
chk("gate len 50% halves", pulse_w(4410, 50, 44100) == 2205)
chk("gate len min pulse 10ms", pulse_w(100, 10, 44100) == 441)

# Density thin threshold replica
def thr(density, eff): return 1 - abs(density)/100 * eff
chk("density -100 eff1 thr0 drops all", thr(-100, 1) == 0)
chk("density -25 eff1 thr .75", abs(thr(-25,1) - 0.75) < 1e-9)
chk("density eff0 thr1 passes all", thr(-25, 0) == 1)

# Density echo chance decay
def ech(d, k, eff): return (d/100) ** k * eff
chk("echo chance k2 decay70 eff1", abs(ech(70,2,1) - 0.49) < 1e-9)

# Timeline Next/Cycle ranges for 8 transforms
def nxt(t): return (t+1) % 8
def cyc(t): return 1 if t >= 7 else t+1
chk("next wraps 7->0", nxt(7) == 0)
chk("cycle skips off wraps 7->1", cyc(7) == 1)

# Colundi absolute anchor: degree at 6418.08 cents from 10.8 = 440 Hz
chk("colundi 6418c ~ 440Hz", abs(10.8 * 2**(6418.08037/1200) - 440) < 0.5)

# Glide one-pole coefficient at tau=100ms, sr=44100
coeff = 1 - math.exp(-1/(0.1*44100))
chk("glide coeff ~0.000227", abs(coeff - 0.0002267) < 1e-6)

print("FAILURES:", fails if fails else "none")
raise SystemExit(1 if fails else 0)
