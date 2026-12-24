# DSP Modules Used by Documentation

Companion to `examples/DSP_MODULES_USED.md`, which covers the JUCE plugin
examples. This one covers `documentation/`: the explore/benchmark programs
and design tools that live alongside the library's write-ups. Several
headers that no example reaches (direct or indirect) are exercised here
instead - this folder is where they're actually alive.

Scope: only `documentation/*/*.cpp` (and nested) files that `#include` a
`src/includes/` header. Python generator scripts (`documentation/Metronome`,
`fit*.py`, etc.) are out of scope - they don't touch the C++ library.

## Headers used by documentation programs

| Header | Used by | CMake target | Built? |
|---|---|---|---|
| Analysis/FftMisc.h | KarplusStrong/KarplusStrongExplore.cpp, Filters/PoleMixing/PoleMixingExplore.cpp, Wavetables/WavetablesExplore.cpp | KarplusStrongExplore, PoleMixingExplore, WavetablesExplore | yes |
| Analysis/FrequencyScale.h | OfflineSpectrogram/OfflineSpectrogramExplore.cpp | OfflineSpectrogramExplore | yes |
| Analysis/HarmonicSpectrum.h | HarmonicSpectrum/HarmonicSpectrumExplore.cpp | HarmonicSpectrumExplore | yes |
| Analysis/MelColumns.h | MelColumns/MelColumnsExplore.cpp | MelColumnsExplore | yes |
| Analysis/OfflineStft.h | OfflineSpectrogram/OfflineSpectrogramExplore.cpp | OfflineSpectrogramExplore | yes |
| Analysis/Spectrogram.h | Wavetables/WavetablesExplore.cpp | WavetablesExplore | yes |
| Analysis/SimpleStats.h | Filters/BandpassImpulses/BpImpulseExplore.cpp, ResoVoiceExplore.cpp | BandpassImpulseExplore, ResoVoiceExplore | yes |
| Analysis/NoteSegmenter.h | NoteSegmenter/NoteSegmenterExplore.cpp | NoteSegmenterExplore | yes |
| Analysis/NoteVerifier.h | NoteSegmenter/NoteVerifierExplore.cpp | NoteVerifierExplore | yes |
| Analysis/Slicer.h | Slicer/SlicerExplore.cpp | SlicerExplore | yes |
| Analysis/ZeroCrossings.h | Filters/BandpassImpulses/BpImpulseExplore.cpp | BandpassImpulseExplore | yes |
| Filters/BiquadResoBP.h | Filters/BandpassImpulses/BpImpulseExplore.cpp, BpParallelPerformance.cpp | BandpassImpulseExplore, BandpassImpulsePerformance | yes |
| Filters/BiquadResoBPParallelSIMD.h | same two files | same two targets | yes |
| Filters/BiquadResoBandPassParallel.h | same two files | same two targets | yes |
| Analysis/WaveformOverview.h | OfflineSpectrogram/OfflineSpectrogramExplore.cpp | OfflineSpectrogramExplore | yes |
| Analysis/PitchNoteTracker.h | YinPitch/StampedYinExplore.cpp, YinPitch/StampedYinGuitarExplore.cpp | StampedYinExplore, StampedYinGuitarExplore | yes |
| Analysis/StampedYinPitchDetector.h | YinPitch/StampedYinExplore.cpp, YinPitch/StampedYinGuitarExplore.cpp | StampedYinExplore, StampedYinGuitarExplore | yes |
| Analysis/YinPitchDetector.h | YinPitch/StampedYinExplore.cpp (noise comparison) | StampedYinExplore | yes |
| Filters/LinkwitzRileySplit.h | Filters/LinkwitzRileySplit/LinkwitzRileySplitExplore.cpp | LinkwitzRileySplitExplore | yes |
| Filters/OnePoleFilter.h | Filters/OnePoleFilter/OnePoleExplore.cpp, Parameters/OnePoleSmootherExplore.cpp | OnePoleExplore, OnePoleSmootherExplore | yes |
| Filters/TunedComb.h | Filters/TunedComb/TunedCombExplore.cpp | TunedCombExplore | yes |
| NonLinear/KorenTube.h | NonLinear/TubeStages/TubeStagesExplore.cpp | TubeStagesExplore | yes |
| NonLinear/GridCoupling.h | NonLinear/TubeStages/TubeStagesExplore.cpp | TubeStagesExplore | yes |
| NonLinear/TabulatedCurve.h | NonLinear/TubeStages/TubeStagesExplore.cpp | TubeStagesExplore | yes |
| NonLinear/TriodeStage.h | NonLinear/TubeStages/TubeStagesExplore.cpp | TubeStagesExplore | yes |
| NonLinear/PushPullPowerStage.h | NonLinear/TubeStages/TubeStagesExplore.cpp | TubeStagesExplore | yes |
| Filters/CombResonator.h | Filters/TunedComb/TunedCombExplore.cpp | TunedCombExplore | yes |
| Filters/PeakTunedPoleMixing.h | Filters/PoleMixing/PeakTunedExplore.cpp | PeakTunedExplore | yes |
| Filters/PoleMixingFilter.h | Filters/PoleMixing/PoleMixingExplore.cpp | PoleMixingExplore | yes |
| Filters/SvfResoBP.h | Filters/BandpassImpulses/BpImpulseExplore.cpp | BandpassImpulseExplore | yes |
| Generators/ExcitationTechnique.h | KarplusStrong/KarplusStrongExplore.cpp | KarplusStrongExplore | yes |
| Generators/KarplusStrongVoice.h | KarplusStrong/KarplusStrongExplore.cpp | KarplusStrongExplore | yes |
| Generators/Excitation.h | Filters/BandpassImpulses/BpImpulseExplore.cpp | BandpassImpulseExplore | yes |
| Generators/RandomStyle/VelvetCrackle.h | VelvetNoise/VelvetNoise.cpp | VelvetNoise | yes |
| Generators/ResoGenerator.h | Filters/BandpassImpulses/BpImpulseExplore.cpp, ResoVoiceExplore.cpp | BandpassImpulseExplore, ResoVoiceExplore | yes |
| Generators/OrnsteinUhlenbeckProcess.h | OrnsteinUhlenbeck/OrnsteinUhlenbeckTimeline.cpp | OrnsteinUhlenbeckTimeline | yes |
| Generators/ExactOrnsteinUhlenbeck.h | OrnsteinUhlenbeck/ExactOrnsteinUhlenbeckExplore.cpp | ExactOrnsteinUhlenbeckExplore | yes |
| Numbers/Random.h | OrnsteinUhlenbeck/ExactOrnsteinUhlenbeckExplore.cpp (and through Generators/ExactOrnsteinUhlenbeck.h) | ExactOrnsteinUhlenbeckExplore | yes |
| Generators/AdsEnvelope.h | Generators/EnvelopeCurveExplore.cpp | EnvelopeCurveExplore | yes |
| Parameters/CutoffTrajectory.h | Filters/PoleMixing/PeakTunedExplore.cpp | PeakTunedExplore | yes |
| Parameters/OnePoleSmoother.h | Parameters/OnePoleSmootherExplore.cpp | OnePoleSmootherExplore | yes |
| Numbers/Convert.h | KarplusStrongExplore.cpp, BpImpulseExplore.cpp, ResoVoiceExplore.cpp | KarplusStrongExplore, BandpassImpulseExplore, ResoVoiceExplore | yes |
| Wavetables/WaveTableOscillator.h | Wavetables/WavetablesExplore.cpp | WavetablesExplore | yes |
| Wavetables/WaveTableStorage.h | Wavetables/WavetablesExplore.cpp | WavetablesExplore | yes |
| AudioFile/SaveWav.h | BirdSynth/SyrinxExplore.cpp | SyrinxExplore | yes |
| Generators/SyrinxNormalForm.h | BirdSynth/SyrinxCalibrate.cpp | SyrinxCalibrate | yes |
| Generators/SyrinxOscillator.h | BirdSynth/SyrinxExplore.cpp | SyrinxExplore | yes |

