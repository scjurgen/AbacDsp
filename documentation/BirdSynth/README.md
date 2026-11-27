# BirdSynth

Reference material for the bird voice synthesizer: the offline Python renderer the
real-time port is checked against, and the workflow that tuned its presets against real
recordings.

- `python-reference/`: the `birdsynth` Python package (syrinx normal form, trachea, OEC,
  formants, EQ, beak, percussion, environment), its 11 presets, its pytest suite and
  its verification report, copied unchanged from nature-sounds commit 233c072. It is
  frozen: it is the reference, not a place for new features. The score format and the
  model are described in `python-reference/README.md`, the comparison with theory in
  `python-reference/docs/verification/README.md`.
- `reference-analysis/`: measuring reference recordings and renders (`birdref.py`) and
  the preset-against-recording report (`compare_reference.py`).
- `SyrinxCalibrate.cpp`, `generate-calibration.sh`: the calibration table of the C++
  syrinx, see [C++ syrinx](#c-syrinx).
- `SyrinxExplore.cpp`, `TractExplore.cpp`, `SourcesExplore.cpp`, `EngineExplore.cpp`,
  `generate.sh`: the verification charts of the C++ port and its comparison with the
  Python reference; data and WAVs go to `generated/` (gitignored).
- `fit_absorption.py`: the air absorption table of the example, see
  [C++ tract](#c-tract).
- `ReverbCalibrate.cpp`, `generate-reverb-calibration.sh`: the reverb energy table of the
  example, see [C++ engine](#c-engine).

## Setup

```sh
documentation/BirdSynth/python-reference/scripts/setup-venv.sh
```

creates `python-reference/.venv` (gitignored) with the pinned packages of
`requirements.txt` and `birdsynth` itself; both folders use this venv. From
`python-reference/`:

```sh
.venv/bin/python -m pytest -q
.venv/bin/ruff check --no-respect-gitignore src tests tools
.venv/bin/birdsynth render-presets -o out/presets --spectrograms
.venv/bin/python tools/make_verification.py
```

`--no-respect-gitignore` keeps ruff from walking into parent directories. The other
scripts of this folder are checked with the same rules (`ruff.toml` extends the
reference's `pyproject.toml`).

## C++ syrinx

The source of the real-time port lives in `src/includes/Generators/`:

- `SyrinxNormalForm.h`: the labial oscillator normal form (Gardner et al. 2001), the
  tonality and effort mapping and `measure()`, which finds the limit cycle at constant
  alpha and beta.
- `SyrinxCalibration_generated.h`: natural frequency, mean and amplitudes over 21
  tonalities x 16 efforts, written by `generate-calibration.sh` from `measure()`. The
  script compares it with the Python table (`compare_calibration.py`): all seven tables
  agree to the last of their 6 decimals.
- `SyrinxOscillator.h`: the generator, one or two coupled halves, pitch imposed by
  warping time, double state, RK4 with substeps, no allocation.

It follows the Python `sources/syrinx.py` step by step, with three differences that come
from running sample by sample instead of on a whole element:

- The roughness noise is scaled to unit RMS from the analytic variance of its
  Butterworth low-pass (Yule-Walker), not by measuring the noise of the element.
- The cutoffs of the roughness noise and of the DC block are set by the caller; Python
  derives them from the median and the minimum f0 of the element. `start()` sets the DC
  block to a quarter of the current f0.
- The DC block is the core first-order `OnePoleFilter` high-pass (matched-z pole), not a
  bilinear Butterworth; at a quarter of f0 the two differ by far less than the float
  resolution of the output.

`generate.sh` builds `SyrinxExplore`, renders the charts below and compares the C++
waveforms with the Python ones. All renders run at 192 kHz, the 4x oversampled rate the
voice runs at.

### Waveforms against the Python reference

At 1 kHz and effort 1, for both outputs and three tonalities, the C++ output differs
from the Python output by at most 2e-6 over 100 ms, which is the float resolution of the
output; f0 is the same to 0.01 Hz.

![C++ against Python](syrinx_python_compare.png)

### Limit cycle against effort

Peak-to-peak amplitude of x and natural frequency over effort, measured with `measure()`.
The two onsets are those of the theory (Mindlin and Laje 2005, ch. 3):

- Hopf side (tonality 0.75 and 1): the amplitude grows from zero (sound from effort 0.25
  to 0.26, below the nominal onset at 0.28 because the calibration counts a cycle only
  above 0.05 peak to peak) and the frequency starts at a finite value (0.094 and 0.123
  cycles per tau).
- Saddle-node side (tonality 0 to 0.5): the amplitude jumps to its full size at the
  onset (2.1, 1.8, 1.15 at effort 0.28) and the frequency starts at zero. The chart
  shows 0 up to effort 0.29 to 0.32, where the period is too long for `measure()` to see
  three periods in its window. f² / (effort - 0.28) stays at 0.0051 to 0.0056 for
  tonality 0 and 0.25 from effort 0.35 to 0.8, the square-root law of the saddle-node
  on the invariant circle (the period diverges like 1 / sqrt(alpha - alpha_c)). At
  tonality 0.5, near the switch between the two onsets, the law holds only close to the
  onset.

The spike at effort 0.05 for tonality 0.5 is not a limit cycle: alpha is almost 0 there,
the start x = 0.01 spirals slowly around the fixed point x = 0 and has not settled when
`measure()` looks. The Python reference shows the same; it is inaudible (the effort
level is 0 below 0.2) and the oscillator starts at the calibrated mean, not at 0.01.

![limit cycle](syrinx_bifurcation.png)

### Pitch

The time warp holds the requested pitch from 200 Hz to 16 kHz within -0.34 to +0.16
cents for both outputs and three tonalities (autocorrelation period, refined over 40
periods). The unit tests ask for 1 %, as the Python tests do.

![pitch error](syrinx_pitch.png)

### Glide and effort ramp

A glide from 300 Hz to 12 kHz in 3 s with 0.1 s fades, and an effort ramp from 0 to 1.5
at 1 kHz. Both behave as in Python and show two properties of the model, not of the port:

- On the saddle-node side (tonality 0.1) the harmonics reach Nyquist (96 kHz) from about
  3 kHz upward and fold back. The folded lines stay above 24 kHz, where the 4x
  decimation removes them; below 24 kHz they are 77 to 115 dB under the harmonics
  (measured at constant f0 from 1 to 12 kHz). The Hopf side (tonality 0.9) has few
  harmonics.
- The fade-out ends with a broadband click: the oscillation stops abruptly at the onset
  (effort 0.28), where the effort level, which fades from effort 0.75 down to 0.2, is
  still 0.016 (-36 dB re effort 1).

In the effort ramp the sound starts at 0.56 s (effort 0.28) with its harmonics at once,
as the saddle-node side (tonality 0.3) should.

![glide](syrinx_glide.png)

![effort ramp](syrinx_effort.png)

## C++ tract

The tract pieces of the example live in `examples/birdsynth/src/impl/`. Trachea, OEC,
formant bank and beak run at the internal 4x rate (192 kHz) on the sum of all sources of a
bird, as in Python; eq and air absorption run at the plugin's 48 kHz:

- `TracheaTube.h`: the lossy tube with the loss low-pass in the loop, its delay taken out
  of the delay line, a new length glides to its delay.
- `BirdTract.h`: `OecResonator` (normalized SVF band-pass), `FormantBank` (scipy's
  `iirpeak` design per formant), `BeakRadiator` (gape-dependent low-pass and radiation
  high-pass), and `BirdTract`, which chains them after the trachea.
- `BirdEqFilter.h`: the `tract.eq` curve as a minimum-phase FIR (cepstral design, 512
  taps at 48 kHz) instead of the Python zero-phase FFT filter.
- `BirdAirAbsorption.h`: one-pole low-pass and high shelf whose parameters come from a
  table fitted to ISO 9613-1 by `fit_absorption.py`, interpolated as the distance glides.

`generate.sh` builds `TractExplore`, which writes impulse responses with the crow-caw
bird; `compare_tract.py` compares them with the Python pieces, the eq with its curve and
the air absorption with ISO 9613-1.

- Trachea, OEC, formant bank, beak and the whole chain agree with Python to 0.00 dB from
  100 Hz to 20 kHz: the same filters with the same coefficients (the SVF of the core is
  the same topology as the Python one).
- The eq FIR stays within 0.11 dB of the crow's curve from 200 Hz to 20 kHz. Its phase
  differs: minimum phase instead of zero phase, so the eq rings after a transient instead
  of before and after it.
- The air absorption is an approximation fitted from 500 Hz to 20 kHz at 48 kHz: within
  0.35 dB of ISO 9613-1 up to 100 m and 3.3 dB at 200 m. Where ISO attenuates by more
  than 40 dB the filter is only asked for at least 40 dB, which is why its top end stays
  near -40 dB at 200 m.

![tract against Python](tract_compare.png)

## C++ sources and percussion

What feeds the tract, also in `examples/birdsynth/src/impl/`, all at the internal 4x rate:

- `BirdSources.h`: `SyllableSource` (syrinx with one or two halves, curves, fm and am,
  turbulence, and the OEC and gape tracks), `NoiseSource` (hiss, breath, turbulent),
  `SourceBank` (up to four elements at once, the oldest stolen with a 3 ms fade, the
  newest writing the tracks) and `ControlTracks` (gaps and smoothing of the tracks).
- `BirdNoise.h`: band-limited noise at unit RMS.
- `BeakPercussion.h`: beak hits as decaying modes plus a contact burst, train timing,
  pouch resonance, three percussion events at once.
- `BirdEventQueue.h`: the elements scheduled by start sample.

Where the Python reference looks at the whole element, the port decides when the element
starts or follows causally:

- The roughness cutoff and the DC block use the median and minimum f0 of the element,
  taken from 257 points of its curves when it starts.
- The turbulence follows the voiced signal relative to its peak. Python measures the peak
  of the whole element; the port estimates it from the effort curve and a table of the
  syrinx output peak over tonality, measured when the bank is built.
- Band-limited noise is scaled to unit RMS from the energy of its filter's impulse
  response, not from the noise of the element. The band-pass is a second-order high-pass
  times a low-pass instead of a fourth-order Butterworth band-pass: same skirts, slightly
  different corners.
- Beak hits are normalized to their own peak by rendering each one into a buffer when it
  starts.
- The OEC and gape tracks hold the last OEC value in gaps (Python interpolates to the next
  element) and are smoothed by two cascaded one-poles instead of one run forward and
  backward: the same magnitude, a lag of about twice the time constant.
- As in Python, a syllable's `gain_db` counts twice, as the element gain and as the
  default gain of each half.

`generate.sh` builds `SourcesExplore`; `compare_sources.py` renders the same elements in
Python. Syllables without turbulence and roughness are deterministic and compared sample by
sample: the crow caw within 1.1e-4 of its peak 0.57, a syllable with am within 3e-5, and
one with two halves, fm and a -4 dB half within 6.5e-4 of its peak 1.1 (curves evaluated
in float); the OEC and gape tracks agree to 1e-6. Noisy elements are compared by their mean
spectrum over 20 renders (200 for the single clap, which varies a lot from hit to hit): the
noisy caw, the two halves with turbulence, the stork clatter with pouch and the clap
within 0.7 to 0.9 dB, the hiss within 1.7 dB (the band-pass approximation).

![sources against Python](sources_waveforms.png)

![noisy sources and percussion against Python](sources_spectra.png)

## C++ engine

`BirdEngine.h` plays one bird at the plugin's 48 kHz, sample-accurate and without
allocation in `processBlock()`:

- Two `UpDownSampler`s at 4x run on silence: one around the sources, control tracks and
  tract, one around the percussion. They have the same latency, so the eq (48 kHz) acts on
  the tract only and the percussion still lines up with it, as in Python.
- After them: DC high-pass (min(20 Hz, 0.3 base frequency)), the bird's trim instead of
  the Python normalization, air absorption, constant-power pan and the reverb send, mixed
  as (1 - mix) dry plus mix wet as in Python at 10 m; nearer or farther, the dry share
  scales with 10 m / distance at constant power.
- `BirdEnvironment.h`: open, forest, reed bed and cave as a 32-line `FdnTankGlide` with 16
  damped lines and slight modulation (about 2 cents), set from decay (the Python mid-band
  RT60), damping (the faster high band) and room size, each scaled by the Size, Decay and
  Tone dials. The wet gain is calibrated to unit impulse-response energy at 1x as the
  Python impulse response is; other Size and Decay settings are compensated by a measured
  table (`BirdReverbCalibration_generated.h`, within 0.6 dB in the tests at the dial
  ends). It sounds different from the Python convolution; the golden comparison will
  compare RT60 and band energy only.
- Events carry absolute output samples and start at four times that sample internally. A
  new bird (prepared off the audio thread with its eq) takes effect when the next element
  is due or the bird is silent.

`generate.sh` exports the expanded timeline of the crow-caw preset from Python
(`compare_engine.py export`), plays it through the engine (`EngineExplore.cpp`, with the
crow from `CrowPreset.h`) and compares the renders after aligning them:

- latency 140 samples (2.9 ms), onsets within 2.5 ms, durations equal;
- mean spectrum of the caws within 3.2 dB from 500 Hz to 10 kHz;
- median f0 per caw within 28 cents. The roughness makes the pitch wander randomly, and
  Python differs from itself by up to 23 cents with other seeds, so this is the spread of
  the model, not a difference of the port.

The same program measures the load: four overlapping caws, a clatter every second, a hiss,
forest reverb and 40 m distance take 10.8 % of one core at 48 kHz.

![crow-caw through the engine against Python](engine_crow.png)

## Scripts and presets

The example is driven by Lua scripts (API in `examples/birdsynth/README.md`, section
Scripting). `json_to_lua.py` converts the JSON presets into
`examples/birdsynth/base-scripts/<preset>.lua`: `DefineBird` from the score's bird and units,
one definition per distinct element after resolving the library references, and the sequence
as `birdtalk` items. `birdtalk.lua` expands a sequence with the rules of `compose._expand`;
for an unrandomized timeline the onsets, pitch, effort and gain of every element equal the
Python expansion (`BirdTalk_tests.cpp`).

`render_presets.py` (python-reference venv) renders every preset with Python and with
`BirdRenderCli` at 48 kHz, same seed, environment, length and peak normalization, into
`generated/presets/`. The random streams differ (numpy against xoshiro256** and Lua's own),
so the renders are compared by ear and by statistics: the energy envelopes in 10 ms frames
correlate from 0.76 (stork-clatter, random hit times) to 1.00, the first frame above -30 dB
comes within 10 ms (40 ms for the slow onset of giant-3m), and the share of frames above
-30 dB differs by at most 0.01.

## Reference analysis

Recordings are not part of the repository and never become part of it: no recordings,
decoded audio or excerpts are committed. They are named by German species name (e.g.
`rabenkrahe.mp3`) and are always passed with `--reference-dir DIR`. Decoded copies go to
`reference-analysis/cache/`, plots and renders to `reference-analysis/out/`; both are
gitignored. Decoding needs `sox` (or `ffmpeg`).

`refdata.py` holds which recording belongs to which preset and, where known, the sections
confirmed by ear (one bird, no overlapping calls), the single calls in them, the f0 search
range and the EQ grid. So far only the crow has confirmed sections.

Run with `python-reference/.venv/bin/python reference-analysis/birdref.py <command>`:

| command | what it does |
|---|---|
| `ranges` | lists presets, recordings and confirmed sections |
| `decode` | decodes the recordings into `cache/` (48 kHz mono, peak -1 dBFS) |
| `segment` | finds calls in the confirmed sections, prints them as a `calls=` tuple, spectrogram with the calls marked |
| `spectrum` | mean spectrum of the active frames of the calls, reference against renders, with the periodicity; `--peaks N` prints the N highest reference peaks relative to the bird's base frequency (formant candidates) |
| `body` | low end (200-800 Hz against 1-3.2 kHz) and the fill between the harmonics relative to the harmonic peaks |
| `periodicity` | median autocorrelation peak in the f0 lag range (1: periodic, 0: noise) |
| `pitch` | f0 contour per call, median f0, wander (spread around a 100 ms moving average) and frame-to-frame jitter in cents |
| `eq` | the EQ curve: reference mean spectrum minus that of a render without `tract.eq`, smoothed, sampled on the grid, 0 dB at the first point; prints the `eq` points relative to the base frequency |

Every command except `ranges` and `decode` takes `--preset` (default `crow-caw`); the
measuring commands take synthetic WAVs as arguments and `--render` for a fresh render of
the preset. The reference side always uses the confirmed calls; synthetic WAVs are
segmented automatically.

`compare_reference.py --reference-dir DIR` renders every preset that has a recording
and writes side-by-side spectrograms and a feature table (element length, onset interval,
peak frequency, 5-95 % band, flatness) to `out/compare/`. Without confirmed sections it
uses the loudest 10 s, which in flock recordings catches overlapping calls of several
birds; `--range PRESET=T0-T1,...` points it at sections found by ear.

Self-check, done with a stand-in recording made of 12 crow-caw renders at the confirmed
onsets: `segment` finds the 12 calls within 10 ms of the onsets, and `eq` gives back the
preset's own EQ curve within about 1 dB.

### Adding a species

1. Put the recording into the reference directory, add the preset with its file stem to
   `REFERENCES` in `refdata.py`.
2. Listen and note sections with single calls of one bird; add them as `ranges`. Run
   `segment`, check the marked calls in the spectrogram, copy the printed `calls`.
3. Set `f0_hz` around the fundamental and compare reference and render with `spectrum`,
   `body`, `periodicity` and `pitch`.
4. Place formants at the reference peaks (`spectrum --peaks`), then measure the remaining
   difference with `eq` on a grid chosen for the species (`eq_points_hz`).
5. Listen to the result; the measures do not decide alone.

## How the crow was derived

The `crow-caw` preset (500 g bird, base frequency 1104 Hz) was tuned against a carrion
crow recording (`rabenkrahe`).

- Recording window: the first comparison used the loudest 10 s of the recording, which
  is a flock and contained overlapping calls of several birds. Of the sections then
  checked by ear, four (a, b, c and e) hold single calls of one bird: 3.3-4.7 s,
  6.6-7.4 s, 8.9-12.1 s and 24.3-28.3 s, with 12 calls between 0.38 and 0.50 s. All later
  measurements use only these calls.
- Formants: a least-squares fit of a six-resonance bank to the difference between the
  reference and a render without formants did not give a usable result. The formants
  were placed at peaks of the reference mean spectrum instead: 662, 1300, 1900, 2850,
  5900 and 7200 Hz (0.6 to 6.523 times the base frequency, see the preset for Q and
  gain).
- Roughness: the bandwidth of the roughness noise was raised from the default 0.5 f0
  (slow pitch wander) to 3 f0 (cycle-to-cycle irregularity) at roughness 0.06. Its
  measures are the pitch wander and jitter (`pitch`) and the fill between the harmonics
  (`body`).
- EQ: the remaining difference, measured as the difference of the mean spectra
  (`birdref.py eq`), on a grid from 2.8 to 10 kHz. It carries the steep valley of the
  crow calls (from 0 dB at 2.8 kHz down to -14 dB at 3.5 kHz, back to -2 dB at 6 kHz)
  and the slope above 6 kHz (-13 dB at 9 to 10 kHz).

## References

- Boersma, P. (1993). Accurate short-term analysis of the fundamental frequency and the
  harmonics-to-noise ratio of a sampled sound. IFA Proceedings 17, 97-110 (periodicity
  and pitch tracking with the window's autocorrelation removed).
- Gardner, T., Cecchi, G., Magnasco, M., Laje, R., Mindlin, G. B. (2001). Simple motor
  gestures for birdsongs. Phys. Rev. Lett. 87, 208101,
  https://doi.org/10.1103/PhysRevLett.87.208101 (the normal form).
- Mindlin, G. B., Laje, R. (2005). The Physics of Birdsong. Springer (Hopf and
  saddle-node onsets).
- Suthers, R. A. (1990). Contributions to birdsong from the left and right sides of the
  intact syrinx. Nature 347, 473-477 (two independent halves).
- Yule-Walker equations of an autoregressive process (variance of the roughness noise):
  https://en.wikipedia.org/wiki/Autoregressive_model#Yule%E2%80%93Walker_equations
- ISO 9613-1:1993, Acoustics: Attenuation of sound during propagation outdoors, Part 1
  (air absorption).
- Oppenheim, A. V., Schafer, R. W. (2010). Discrete-Time Signal Processing, 3rd ed.,
  Pearson, section 13.9 (cepstrum and minimum phase; the eq FIR).
- The other model references are listed in `python-reference/README.md`.
