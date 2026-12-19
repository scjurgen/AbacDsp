# PitchShifter (staging)

A two-voice phase vocoder pitch shifter for guitar (time stretch by phase accumulation, overlap-add, resample back to the
block size) built on pffft, plus its verification and a comparison with `Spectral/PhaseVocoderPitcher.h`. The code lives
here until it matches the AbacDsp standards; then it moves to `src/includes/Spectral/` and the tests to `test/`.

Based on Flanagan and Golden 1966, Dolson 1986, Laroche and Dolson 1999, Puckette 1995, Zoelzer DAFX. The
target is a guitar, so nothing below 50 to 60 Hz matters: DC and Nyquist bins are discarded.

## Quick start

`./generate.sh` builds `PitchShifterExplore` and `PhaseVocoderPitcherAnalysis` (behind `EXPLORE_STUFF`, into the
gitignored `build/`), runs them, sets up a local `.venv` and renders the PNGs in this folder. Plot data goes to
`generated/`, listening files to `audio/` (gitignored). Guitar recordings from `guitar-samples/` are processed when present.

    build/documentation/PitchShifter/PitchShifterTests    # GoogleTest, prints pitch error / SNR / level per case
    build/documentation/PitchShifter/PitchShifterBench    # cost per block, float and double

## Files

| File | Purpose |
|---|---|
| `PitchShifterClasses.h` | `PSAnalysis<T>`, `PSSynthesis<T>` (float or double, one analysis feeds any number of syntheses) |
| `KhansVoice.h`, `GainClass.h` | two voices with a gain ramp per block, `Quality` levels |
| `PitchShifterMeasure.h` | test signals (sine, saw, square) and the measurements shared by tests and plots |
| `PitchShifterTests.cpp`, `PitchShifterBench.cpp`, `PitchShifterExplore.cpp` | verification, cost, plots and audio |
| `PhaseVocoderPitcherAnalysis.cpp`, `LibraryPitcher.*` | measures the library class with the same metrics |
| `PitchShifterCompare.cpp`, `NewPitcher.*` | the old library class against `PhaseVocoderPitchShifter` |

## How it works

Per block of `hop` samples the analysis takes a Hann-windowed FFT of the last `N = hop * frames` samples, finds the
spectral peaks once for all voices and derives phase advance and true frequency at the peaks only. Every bin of a peak's
region (the bins nearer to it than to the next peak) keeps its analysis phase relation to the peak (identity phase
locking, Laroche and Dolson 1999), so a voice turns the whole region by one angle: one cosine and sine per peak and one
complex multiplication per bin.

A voice places its frames `hop * 2^(s/12)` apart, inverse transforms, overlap-adds and reads the result back at a ratio
of `2^(s/12)`. Frames start on whole samples: the distance is rounded, the remainder is carried over, and the read-back
starts at the matching fractional position. The phase advances by the distance to the frame before. Shifting up, the
bins that would land above Nyquist are left out, so they cannot fold back. `process()` does not allocate.

In `float` the trigonometry is the polynomials of `src/includes/Numbers/FastTrig.h` (Abramowitz and Stegun), `double` uses `std::`. The test
`SameOutputAsTheMethodWrittenOutBinByBin` holds the output against the method written out bin by bin while the shift
changes: below -230 dB in `double`, and -68 to -108 dB in `float`, where rounding accumulates differently.

Quality levels, `frames` for block 64 / 128 / 256: low 12 / 6 / 3, mid 16 / 8 / 4, high 20 / 10 / 5. The FFT is 768,
1024 and 1280 samples, at 48 kHz bins of 62.5, 46.9 and 37.5 Hz.

## What the charts show

### Sine (`ps_spectrum_sine.png`)

![Sine shifted +7](ps_spectrum_sine.png)

110 Hz shifted +7 semitones (164.8 Hz), one line at every level. The spurious lines are at most -55 dB for low,
-62 dB for mid and -65 dB for high.

### Saw (`ps_spectrum_saw.png`, `ps_spectrum_e2.png`)

![Saw 110 Hz shifted +7](ps_spectrum_saw.png)

A saw at 110 Hz (harmonics to 8 kHz) against an ideal saw at the shifted pitch. High follows the ideal harmonics
closely; mid is clean from 1 kHz up but smeared below; low fills the gaps between the harmonics with noise at -40 dB.
The harmonics of the input are 1.8 (low), 2.3 (mid) and 2.9 (high) bins apart and the Hann main lobe is four bins wide.
E2 (82.4 Hz, `ps_spectrum_e2.png`) is worse at every level, as it must be.

### Resolution (`ps_resolution.png`)

![SNR against fundamental](ps_resolution.png)

Harmonic SNR (power within 3 bins of a harmonic against the rest) of a saw shifted +7 against its fundamental. It
climbs where the harmonics are about 3 bins apart (vertical lines: 188, 141 and 113 Hz) and stays around 40 dB and
more from 150 Hz (high), 190 Hz (mid) and 250 Hz (low). At 80 Hz and below it is 6 dB at most (the harmonics are not
resolved).

### Shift sweep (`ps_sweep.png`)

![Sweep over the shift](ps_sweep.png)

