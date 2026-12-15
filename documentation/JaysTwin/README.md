# Jays Twin: models and fits

Background of the Jays Twin example (`examples/jaystwin`): the optical tremolo model, the derivation of the tone stack,
the fit of the cabinets and the stereo structure of the amp. The sections up to "Open" are the tremolo, "Tone stack"
and "Cabinets" follow, then "Stereo spring tanks" and "Stereo amp and delays"; "Files" lists everything in this folder.

## Tremolo

The optical vibrato of the Fender Twin Reverb (AB763) is amplitude modulation: a tube oscillator pulses a neon lamp,
the lamp lights a photocell (LDR) and the photocell changes the signal. The goal is a model whose gain envelope
matches a measured one; it is `AbacDsp::OpticalTremolo`, a stage of the Jays Twin.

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
11.68 Hz. `setOrganic` continues the random sequence when only the amount changes and restarts it for a new seed;
`reset()` returns the instance to the state of a new one. The Jays Twin example puts the class on V4B's input, after the
dry signal and the reverb return are summed, so the reverb tail is chopped with the dry signal. It has Speed,
Intensity and Organic knobs.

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

## Tone stack

The Twin's tone stack is the Fender-Marshall TMB network (treble, bass and mid pots, three capacitors, a slope
resistor) of Yeh and Smith. `FenderToneStack` uses the closed form with the amp's source resistance and the load of
the stage behind it, which the published formula leaves out: `toneStackAnalogLoaded()` in
`src/includes/Filters/FenderToneStack.h`, generated by `derive_tonestack.py`. The script solves the nodal equations of
the circuit with sympy and prints the coefficient polynomials; with no source resistance and no load they reduce to
the formula of Yeh and Smith. Run it with `pip install sympy` (not in `requirements.txt`); its output is the body of
that function, character for character.

The digital stack is the bilinear transform of the analog one, split into a first-order and a second-order section.
`test/Filters/FenderToneStack_test.cpp` checks it against:

- a nodal analysis of the circuit written independently in the test (random pots and every pot at its end stop,
  source and load included, 1e-5 dB),
- the formula of Yeh and Smith (1e-9 dB without source and load),
- the model of the Bassman 5F6-A in Yet Another Tonestack Calculator (YATSC), `yatsc_bassman_5f6a.csv` (15 pot
  settings, as the tool has it and with an ideal source, within 0.002 dB). The model code is not in this repository,
  only the numbers it gave.

## Cabinets

Two cabinets, a 2x12 with Jensen-type speakers and a Bludotone open-back 2x12 with Austin Speaker Works speakers,
each a chain of eight biquads (two high-pass, four peaks, two low-pass) so that switching exchanges only the
coefficients. The targets are smoothed magnitude curves (1/6 octave) of four cabinet impulse responses of a Fractal
FM3 each, recorded as log sweeps: `fm3_jensen.csv`, `fm3_bludotone.csv`. `fm3_target.py` makes them from the local
recordings, which are not in the repository (the Recorder tool that made them is in jaypacks-dwarf-dsp); the
impulse responses themselves are never stored.

`fit_cabinet.py` fits the chain to the targets in double (numpy only, a few minutes), prints the tables of
`src/includes/Filters/TwinCabinet.h` with the error per band, and with `--chart` renders `jt_cabinets_fit.png`.
The bounds keep every section in a role (high-passes from 15 to 250 Hz, peaks within 15 dB, low-passes from 3 kHz
with Q at most 2), so the response falls above the data and does not boost below it.

![cabinet fits](jt_cabinets_fit.png)

| | rms 35 Hz to 8 kHz | worst | rms to 16 kHz |
|---|---|---|---|
| Jensen | 0.94 dB | 4.75 dB at 7.1 kHz | 1.62 dB |
| Bludotone | 1.07 dB | 4.38 dB at 1.4 kHz | 1.12 dB |

`test/Filters/TwinCabinet_test.cpp` reads the two CSV files and holds the compiled tables to these numbers.

### Left and right speaker

