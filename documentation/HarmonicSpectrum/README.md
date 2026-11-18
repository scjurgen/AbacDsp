# HarmonicSpectrum verification plots

Checks `src/includes/Analysis/HarmonicSpectrum.h` directly, with no JUCE involved: the amplitude of a sine against its
position between two bins, the harmonics of a band-limited saw against 1/h over the pitch range, and which partials
count as inharmonic while one is swept between the harmonics, and the decimated analysis against its lowpass. The class
takes one Hann-windowed FFT of the last samples
and a known fundamental, and gives the amplitudes of the first harmonics and the strongest partials off the series.

## Quick start

`./generate.sh` runs the whole pipeline in one step: configures and builds `HarmonicSpectrumExplore` (behind
`EXPLORE_STUFF`, into a gitignored `build/` at the repo root), runs it, sets up a local `.venv` from `requirements.txt`,
and renders the four PNGs in this folder. The intermediate `PyConPlot.py` text goes into a gitignored `generated/`
subfolder. The program prints the figures quoted below.

## What the class does

The charts use an FFT of 4096 samples at 48 kHz (bins 11.7 Hz apart, 85 ms), 16 harmonics and 3 peaks. A peak is placed
with Grandke's three-bin estimator for the Hann window,

    delta = 2 (|X[k+1]| - |X[k-1]|) / (|X[k-1]| + 2 |X[k]| + |X[k+1]|)

and its amplitude is the peak bin divided by the Hann kernel at that offset, `sinc(delta) / (1 - delta^2)`. Both are
exact for a lone sinusoid up to the difference between the periodic window and its continuous kernel, which is O(1/N^2).
Harmonic h is the loudest peak within max(1.5 bins, f0 / 4) of h f0. A partial outside that distance from every
multiple of f0 is a candidate peak when it is the largest bin within two bins either side, which rejects the Hann side
lobes, and above both an absolute floor (1e-4) and 1 % of the largest bin.

## What the charts show

### Amplitude against the position between two bins (`hs_scalloping.png`)

![Amplitude of a sine against its offset from a bin](hs_scalloping.png)

A sine of amplitude 0.5 moved from half a bin below bin 100 to half a bin above, in 101 steps. The raw peak bin loses
up to 1.42 dB halfway between two bins (the scalloping loss of the Hann window, the theory curve). The log parabola, the
common alternative, overestimates by up to 0.32 dB there, and its frequency is off by up to 0.016 bins (bottom chart).
The class is within 0.0001 dB over the whole range, and a peak beside it at 1.73 f0 is placed within 0.0001 bins.

### Harmonics of a saw (`hs_saw.png`)

![Band-limited saw harmonics against 1/h](hs_saw.png)

A saw of amplitude 0.6 (harmonics 0.6 / h up to 0.45 of the sample rate) at f0 from 32.7 Hz (C1) to 1760 Hz. From
41.2 Hz up (3.5 bins per f0) every harmonic is within 0.06 dB of 1/h, from 110 Hz up within 0.002 dB. At 32.7 Hz (2.8
bins) the main lobes of neighbouring harmonics, four bins wide, overlap and the error reaches 0.53 dB. A shorter FFT
moves that limit up in proportion: at 2048 samples it is at about 82 Hz.

### Inharmonic partial swept between the harmonics (`hs_sweep.png`)

![Reported ratio of a swept partial](hs_sweep.png)

Harmonics 1 to 3 at 0.5, 0.25 and 0.17 with a partial of 0.3 swept from 1 to 3.5 f0 at f0 = 220 Hz. Within a quarter
of f0 of a harmonic the partial is taken as part of that harmonic (reported 0); elsewhere it is the first peak, its
ratio within 0.0002 of the truth. 253 of 501 positions are reported, half of the range, as the tolerance of f0 / 4
either side of each harmonic predicts.

### Decimated analysis (`hs_decimated.png`)

![Decimated by 4: saw harmonics and aliasing against the lowpass](hs_decimated.png)

With `decimation` n > 1 a 4th-order Butterworth lowpass (two biquads, Q 0.5412 and 1.3066) at 0.4 of the reduced rate
comes before keeping every n-th sample; harmonics above that cutoff read 0. The charts use n = 4 and an FFT of 512:
12 kHz, bins 23.4 Hz apart, 43 ms, the cutoff at 4.8 kHz, about 1/9 of the transform work of 4096 points at 48 kHz.
The theory is the bilinear transform of the Butterworth, prewarped at the cutoff as the biquads are designed:
`1 / sqrt(1 + (tan(pi f / fs) / tan(pi fc / fs))^8)`.

Top: a saw at 110, 220 and 440 Hz. Each harmonic reads 1/h times the lowpass, within 0.006 dB at 220 Hz and 0.001 dB at
440 Hz; up to 0.1 dB at 110 Hz, which is 4.7 bins, near the 3.5 bins below which the harmonics overlap (82 Hz here).
The lowpass costs a harmonic up to 3 dB just below the cutoff.

Bottom: a sine of 0.5 from 1 to 23 kHz, read at the frequency where it lands after the decimation (where that is
below the cutoff). It follows the lowpass to within 0.01 dB. The loudest alias, of a tone just above 6 kHz that lands
near the cutoff, is -15.7 dB; a tone above 9.6 kHz lands below 2.4 kHz at -25 dB or less.

## References

- T. Grandke, "Interpolation Algorithms for Discrete Fourier Transforms of Weighted Signals", IEEE Transactions on
  Instrumentation and Measurement 32(2), 1983, pp. 350-355, doi:10.1109/TIM.1983.4315077
- Hann window, its kernel and scalloping loss: <https://ccrma.stanford.edu/~jos/sasp/Hann_Hanning_Raised_Cosine.html>,
  <https://en.wikipedia.org/wiki/Window_function#Hann_and_Hamming_windows>

- Butterworth filter and the bilinear transform: <https://en.wikipedia.org/wiki/Butterworth_filter>,
  <https://en.wikipedia.org/wiki/Bilinear_transform>

The links are in `WEB-REFERENCES.md`.