## Not used by examples, but alive here

Cross-referencing against `examples/DSP_MODULES_USED.md`'s "not used"
tables: these headers were marked unused by any example (direct or
indirect) but do get compiled and exercised by a documentation program.

| Header | Why it looked unused | Actually exercised by |
|---|---|---|
| Analysis/SimpleStats.h | no example includes it, nothing pulls it in transitively | BpImpulseExplore, ResoVoiceExplore |
| Analysis/ZeroCrossings.h | same | BpImpulseExplore |
| Filters/BiquadResoBPParallelSIMD.h | standalone SIMD alternative, no example uses it | BpImpulseExplore, BandpassImpulsePerformance (this is literally its performance-comparison benchmark) |
| Filters/BiquadResoBandPassParallel.h | same | BpImpulseExplore, BandpassImpulsePerformance |
| Filters/TunedComb.h | no example includes it | TunedCombExplore |
| NonLinear/TriodeStage.h, NonLinear/PushPullPowerStage.h | new, no example includes them yet (jaypacks-dwarf-dsp ports them) | TubeStagesExplore |
| NonLinear/KorenTube.h, NonLinear/GridCoupling.h, NonLinear/TabulatedCurve.h | only through the two stages | TubeStagesExplore |
| Generators/Excitation.h | superseded by ExcitationTechnique.h in the examples | BpImpulseExplore |
| Generators/RandomStyle/VelvetCrackle.h | no example includes it | VelvetNoise |

So of the 6 truly "not used by any example" headers previously flagged in
Generators/Analysis/Filters, only `Generators/AttackRamp.h`,
`Generators/FileIo/ReadResoVoice.h`, `Generators/JuliaWalk.h`, and
`Generators/ResoParallelSIMD.h` remain unreferenced anywhere in the repo
outside of tests.

## Removed as stale

Three dead files that used to live here were removed as part of a
documentation cleanup pass: `documentation/Reverbs/FDN/
performanceFdnWalshAndBlockDelay.cpp` (plus its `CMakeLists.txt`) compared
five now-deleted `FdnTank*` variants to find the fastest - a question
already answered by `FdnTankBlockDelayWalshSIMD` being the one that
survived into `src/includes/Reverbs/` - and it referenced headers that no
longer exist. `documentation/Filters/BandpassImpulses/
BpImpulseExplore.Old.cpp` and `BpParaPerformanceSize.cpp` were both
superseded, unbuilt drafts. None of the three ever counted as "used" here;
their removal doesn't change any row above. `Reverbs/FdnReverb.h` remains
unreferenced anywhere in the repo outside of tests.

## Generator tools, not consumers

Two documentation folders don't *use* the listed library headers so much as
*produce* them - worth noting so they aren't mistaken for consumers:

- `documentation/Filters/SincFilterDesign/` regenerates the windowed-sinc
  coefficient tables (`sinc_*.h`) that live in
  `src/includes/Filters/Sinc/`. Its own `sinc_*.h`/`SincFilter.h` files are
  local copies used only to develop the generator, not includes of the
  library's copies.
- `documentation/Filters/PoleMixing/fitPoleMixingCorrections.py` produces
  `src/includes/Filters/PoleMixingCorrections_generated.h`.

Both are Python tools with no CMake target of their own (aside from
`PoleMixingExplore.cpp`, which separately *does* consume the library's
`PoleMixingFilter.h`, as listed above).