The amp is stereo from the output stage on, with one cabinet per side. The two sides are not copies: on the left the
peaks and notches move down in frequency and get a little deeper, on the right they move up and get a little shallower.
The spread is part of each fit (`frequencySpread`, `depthSpread` in `TwinCabinet.h`): 2.5 % and 8 % for the Jensen,
1 % and 4 % for the Bludotone, whose notches are narrow and steep. Each side is then trimmed so its 500 Hz to 2 kHz
level equals the fit's, so the stereo image stays centred; what remains is the movement of the peaks and notches.
The mean of both sides stays within 0.3 dB of the fit.

`cabinet_sides.py` (numpy only, it reads the tables and spreads from `TwinCabinet.h`) prints the difference and with
`--chart` renders `jt_cabinet_sides.png`:

![cabinet sides](jt_cabinet_sides.png)

| | left minus right, rms 35 Hz to 8 kHz | worst |
|---|---|---|
| Jensen | 0.51 dB | 1.8 dB |
| Bludotone | 0.64 dB | 2.3 dB |

The worst values sit on the flanks of the narrowest notches (the Bludotone's at 115 Hz and 6.8 kHz), where a small
frequency shift is a large level change.

## Stereo spring tanks

Each side of the stereo amp has its own spring tank (`TwinSide`), fed by its own side of the chorus. With the chorus off
both sides would get the same signal, and two equal tanks would return the same reverb, so the springs' round trips are
3 % shorter on the left and 3 % longer on the right (`kTankSpread` in `TwinCircuit.h`); the high and low sections,
the decay and the diffuser stay as they are. `StereoTankExplore.cpp` renders the tails of both sides after a noise burst
at Reverb 10, once with equal tanks and once with the detuned ones; `stereo_tanks.py` (numpy only) prints and plots them:

![stereo tanks](jt_stereo_tanks.png)

| | correlation | mean coherence 40 to 500 Hz | 500 Hz to 2 kHz | 2 to 8 kHz |
|---|---|---|---|---|
| one tank twice | 1.00 | 1.00 | 1.00 | 1.00 |
| two detuned tanks | 0.02 | 0.13 | 0.12 | 0.08 |

The tail of each side keeps the level of the single tank within about 1 dB (left +0.6 dB, right -0.4 dB; 0.3 dB of
that is the cabinets). `Jaystwin_tests.cpp` of the example asserts the correlation below 0.3 and the level.

To rebuild the data: `dev-scripts/dev-explore.sh documentation/JaysTwin/StereoTankExplore.cpp --example jaystwin`
builds and runs it (give the output directory as the argument of the binary in `explore/`), then
`.venv/bin/python stereo_tanks.py generated --chart`.

## Stereo amp and delays

The preamp is mono: compressor, V2A, tone stack, volume and bright, V2B. The chorus after it gives the two sides
different signals. Each side has its own driver, spring tank, V4B, phase inverter and power tubes, cabinet and level
(`TwinSide`); the tremolo gain is shared and multiplies both. Both sides get the same signal while the chorus is
off and still differ by their cabinet variant and tank detune (the two sections above). After the chorus depth has
come back to 0 the two power stages still hold different histories and converge to within -74 dB in 3 to 4 s.

`SideVoicing::Matched` (the centre cabinet and an undetuned tank on both sides) reproduces the former mono amp sample
for sample; it was used to check the refactoring to two sides and by the tests that measure the single-tank levels.
The stereo amp costs about twice the CPU of the mono amp (9.1 % against 4.8 % of one core for a 2 s render with the
High reverb, -O2).

The stereo delay and the slap delay behind the speakers are library classes with their own folder of plots,
`../Delays/AnalogStereoDelay/README.md`. With both delays on they add about 0.1 % of one core.

## Files

| File | Purpose |
|---|---|
| `generate.sh`, `TremoloExplore.cpp`, `extract_reference.py` | tremolo model against the traced figure |
| `derive_tonestack.py` | coefficients of the loaded tone stack (sympy) |
| `fit_cabinet.py`, `fm3_target.py` | cabinet fit and its targets |
| `cabinet_sides.py` | left and right speaker against the fit |
| `StereoTankExplore.cpp`, `stereo_tanks.py` | tails and coherence of the two spring tanks |
| `fm3_jensen.csv`, `fm3_bludotone.csv`, `yatsc_bassman_5f6a.csv` | data the tests read |
| `tm_organic.png`, `jt_cabinets_fit.png`, `jt_cabinet_sides.png`, `jt_stereo_tanks.png` | committed plots |
