# Jays Twin

A Fender Twin Reverb (AB763 blackface, vibrato channel) for guitar as a standalone application: the three
preamp triodes, the tone stack, the bright switch, the phase inverter and the four 6L6GC power tubes with the
amp's feedback, the spring reverb with its driver and recovery tubes, an optical tremolo and a 2x12 open-back
cabinet. A compressor sits in front of the amp. The amp is stereo: a mono preamp feeds a Dimension-style chorus, and
each speaker has its own spring tank, power stage and cabinet variant. A stereo delay and a slap delay follow the
speakers. The tube stages work in volts with the component values of the AB763; the DSP is in
`src/impl/TwinAmp.h`, the plugin shell is generated from `JuceStandaloneGenerator/blueprints/jaystwin.json`.

## Signal flow

```
in (mixed to mono) -> compressor -> V2A -> tone stack -> volume + bright -> V2B -> chorus -> left, right

each side (left and right):
signal -> dwell -> V3 driver -> diffuser -> spring tank -> V4A -> Reverb pot -> wet
(signal + wet) x tremolo gain -> V4B -> phase inverter + 6L6GC -> cabinet -> level

left, right -> stereo delay -> slap delay -> out
```

The reverb return meets the dry signal ahead of the tremolo, so the tremolo chops the reverb tail too, as the
amp does; one tremolo gain multiplies both sides. Reverb 0 is the dry amp. Compressor Ratio 1 with Makeup 0,
Tremolo Intensity 0, Chorus Depth 0 and Mix 0 of both delays leave the signal untouched. The input is mixed to mono.
The chorus gives the two sides different signals ahead of the power stages. With Depth 0 both sides get the same
signal and still differ slightly: the two cabinets are variants of the chosen model and the two spring tanks are
detuned by 3 % in opposite directions, so the reverb is not the same twice.

## Controls

| Row | Control | Range | What it does |
|---|---|---|---|
| 1 | Gain | 0 to 11 | the volume knob; goes up to eleven |
| 1 | Level | -30 to 12 dB | output level after the cabinet |
| 1 | Cabinet | Jensen, Bludotone | 2x12 with Jensen-type speakers, or a Bludotone open-back with Austin Speaker Works speakers |
| 1 | Bright | switch | bright cap across the volume pot: a treble lift that is strong at low volume and gone at full volume |
| 1 | Bass, Mid, Treble | -5 to 5 | the Twin's tone stack, 0 is the pot at noon (5 on the amp); the knobs interact and the middle is always scooped |
| 2 | Reverb | 0 to 10 | reverb return level |
| 2 | Decay | 1.2 to 4 s | decay of the tank at low frequencies |
| 2 | Dwell | -24 to 12 dB | level into the tank's driver tube |
| 2 | Spring | Two, Three, One | the tank variants |
| 2 | Reverb quality | Off, Econ, High | High runs the wet path at the host rate, Econ at half the rate, Off skips it |
| 2 | Kick | momentary switch | bumps the amp: the springs crash |
| 2 | Tremolo Speed | 0 to 10 | 3.7 to 11.7 Hz, geometric |
| 2 | Tremolo Intensity | 0 to 10 | 0 is off |
| 2 | Tremolo Organic | 0 to 10 | slow variation of threshold, flank speed, depth and rate from cycle to cycle |
| 3 | Threshold | -60 to 0 dB | compressor threshold |
| 3 | Ratio | 1 to 20 | 1 is off |
| 3 | Attack, Release | 5 to 100 ms, 50 to 1000 ms | the detector is an RMS of 20 ms, so the attack cannot be faster than that |
| 3 | Makeup | 0 to 24 dB | gain behind the compressor, ahead of the preamp: how hard the signal drives it |
| 3 | Chorus Speed | 0 to 10 | 0.1 to 4 Hz, geometric |
| 3 | Chorus Depth | 0 to 10 | swing of the two delays up to 3 ms; 0 is off |
| 4 | Slap Time | -250 to 250 ms | one echo of the mean of both speakers; positive puts it on the right speaker, negative on the left |
| 4 | Slap Mix | 0 to 10 | equal-power crossfade between the speaker and the echo; 0 is off |
| 4 | Slap Spread | 0 to 10 | 10 puts the echo on the chosen speaker only, 0 gives both the same echo (a mono slap) |
| 4 | Delay Left, Delay Right | 10 ms to 10 s | the time of each side, on a logarithmic knob; a small change moves like tape (the pitch bends), a step of more than 50 ms is taken at once and may click |
| 4 | Delay Tone | 0 to 10 | low-pass in the loop, 1.5 to 12 kHz |
| 4 | Delay Mix | 0 to 10 | the echoes are added to the full dry signal; 0 is off |
| 4 | Fdbk LL, RL, LR, RR | 0 to 10 | feedback per path, the first letter is the line the echo comes from, the second the line it goes into (LR is left into right); all at 10 build up until the saturation holds them |
| 5 | Level meter, CPU, spectrogram | | displays |

The rows are in sections separated by a vertical line: levels and tone, reverb and tremolo, compressor and chorus,
slap and stereo delay.

Named patches are in the Settings menu. The factory presets in `factory-patches/` all use Three springs and Dwell 6 dB
(Reggae: Two springs, Dwell 12 dB) and their levels are matched to about the same loudness; they are copied into
`Patches/Factory/` when a dev build from a checkout starts.

