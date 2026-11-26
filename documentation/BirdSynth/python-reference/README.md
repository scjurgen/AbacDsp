# birdsynth

Offline synthesis of bird vocalizations and beak sounds. A JSON score describes
the bird (mainly its body mass) and what it sings; birdsynth renders a WAV file.

The sound engine is phenomenological but built from published physical models:
a nonlinear syrinx oscillator, a tube model of the trachea, a resonating throat
cavity and a gape dependent beak. Every size dependent quantity comes from
body mass through allometric laws that can be bent on purpose: a 0.5 g bird
sings very high and fast, a 400 kg bird slow and deep, with the same score.

## Setup

```sh
scripts/setup-venv.sh          # creates .venv, installs requirements and birdsynth
source .venv/bin/activate
```

numba is optional but strongly recommended (the oscillator and filters run
50 to 200 times slower in plain Python).

## Usage

```sh
birdsynth presets                                # list bundled presets
birdsynth render nightingale                     # -> out/nightingale.wav
birdsynth render my-song.json -o song.wav -v --spectrogram song.png
birdsynth render dove-coo --mass-kg 0.005        # the same coo from a 5 g bird
birdsynth render-presets -o out/presets --spectrograms
birdsynth spectrogram song.wav
```

From Python:

```python
import birdsynth

result = birdsynth.render(score_dict)              # result.audio, result.sample_rate
birdsynth.render_file("song.json", "song.wav")
```

## How it works

```
score -> timeline (repeat, group, refs, jitter, variation)
      -> per element at 4x oversampling:
           syrinx (1 or 2 voices) + turbulence | hiss / breath noise | beak percussion
      -> trachea -> throat cavity (OEC) -> beak          (percussion bypasses the tract)
      -> downsample -> environment (distance, air absorption, reverb, pan) -> normalize
```

- Syrinx: the labial oscillator normal form of Gardner, Cecchi, Magnasco,
  Laje and Mindlin (2001). `tonality` moves the labial tension between the Hopf
  regime (pure whistles) and the saddle-node regime (pulsed, harmonic-rich).
  `effort` moves the air sac pressure across the onset threshold, so onsets
  and the growth of the oscillation come from the dynamics. Pitch is imposed
  exactly by warping the oscillator's time with a calibration table
  (`sources/syrinx_calibration.json`, regenerate with
  `python -m birdsynth.sources.syrinx --calibrate`). Two voices model the two
  halves of the syrinx; `roughness` (pressure noise) and `coupling` produce
  irregular and chaotic calls. `source` selects what is radiated: the labial
  position (default, smooth) or the labial velocity (6 dB per octave
  brighter, sharp pulses), which harsh calls of larger birds need.
  `roughness_bandwidth` sets the bandwidth of the roughness noise relative to
  f0: about 0.5 (default) gives slow pitch wander, 2 and more gives
  cycle-to-cycle irregularity (rasp, a "full" voice).
- Tonal source (`model: "tonal"`): band-limited additive synthesis with
  per-sample phase integration, for when the oscillator is not wanted.
- Trachea: tube closed at the syrinx and open at the larynx, resonances at
  (2n - 1) c / 4L; length from Hinds and Calder (1971) times `elongation`
  (coiled tracheas of cranes and swans).
- OEC: a resonator that follows the pitch (songbirds) or stays fixed and
  low (closed-beak coos and hoots).
- Formants: an optional parallel bank of fixed resonances per bird
  (`tract.formants`), for the distinct formant pattern of corvids, geese,
  cranes. Given relative to the base frequency, they scale with body size.
- EQ: an optional correction curve per bird (`tract.eq`, `[frequency, dB]`
  points, zero-phase), for spectral details resonances cannot produce, such as
  the steep valley in crow calls. Descriptive rather than physical; the crow
  curve was measured against clean recordings.
- Beak: low-pass whose cutoff rises with the gape; the gape can follow
  the pitch.
- Beak percussion: modal synthesis of claps, snaps, clicks, clatter trains
  (with throat pouch) and rattles.
