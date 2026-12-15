# Example plugins

JUCE-based standalone/VST3/AU plugins under `examples/`, built with
`-DBUILD_FULL_PROJECT=ON` (see root `README.md`). Each plugin's JUCE plumbing
(processor, editor, parameter layout) is generated from a blueprint in
`JuceStandaloneGenerator/blueprints/`. The actual DSP algorithm is a separate,
hand-written class in that example's `src/impl/` (for example
`src/impl/TanpuraImpl.h`); the generator wires parameters to it but never
generates or overwrites it.

| Name                      | Type       | Lua | Samples | Custom UI                  | DSP                                                                                                                            |
|---------------------------|------------|-----|---------|-----------------------------|---------------------------------------------------------------------------------------------------------------------------------|
| Ambientpad                | Instrument | x   |         |                             | two morphing wavetable layers, pole-mixing filter, four Ornstein-Uhlenbeck processes plus per-voice LFOs, distortion, phaser/chorus/FDN reverb bus |
| Ambientsynth              | Instrument | x   |         |                             | two morphing wavetable layers, pole-mixing filter (LP4/LP2/LP1Notch/Notch/BP2/HP1LP3/AP4), Ornstein-Uhlenbeck + per-voice LFO modulation, phaser/chorus/FDN reverb bus |
| Birdsynth                 | Instrument | x   |         |                             | syrinx normal-form oscillator, trachea/OEC/formant/beak tract, minimum-phase FIR eq, beak percussion, 4x UpDownSampler, air absorption, FDN environment reverb |
| Delay                     | Effect     |     |         |                             | modulated feedback delay, one-pole low/high/all-pass filters                                                                    |
| Dronesequencer            | Instrument | x   |         |                             | Karplus-Strong string ensemble, Ornstein-Uhlenbeck excitation drift, ADS envelope, biquad, FDN reverb                           |
| Groover                   | Effect     |     | x       |                             | sample-based drum kit playback (GrooveKit/GrooveDrumPlayer)                                                                     |
| Guisandbox                | Effect     |     |         | widget sandbox              | none (passthrough, UI-only)                                                                                                     |
| Jaystwin                  | Effect     |     |         |                             | Twin Reverb amp: tube stages, tone stack, spring reverb, tremolo, 2x12 cabinets, compressor, chorus, stereo and slap delay      |
| Looper                    | Effect     |     | x       | slice/loop clock displays  | transient slicing (FFT-based), beat/click sequencer, loop recorder, MIDI/pattern sequencer, sample-based drum kit for the click |
| Maxdiffuser               | Effect     |     |         | processing-size displays   | series allpass diffuser chain, FDN reverb, pitch shifting, biquad, waveshaping distortion                                       |
| Metronome                 | Effect     | x   | x       | beat/spectrogram displays  | beat sequencer, click generator, sample-based drum voicings, onset/timing analysis against the beat grid; Lua-scripted pattern and analysis positions |
| Minireverb                | Effect     |     |         |                             | order-32 FDN reverb (Walsh-Hadamard mix), two in-tank pitch shifters, per-line hi/lo-pass filtering, vibrato                     |
| Morphexsynth              | Instrument | x   |         |                             | 3 wavetable oscillators, pole-mixing filter, amp/filter/pitch envelopes, LFO, distortion, 10-slot MPE routing matrix, phaser/chorus/reverb bus |
| Organicchorus             | Effect     | x   |         |                             | multi-voice BBD-style chorus/flanger (variable-write-clock tape delay per voice), Ornstein-Uhlenbeck/Wow/Flutter modulation, one-pole tone filtering, saturation                |
| Pathfinder                | Effect     | x   |         | Lua graph editor           | general-purpose Lua-scripted DSP graph host (routing, filter, control/modulation, feedback nodes); default graph: shared-stereo WobbleDelay tape vibrato via UpDownSampler; presets for chorus/BBD-chorus/widener/resonant-feedback graphs |
| Pingsynth                 | Instrument | x   |         |                             | modal resonator (ringing bandpass) bank, FDN reverb, pitch detection for Lua-side tuning                                        |
| Plaingain                 | Effect     |     |         |                             | gain staging, biquad shelving filters, latency-compensation delay                                                               |
| Resonik                   | Effect     | x   |         |                             | resonator bank (biquad + SVF bandpass), multi-tap delay, pitch detection                                                        |
| Sampleplayer              | Instrument |     | x       |                             | sample playback (Ogg), samplerate conversion, pitch/hi/lo-pass block processors, FDN send reverb                                |
| Sampleplayertimestretched | Instrument |     | x       |                             | independent time-stretch/pitch sample playback, resampling pitch shifter                                                        |
| Spectraltap               | Effect     | x   |         |                             | comb resonator, multi-mode SVF and SVF bandpass filters, multi-tap delay, FDN reverb, pitch detection                           |
| Tanpura                   | Instrument |     |         |                             | Karplus-Strong string ensemble, Ornstein-Uhlenbeck excitation drift, ADS envelope, biquad, FDN send reverb                      |
| Tapelooper                | Effect     | x   | x       | tape display                | variable-speed sinc-interpolated tape delay, tape hysteresis, compressor, ring modulator, tremolo, pole-mixing filter, multi-tap delay, FDN reverb, sample-based drum kit, beat-locked loop timekeeping |