| Preset | Character |
|---|---|
| Clean Twin | classic clean, Bright on, Jensen, a little reverb |
| Driven Twin | Gain 8, Bludotone, more reverb |
| Mike Stern | slightly pushed clean with the chorus (Speed 3, Depth 6) |
| Reggae | slight drive, compressor (4:1), Two springs at full dwell, darker tone |
| Rockabilly | slap of 110 ms on the right speaker, Mix 7, Spread 3 |
| Ambient | compressor 10:1 for long notes, chorus, stereo delay of 750 ms and 1130 ms with feedback on all four paths, long reverb |
| Fixed Looper | stereo delay of 600 ms (a quarter at 100 bpm, 25 % feedback) and 9600 ms (four bars, no feedback) |

## Models and checks

- Tone stack: the closed form of Yeh and Smith extended by the source resistance and the load of the stages around it
  (`Filters/FenderToneStack.h`), checked against a nodal analysis of the circuit and the YATSC model of the Bassman.
- Tubes: Koren's triode and pentode equations with grid coupling (`NonLinear/`), spring tank: dispersive allpass
  cascades with a spectral delay filter loop (`Reverbs/SpringReverb.h`).
- Cabinets: eight biquads each, fitted to smoothed magnitude curves of four Fractal FM3 cabinet impulse responses
  (`Filters/TwinCabinet.h`). The left and right speaker are variants of the fit: the frequency and depth of its peaks
  differ by a few percent (0.5 to 0.6 dB rms between the sides), the mean of both stays on the fit.
- Spring tanks: one per side, the left with 3 % shorter and the right with 3 % longer spring round trips; the two
  returns are decorrelated (coherence about 0.1) at the level of a single tank.
- Compressor: RMS detector (20 ms) with a 6 dB soft knee and peak-follower ballistics (`Dynamics/RmsCompressor.h`).
- Chorus: two slowly moving delays at 9 and 14 ms, one inverted into the right channel, high-passed at 200 Hz and
  added to the dry signal, after the Roland Dimension D (`Modulation/DimensionChorus.h`); the real unit has four mode
  buttons, here Speed and Depth are free.
- Stereo delay: two lines of 10 ms to 10 s with their own times, a low-pass and a tanh in each loop, and a feedback
  matrix of four feedback paths whose spectral radius is kept near 1 (`Delays/AnalogStereoDelay.h`,
  `Delays/SpectralRadiusStabiliser.h`). Slap: one echo of up to 250 ms placed on a speaker by the sign of its time
  (`Delays/SlapDelay.h`). Small time changes of both glide at tape speed, a step of more than 50 ms is taken at once
  (`Delays/GlidingDelayLine.h`).
- Tremolo: lamp and photocell state machine fitted to the measured envelope of a Twin Reverb
  (`Modulation/OpticalTremolo.h`).

The derivations, fits and plots are in `documentation/JaysTwin/README.md`; the delays' plots are in
`documentation/Delays/AnalogStereoDelay/README.md`. The unit tests of the amp are in
`src/unittests/Jaystwin_tests.cpp`, those of the single stages in `test/Filters/`, `test/Generators/` and
`test/Modulation/`.

## References

- D. T. Yeh, J. O. Smith, "Discretization of the '59 Fender Bassman tone stack", DAFx-06,
  https://ccrma.stanford.edu/~dtyeh/tonestack/
- Rob Robinette, AB763 model differences, https://robrobinette.com/AB763_Model_Differences.htm and the annotated
  Bassman 5F6-A schematic, https://robrobinette.com/images/Guitar/Bassman/5F6A_Annotated_Fender_Schematic.pdf
- Yet Another Tonestack Calculator, https://github.com/why-trv/yet-another-tonestack-calculator
  (https://tonestack.yuriturov.com); only numbers from its Bassman model are used, in
  `documentation/JaysTwin/yatsc_bassman_5f6a.csv`
- N. Koren, "Improved vacuum-tube models for SPICE simulations", Glass Audio, 1996,
  https://www.normankoren.com/Audio/Tubemodspice_article.html
- J. Pakarinen, D. T. Yeh, "A review of digital techniques for modeling vacuum-tube guitar amplifiers",
  Computer Music Journal 33(2), 2009, https://doi.org/10.1162/comj.2009.33.2.85
- J. Parker, "Efficient dispersion generation structures for spring reverb emulation", EURASIP JASP, 2011,
  https://doi.org/10.1155/2011/646134
- H. Gamper, J. Parker, V. Välimäki, "Automated calibration of a parametric spring reverb model", DAFx-11,
  https://www.dafx.de/paper-archive/2011/Papers/39_e.pdf
- Spectral radius, https://en.wikipedia.org/wiki/Spectral_radius; Slapback echo,
  https://en.wikipedia.org/wiki/Slapback_echo; Analog delay, https://en.wikipedia.org/wiki/Analog_delay
- GuitMod, "Tremolo amplitude envelope, Fender '65 Twin Reverb blackface", 2016,
  https://guitmod.wordpress.com/2016/09/22/tremolo-amplitude-envelope-fender-65-twin-reverb-blackface/
- R. Elliott, "Care and Feeding of Spring Reverb Tanks"
