# Offline spectrogram verification plots

Checks `src/includes/Analysis/OfflineStft.h`, `FrequencyScale.h` and `WaveformOverview.h` directly, with no JUCE
involved. Together they are the data behind a picture of a whole recording: the levels of its spectrum over time, the
frequency axis to draw them on, and the waveform below them.

## Quick start

`./generate.sh` runs the whole pipeline in one step: configures and builds `OfflineSpectrogramExplore` (behind
`EXPLORE_STUFF`, into a gitignored `build/` at the repo root), runs it, sets up a local `.venv` from
`requirements.txt`, and renders the four PNGs in this folder. The intermediate `PyConPlot.py` text goes into a
gitignored `generated/` subfolder. The program prints the figures quoted below.

## What the classes do

`OfflineStft` splits the signal into a chosen number of columns. It transforms Hann-windowed frames a quarter window
apart, and a column keeps the maximum per bin of the frames centred inside it. Frame i is centred on sample i times the
hop and reads zero outside the signal. The level is in dB re a full-scale sine centred on a bin.

`FrequencyScale` maps 0..1 to a frequency range and back: linear, logarithmic, or mel with
2595 log<sub>10</sub>(1 + f / 700).

`waveformOverview()` gives the minimum and maximum of each column, with the column borders of `columnStart()`.

## What the charts show

### Level of a tone between two bins (`os_scalloping.png`)

![Loudest bin against the offset of a sine from a bin](os_scalloping.png)

A full-scale sine from bin 40 to bin 41 for windows of 256, 4096 and 16384. The reference is the scalloping of the Hann
window, sinc(d) / (1 - d<sup>2</sup>) with d the distance to the nearest bin in bins: 0 dB on a bin, -1.42 dB halfway.
The largest deviation is 0.034 dB, at a window of 256: the window of `FftMisc.h` is symmetric, so its mean is
(N - 1) / (2 N) instead of 1/2.

### Level of a click against its position (`os_click.png`)

![Loudest bin of a click against its shift](os_click.png)

A single sample of 1, shifted across half a window of 4096. A frame reads it as 4 w(n) / N, w at its place n in the
frame, and the column keeps the largest of the frames. The measurement matches this to 0.000 dB. With a hop of a quarter
window the level of a click varies by 1.4 dB with its position, and it is never lost.

### Frequency axes (`os_scales.png`)

![Position on the axis against frequency for the three scales](os_scales.png)

The position of 20 Hz to 24 kHz on the three axes. The logarithmic one is a straight line over log frequency, the mel
one is close to linear below 700 Hz and close to logarithmic above. `hzAt(positionOf(f))` gives f back with a relative
error of 2e-6 at most.

### Waveform of a decaying sine (`os_waveform.png`)

![Column extremes of a decaying sine against its envelope](os_waveform.png)

Two seconds of a 440 Hz sine with a time constant of 0.6 s in 200 columns. A column is 10 ms, 4.4 periods, so its
extremes are on the envelope: the largest distance of a maximum from the envelope at the start of its column is 0.0033.

## Cost

Ten minutes of audio at 48 kHz into 4096 columns on an Apple Silicon machine, one thread, release build, with the size
of the result when all columns are kept:

| window | time | result |
|---:|---:|---:|
| 256 | 0.70 s | 2 MiB |
| 4096 | 0.89 s | 32 MiB |
| 16384 | 0.99 s | 128 MiB |

## References

- Short-time Fourier transform: <https://ccrma.stanford.edu/~jos/sasp/Short_Time_Fourier_Transform.html>
- Hann window: <https://ccrma.stanford.edu/~jos/sasp/Hann_Hanning_Raised_Cosine.html>
- Scalloping loss: F. J. Harris, "On the Use of Windows for Harmonic Analysis with the Discrete Fourier Transform",
  Proc. IEEE 66(1), 1978, doi:10.1109/PROC.1978.10837
- Mel scale: <https://en.wikipedia.org/wiki/Mel_scale>

All are in `WEB-REFERENCES.md`.
