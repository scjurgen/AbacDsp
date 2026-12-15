# Jays Twin

A Fender Twin Reverb (AB763 blackface, vibrato channel) for guitar as a standalone application: the three
preamp triodes, the tone stack, the bright switch, the phase inverter and the four 6L6GC power tubes with the
amp's feedback, the spring reverb with its driver and recovery tubes, an optical tremolo and a 2x12 open-back
cabinet. A compressor sits in front of the amp and a Dimension-style chorus ends the chain and makes the output
stereo. The tube stages work in volts with the component values of the AB763; the DSP is in
`src/impl/TwinAmp.h`, the plugin shell is generated from `JuceStandaloneGenerator/blueprints/jaystwin.json`.

## Signal flow

```
in -> compressor -> V2A -> tone stack -> volume + bright -> V2B -> tremolo -> V4B -> phase inverter + 6L6GC
                                                                |                 ^
                                                                +-> dwell -> V3 driver -> diffuser -> spring tank
                                                                                          -> V4A -> Reverb pot
   -> cabinet -> level -> chorus -> left, right
```

The reverb return meets the dry signal ahead of the tremolo, so the tremolo chops the reverb tail too, as the
amp does. Reverb 0 is the dry amp. Compressor Ratio 1 with Makeup 0, Tremolo Intensity 0 and Chorus Depth 0
leave the signal bit-identical. The input is mixed to mono; only the chorus makes the output stereo.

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
| 4 | Level meter, CPU, spectrogram | | displays |

The rows are in sections separated by a vertical line: levels and tone, reverb and tremolo, compressor and chorus.

Named patches are in the Settings menu.

## Models and checks

- Tone stack: the closed form of Yeh and Smith extended by the source resistance and the load of the stages around it
  (`Filters/FenderToneStack.h`), checked against a nodal analysis of the circuit and the YATSC model of the Bassman.
- Tubes: Koren's triode and pentode equations with grid coupling (`NonLinear/`), spring tank: dispersive allpass
  cascades with a spectral delay filter loop (`Reverbs/SpringReverb.h`).
- Cabinets: eight biquads each, fitted to smoothed magnitude curves of four Fractal FM3 cabinet impulse responses
  (`Filters/TwinCabinet.h`).
- Compressor: RMS detector (20 ms) with a 6 dB soft knee and peak-follower ballistics (`Dynamics/RmsCompressor.h`).
- Chorus: two slowly moving delays at 9 and 14 ms, one inverted into the right channel, high-passed at 200 Hz and
  added to the dry signal, after the Roland Dimension D (`Modulation/DimensionChorus.h`); the real unit has four mode
  buttons, here Speed and Depth are free.
- Tremolo: lamp and photocell state machine fitted to the measured envelope of a Twin Reverb
  (`Modulation/OpticalTremolo.h`).

The derivations, fits and plots are in `documentation/JaysTwin/README.md`. The unit tests of the amp are in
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
- GuitMod, "Tremolo amplitude envelope, Fender '65 Twin Reverb blackface", 2016,
  https://guitmod.wordpress.com/2016/09/22/tremolo-amplitude-envelope-fender-65-twin-reverb-blackface/
- R. Elliott, "Care and Feeding of Spring Reverb Tanks"
