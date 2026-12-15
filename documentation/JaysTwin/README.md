# Jays Twin: tremolo model

Exploration of the optical vibrato of the Fender Twin Reverb (AB763), which is amplitude modulation: a tube
oscillator pulses a neon lamp, the lamp lights a photocell (LDR) and the photocell changes the signal. The goal is a
model whose gain envelope matches a measured one, before it becomes a stage of the Jays Twin example.

## Reference

GuitMod, "Tremolo amplitude envelope, Fender '65 Twin Reverb blackface" (2016):
https://guitmod.wordpress.com/2016/09/22/tremolo-amplitude-envelope-fender-65-twin-reverb-blackface/

The measurement is of a reissue amp: a 1 kHz sine, Intensity full, Speed at its slowest and at its fastest. The figure
is not copied into this repository. `generate.sh` needs two files in `reference/` (gitignored): the figure, and a
silhouette of it of the same size (black waveform on white, the 1 kHz display aliasing removed) that is made by hand.

```
curl -o documentation/JaysTwin/reference/twinreverb_tremolo_reference.png \
    https://guitmod.wordpress.com/wp-content/uploads/2016/09/twinreverb_tremolo.png
```

## Running

`./generate.sh` traces the envelope of both panels from the silhouette with `extract_reference.py` (time scale from
the ruler of the original, peak normalised, shifted so that the first falling edge through 50 % is at t = 0), builds
and runs `TremoloExplore` and renders `tm_compare.png`: the traced outline against the model, as gain and in dB, at
both speeds. That plot contains the traced outline and is therefore not committed. `tm_organic.png` shows the model
alone with organic variation and is committed.

## What the figure shows

- The gain is not a sine and not symmetric: a fall of about 11 to 13 ms, a recovery of about 40 ms as an S-curve.
- The slopes have the same shape at both speeds (3.748 Hz and 11.68 Hz). Speed changes how long the gain stays up
  and down, not how fast it moves, so the flanks are functions of time, not of the LFO phase.
- The floor is not flat: the gain is lowest about 30 ms after the fall at the slow speed, about 13 ms at the fast
  speed (the lowest point follows the LFO peak), and rises by about 5 dB before the main recovery.

## Model

The model is the library class `AbacDsp::OpticalTremolo` (`src/includes/Modulation/OpticalTremolo.h`, float, tables
baked at construction, test in `test/Modulation/OpticalTremolo_test.cpp`). `TremoloExplore` only fits its constants and
plots it. Two choices are not from the measurement: Intensity scales both depths in dB linearly (0 passes the input
bit for bit, 1 is the measured Intensity full), and the rate is clamped to the two measured speeds, 3.748 and
11.68 Hz.

A sine LFO lights the lamp while it is above a threshold. While lit, the gain has a target in dB: `edge depth` below
0 dB at the strike, `peak depth` deeper at the LFO peak. Unlit, the target is 0 dB. The gain chases the target at the
rate of the measured flank: `down(gain)` in dB per ms when it must fall, `up(gain)` when it must rise. Both rates are
functions of the current gain in dB, so any monotone flank shape is possible, and a flank that is interrupted by the
next event continues from where it is. When the target is a step, this is exactly an event-triggered flank curve.

The unknowns are the threshold, the two depths and the two rate curves (11 knots each, linear in the logarithm of the
rate), 25 numbers. `TremoloExplore <directory> --fit` fits them to the traced outline in dB by a (1+1) evolution
strategy with a smoothness penalty on the rate curves, 3 restarts of 15000 iterations (about two minutes) and prints
them as the constants `kBothSpeeds` and `kSlowOnly`, which are frozen in the source. Without `--fit` the program uses
those constants, so `generate.sh` takes seconds. The seeds are fixed; another standard library draws other normal
numbers and ends in a slightly different fit.

### Organic variation

