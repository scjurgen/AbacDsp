# Birdsynth

A Lua-scripted bird voice for ambients that suggest birds and other animals, without a claim
of matching real species. One bird is a syrinx model (two labia, the normal form of Gardner et
al. 2001), a shared vocal tract (trachea, oral-esophageal cavity, formants, beak), beak
percussion, air absorption over distance and a reverb per environment. A script defines the
bird and its calls when it loads and sings them from callbacks, so a script is what the JSON
score is in the Python prototype (`documentation/BirdSynth/python-reference/`), with the same
keys and units.

The engine runs at 48 kHz; the sources, the tract and the percussion run 4x oversampled.

## Controls

| Control | Range | Description |
|---|---|---|
| Play | on / off | Fires `OnStart` / `OnStop`; on start the random streams restart from Seed; a script loaded while playing starts at once |
| Seed | 1 - 9999 | Seed of `math.random` and of every element's noise and beak timing |
| Mass | 0.25 - 4 x | Bends the body mass of the scripted bird: pitch, timing, trachea and beak follow (explicit sizes in `DefineBird` too); a change reaches the sound at the next element |
| Distance | 1 - 200 m | Air absorption (high frequencies fall off with distance); the direct sound falls as 10 m / distance against the reverb, at constant power |
| Environment | none, open, forest, reed bed, cave | Reverb of the surroundings |
| Reverb | 0 - 100 % | Wet share of the reverb at 10 m, mixed as (1 - mix) dry plus mix wet |
| Size | 0.1 - 10 x | Room size of the environment's reverb; the wet level stays the same |
| Decay | 0.1 - 10 x | RT60 of the environment's reverb; the wet level stays the same |
| Tone | -3 - 3 oct | Shifts the reverb's damping cutoff: darker or brighter tail |
| Pan | -100 - 100 % | Constant-power pan of the dry bird |
| Level | -60 - 12 dB | Output level |

The factory patches are the Python prototype's presets (seed, distance, environment and mix
of the score; dry at 1 m where the score has no environment) and Crow Bouts. They are generated
with the preset scripts by `documentation/BirdSynth/json_to_lua.py`.

## Scripting

This section covers what is specific to Birdsynth. For everything shared with the other
Lua-scripted examples (MIDI handlers, `OnStart`/`OnStop`, `Timer`, `UICreateParameterSet`,
`import`, the available standard library) see `../../LUA-MANUAL.md`.

### Defining the bird (at load time)

These run at the top level of a script, while it loads; called from a callback they raise an
error. A load that fails (a Lua error or a table that breaks the schema) keeps the previous
bird. Errors name the path of the value, e.g. `caw.pitch.points: point times must be
non-decreasing` or `bird.tract.formants[2].q: must be >= 0.3, got 0.1`; list indices are
1-based.