- Environment: ISO 9613-1 air absorption, synthetic reverb (open, forest,
  reed_bed, cave), stereo panning.

## Score reference

```json
{
  "description": "free text",
  "format": {"sample_rate": 48000, "bit_depth": 24, "channels": 1,
             "normalize_dbfs": -1.0, "oversample": 4, "tail_s": 0.25},
  "seed": 7,
  "units": {"time": "relative", "pitch": "relative"},
  "bird": {
    "mass_kg": 0.02,
    "base_frequency_hz": null, "time_scale": null,
    "scaling": {"frequency_exponent": -0.4, "time_exponent": 0.2,
                "reference_mass_kg": 0.02, "reference_frequency_hz": 4000},
    "syrinx": {"model": "normal_form", "source": "position", "coupling": 0.0,
               "turbulence": 0.04, "roughness": 0.0, "roughness_bandwidth": 0.5},
    "tract": {"trachea_length_m": null, "elongation": 1.0, "reflection": 0.6, "loss_hz": null,
              "oec": {"hz": null, "q": 2.5, "mix": 0.7, "tracks_pitch": true, "ratio": 1.0},
              "formants": [{"freq": 1.5, "unit": "relative", "q": 5, "gain_db": 0}],
              "eq": {"unit": "relative", "points": [[2.5, 0], [3.0, -12], [5.4, -2]]}},
    "beak": {"length_m": null, "resonance_hz": null, "gape": 0.5, "rest_gape": 0.1,
             "gape_tracks_pitch": true, "radiation": 0.5, "mode_hz": null, "pouch_hz": 0}
  },
  "environment": {"distance_m": 0, "temperature_c": 20, "humidity_pct": 70,
                  "reverb": "none", "mix": 0.25, "pan": 0.0},
  "library": {"chip": {"type": "syllable", "duration": 0.03, "pitch": {"from": 2, "to": 1.2}}},
  "sequence": [ "...elements..." ]
}
```

`null` means "derive from body mass". All keys are optional except `sequence`.
`formants` defaults to none; each entry needs `freq` (in the score's pitch unit
unless it has its own `unit`), `q` defaults to 5 and `gain_db` to 0. `eq`
defaults to none; it is a list of `[frequency, dB]` pairs with increasing
frequency (or an object with `unit` and `points`), interpolated over log
frequency and held constant beyond the first and last point.
Unknown keys are rejected with the path of the offending value.

Units. With `"relative"` (the default) times are multiples of the bird's
time scale and pitches multiples of its base frequency, so one score scales
with the bird. `"s"` and `"hz"` are absolute. Elements accept `time_unit`,
curves accept `unit`.

Curves (pitch, effort, tonality, gape) run over the element from t = 0 to
1: a number, a list of `[t, value]` pairs, `{"from": a, "to": b}` or
`{"points": [...], "curve": "linear" | "exp" | "smooth" | "step"}`.

Elements (all accept `at` (absolute start within the enclosing container),
`gap` (pause before), `time_unit`, `gain_db`, `label`, `ref` (library entry plus
overrides)):

| type | keys |
|---|---|
| `syllable` | `duration`, `pitch`, `effort` (0..1.5), `tonality` (0..1), `roughness`, `turbulence`, `fm` / `am` (`rate_hz`, `depth_semitones` / `depth`, `shape`: sine, triangle, saw, saw_down, square), `gape`, `model`, `jitter` (tonal model), `voices` (one or two objects with pitch, effort, tonality, roughness, fm, am, gain_db), `coupling` |
| `noise` | `kind` (hiss, breath, turbulent), `duration`, `effort`, `center` (relative to base frequency), `bandwidth` (octaves), `level`, `gape` |
| `beak` | `kind` (clap, snap, click, clatter, rattle), `count`, `rate_hz` (number or `[start, end]`), `duration`, `jitter`, `strength` (number or list over the train), `pouch` |
| `silence` | `duration` |
| `repeat` | `count`, `body`, `interval` (onset to onset) or `spacing` (end to start), `jitter`, `accelerando` (factor per repetition), `pitch_step_semitones`, `effort_step` (factor per repetition), `vary` (`pitch_semitones`, `effort`, `duration`: random per repetition) |
| `group` | `body` (sequential elements) |

