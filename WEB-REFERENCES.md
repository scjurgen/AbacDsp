# Web references

External sources cited from `@see` tags in `src/includes/`, grouped by topic.
Every URL here resolves (checked HTTP 200). Verify with:

```bash
dev-scripts/dev-check-urls.sh              # everything in src/includes and this file
dev-scripts/dev-check-urls.sh URL [URL...] # a candidate, before citing it
```

Check a link **before** citing it, not after. One dead link was already caught
that way: `ccrma.stanford.edu/~jos/pasp/Vibrato.html` is a 404 and was replaced
with `Vibrato_Simulation.html`. Two more in existing source comments were found
dead and repointed (see the notes at the end).

## Standing sources

Stable, broad, and worth knowing about independently of any one class.

| Source | Scope |
| --- | --- |
| [Julius O. Smith, online books](https://ccrma.stanford.edu/~jos/) | Four volumes on digital filters, physical audio signal processing, spectral audio signal processing and the mathematics of the DFT. The default citation target here. |
| [Audio EQ Cookbook](https://webaudio.github.io/Audio-EQ-Cookbook/audio-eq-cookbook.html) | Robert Bristow-Johnson's biquad design formulas, in the W3C-hosted copy that has outlived several earlier URLs. |
| [DAFx paper archive](https://www.dafx.de/paper-archive/) | Proceedings of the International Conference on Digital Audio Effects, free PDFs back to 1998. |
| [AES E-Library](https://aes2.org/publications/elibrary/) | Paywalled, so citations give author, title and year in the text and the URL only as a convenience. |
| [musicdsp.org](https://www.musicdsp.org/) | Long-running archive of DSP snippets and derivations. |

## Filters

| Reference | Cited from |
| --- | --- |
| [One-pole filters (JOS)](https://ccrma.stanford.edu/~jos/filters/One_Pole.html) | `OnePoleFilter.h`, `OnePoleSmoother.h`, and by delegation `BlockProcLowpass.h`, `BlockProcHighpass.h` |
| [Feedback comb filters (JOS)](https://ccrma.stanford.edu/~jos/pasp/Feedback_Comb_Filters.html) | `TunedComb.h` |
| [First-order allpass interpolation (JOS)](https://ccrma.stanford.edu/~jos/pasp/First_Order_Allpass_Interpolation.html) | `TunedComb.h` |
| [Karplus-Strong algorithm (JOS)](https://ccrma.stanford.edu/~jos/pasp/Karplus_Strong_Algorithm.html) | `TunedComb.h`, `CombResonator.h` |
| [Transposed direct forms (JOS)](https://ccrma.stanford.edu/~jos/filters/Transposed_Direct_Forms.html) | `Biquad.h` |
| [Audio EQ Cookbook](https://webaudio.github.io/Audio-EQ-Cookbook/audio-eq-cookbook.html) | `Biquad.h`, `PeakBiquad` |
| [Chebyshev filter](https://en.wikipedia.org/wiki/Chebyshev_filter) | `ChebyshevBiquad`, `Chebyshev4Lowpass.h` |
| [Cytomic SVF, linear trapezoidal optimised](https://cytomic.com/files/dsp/SvfLinearTrapOptimised2.pdf) | `SvfResoBP.h`. Andrew Simper's derivation of the zero-delay-feedback state variable filter. |
| [Electronotes EN85, voltage controlled filters](http://electronotes.netfirms.com/EN85VCF.pdf) | `PoleMixingFilter.h`, `PeakTunedPoleMixing.h`, the original pole-mixing writeup |
| [Expedition Electronics, pole mixing](https://expeditionelectronics.com/Diy/Polemixing) | `PoleMixingFilter.h`, `PeakTunedPoleMixing.h` |
| [Electric Druid, multimode filters part 2: pole mixing](https://electricdruid.net/multimode-filters-part-2-pole-mixing-filters) | `PeakTunedPoleMixing.h`, source of the Oberheim Xpander / Matrix-12 mode table |
| [Pink noise filter (musicdsp)](https://www.musicdsp.org/en/latest/Filters/76-pink-noise-filter.html) | `PinkFilter.h`, Paul Kellett's pole sets |
| [Pink noise](https://en.wikipedia.org/wiki/Pink_noise) | `PinkFilter.h` |
| [Memoryless nonlinearities (JOS)](https://ccrma.stanford.edu/~jos/pasp/Memoryless_Nonlinearities.html) | `Distortion.h` |
| [Parker, Efficient dispersion generation structures for spring reverb emulation (EURASIP JASP 2011)](https://doi.org/10.1155/2011/646134) | `SpectralDelayFilter.h`, `SpringReverb.h`. Stretched allpass cascade and its group delay (eq. 2 to 4), the C_lf and C_hf loops; open access, CC BY. |
| [Gamper, Parker, Välimäki, Automated calibration of a parametric spring reverb model (DAFx-11)](https://www.dafx.de/paper-archive/2011/Papers/39_e.pdf) | `SpringReverb.h`, `documentation/Reverbs/Spring/`. Fractional stretch, the 40 Hz DC blocker in the loop, the wide-band series decaying 1.3 times slower, the KA-1210 spring values. |
| [Koren, Improved vacuum-tube models for SPICE simulations (Glass Audio 1996)](https://www.normankoren.com/Audio/Tubemodspice_article.html) | `KorenTube.h`, `TriodeStage.h`, `PushPullPowerStage.h`. Triode and pentode equations, 12AX7 / 12AT7 / 6L6GC parameters. Personal site, snapshot in the notes below. |
| [Pakarinen, Yeh, A review of digital techniques for modeling vacuum-tube guitar amplifiers (CMJ 2009), doi:10.1162/comj.2009.33.2.85](https://doi.org/10.1162/comj.2009.33.2.85) | `GridCoupling.h`. Grid current, coupling capacitors, bias shift and blocking. |
| [Parker, Zavalishin, Le Bivic, Reducing the aliasing of nonlinear waveshaping using continuous-time convolution (DAFx-16)](https://www.dafx.de/paper-archive/2016/dafxpapers/20-DAFx-16_paper_41-PN.pdf) | `TabulatedCurve.h`. First-order antiderivative antialiasing. |
| [Yeh, Smith, Discretization of the '59 Fender Bassman tone stack (DAFx-06)](https://ccrma.stanford.edu/~dtyeh/tonestack/) | `FenderToneStack.h`. Closed-form TMB tone stack, the form the loaded variant extends |
| [Rob Robinette, AB763 model differences](https://robrobinette.com/AB763_Model_Differences.htm) | `FenderToneStack.h`, Twin Reverb tone stack values |
| [Rob Robinette, Bassman 5F6-A annotated schematic](https://robrobinette.com/images/Guitar/Bassman/5F6A_Annotated_Fender_Schematic.pdf) | `FenderToneStack.h`, Bassman tone stack values |
| [Yet Another Tonestack Calculator](https://github.com/why-trv/yet-another-tonestack-calculator) | `examples/jaystwin/`, `documentation/JaysTwin/yatsc_bassman_5f6a.csv`: the Bassman model that `FenderToneStack_test.cpp` checks against (the tool: https://tonestack.yuriturov.com) |
| [Half-band filter](https://en.wikipedia.org/wiki/Half-band_filter) | `HalfbandFir.h` |
| [Kaiser window](https://en.wikipedia.org/wiki/Kaiser_window) | `HalfbandFir.h` |
| [Digital audio resampling (JOS)](https://ccrma.stanford.edu/~jos/resample/) | `Sinc/SincFilter.h` |
| [Modal representation (JOS)](https://ccrma.stanford.edu/~jos/pasp/Modal_Representation.html) | `BiquadResoBandPassParallel.h`, `ResoGenerator.h` |
| [AoS and SoA](https://en.wikipedia.org/wiki/AoS_and_SoA) | `BiquadResoBPParallelSIMD.h`, `ResoParallelSIMD.h` |

## Delays and modulation

| Reference | Cited from |
| --- | --- |
| [Time-varying delay effects (JOS)](https://ccrma.stanford.edu/~jos/pasp/Time_Varying_Delay_Effects.html) | `FracReadHead.h`, `GlidingDelayLine.h`, `ModulationDelay.h`. Why a moving read head shifts pitch. |
| [Vibrato simulation (JOS)](https://ccrma.stanford.edu/~jos/pasp/Vibrato_Simulation.html) | `BlockProcVibrato.h` |
| [Dispersion (JOS)](https://ccrma.stanford.edu/~jos/pasp/Dispersion.html) | `DispersionDelay.h`, allpass-induced frequency-dependent delay |
| [Wow and flutter](https://en.wikipedia.org/wiki/Wow_and_flutter) | `VariSpeedTapeDelay.h`, `Flutter.h`, `Wow.h` |
| [Chorus effect](https://en.wikipedia.org/wiki/Chorus_effect) | `DimensionChorus.h` |
| [Delay (audio effect)](https://en.wikipedia.org/wiki/Delay_%28audio_effect%29) | `AnalogStereoDelay.h` |
| [Analog delay](https://en.wikipedia.org/wiki/Analog_delay) | `AnalogStereoDelay.h`. Tone-filtered, saturating feedback loop |
| [Slapback echo](https://en.wikipedia.org/wiki/Slapback_echo) | `SlapDelay.h` |
| [Spectral radius](https://en.wikipedia.org/wiki/Spectral_radius) | `SpectralRadiusStabiliser.h`. The loop gain of a feedback matrix |
| [Eigenvalue algorithm, 2x2 matrices](https://en.wikipedia.org/wiki/Eigenvalue_algorithm) | `SpectralRadiusStabiliser.h`. Closed-form eigenvalues from trace and determinant |
| [Ring modulation](https://en.wikipedia.org/wiki/Ring_modulation) | `RingModulator.h`, `WaveTableRingModulator.h` |
| [GuitMod, Tremolo amplitude envelope, Fender '65 Twin Reverb blackface](https://guitmod.wordpress.com/2016/09/22/tremolo-amplitude-envelope-fender-65-twin-reverb-blackface/) | `OpticalTremolo.h` (via `documentation/JaysTwin/README.md`): the measured envelope its constants are fitted to. The figure is not in this repository |

## Diffusion and reverb

| Reference | Cited from |
| --- | --- |
| [Schroeder allpass sections (JOS)](https://ccrma.stanford.edu/~jos/pasp/Schroeder_Allpass_Sections.html) | `SchroederAllpass.h`, `SchroederDiffuser.h` |
| [FDN reverberation (JOS)](https://ccrma.stanford.edu/~jos/pasp/FDN_Reverberation.html) | `FdnTankRef.h`, `FdnReverb.h`, `FdnTankGlide.h` |
| [DC blocker (JOS)](https://ccrma.stanford.edu/~jos/filters/DC_Blocker.html) | `SpringReverb.h` |
| [Butterworth filter](https://en.wikipedia.org/wiki/Butterworth_filter) | `SpringReverb.h`, the Q of the 8th-order lowpass |
| [Givens rotation](https://en.wikipedia.org/wiki/Givens_rotation) | `SpringReverb.h`, the near-identity coupling of the springs |
| [de Soras, Denormal numbers in floating point signal processing applications (2005)](https://ldesoras.fr/doc/articles/denormal-en.pdf) | `SpringReverb.h`, constant value addition (section 3.2.3). Personal site, snapshot in the notes below. |
| [Hadamard matrix](https://en.wikipedia.org/wiki/Hadamard_matrix) | `HadamardFeed.h`, on why an orthogonal mix makes decay a single scalar |
| [Interaural time difference](https://en.wikipedia.org/wiki/Interaural_time_difference) | `FdnTankSpicedBase.h`, on the 0.33 ms ceiling for stereo taps |

## Dynamics

| Reference | Cited from |
| --- | --- |
| [D. Giannoulis, M. Massberg, J. D. Reiss, "Digital dynamic range compressor design", JAES 2012 (archive.org snapshot)](https://web.archive.org/web/2022/https://www.eecs.qmul.ac.uk/~josh/documents/2012/GiannoulisMassbergReiss-dynamicrangecompression-JAES2012.pdf) | `RmsCompressor.h`: the soft-knee gain curve. The original university URL is a 404 |

## Spectral and analysis

| Reference | Cited from |
| --- | --- |
| [Phase vocoder (JOS)](https://ccrma.stanford.edu/~jos/sasp/Phase_Vocoder.html) | `PhaseVocoderPitchShifter.h`, `StretchedSampleProducer.h` |
| [Abramowitz and Stegun, Handbook of Mathematical Functions](https://en.wikipedia.org/wiki/Abramowitz_and_Stegun) | `FastTrig.h` |
| [Short-time Fourier transform (JOS)](https://ccrma.stanford.edu/~jos/sasp/Short_Time_Fourier_Transform.html) | `SpectrogramBase`, `OfflineStft.h` |
| [Mathematics of the DFT (JOS)](https://ccrma.stanford.edu/~jos/mdft/) | `BasicFFT` |
| [Welch's method](https://en.wikipedia.org/wiki/Welch%27s_method) | `FFTResponse` |
| [Window function](https://en.wikipedia.org/wiki/Window_function) | `Excitation.h`, `MelColumns.h`, `HarmonicSpectrum.h` |
| [Hann window (JOS)](https://ccrma.stanford.edu/~jos/sasp/Hann_Hanning_Raised_Cosine.html) | `HarmonicSpectrum.h`, `OfflineStft.h` |
| [Harris 1978, doi:10.1109/PROC.1978.10837](https://doi.org/10.1109/PROC.1978.10837) | `documentation/OfflineSpectrogram/` (scalloping loss) |
| [Grandke 1983, doi:10.1109/TIM.1983.4315077](https://doi.org/10.1109/TIM.1983.4315077) | `HarmonicSpectrum.h` |
| [Butterworth filter](https://en.wikipedia.org/wiki/Butterworth_filter) | `HarmonicSpectrum.h` (decimation lowpass) |
| [Bilinear transform](https://en.wikipedia.org/wiki/Bilinear_transform) | `BilinearTransform.h`, `HarmonicSpectrum.h` (theory of the decimation chart) |
| [Mel scale](https://en.wikipedia.org/wiki/Mel_scale) | `MelSpectroGram`, `MelColumns.h`, `FrequencyScale.h` |
| [Constant-Q transform](https://en.wikipedia.org/wiki/Constant-Q_transform) | `OctaveBandAnalyzer.h` |
| [Hidden-line removal](https://en.wikipedia.org/wiki/Hidden-line_removal) | `FloatingHorizonFFTImage` |
| [kissfft](https://github.com/mborgerding/kissfft) | `KissFft` |

Cited by author and year rather than URL, being paywalled or journal-hosted:

- de Cheveigne and Kawahara, "YIN, a fundamental frequency estimator for speech
  and music", JASA 111(4), 2002 - `YinPitchDetector.h`,
  `StampedYinPitchDetector.h`
- Bello et al., "A Tutorial on Onset Detection in Music Signals", IEEE Trans.
  Speech and Audio Processing 13(5), 2005 - `Slicer.h`
- Valimaki, Holm-Rasmussen, Alary, Lehtonen, "Late Reverberation Synthesis Using
  Filtered Velvet Noise", Applied Sciences 7(5), 2017 - `VelvetCrackle.h`
- Välimäki, Abel, Smith, "Spectral Delay Filters", JAES 57(7/8), 2009 -
  `SpectralDelayFilter.h`
- Abel and Huang, "A Simple, Robust Measure of Reverberation Echo Density", AES
  121st Convention, 2006 - `documentation/Reverbs/Spring/`

## Generators, wavetables and numerics

| Reference | Cited from |
| --- | --- |
| [A wavetable oscillator (earlevel)](https://www.earlevel.com/main/2012/05/04/a-wavetable-oscillator-part-1/) | `WaveTableStorage.h`, `WaveTableOscillator.h` |
| [Aliasing](https://en.wikipedia.org/wiki/Aliasing) | `NaiveGenerators/Generator.h` |
| [Exponential decay](https://en.wikipedia.org/wiki/Exponential_decay) | `AdsEnvelope.h` (`ExponentialApproach`) |
| [Additive synthesis](https://en.wikipedia.org/wiki/Additive_synthesis) | `HarmonicGenerator.h` |
| [Ornstein-Uhlenbeck process](https://en.wikipedia.org/wiki/Ornstein%E2%80%93Uhlenbeck_process) | `OrnsteinUhlenbeckProcess.h`, `ExactOrnsteinUhlenbeck.h`. The exact transition over a step is D. T. Gillespie, "Exact numerical simulation of the Ornstein-Uhlenbeck process and its integral", Physical Review E 54(2), 1996. |
| [xoshiro / xoroshiro generators (Vigna)](https://prng.di.unimi.it/) | `Random.h`. xoshiro256** is D. Blackman, S. Vigna, "Scrambled Linear Pseudorandom Number Generators", ACM Transactions on Mathematical Software 47(4), 2021; splitmix64 seeding as recommended there. |
| [Box-Muller transform](https://en.wikipedia.org/wiki/Box%E2%80%93Muller_transform) | `Random.h` |
| [Julia set](https://en.wikipedia.org/wiki/Julia_set) | `JuliaWalk.h` |
| [Simple motor gestures for birdsongs (Gardner et al. 2001)](https://doi.org/10.1103/PhysRevLett.87.208101) | `SyrinxNormalForm.h`. The labial oscillator normal form; Hopf and saddle-node onsets also in G. B. Mindlin, R. Laje, "The Physics of Birdsong", Springer, 2005. |
| [Yule-Walker equations](https://en.wikipedia.org/wiki/Autoregressive_model#Yule%E2%80%93Walker_equations) | `SyrinxOscillator.h` (`UnitLowPassNoise`) |
| [Elephant, polynomial interpolators (Niemitalo)](https://yehar.com/blog/wp-content/uploads/2009/08/deip.pdf) | `Interpolation.h`, `MultichannelInterpolation.h`. Source of the optimal least-squares kernels. |
| [Decibel](https://en.wikipedia.org/wiki/Decibel) | `Convert.h` |
| [Hysteresis](https://en.wikipedia.org/wiki/Hysteresis) | `SimpleHysteresis.h` |
| [vorbisfile API](https://xiph.org/vorbis/doc/vorbisfile/) | `LoadOgg.h` |

## Notes on link rot

- `earlevel.com/main/2012/05/04/a-wavetable-oscillator-part-1/` is a personal site, cited from `WaveTableStorage.h` and
  `WaveTableOscillator.h`. Snapshot:
  `web.archive.org/web/20260418094159/https://www.earlevel.com/main/2012/05/04/a-wavetable-oscillator-part-1/`.

- `normankoren.com/Audio/Tubemodspice_article.html` is a personal site, cited from `KorenTube.h`. Snapshot:
  `web.archive.org/web/20261101192455/https://www.normankoren.com/Audio/Tubemodspice_article.html`.
- `ldesoras.fr/doc/articles/denormal-en.pdf` is a personal site (moved from `ldesoras.free.fr`), cited from
  `SpringReverb.h`. Snapshot, checked 2026-12-03:
  `web.archive.org/web/20241118042435/https://ldesoras.fr/doc/articles/denormal-en.pdf`.
- `doi.org/10.1162/comj.2009.33.2.85` resolves to MIT Press, which answers 403 to scripts; the DOI was checked
  through Crossref (title, journal 33(2)) on 2026-12-03.

- `ccrma.stanford.edu/~jos/pasp/Vibrato.html` - 404. Use `Vibrato_Simulation.html`.
- `ccrma.stanford.edu/~jos/pasp/Feedback_Delay_Networks.html` - 404. Use
  `FDN_Reverberation.html`.
- `expeditionelectronics.com/Diy/Polemixing/math` - 404; was cited in
  `PoleMixingFilter.h` before this pass. The parent page is live and now cited
  instead. The derivation itself survives in the Wayback Machine: prefix the
  dead URL above with `web.archive.org/web/2023/`.
- `firstpr.com.au/dsp/pink-noise/` - the canonical Kellett writeup, but the host
  did not respond when checked. The musicdsp mirror is cited instead.