- `DefineBird{ ... }`: the score's `bird` object (`mass_kg`, `base_frequency_hz`,
  `time_scale`, `scaling`, `syrinx`, `tract` with `oec`, `formants` and `eq`, `beak`), plus
  `trim_db` (fixed output trim in dB, -60 to 48, replaces the Python normalization) and
  `units = { time =
  "relative" | "s", pitch = "relative" | "hz" }` (the score's top-level units). Without
  `DefineBird` the bird has the defaults of an empty `bird` object.
- `DefineSyllable(name, { ... })`: a score syllable (`duration`, `pitch`, `effort`,
  `tonality`, `roughness`, `fm`, `am`, `gain_db`, `turbulence`, `gape`, `voices`,
  `coupling`, `time_unit`). Only the `normal_form` model is available. At most 32.
- `DefineNoise(name, { kind = "hiss" | "breath" | "turbulent", duration = ... })`: a score
  noise element (`effort`, `center`, `bandwidth`, `level`, `gape`, `gain_db`, `time_unit`).
  At most 16.
- `DefineBeak(name, { kind = "clap" | "snap" | "click" | "clatter" | "rattle" })`: a score
  beak element (`count`, `duration`, `rate_hz` as a number or `{ start, end }`, `jitter`,
  `strength` as a number or a list, `pouch`, `gain_db`, `time_unit`). At most 16.

Names share one name space across the three kinds. Curves take the forms of the score: a
number, a list of `{ t, value }` pairs, or `{ points = ..., curve = "linear" | "exp" |
"smooth" | "step" }`, `{ from = a, to = b }`, `{ value = v }`; pitch curves also take
`unit = "relative" | "hz"`. At most 16 points per curve.

With relative units, pitch is a multiple of the bird's base frequency and time a multiple of
its time scale, both derived from the mass (Fletcher 2004; see
`documentation/BirdSynth/README.md`).

### Singing (in callbacks)

- `Sing(name, mods)`, `Noise(name, mods)`, `Beak(name, mods)` start a defined element and
  return its length in seconds (for a beak: the last hit plus 20 ms times the time scale).
  They return nil for an unknown name or a name of another kind. They are realtime-safe;
  when the queue is full the event is dropped but the length is still returned.
- `mods` (all optional): `delay` (ms from now) or `time` (seconds on the `Now()` clock),
  `pitch` (multiplier), `pitch_semitones`, `effort` (multiplier), `duration` (multiplier),
  `gain` (multiplier), `gain_db`, `seed` (integer; decides the noise and the beak hit times of
  this occurrence, drawn from the Seed stream when absent).
- `Length(name, mods)`: the length an occurrence with these mods would have, without singing
  it (pass the same `seed` for a beak train with jitter).
- `Now()`: seconds on the engine clock at the start of the current block.
- `BirdTimeScale()`, `BirdBaseFrequency()`: of the current bird.
- `BirdTimeFactor(unit)`: the factor of a time unit (`"relative"`, `"s"`, nil for the
  bird's default); `ElementTimeFactor(name)`: the factor of that element's own unit.
- `ScriptLoading()`: true while the script loads.

An element sung while another sounds overlaps with it; at most 4 syllables or noises and 3
beak events sound at once, a new one beyond that fades out the oldest.

### birdtalk: timelines and bout patterns

`import "birdtalk"` (`base-scripts/birdtalk.lua`) plays the score's sequence with the timing
rules of the Python reference:

- `Syllable(name, opts)`, `NoiseItem(name, opts)`, `BeakItem(name, opts)`,
  `Silence(duration, opts)`; `opts`: `at` (from the start of the enclosing group), `gap` (after
  the previous item), `time_unit`, `gain_db` (extra gain of this occurrence).
- `Sequence{ item, ... }`, `Group{ item, ..., at, gap, gain_db, time_unit }`: items one after
  the other.
- `Repeat{ count, interval (onset to onset) or spacing (end to start), jitter, accelerando,
  pitch_step_semitones, effort_step, vary = { pitch_semitones, effort, duration }, item, ... }`.
- `Play(item, { start, pitch_semitones, on_done })`: plays the item once and returns an id
  for `StopPattern(id)`; `start` is a time on the `Now()` clock (default: now), `on_done`
  receives the end time.
- `Bouts{ body, count = { min, max }, interval or spacing = { min, max }, pause_s = { min,
  max }, drift_semitones, drift_step_semitones, time_unit, ... }` with `Play`: bouts of
  `count` calls (the `Repeat` keys apply), each followed by a pause in seconds, every bout
  shifted in pitch by a bounded random walk; until `StopPatterns()`.
- `Expand(item)`: the leaves of an item with their start times, and its end time.

`Play` expands the whole item when it is called, then one `Timer.Every` pushes the elements
that start within the next 0.3 s with their exact start times.

### Example

```lua
import "birdtalk"

DefineBird{ mass_kg = 0.5, syrinx = { source = "velocity", roughness = 0.06 } }

DefineSyllable("caw", {
    duration = 0.24, tonality = 0.15,
    effort = { points = { { 0, 0 }, { 0.08, 1 }, { 0.5, 0.95 }, { 1, 0 } }, curve = "smooth" },
    pitch = { points = { { 0, 0.29 }, { 0.15, 0.322 }, { 1, 0.25 } }, curve = "smooth" },
})

function OnStart()
    Play(Bouts{ body = "caw", count = { 3, 5 }, interval = { 0.38, 0.46 }, pause_s = { 8, 15 } })
end

function OnNoteOn(channel, note, velocity)
    Sing("caw", { pitch_semitones = note - 60, effort = velocity / 127 })
end

function OnStop()
    StopPatterns()
end
```

### Base scripts

- `birdtalk.lua`: the timeline library above.
- One script per Python preset (`crow-caw`, `crane-bugle`, `dove-coo`, `giant-3m`,
  `goose-honk-and-hiss`, `nightingale`, `owl-hoot`, `stork-clatter`, `tiny-chip`,
  `two-voice-song`, `warbler-trill`), generated from the JSON by
  `documentation/BirdSynth/json_to_lua.py`; each plays its sequence once on Play. Edit the
  JSON and regenerate rather than the generated script. Their `trim_db` puts the dry bird's
  peak at -6 dBFS (`documentation/BirdSynth/measure_trims.py`, `bird_trims.json`).
- `crow-bouts.lua`: the crow singing bouts of 3 to 5 caws with 30 to 50 s pauses.

### Headless rendering

`src/unittests/BirdRenderCli.cpp` renders a script through the same player as the plugin,
without JUCE:

```
BirdRenderCli <script.lua> <seconds> <out.wav> [--seed N] [--environment none|open|forest|reed_bed|cave]
              [--distance M] [--mix X] [--pan P] [--channels 1|2] [--normalize-dbfs DB] [--base-scripts DIR]
```

A mono file holds (L + R) / sqrt(2), the bird before a centred pan; `--normalize-dbfs` acts on
the channels written. It is built with the unit tests (`dev-scripts/dev-build.sh
BirdRenderCli`). `documentation/BirdSynth/render_presets.py` renders every preset with it and
with the Python prototype, side by side.

## Baseline test

`src/unittests/BirdPresetBaseline_tests.cpp` renders every base script and compares level,
octave bands and the timing and level of every element with the snapshot
`src/unittests/baseline/presets.txt`, so any change of the sound fails it. After an intended
change, regenerate the snapshot with `BIRDSYNTH_UPDATE_BASELINE=1
dev-scripts/dev-test.sh BirdsynthScript` and commit it with the change (details in
`documentation/BirdSynth/README.md`).