One amount from 0 to 1 (and a seed) adds a controlled spread on top of the baseline curves. At amount 0 nothing is
drawn and the output is the baseline exactly. At amount 1:

- Each time the lamp goes out, a new cycle is drawn: lamp threshold (sigma 0.03), flank speed (sigma 5 %, as a
  factor on both rates) and depth (sigma 0.8 dB). One draw lasts one cycle, so the variation is cycle to cycle, not
  within a flank.
- The LFO rate drifts slowly: an Ornstein-Uhlenbeck process (time constant 3 s, updated every ms) scales the rate with
  sigma 1.5 %.
- All draws are limited to 3 sigma. They come from the library's seeded `Random`, so a seed gives the same sequence
  on every run and platform.

The values are chosen by eye, not measured: the figure has too few cycles for statistics.

Spread measured over 60 s of the model (cycle to cycle, standard deviation):

| Amount | Slow period | Slow rise 10-90 % | Slow floor | Fast period | Fast rise 10-90 % | Fast floor |
|---|---|---|---|---|---|---|
| 0 | 0.00 % | 0.0 % | 0.00 dB | 0.01 % | 0.0 % | 0.00 dB |
| 0.5 | 0.91 % | 5.6 % | 0.43 dB | 0.92 % | 2.4 % | 0.30 dB |
| 1 | 1.74 % | 9.7 % | 0.79 dB | 1.73 % | 4.9 % | 0.58 dB |

The rise time varies more than the flank speed alone, because the threshold moves the instant the lamp goes out. At
fast speed and amount 1, 16 of 693 cycles do not reach 90 % before the next fall, as the baseline only just reaches
0 dB there. The numbers depend on the seed.

![organic variation](tm_organic.png)

## Result

Fitted on both speeds, 48 kHz:

| | Figure, slow | Model, slow | Figure, fast | Model, fast |
|---|---|---|---|---|
| Rise, 10 to 90 % | 42.0 ms | 40.8 ms | 37.3 ms | 37.2 ms |
| Fall, 90 to 10 % | 13.1 ms | 9.8 ms | 11.0 ms | 9.8 ms |
| Time above 50 % of the cycle | 65 % | 65 % | 33 % | 34 % |
| From the fall to the rise, both through 50 % | 94 ms | 94 ms | 57 ms | 57 ms |
| Floor | 3.3 % | 4.5 % | 4.1 % | 4.8 % |
| RMS error over the whole traced curve, in dB | | 0.78 dB | | 1.04 dB |

Threshold 0.611 (the lamp is lit for 29 % of each cycle), edge depth 16.9 dB, peak depth 10.1 dB.

| Gain | down | up |
|---|---|---|
| 0 dB | 8.61 dB/ms | 0.109 dB/ms |
| -1.5 dB | 5.48 | 0.207 |
| -3 dB | 3.60 | 0.341 |
| -6 dB | 2.81 | 0.463 |
| -9 dB | 2.37 | 0.540 |
| -12 dB | 1.84 | 0.622 |
| -16 dB | 1.30 | 0.895 |
| -20 dB | 1.21 | 1.022 |
| -24 dB | 1.16 | 0.249 |
| -28 dB | 0.67 | 0.073 |
| -32 dB | 0.27 | 0.044 |

A fit on the slow speed alone follows the slow panel to 0.38 dB but misses the fast panel by 7.5 dB: it recovers too
early and its floor is only -20 dB. One speed does not fix the lamp window and the depth law; both are needed.

## Open

- The model does not go as deep as the figure at the lowest point: about -27 dB against -29.5 dB, and the fall is
  3 ms faster than the figure's 90 to 10 % time. The one-state model has no memory of how long the lamp was lit.
- Only Intensity full was measured. How Intensity moves the threshold and the depth, and how the Speed knob maps to
  the rate between the two measured speeds, is not in the data.
- The spread sizes of the organic variation are chosen by eye, not measured, and not yet listened to.