Here the list in alphabetical order.
## Ambientpad
A monophonic ambient-pad voice, times up to 16: two morphing wavetable layers through a
resonant pole-mixing filter, a long attack/release amplitude envelope, a distortion stage, and
a phaser/chorus/FDN reverb bus. Motion comes from four correlated Ornstein-Uhlenbeck (mean-
reverting random walk) processes plus per-channel Lua LFOs, rather than a conventional LFO and
ADSR envelopes; an optional Lua-scripted harmonic organism can drive voices autonomously through
a palette of harmonic states.

## Ambientsynth
A real-time-performance sibling of Ambientpad: the same two-morphing-wavetable-layer voice
through a resonant pole-mixing filter (LP4, LP2, LP1Notch, Notch, BP2, HP1LP3 or AP4), times up
to 16, aimed at a human player on a MIDI keyboard instead of an autonomous harmonic organism.
Cutoff, Resonance, Material, Breath and Pitch each carry their own Ornstein-Uhlenbeck wander plus
an independent per-voice LFO; harmony (regions, chord sets, a bass pedal) lives entirely in Lua.

## Birdsynth
Lua-scripted bird voice for ambients that suggest birds and other animals: a syrinx model with
two labia, a shared vocal tract (trachea, oral-esophageal cavity, formants, beak), beak
percussion, air absorption over distance and a reverb per environment. Scripts define the bird
and its calls and sing them from callbacks; a timeline library plays sequences and bouts.

## Delay
Feedback delay with host-synced or free time, low/high/all-pass filtering in
the feedback path, and delay-time modulation.

## Dronesequencer
Lua-scripted drone sequencer: a Karplus-Strong string ensemble driven by a
user script (note timing, pattern, per-voice detune), with its own script
editor and named-script/patch storage.

## Groover
Experimental midifile bases drum machine with humanize options.
Humanize are not random variations the shift timing and dynamics using some researched patterns
that humans do. You can force laid back rhythms.

## Guisandbox
UI/widget experimentation sandbox, not a real effect: audio passes through
mostly unchanged while the controls exist to try out dial/switch/gauge
layouts and behavior before they get used elsewhere.

## Jaystwin
A Fender Twin Reverb (AB763 blackface, vibrato channel) for guitar as a standalone application: tube
stages with the amp's component values, the interacting tone stack with bright switch, a spring reverb
with a kick switch, an optical tremolo that also chops the reverb tail, two 2x12 cabinet models, a compressor
in front and a Dimension-style chorus ahead of two speaker sides, each with its own spring tank, power
stage and cabinet variant, followed by a stereo delay and a slap delay.

## Looper
Records audio, quantizes the loop to whole bars, slices it, and plays the
slices back locked to a metronome click, with a concentric bar/loop clock
display. 

## Maxdiffuser
Diffuser delay chain: up to 100 modulated allpass delays in series, with
pre-delay, pitching, bulge size distribution and damping.