Over -24 to +12 semitones a sine at 110 Hz comes out with 40 to 58 dB at every level. Above +12 it falls, to 24 dB
(high), 12 dB (mid) and 6 dB (low) at +24. Saw 110 Hz: high 30 to 49 dB up to +20 and 24 dB at +24, mid 6 to 24 dB,
low -1 to 23 dB; at 0 semitones all three are 43 dB (the frames are the input). The level against the input is within
0.2 dB, except for a sine above +17 at low (+1.0 dB at +24) and mid (+0.2 dB). The pitch error (bottom right) is below
0.01 cent for block 64, 128 and 256; the test requires 0.1 cent in steps of 0.175 semitones.

While the shift sweeps an octave up and down twice a second, a 2 kHz sine stays within -0.3 and +0.2 dB without clicks.

### Cost

Median time per block (one analysis, two voices, Apple silicon with NEON), about the same for 64, 128 and 256:

| | low | mid | high |
|---|---|---|---|
| float | 4 us | 5 us | 6 us |
| double | 7 us | 11 us | 13 us |

At block 64 (1333 us) that is below 1 %.

## PhaseVocoderPitcher.h

The library class (FFT 4096, hop 512, peaks moved with their regions by whole bins) measured with the same signals,
behind `LibraryPitcher` because its global-namespace `pffft.h` use cannot share a translation unit with `pffft.hpp`.

### Quality

Harmonic SNR over the shifts -12 to +12 (dB):

| | sine 110 | saw 110 | saw 220 |
|---|---|---|---|
| PhaseVocoderPitcher | 42 to 57 | 43 to 50 | 43 to 48 |
| KhansVoice high | 42 to 57 | 31 to 48 | 41 to 48 |

![Library class, shift sweep](pvp_shift.png)

The level of a sine is within 1.7 dB of the input. Over 90 s of run time the SNR stays at 42 dB (sine 220 Hz, +7).

### Processing spikes

The frame is not 4096 samples apart: an FFT of 4096 is computed every 512 samples inside `step()`, in one call. A call
that does not reach the hop costs 0.1 us, the call that does costs about 170 to 220 us (a 4096 FFT pair and the per-bin
work for 2049 bins).

![Time per call, block 64](pvp_timing.png)

| block | median | mean | max | budget | max / budget |
|---|---|---|---|---|---|
| 64 | 0.12 us | 11.5 us | 174 us | 1333 us | 13 % |
| 128 | 0.25 us | 23.6 us | 194 us | 2667 us | 7.3 % |
| 256 | 77 us | 48 us | 221 us | 5333 us | 4.1 % |

At block 64 the mean is about twice the cost of two KhansVoice voices at high (6 us) and the peak is 15 times the mean.
On a CPU five times slower the spike would be 65 % of a 64-sample block. The latency is 4096 samples (85 ms), against
`N - hop` (1152 samples, 24 ms at high) here.

## Open points before the move to `src/includes/`

- Standards: the headers are C++17 with `std::vector`; AbacDsp wants C++20 concepts instead of `static_assert`, `std::span`,
  block sizes as template parameters, no allocation after construction (`setQuality()` reallocates), `const` locals.
- `pffft.hpp` and `pffft.h` cannot be used together in one translation unit (the library class needs the latter).
- Large upward shifts with few frames: at +24 the frames are `4 * hop` apart, which leaves little or no overlap. Sine
  440 Hz at +24, block 64 / 128 / 256: high 45 / 24 / 3 dB, mid 45 / 13 / 0 dB, low 45 / 5 / -2 dB, and the level rises
  by up to 4 dB.
- Rounding the frame distance to whole samples modulates the overlap-add slightly, which adds to the spurious lines
  of a shifted sine.
- Low notes need the high level or a longer FFT: about 3 bins per harmonic spacing, E2 needs an FFT of 1750.

## Listening files (`audio/`)

Mono 24 bit 48 kHz, `_in` is the source, `_p7` and `_m5` are voice 1 (+7) and voice 2 (-5) of the same run for `low`,
`mid` and `high`: `saw110_*`, `saw82_*` (3 s), and the guitar scale and the bends from `guitar-samples/`. `_sweep` is
voice 1 sweeping an octave up and down once every two seconds. The levels
were checked (RMS within 0.1 dB of the source), the sound was not.

## References

- J. L. Flanagan, R. M. Golden, "Phase Vocoder", Bell System Technical Journal 45(9), 1966, doi:10.1002/j.1538-7305.1966.tb01706.x
- M. Dolson, "The phase vocoder: A tutorial", Computer Music Journal 10(4), 1986, doi:10.2307/3680093
- J. Laroche, M. Dolson, "Improved phase vocoder time-scale modification of audio", IEEE Trans. Speech and Audio
  Processing 7(3), 1999, doi:10.1109/89.759041
- J. Laroche, M. Dolson, "New phase-vocoder techniques for pitch-shifting, harmonizing and other exotic effects",
  IEEE WASPAA 1999, doi:10.1109/ASPAA.1999.810857
- S. Bernsee, "Pitch Shifting Using The Fourier Transform", <https://www.dspdimension.com> (the source of the
  frequency estimate used by the library class)
- M. Abramowitz, I. A. Stegun, "Handbook of Mathematical Functions", 1964, 4.3.97, 4.3.99, 4.4.49,
  <https://en.wikipedia.org/wiki/Abramowitz_and_Stegun>
- pffft: <https://bitbucket.org/jpommier/pffft>
- Hann window: <https://ccrma.stanford.edu/~jos/sasp/Hann_Hanning_Raised_Cosine.html>