## Presets

| preset | what |
|---|---|
| tiny-chip | 6 g, very high and fast see-saw notes |
| warbler-trill | 9 g, descending cadence |
| two-voice-song | 100 g, fluted notes, amplitude trill, two independent voices |
| dove-coo | 500 g, closed-beak coos |
| owl-hoot | 500 g, hoots with tremolo, bill snaps, forest at 40 m |
| crow-caw | 500 g, raspy pitched caws, tuned against clean carrion crow calls |
| goose-honk-and-hiss | 3.3 kg, honk bursts with goose formants, and a hiss |
| crane-bugle | 5.5 kg, elongated trachea, bright harmonic duet |
| stork-clatter | 3.5 kg, bill clatter with throat pouch |
| giant-3m | imaginary 400 kg bird |
| nightingale | 22 g, four contrasting songs |

## Verification

`docs/verification/README.md` (generated by `python tools/make_verification.py`)
compares the model with theory: body size scaling, the oscillator's
bifurcation map and pitch accuracy, trachea resonances, ISO 9613-1 absorption.
`python ../reference-analysis/compare_reference.py --reference-dir DIR` compares
the presets with real recordings of similar species (output in
`../reference-analysis/out/compare/`, not committed). Use `--range PRESET=T0-T1,...` to point it at clean sections of a
recording (one bird, no overlapping calls); without ranges it falls back to
the loudest 10 s, which in flock recordings often catches several birds.

## References

- Boersma, P. (1993). Accurate short-term analysis of the fundamental frequency and the harmonics-to-noise ratio of a sampled sound. IFA Proceedings 17, 97-110.
- Fitch, W. T. (1999). Acoustic exaggeration of size in birds via tracheal elongation: comparative and theoretical analyses. J. Zool. 248, 31-48.
- Fletcher, N. H., Riede, T., Suthers, R. A. (2006). Model for vocalization by a bird with distensible vocal cavity and open beak. J. Acoust. Soc. Am. 119, 1005-1011.
- Fletcher, N. H. (2004). A simple frequency-scaling rule for animal communication. J. Acoust. Soc. Am. 115, 2334-2338.
- Gardner, T., Cecchi, G., Magnasco, M., Laje, R., Mindlin, G. B. (2001). Simple motor gestures for birdsongs. Phys. Rev. Lett. 87, 208101.
- Hinds, D. S., Calder, W. A. (1971). Tracheal dead space in the respiration of birds. Evolution 25, 429-440.
- Hoese, W. J., Podos, J., Boetticher, N. C., Nowicki, S. (2000). Vocal tract function in birdsong production: experimental manipulation of beak movements. J. Exp. Biol. 203, 1845-1855.
- ISO 9613-1:1993, Acoustics: Attenuation of sound during propagation outdoors, Part 1.
- Mindlin, G. B., Laje, R. (2005). The Physics of Birdsong. Springer.
- Nelson, B. S., Beckers, G. J. L., Suthers, R. A. (2005). Vocal tract filtering and sound radiation in a songbird. J. Exp. Biol. 208, 297-308.
- Perl, Y. S., Arneodo, E. M., Amador, A., Goller, F., Mindlin, G. B. (2011). Reconstruction of physiological instructions from Zebra finch song. Phys. Rev. E 84, 051909.
- Riede, T., Suthers, R. A., Fletcher, N. H., Blevins, W. E. (2006). Songbirds tune their vocal tract to the fundamental frequency of their song. PNAS 103, 5543-5546.
- Suthers, R. A. (1990). Contributions to birdsong from the left and right sides of the intact syrinx. Nature 347, 473-477.
- Zavalishin, V. (2012). The Art of VA Filter Design. Native Instruments.