## Metronome
Settable-BPM metronome with 26 rhythm presets (simple, compound and odd meters, swing),
bar-drop patterns, host sync and circular beat/spectrogram displays. Besides the damped-sine
click, ten voicings play real drum-kit hits (kick, snare, hihat, toms, shaker, ...) from the
selectable 808, Reggae and Pocket kits. An Analysis mode listens to the input for onsets, measures
their timing against the beat/subdivision grid, ignoring onsets more than 70 ms from any grid
position, and exports an HTML report (an overall deviation histogram, a full-bar hit distribution
with the ignored onsets in gray, a per-position table). A Lua script can program the played
pattern (several instruments per beat, each at its own dB level) and the analysis positions
independently of each other.

## Minireverb
Order-32 FDN reverb (`FdnTankBlockDelayWalshSIMD`/`FdnTankSpiced`) with
Walsh-Hadamard mixing, two in-tank pitch shifters, and low/high-pass shaping
per delay line.

## Morphexsynth
An MPE subtractive synth ported from modabacad's `NubuNiif`: three wavetable oscillators through
a resonant pole-mixing filter, amp/filter/pitch envelopes, an LFO, a distortion stage, and a
10-slot MPE routing matrix that lets X/Y/Z/velocity/note/envelope amount feed any of a dozen-plus
destinations through a curve and depth. Only Vol, Cutoff and Reso are blueprint dials; everything
else (oscillators, envelopes, filter type, LFO, distortion, the MPE matrix, and the phaser/
chorus/reverb bus) is Lua-only.

## Organicchorus
Multi-voice BBD-style chorus/flanger: each voice is a genuine variable-speed tape
delay (not a read-position fake) whose write clock stays clean (baseline speed plus
an independent Ornstein-Uhlenbeck drift) while Wow and Flutter modulate the read
head instead, wrapped in per-voice feedback and tone shaping. Four configurations
(Classic, Wide, Tri Ensemble, Flanger) share six macros (Configuration, Tone, Speed,
Depth, Feedback, Mix); two extra live-tweak knobs (Drift, Spread) are Lua-scripted.

## Pathfinder
A general-purpose audio-graph host: the signal chain, controls and modulation are a Lua script
edited in the app itself, compiled into a real-time DSP graph from a library of routing, filter,
control/modulation and feedback nodes. It starts as a shared-stereo tape vibrato (one
`WobbleDelay` read head per channel inside an `UpDownSampler`, wow/flutter modulated, 100% wet);
ten ready-made template graphs cover chorus families, a BBD-style chorus, a widener and a
resonant feedback loop.

## Pingsynth
A Lua-scripted modal resonator synth: each voice is a bank of ringing bandpass resonators,
excited by an impulse.


## Plaingain
Passthrough gain stage with low/high shelving, IO level metering, spectrogram
and a latency compensation control.

## Resonik
A bank of up to 100 parallel resonator chains (`BiquadResoBP` feeding
`SvfResoBP`), spread across a frequency range with distributed decay, gain
and delay, turning audio into ringing, decaying tones.

## Sampleplayer
Multi-voice sample player: per-voice level and pitch, solo, and a shared
reverb send with decay/shimmer controls.

## Sampleplayertimestretched
Sample player with independent pitch/time-stretching: position and playback
advance are controlled separately from pitch.

## Spectraltap
A Lua-scripted multitap delay: up to 24 taps share one delay buffer, each independently timed,
panned and shaped by one of eight spectral voice types (bandpass, lowpass, highpass, notch,
resonator, formant, comb resonator or ring modulator), plus a bypass tap. A patch's script owns
the tap topology and every tap's targets; the engine owns Hz-to-coefficient mapping, smoothing
and DSP safety. A tempo-synced feedback loop and an FDN reverb tail sit behind the tap bank.

## Tanpura
Plucked-string simulation of the Indian drone instrument: a Karplus-Strong
string ensemble with a fixed pattern sequencer, per-string filter envelope,
and send reverb.

## Tapelooper
Another looper based on a variable speed tape loop with 3 Stereo Tracks and a Drumtrack.
Freely programmable effects chains for every track so you can e.g. do filter effects that morph in 
time.