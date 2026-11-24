# TunedComb verification plots

Checks `AbacDsp::TunedComb` (`src/includes/Filters/TunedComb.h`) against its
contract: the fundamental lies on the set pitch, the fundamental decays in the
set T60, the negative mode keeps only the odd harmonics, and the output gain
follows its formula. `CombResonator` (`src/includes/Filters/CombResonator.h`)
is measured next to it on the same notes. All numbers below are from the
summary that `TunedCombExplore` prints (48 kHz).

`tc_response.png`, `tc_tuning.png`, `tc_decay.png` and `tc_gain.png` are
checked in; `./generate.sh` rebuilds them (it builds `TunedCombExplore` behind
`EXPLORE_STUFF` into the gitignored `build/`, writes the text data and
`summary.txt` to the gitignored `generated/`, and renders with
`Plot/PyConPlot.py` in a local `.venv`).

## The loop

    v[n] = x[n] ± g L(A(v[n - M])),  y[n] = s v[n]

- M is a whole number of samples, A a first-order allpass
  (η + z⁻¹) / (1 + η z⁻¹) that adds the fraction δ ∈ [0.5, 1.5), η = (1 - δ) / (1 + δ).
  An allpass loses nothing, so the decay does not depend on the fraction (a
  linear interpolator would damp the loop more at a fraction of 0.5).
- L = (1 - p) / (1 - p z⁻¹) damps the higher harmonics, as in Karplus-Strong.
- Tuning: M + the phase delay of A + the phase delay of L, all at the pitch f,
  equal the loop length: fs / f, or fs / (2 f) in negative mode. The allpass
  fraction starts from the first-order guess and gets two corrections from its
  exact phase delay at f. The phase delay of L is the part that a plain
  Karplus-Strong loop leaves uncompensated; it makes the comb flat, more so
  at high pitches.
- Damping: p is chosen so that |L(f)| = c = 0.999 at every pitch, the smaller
  root of (1 - c²) p² - 2 (1 - c² cos ω) p + (1 - c²) = 0, capped at 0.5. A
  fixed pole would make the high pitches die fast regardless of the set T60,
  because g must stay below 1. The price: high pitches keep more of their
  harmonics and ring brighter.
- Decay: one round trip lasts 1/f (negative: 1/(2f)) seconds and loses its share
  of 60 dB, so g |L(f)| = 10^(-3 / (f T60)) (negative: 10^(-3 / (2 f T60))).
  g is capped at 0.9995, which sets the longest T60:
  -3 / (f log10(0.9995 c)), halved in negative mode.
- Output gain: s = sqrt((1 - g) sqrt(1 - g²)), halfway in dB between keeping
  the peaks of an undamped comb at 0 dB (1 - g) and keeping white-noise power
  (sqrt(1 - g²)).

## Negative mode

A negative loop gain puts the peaks where the loop phase is π: at f, 3f, 5f, ...
for a loop of half a period, with dips at 0, 2f, 4f. That is the
quarter-wave resonator of acoustics (a pipe closed at one end, the clarinet
bore): hollow, odd harmonics only, at the same pitch as the positive mode. It
also has no peak at DC, where the positive comb has one.

`CombResonator` keeps the loop length and flips only the sign, so its negative
mode sounds an octave below the set frequency.

## What the plots show

![Response, positive and negative](tc_response.png)

220 Hz, T60 0.3 s. Positive: peaks on every harmonic and at DC. Negative:
peaks on the odd harmonics, dips on the even ones and at DC; 2f lies 31.6 dB
below f. The peaks fall with frequency by the damping of L.

![Tuning of the fundamental, C1 to C8](tc_tuning.png)

The fundamental against the set pitch, every semitone from C1 to C8. TunedComb
(from its `response()`, which the unit tests check against the audio within
0.02 dB): largest error 0.096 cent in positive mode, 0.071 cent in negative
mode. The spikes near the top are where the loop is only a few samples long
and the slope of |L| pulls the peak slightly off the zero of the loop phase. `CombResonator` (measured on
its audio with a sine search, T60 about 0.5 s): -3.96 cent at A4, -9.38 cent
at C6, -34.63 cent at C8, the uncompensated delay of its damping filter and
its linear interpolation.

![Decay](tc_decay.png)

Top: the T60 of the fundamental, measured on the free decay after a sine at
the pitch, every third semitone. For set values of 0.5 s and 2 s in both
modes the largest error is 0.74 %. Where the set value is above the longest
decay, the comb rings for the longest decay instead (2 s in negative mode
above about 1 kHz, in positive mode above about 2 kHz). `CombResonator` set to
0.5 s: its decay value is a time constant of the loop gain (60 dB is 6.9 time
constants), shortened by its fixed damping and its interpolation, so the
measured T60 is 3.74 times the set value at A4 and falls steeply above 1 kHz.

Bottom: the longest T60 (loop gain at its cap) and the damping pole. The pole
stays at its cap of 0.5 up to 233.1 Hz and is 0.298 at A4. The longest T60 at
C8 is 1.10 s in positive mode and 0.55 s in negative mode.

![Output gain](tc_gain.png)

220 Hz, the loop gain g on a -log10(1 - g) axis (1 is g = 0.9, 3 is
g = 0.999). At g = 0.98 the fundamental is +9.63 dB and white noise -19.68 dB.
The peak flattens out near the cap, where |L| = 0.999 starts to count against
1 - g. White noise stays within a few dB of a peak-normalised undamped comb
(green), below it at high g by the damping.

## References

- J. O. Smith, Physical Audio Signal Processing: [Feedback comb filters](https://ccrma.stanford.edu/~jos/pasp/Feedback_Comb_Filters.html),
  [First-order allpass interpolation](https://ccrma.stanford.edu/~jos/pasp/First_Order_Allpass_Interpolation.html),
  [Karplus-Strong algorithm](https://ccrma.stanford.edu/~jos/pasp/Karplus_Strong_Algorithm.html).
