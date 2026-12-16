// Tests of the Jays Twin amp (TwinAmp) and of the plugin around it (JaysTwinImpl).
// A value that pins a result says where it comes from, next to the value.
// "As built": recorded from the code, a regression guard with no outside source. Rounding tolerances need none.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <gtest/gtest.h>
#include <numbers>
#include <numeric>
#include <random>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

#include "Numbers/Convert.h"
#include "impl/JaysTwinImpl.h"
#include "impl/TwinAmp.h"

namespace
{
constexpr float kFs{48000.0f};
constexpr size_t kSecond{static_cast<size_t>(kFs)};

[[nodiscard]] constexpr size_t samples(const size_t milliseconds)
{
    return milliseconds * kSecond / 1000;
}

// The plugin's block size in the tests.
constexpr size_t kImplBlock{16};

// Selections of the amp, by the index its setters take.
constexpr size_t kQualityOff{static_cast<size_t>(TwinAmp::ReverbQuality::Off)};
constexpr size_t kQualityEcon{static_cast<size_t>(TwinAmp::ReverbQuality::Econ)};
constexpr size_t kQualityHigh{static_cast<size_t>(TwinAmp::ReverbQuality::High)};
constexpr size_t kThreeSprings{1};
constexpr size_t kOneSpring{2};
constexpr size_t kBludotone{static_cast<size_t>(AbacDsp::TwinCabinetType::Bludotone)};
constexpr size_t kOutOfRange{9};

// Knob positions. Gain 3 is the gain of the reverb calibration, 7 drives the stages hard.
constexpr float kKnobMax{JaysTwinImpl<kImplBlock>::kKnobMax};
constexpr float kKnobCentre{0.5f * kKnobMax};
constexpr float kCleanGain{3.0f};
constexpr float kDrivenGain{7.0f};

// Peaks of the test chord. 0.25 (-12 dBFS) is the playing level of the reverb calibration.
constexpr double kPlayingPeak{0.25};
constexpr double kQuietPeak{0.1};
// Small enough that every stage stays linear.
constexpr double kSmallSignalPeak{0.0025};

// Floor of levelDb() (-240 dB), so that silence compares as a number.
constexpr double kSilenceGain{1e-12};
// Window of the block levels that the tremolo tests look at.
constexpr size_t kRmsWindow{samples(10)};

struct Knobs
{
    float gain{kCleanGain};
    float reverb{0.0f};
    size_t quality{kQualityHigh};
};

struct Tremolo
{
    float speed{kKnobCentre};
    float intensity{0.0f};
    float organic{0.0f};
};

struct Compressor
{
    float threshold{0.0f};
    float ratio{1.0f};
    float attack{20.0f};
    float release{100.0f};
    float makeup{0.0f};
};

struct Stereo
{
    std::vector<float> left;
    std::vector<float> right;
};

struct KickPress
{
    size_t at;
    bool pressed;
};

[[nodiscard]] double levelDb(const double gain)
{
    return Convert::gainToDb(std::max(std::abs(gain), kSilenceGain));
}

[[nodiscard]] double energy(const std::span<const float> x)
{
    return std::accumulate(x.begin(), x.end(), 0.0, [](const double sum, const float v)
                           { return sum + static_cast<double>(v) * static_cast<double>(v); });
}

[[nodiscard]] double rmsOf(const std::span<const float> x)
{
    return std::sqrt(energy(x) / static_cast<double>(x.size()));
}

/// RMS of a - b from sample `from` on.
[[nodiscard]] double differenceRms(const std::vector<float>& a, const std::vector<float>& b, const size_t from)
{
    std::vector<float> difference(a.size() - from);
    std::ranges::transform(std::span{a}.subspan(from), std::span{b}.subspan(from), difference.begin(), std::minus{});
    return rmsOf(difference);
}

[[nodiscard]] double largestDifference(const std::vector<float>& a, const std::vector<float>& b, const size_t from,
                                       const size_t to)
{
    return std::transform_reduce(
        a.begin() + from, a.begin() + to, b.begin() + from, 0.0, [](const double x, const double y)
        { return std::max(x, y); }, [](const float x, const float y) { return static_cast<double>(std::abs(x - y)); });
}

[[nodiscard]] double largestDifference(const Stereo& a, const Stereo& b, const size_t from, const size_t to)
{
    return std::max(largestDifference(a.left, b.left, from, to), largestDifference(a.right, b.right, from, to));
}

[[nodiscard]] float peakBetween(const std::vector<float>& x, const size_t from, const size_t to)
{
    return std::ranges::max(std::span{x}.subspan(from, to - from) |
                            std::views::transform([](const float v) { return std::abs(v); }));
}

[[nodiscard]] double correlation(const std::vector<float>& a, const std::vector<float>& b)
{
    const double cross =
        std::inner_product(a.begin(), a.end(), b.begin(), 0.0, std::plus{}, [](const float x, const float y)
                           { return static_cast<double>(x) * static_cast<double>(y); });
    return cross / std::sqrt(energy(a) * energy(b));
}

[[nodiscard]] float sineSample(const size_t n, const float hz, const float peak)
{
    return peak * std::sin(2.0f * std::numbers::pi_v<float> * hz * static_cast<float>(n) / kFs);
}

/// The test chord (six open strings, eight harmonics each) at this peak, as in the Dwarf pedal's tests.
[[nodiscard]] std::vector<float> chord(const size_t length, const double peak)
{
    constexpr int kHarmonics{8};
    // E2, A2, D3, G3, B3, E4 as MIDI notes.
    constexpr auto kOpenStrings = std::to_array({40, 45, 50, 55, 59, 64});
    std::vector<double> s(length);
    for (size_t i = 0; i < length; ++i)
    {
        for (const int note : kOpenStrings)
        {
            const double f = Convert::noteToFrequency<double>(note);
            for (int k = 1; k <= kHarmonics; ++k)
            {
                const double phase = 2.0 * std::numbers::pi * f * k * static_cast<double>(i) / kFs + k;
                s[i] += std::sin(phase) / (0.5 * k * k + 0.5);
            }
        }
    }
    const double top = std::ranges::max(s | std::views::transform([](const double v) { return std::abs(v); }));
    std::vector<float> out(length);
    std::ranges::transform(s, out.begin(), [&](const double v) { return static_cast<float>(v * peak / top); });
    return out;
}

[[nodiscard]] const TwinSide& leftSide(const TwinAmp& amp)
{
    return amp.side(AbacDsp::TwinCabinetSide::Left);
}

[[nodiscard]] const TwinSide& rightSide(const TwinAmp& amp)
{
    return amp.side(AbacDsp::TwinCabinetSide::Right);
}

/// The left channel of the amp for a mono block.
void processLeft(TwinAmp& amp, const std::span<const float> in, const std::span<float> out)
{
    for (size_t i = 0; i < in.size(); ++i)
    {
        out[i] = amp.stepStereo(in[i]).first;
    }
}

[[nodiscard]] Stereo processStereo(TwinAmp& amp, const std::span<const float> in)
{
    Stereo out;
    for (const float x : in)
    {
        const auto [left, right] = amp.stepStereo(x);
        out.left.push_back(left);
        out.right.push_back(right);
    }
    return out;
}

/// The left channel of a new amp with these settings.
[[nodiscard]] std::vector<float> run(const std::vector<float>& in, const Knobs& knobs, const float dwell = 0.0f,
                                     const SideVoicing voicing = SideVoicing::Individual)
{
    TwinAmp amp{kFs, voicing};
    amp.setGain(knobs.gain);
    amp.setReverb(knobs.reverb);
    amp.setQuality(knobs.quality);
    amp.setDwell(dwell);
    amp.reset();
    std::vector<float> out(in.size());
    processLeft(amp, in, out);
    return out;
}

/// Level of the wet path in dB against the dry amp, from sample `from` on: the output minus the output at Reverb 0.
[[nodiscard]] double wetDb(const std::vector<float>& in, const Knobs& knobs, const size_t from)
{
    Knobs dryKnobs{knobs};
    dryKnobs.reverb = 0.0f;
    const auto dry = run(in, dryKnobs, 0.0f, SideVoicing::Matched);
    const auto wet = run(in, knobs, 0.0f, SideVoicing::Matched);
    return levelDb(differenceRms(wet, dry, from) / rmsOf(std::span{dry}.subspan(from)));
}

/// The amp on silence at this reverb, the kick switch set to each value at its sample.
[[nodiscard]] std::vector<float> kicked(const size_t length, const std::vector<KickPress>& presses, const float reverb,
                                        const size_t quality = kQualityHigh)
{
    TwinAmp amp{kFs};
    amp.setReverb(reverb);
    amp.setQuality(quality);
    amp.reset();
    std::vector<float> out(length);
    for (size_t i = 0; i < length; ++i)
    {
        for (const auto& [at, pressed] : presses)
        {
            if (at == i)
            {
                amp.setKick(pressed);
            }
        }
        out[i] = amp.stepStereo(0.0f).first;
    }
    return out;
}

// The switch pressed at the start and released 100 samples later.
constexpr size_t kKickRelease{100};
const std::vector<KickPress> kOneKick{{0, true}, {kKickRelease, false}};

void setTremolo(TwinAmp& amp, const Tremolo& tremolo)
{
    amp.setTremoloSpeed(tremolo.speed);
    amp.setTremoloIntensity(tremolo.intensity);
    amp.setTremoloOrganic(tremolo.organic);
    amp.reset();
}

[[nodiscard]] std::vector<float> runTremolo(const std::vector<float>& in, const Tremolo& tremolo)
{
    TwinAmp amp{kFs};
    amp.setGain(kDrivenGain);
    setTremolo(amp, tremolo);
    std::vector<float> out(in.size());
    processLeft(amp, in, out);
    return out;
}

/// RMS of each window in dB, from sample `from` on.
[[nodiscard]] std::vector<double> blockRmsDb(const std::vector<float>& x, const size_t from)
{
    std::vector<double> levels;
    for (size_t start = from; start + kRmsWindow <= x.size(); start += kRmsWindow)
    {
        levels.push_back(levelDb(rmsOf(std::span{x}.subspan(start, kRmsWindow))));
    }
    return levels;
}

/// Dips per second: falling crossings of the level halfway between the loudest and the quietest block.
[[nodiscard]] double dipRate(const std::vector<double>& levels)
{
    const auto [low, high] = std::ranges::minmax(levels);
    const double middle = 0.5 * (low + high);
    const size_t count = std::transform_reduce(levels.begin(), levels.end() - 1, levels.begin() + 1, size_t{0},
                                               std::plus{}, [middle](const double before, const double now)
                                               { return size_t{before >= middle && now < middle}; });
    const double seconds = static_cast<double>(levels.size() * kRmsWindow) / kFs;
    return static_cast<double>(count) / seconds;
}

[[nodiscard]] double levelSwingDb(const std::vector<double>& levels)
{
    const auto [low, high] = std::ranges::minmax(levels);
    return high - low;
}

// Tremolo at full intensity: the least swing that counts as chopped, and the rate tolerance (both as built).
constexpr double kMinTremoloSwingDb{15.0};
constexpr double kDipRateToleranceHz{0.5};

[[nodiscard]] std::vector<float> runCompressor(const std::vector<float>& in, const Compressor& settings)
{
    TwinAmp amp{kFs};
    amp.setReverb(0.0f);
    amp.setCompressorThreshold(settings.threshold);
    amp.setCompressorRatio(settings.ratio);
    amp.setCompressorAttack(settings.attack);
    amp.setCompressorRelease(settings.release);
    amp.setCompressorMakeup(settings.makeup);
    amp.reset();
    std::vector<float> out(in.size());
    processLeft(amp, in, out);
    return out;
}

[[nodiscard]] Stereo runChorus(const std::vector<float>& in, const float speed, const float depth,
                               const SideVoicing voicing = SideVoicing::Individual)
{
    TwinAmp amp{kFs, voicing};
    amp.setReverb(0.0f);
    amp.setChorusSpeed(speed);
    amp.setChorusDepth(depth);
    amp.reset();
    return processStereo(amp, in);
}

/// Both reverb tails at Reverb 10 after 0.2 s of noise, from 0.4 s after the burst for 1.5 s.
[[nodiscard]] Stereo reverbTails(const SideVoicing voicing, const size_t quality = kQualityHigh)
{
    constexpr size_t kBurst{samples(200)};
    constexpr size_t kFrom{3 * kBurst};
    constexpr size_t kLength{samples(1500)};
    constexpr float kNoisePeak{0.3f};
    constexpr unsigned kSeed{7};

    TwinAmp amp{kFs, voicing};
    amp.setReverb(kKnobMax);
    amp.setQuality(quality);
    amp.reset();
    std::mt19937 random{kSeed};
    std::uniform_real_distribution<float> noise{-kNoisePeak, kNoisePeak};
    Stereo tails;
    for (size_t i = 0; i < kFrom + kLength; ++i)
    {
        const auto [left, right] = amp.stepStereo(i < kBurst ? noise(random) : 0.0f);
        if (i >= kFrom)
        {
            tails.left.push_back(left);
            tails.right.push_back(right);
        }
    }
    return tails;
}

/// The plugin's channels against a reference amp fed the mono mix of the same input, sample for sample.
template <typename Input>
void expectImplMatchesAmp(JaysTwinImpl<kImplBlock>& impl, TwinAmp& reference, const size_t blocks, Input&& input)
{
    AbacDsp::AudioBuffer<2, kImplBlock> in;
    AbacDsp::AudioBuffer<2, kImplBlock> out;
    for (size_t block = 0; block < blocks; ++block)
    {
        for (size_t i = 0; i < kImplBlock; ++i)
        {
            std::tie(in(i, 0), in(i, 1)) = input(block * kImplBlock + i);
        }
        impl.processBlock(in, out);
        for (size_t i = 0; i < kImplBlock; ++i)
        {
            const auto [left, right] = reference.stepStereo(0.5f * (in(i, 0) + in(i, 1)));
            ASSERT_EQ(out(i, 0), left);
            ASSERT_EQ(out(i, 1), right);
        }
    }
}

// Timing of renderImpl(): the knobs' glides settle, then a chord burst rings out.
constexpr size_t kWarmup{kSecond};
constexpr size_t kBurstLength{samples(100)};
constexpr size_t kRingOut{samples(1500)};

/// A silent warm-up, a chord burst, then silence; returns the plugin's output from the burst on.
template <typename Setup>
[[nodiscard]] Stereo renderImpl(Setup&& setup)
{
    JaysTwinImpl<kImplBlock> impl{kFs};
    setup(impl);
    const auto burst = chord(kBurstLength, kPlayingPeak);
    Stereo out;
    AbacDsp::AudioBuffer<2, kImplBlock> in;
    AbacDsp::AudioBuffer<2, kImplBlock> block;
    for (size_t start = 0; start < kWarmup + kBurstLength + kRingOut; start += kImplBlock)
    {
        for (size_t i = 0; i < kImplBlock; ++i)
        {
            const size_t n = start + i;
            const float x = n >= kWarmup && n < kWarmup + burst.size() ? burst[n - kWarmup] : 0.0f;
            in(i, 0) = x;
            in(i, 1) = x;
        }
        impl.processBlock(in, block);
        for (size_t i = 0; i < kImplBlock; ++i)
        {
            if (start + i >= kWarmup)
            {
                out.left.push_back(block(i, 0));
                out.right.push_back(block(i, 1));
            }
        }
    }
    return out;
}

// Echo time of the delay and slap tests, and a second time for the right delay.
constexpr size_t kEchoMs{100};
constexpr size_t kRightEchoMs{150};
constexpr size_t kEchoSamples{samples(kEchoMs)};
// The delay's read reaches its neighbours, so bit-exact comparisons stop this far before an echo.
constexpr size_t kInterpolationReach{4};
// An echo at Delay Mix 10 is far above this: it tells "an echo is there" from rounding (as built).
constexpr double kAudibleEcho{0.01};
constexpr double kAudibleChange{0.001};

void setDelayOn(JaysTwinImpl<kImplBlock>& impl)
{
    impl.setDelayLeft(static_cast<float>(kEchoMs));
    impl.setDelayRight(static_cast<float>(kEchoMs));
    impl.setDelayMix(kKnobMax);
}

using FeedbackSetter = void (JaysTwinImpl<kImplBlock>::*)(float);
constexpr auto kFeedbackSetters = std::to_array<FeedbackSetter>(
    {&JaysTwinImpl<kImplBlock>::setFeedbackLeftToLeft, &JaysTwinImpl<kImplBlock>::setFeedbackRightToLeft,
     &JaysTwinImpl<kImplBlock>::setFeedbackLeftToRight, &JaysTwinImpl<kImplBlock>::setFeedbackRightToRight});
} // namespace

// The tremolo's speed range is that of the traced envelope of a blackface Twin Reverb (documentation/JaysTwin);
// the knob runs geometrically, so its centre is the geometric mean of the ends.
TEST(TwinAmpTest, TremoloKnobRunsGeometricallyBetweenTheMeasuredSpeeds)
{
    constexpr float kMeasuredSlowestHz{3.748f};
    constexpr float kMeasuredFastestHz{11.68f};
    constexpr float kToleranceHz{1e-3f};

    EXPECT_NEAR(TwinAmp::tremoloRateForKnob(0.0f), kMeasuredSlowestHz, kToleranceHz);
    EXPECT_NEAR(TwinAmp::tremoloRateForKnob(kKnobMax), kMeasuredFastestHz, kToleranceHz);
    EXPECT_NEAR(TwinAmp::tremoloRateForKnob(kKnobCentre), std::sqrt(kMeasuredSlowestHz * kMeasuredFastestHz),
                kToleranceHz);
    EXPECT_LT(TwinAmp::tremoloRateForKnob(4.0f), TwinAmp::tremoloRateForKnob(6.0f));
}

// Intensity 0 must be a bit-exact bypass whatever Speed and Organic say, so the tremolo costs no tone when off.
TEST(TwinAmpTest, TremoloIntensityZeroLeavesTheAmpUntouched)
{
    const auto in = chord(2 * kSecond, kPlayingPeak);
    const auto plain = runTremolo(in, Tremolo{});
    EXPECT_EQ(runTremolo(in, {.speed = 9.0f, .intensity = 0.0f, .organic = kKnobMax}), plain);
    EXPECT_EQ(runTremolo(in, {.speed = 0.0f, .intensity = 0.0f, .organic = 0.0f}), plain);
}

// At full intensity the level dips once per cycle. The steady tone checks the measure itself: without
// intensity it must see (almost) no swing.
TEST(TwinAmpTest, TremoloDipsTheLevelAtTheSpeedRate)
{
    const auto in = chord(4 * kSecond, kPlayingPeak);
    for (const float speed : {0.0f, kKnobMax})
    {
        const auto levels = blockRmsDb(runTremolo(in, {.speed = speed, .intensity = kKnobMax}), kSecond);
        EXPECT_GT(levelSwingDb(levels), kMinTremoloSwingDb) << speed;
        EXPECT_NEAR(dipRate(levels), TwinAmp::tremoloRateForKnob(speed), kDipRateToleranceHz) << speed;
    }

    constexpr float kToneHz{1000.0f};
    // As built.
    constexpr double kMaxSteadySwingDb{1.0};
    std::vector<float> tone(4 * kSecond);
    for (size_t i = 0; i < tone.size(); ++i)
    {
        tone[i] = sineSample(i, kToneHz, static_cast<float>(kPlayingPeak));
    }
    const auto plain = blockRmsDb(runTremolo(tone, {.speed = 0.0f}), kSecond);
    EXPECT_LT(levelSwingDb(plain), kMaxSteadySwingDb);
}

// The tremolo sits behind the point where the reverb is mixed in, as on the Twin: it chops the tail too.
TEST(TwinAmpTest, TremoloChopsTheReverbTail)
{
    constexpr size_t kTailStart{samples(600)};
    auto in = chord(samples(200), kPlayingPeak);
    in.resize(4 * kSecond, 0.0f);
    const auto tail = [&in](const float intensity)
    {
        TwinAmp amp{kFs};
        amp.setGain(kDrivenGain);
        amp.setReverb(6.0f);
        setTremolo(amp, {.speed = 0.0f, .intensity = intensity});
        std::vector<float> out(in.size());
        processLeft(amp, in, out);
        return blockRmsDb(out, kTailStart);
    };

    const auto off = tail(0.0f);
    const auto on = tail(kKnobMax);
    std::vector<double> gainDb(off.size());
    std::ranges::transform(on, off, gainDb.begin(), std::minus<double>{});
    EXPECT_GT(levelSwingDb(gainDb), kMinTremoloSwingDb);
    EXPECT_NEAR(dipRate(gainDb), TwinAmp::tremoloRateForKnob(0.0f), kDipRateToleranceHz);
}

// reset() restarts the LFO, the lamp and the random drift, so a render after it repeats bit for bit.
TEST(TwinAmpTest, ResetRestartsTheTremolo)
{
    const auto in = chord(kSecond, kPlayingPeak);
    const Tremolo tremolo{.speed = 6.0f, .intensity = kKnobMax, .organic = kKnobMax};
    TwinAmp used{kFs};
    used.setGain(kDrivenGain);
    setTremolo(used, tremolo);
    std::vector<float> first(in.size());
    processLeft(used, in, first);
    used.reset();
    std::vector<float> again(in.size());
    processLeft(used, in, again);

    EXPECT_EQ(again, runTremolo(in, tremolo));
}

// A loud lopsided signal charges the capacitors of the power stage and V4B; reset() must discharge them,
// otherwise the next render starts with a thump.
TEST(TwinAmpTest, ResetGivesTheRestState)
{
    constexpr size_t kLength{samples(100)};
    constexpr float kLoudUp{0.9f};
    constexpr float kLoudDown{-0.4f};

    TwinAmp amp{kFs};
    amp.setGain(TwinAmp::kMaxGain);
    for (size_t i = 0; i < kLength; ++i)
    {
        static_cast<void>(amp.stepStereo(i % 3 == 0 ? kLoudUp : kLoudDown));
    }
    amp.reset();
    EXPECT_EQ(leftSide(amp).getStages().power.capacitorVoltageA(), 0.0);
    EXPECT_EQ(leftSide(amp).getStages().v4b.capacitorVoltage(), 0.0);
    for (size_t i = 0; i < kLength; ++i)
    {
        EXPECT_EQ(amp.stepStereo(0.0f).first, 0.0f);
    }
}

// At Reverb 0 the pot's wiper is at ground: nothing that the tank, its decay or the dwell do may reach the output.
TEST(TwinAmpTest, ReverbZeroIsExactlyTheDryAmp)
{
    const auto in = chord(samples(500), kPlayingPeak);
    const Knobs dry{.gain = kDrivenGain};
    TwinAmp other{kFs};
    other.setSpring(kThreeSprings);
    other.setDecay(TwinAmp::kMaxDecay);
    other.setGain(kDrivenGain);
    other.setReverb(0.0f);
    other.setDwell(TwinAmp::kMaxDwellDb);
    other.reset();
    std::vector<float> otherOut(in.size());
    processLeft(other, in, otherOut);
    EXPECT_EQ(run(in, dry), otherOut);
    EXPECT_NE(run(in, {.gain = kDrivenGain, .reverb = 2.0f}), otherOut);
}

// The tank gain was set by listening on the Dwarf pedal (2026-12-03): the Reverb 0.3 of a first calibration
// (Reverb 10 as loud as the dry amp, +0.2 dB) became the new Reverb 2. The pot is linear, so: 0.3 / 2.
TEST(TwinAmpTest, WetAtReverbTenHasTheCalibratedLevel)
{
    constexpr double kFirstCalibrationWetDb{0.2};
    constexpr double kCalibrationShare{0.3 / 2.0};
    // As on the Dwarf pedal, which measures 16.0 dB below the dry amp with the Jensen cabinet.
    constexpr double kToleranceDb{0.5};
    // The tank is filled after 3 of the 6 seconds.
    constexpr size_t kFilled{3 * kSecond};

    const double expected = kFirstCalibrationWetDb + Convert::gainToDb(kCalibrationShare);
    EXPECT_NEAR(wetDb(chord(6 * kSecond, kPlayingPeak), {.reverb = kKnobMax}, kFilled), expected, kToleranceDb);
}

// Robinette's AB763 layout marks the Reverb pot "100K Lin": the wet level follows the knob, -6 dB at half.
// Small signals keep every stage linear, so nothing else moves the ratio. The tolerance is as built.
TEST(TwinAmpTest, ReverbKnobIsTheLinearPot)
{
    constexpr float kTenth{1.0f};
    constexpr double kToleranceDb{0.05};
    const auto in = chord(2 * kSecond, kSmallSignalPeak);
    const double full = wetDb(in, {.reverb = kKnobMax}, kSecond);
    EXPECT_NEAR(wetDb(in, {.reverb = kKnobCentre}, kSecond) - full, Convert::gainToDb(0.5), kToleranceDb);
    EXPECT_NEAR(wetDb(in, {.reverb = kTenth}, kSecond) - full, Convert::gainToDb(0.1), kToleranceDb);
}

// Spring type and decay reach both tanks, out-of-range values clamp, and the three springs differ by 7 % in
// length and 5 % in transition frequency (TwinCircuit::springType) from the library's default spring.
TEST(TwinAmpTest, SettingsSetTheTank)
{
    constexpr float kBelowMinDecay{0.5f};
    constexpr float kAboveMaxDecay{9.0f};
    constexpr float kRoundTripSeconds{0.056f};
    constexpr float kTransitionHz{4300.0f};
    constexpr float kLongerSpring{1.07f};
    constexpr float kShorterSpringTransition{1.05f};

    TwinAmp amp{kFs};
    EXPECT_EQ(leftSide(amp).getSpring().tank().springCount, 2u);
    amp.setSpring(kThreeSprings);
    EXPECT_EQ(leftSide(amp).getSpring().tank().springCount, 3u);
    EXPECT_EQ(leftSide(amp).getEconSpring().tank().springCount, 3u);
    amp.setSpring(kOneSpring);
    EXPECT_EQ(leftSide(amp).getSpring().tank().springCount, 1u);
    amp.setSpring(kOutOfRange);
    EXPECT_EQ(leftSide(amp).getSpring().tank().springCount, 1u);
    amp.setDecay(kBelowMinDecay);
    EXPECT_FLOAT_EQ(leftSide(amp).getSpring().decay().seconds, TwinAmp::kMinDecay);
    amp.setDecay(kAboveMaxDecay);
    EXPECT_FLOAT_EQ(leftSide(amp).getEconSpring().decay().seconds, TwinAmp::kMaxDecay);

    const auto three = TwinAmp::springType(kThreeSprings, TwinAmp::kHighSections);
    EXPECT_FLOAT_EQ(three.springs[1].roundTripSeconds, kRoundTripSeconds * kLongerSpring);
    EXPECT_FLOAT_EQ(three.springs[2].transitionHz, kTransitionHz * kShorterSpringTransition);
    for (size_t i = 0; i < three.springCount; ++i)
    {
        EXPECT_EQ(three.springs[i].highSections, 0u);
    }
}

// Econ exists to halve the cost: half the sections (at half the rate), and High again for unknown values.
TEST(TwinAmpTest, EconRunsHalfTheSectionsPerSpring)
{
    TwinAmp amp{kFs};
    EXPECT_EQ(leftSide(amp).getQuality(), TwinAmp::ReverbQuality::High);
    amp.setQuality(kQualityEcon);
    EXPECT_EQ(leftSide(amp).getQuality(), TwinAmp::ReverbQuality::Econ);
    amp.setQuality(kOutOfRange);
    EXPECT_EQ(leftSide(amp).getQuality(), TwinAmp::ReverbQuality::High);
    EXPECT_EQ(leftSide(amp).getSpring().tank().springs[0].lowSections, TwinAmp::kHighSections);
    EXPECT_EQ(leftSide(amp).getEconSpring().tank().springs[0].lowSections, TwinAmp::kEconSections);
}

// Switching quality must not change how loud the reverb is; Econ's level is trimmed to High's (kEconTrimDb).
// The tolerance is as built.
TEST(TwinAmpTest, EconWetLevelIsHighs)
{
    constexpr double kToleranceDb{0.2};
    const auto in = chord(6 * kSecond, kPlayingPeak);
    const double high = wetDb(in, {.reverb = kKnobMax}, 3 * kSecond);
    EXPECT_NEAR(wetDb(in, {.reverb = kKnobMax, .quality = kQualityEcon}, 3 * kSecond), high, kToleranceDb);
}

// Off skips the wet path altogether: same output as Reverb 0, and the kick has no tank to hit.
TEST(TwinAmpTest, QualityOffIsExactlyReverbZeroAndIgnoresTheKick)
{
    const auto in = chord(kSecond, kPlayingPeak);
    EXPECT_EQ(run(in, {.gain = kDrivenGain, .reverb = kKnobMax, .quality = kQualityOff}, TwinAmp::kMaxDwellDb),
              run(in, {.gain = kDrivenGain}));
    EXPECT_EQ(kicked(kSecond, kOneKick, kKnobMax, kQualityOff), kicked(kSecond, {}, 0.0f));
}

// Silence in: a kick crashes loudly but below clipping, its tail falls by 20 dB within 2 s, and Reverb 0 mutes it.
// The level limits are as built.
TEST(TwinAmpTest, AKickCrashesThroughTheWetPath)
{
    constexpr double kMinCrashDb{-40.0};
    constexpr double kMaxCrashDb{6.0};
    constexpr double kMinTailFallDb{20.0};
    constexpr size_t kLength{3 * kSecond};

    const auto quiet = kicked(kLength, {}, kKnobMax);
    EXPECT_TRUE(std::ranges::all_of(quiet, [](const float x) { return x == 0.0f; }));
    const auto crash = kicked(kLength, kOneKick, kKnobMax);
    const double first = levelDb(peakBetween(crash, 0, kSecond));
    const double last = levelDb(peakBetween(crash, 2 * kSecond, kLength));
    EXPECT_GT(first, kMinCrashDb);
    EXPECT_LT(first, kMaxCrashDb);
    EXPECT_LT(last, first - kMinTailFallDb);
    EXPECT_EQ(kicked(kLength, kOneKick, 0.0f), kicked(kLength, {}, 0.0f));
}

// The switch kicks on press only: a held switch (the host repeats the value) must not kick again.
TEST(TwinAmpTest, OnlyARisingEdgeKicks)
{
    constexpr size_t kLength{2 * kSecond};
    const auto once = kicked(kLength, {{0, true}}, kKnobMax);
    EXPECT_EQ(kicked(kLength, {{0, true}, {kSecond, true}}, kKnobMax), once);
    EXPECT_NE(kicked(kLength, {{0, true}, {samples(500), false}, {kSecond, true}}, kKnobMax), once);
}

// The kick runs at the tank's rate, half in Econ: it must still crash and decay. The level limits are as built.
TEST(TwinAmpTest, EconKickCrashes)
{
    constexpr double kMinCrashDb{-40.0};
    constexpr double kMaxCrashDb{6.0};
    constexpr size_t kLength{3 * kSecond};

    const auto crash = kicked(kLength, kOneKick, kKnobMax, kQualityEcon);
    const float early = peakBetween(crash, 0, kSecond);
    EXPECT_GT(levelDb(early), kMinCrashDb);
    EXPECT_LT(levelDb(early), kMaxCrashDb);
    EXPECT_LT(peakBetween(crash, 2 * kSecond, kLength), early);
}

// A quality change clears the wet path: after a chord has stopped, nothing of the old tank may sound on.
// The first 100 ms after the switch are left to the output stage to settle; the silence limit is as built.
TEST(TwinAmpTest, QualitySwitchStopsTheTailAndStaysFinite)
{
    constexpr size_t kChordEnd{kSecond};
    constexpr size_t kSwitchAt{samples(1500)};
    constexpr size_t kSettle{samples(100)};
    constexpr float kSilent{1e-5f};
    constexpr auto kSwitches = std::to_array<std::pair<size_t, size_t>>({{kQualityHigh, kQualityEcon},
                                                                         {kQualityEcon, kQualityHigh},
                                                                         {kQualityHigh, kQualityOff},
                                                                         {kQualityOff, kQualityHigh}});

    for (const auto& [from, to] : kSwitches)
    {
        std::vector<float> in = chord(3 * kSecond, kPlayingPeak);
        std::ranges::fill(std::span{in}.subspan(kChordEnd), 0.0f);
        TwinAmp amp{kFs};
        amp.setReverb(kKnobMax);
        amp.setQuality(from);
        amp.reset();
        std::vector<float> out(in.size());
        processLeft(amp, std::span<const float>{in}.first(kSwitchAt), std::span<float>{out}.first(kSwitchAt));
        amp.setQuality(to);
        processLeft(amp, std::span<const float>{in}.subspan(kSwitchAt), std::span<float>{out}.subspan(kSwitchAt));
        for (size_t i = kSwitchAt + kSettle; i < out.size(); ++i)
        {
            ASSERT_TRUE(std::isfinite(out[i]));
            EXPECT_LT(std::abs(out[i]), kSilent) << from << " " << to;
        }
    }
}

// The cabinet choice reaches the output: the two models sound different and neither blows up.
TEST(TwinAmpTest, CabinetSwitchStaysFiniteAndChangesTheSound)
{
    const auto in = chord(kSecond, kPlayingPeak);
    TwinAmp jensen{kFs};
    TwinAmp bludo{kFs};
    bludo.setCabinet(kBludotone);
    std::vector<float> jensenOut(in.size());
    std::vector<float> bludoOut(in.size());
    processLeft(jensen, in, jensenOut);
    processLeft(bludo, in, bludoOut);
    EXPECT_NE(jensenOut, bludoOut);
    EXPECT_TRUE(std::ranges::all_of(bludoOut, [](const float x) { return std::isfinite(x); }));
    EXPECT_EQ(leftSide(bludo).getCabinetType(), AbacDsp::TwinCabinetType::Bludotone);
}

// The Gain knob is the volume pot, open at 10. 11 is beyond the real amp: kElevenGain more drive.
TEST(TwinAmpTest, VolumeIsThePotFromOneAndAHalfToTenAndBeyond)
{
    constexpr float kTolerance{1e-6f};
    constexpr float kRatioTolerance{1e-5f};

    EXPECT_NEAR(TwinAmp::volumeForGain(10.0f), 1.0f, kTolerance);
    EXPECT_NEAR(TwinAmp::volumeForGain(TwinAmp::kMaxGain) / TwinAmp::volumeForGain(10.0f), TwinAmp::kElevenGain,
                kRatioTolerance);
    EXPECT_LT(TwinAmp::volumeForGain(0.0f), TwinAmp::volumeForGain(kCleanGain));
    EXPECT_FLOAT_EQ(TwinAmp::potForGain(10.0f), 1.0f);
}

// Ratio 1 with makeup 0 dB is the compressor's bypass, whatever threshold and times say: bit for bit.
TEST(TwinAmpTest, CompressorAtRatioOneLeavesTheAmpUntouched)
{
    const auto in = chord(kSecond, kPlayingPeak);
    const auto plain = runCompressor(in, Compressor{});
    EXPECT_EQ(runCompressor(in, {.threshold = -60.0f, .ratio = 1.0f, .attack = 5.0f, .release = 1000.0f}), plain);
    EXPECT_EQ(run(in, Knobs{}), plain);
}

// A low threshold and a high ratio must be audible in the amp's output, not only in the compressor (as built).
TEST(TwinAmpTest, CompressorLowersTheLevelAboveItsThreshold)
{
    constexpr double kMinReductionDb{3.0};
    const auto in = chord(2 * kSecond, kPlayingPeak);
    const auto plain = runCompressor(in, Compressor{});
    const auto squeezed = runCompressor(in, {.threshold = -40.0f, .ratio = 10.0f});
    const double change = rmsOf(std::span{squeezed}.subspan(kSecond)) / rmsOf(std::span{plain}.subspan(kSecond));
    EXPECT_LT(levelDb(change), -kMinReductionDb);
}

// Makeup drives the preamp harder, like a louder guitar; it is not an output volume.
TEST(TwinAmpTest, MakeupIsAGainInFrontOfThePreamp)
{
    constexpr float kMakeupDb{12.0f};
    const auto in = chord(kSecond, kQuietPeak);
    const float gain = Convert::dbToGain(kMakeupDb);
    std::vector<float> louder(in.size());
    std::ranges::transform(in, louder.begin(), [gain](const float v) { return v * gain; });
    EXPECT_EQ(runCompressor(in, {.makeup = kMakeupDb}), runCompressor(louder, Compressor{}));
}

// Depth 0 switches the chorus off completely: the left side is the amp without chorus, bit for bit.
TEST(TwinAmpTest, ChorusDepthZeroFeedsBothSidesTheSameSignal)
{
    constexpr float kSpeed{7.0f};
    const auto in = chord(kSecond, kPlayingPeak);
    const auto plain = run(in, Knobs{});
    EXPECT_EQ(runChorus(in, kSpeed, 0.0f).left, plain);
    const Stereo matched = runChorus(in, kSpeed, 0.0f, SideVoicing::Matched);
    EXPECT_EQ(matched.left, matched.right);
}

// With matched cabinets and tanks nothing else may differ between the sides: one tremolo serves both.
TEST(TwinAmpTest, MatchedSidesStayIdenticalWithReverbAndTremolo)
{
    TwinAmp amp{kFs, SideVoicing::Matched};
    amp.setGain(kDrivenGain);
    amp.setReverb(6.0f);
    amp.setTremoloIntensity(8.0f);
    amp.setTremoloOrganic(4.0f);
    amp.reset();
    for (const float x : chord(kSecond, kPlayingPeak))
    {
        const auto [left, right] = amp.stepStereo(x);
        ASSERT_EQ(left, right);
    }
}

// The two cabinet variants are meant to be heard as width, not as two different amps.
// The limits for the left-right difference against the left level are as built.
TEST(TwinAmpTest, IndividualSidesDifferOnlyByTheirCabinets)
{
    constexpr double kMinDifferenceDb{-30.0};
    constexpr double kMaxDifferenceDb{-10.0};
    TwinAmp amp{kFs};
    amp.setReverb(0.0f);
    amp.reset();
    const Stereo out = processStereo(amp, chord(2 * kSecond, kPlayingPeak));
    const double difference =
        levelDb(differenceRms(out.left, out.right, kSecond) / rmsOf(std::span{out.left}.subspan(kSecond)));
    EXPECT_GT(difference, kMinDifferenceDb);
    EXPECT_LT(difference, kMaxDifferenceDb);
}

// Full depth must widen (the sides differ) without a jump in loudness on either side. The limits are as built.
TEST(TwinAmpTest, ChorusWidensTheAmpAndKeepsItsLevel)
{
    constexpr double kMinWidthDb{-12.0};
    constexpr double kMaxLossDb{-2.0};
    constexpr double kMaxBoostDb{4.0};
    const auto in = chord(3 * kSecond, kPlayingPeak);
    const auto plain = run(in, Knobs{});
    const Stereo out = runChorus(in, kKnobCentre, kKnobMax);
    const double dry = rmsOf(std::span{plain}.subspan(kSecond));
    EXPECT_GT(levelDb(differenceRms(out.left, out.right, kSecond) / dry), kMinWidthDb);
    for (const auto* channel : {&out.left, &out.right})
    {
        const double level = levelDb(rmsOf(std::span{*channel}.subspan(kSecond)) / dry);
        EXPECT_GT(level, kMaxLossDb);
        EXPECT_LT(level, kMaxBoostDb);
    }
}

// Turning Depth down mid-signal must end in the bypass, not freeze the delay taps apart. The limit is as built.
TEST(TwinAmpTest, TurningTheChorusDepthBackToZeroLetsBothSidesConverge)
{
    constexpr double kConvergedDb{-60.0};
    TwinAmp amp{kFs, SideVoicing::Matched};
    amp.setReverb(0.0f);
    amp.setChorusDepth(kKnobMax);
    amp.reset();
    const auto in = chord(5 * kSecond, kPlayingPeak);
    static_cast<void>(processStereo(amp, std::span{in}.first(kSecond)));
    amp.setChorusDepth(0.0f);
    const Stereo out = processStereo(amp, std::span{in}.subspan(kSecond));
    // Compared from the fourth second on.
    constexpr size_t kSettled{3 * kSecond};
    EXPECT_LT(levelDb(differenceRms(out.left, out.right, kSettled) / rmsOf(std::span{out.left}.subspan(kSettled))),
              kConvergedDb);
}

// Equal input must not give equal reverb: the spring round trips are kTankSpread shorter on the left and longer
// on the right. Matched voicing keeps them equal.
TEST(TwinAmpTest, TheTwoTanksAreDetunedInOppositeDirections)
{
    constexpr float kRoundTripSeconds{0.056f};
    constexpr float kTolerance{1e-6f};
    TwinAmp amp{kFs};
    const auto leftSpring = leftSide(amp).getSpring().tank().springs[0];
    const auto rightSpring = rightSide(amp).getSpring().tank().springs[0];
    EXPECT_NEAR(leftSpring.roundTripSeconds, (1.0f - TwinAmp::kTankSpread) * kRoundTripSeconds, kTolerance);
    EXPECT_NEAR(rightSpring.roundTripSeconds, (1.0f + TwinAmp::kTankSpread) * kRoundTripSeconds, kTolerance);
    TwinAmp matched{kFs, SideVoicing::Matched};
    EXPECT_EQ(leftSide(matched).getSpring().tank().springs[0].roundTripSeconds,
              rightSide(matched).getSpring().tank().springs[0].roundTripSeconds);
}

// The point of the detune: decorrelated returns (the README measures about 0.1) at the loudness of one tank,
// within a dB. The correlation limit is as built.
TEST(TwinAmpTest, TheTwoTanksReturnDecorrelatedReverbWithinADbOfTheSingleTank)
{
    constexpr double kMaxCorrelation{0.3};
    constexpr double kIdenticalTolerance{1e-9};
    constexpr double kLevelToleranceDb{1.0};
    const Stereo matched = reverbTails(SideVoicing::Matched);
    const Stereo individual = reverbTails(SideVoicing::Individual);
    EXPECT_NEAR(correlation(matched.left, matched.right), 1.0, kIdenticalTolerance);
    EXPECT_LT(std::abs(correlation(individual.left, individual.right)), kMaxCorrelation);
    const double reference = rmsOf(matched.left);
    EXPECT_NEAR(levelDb(rmsOf(individual.left) / reference), 0.0, kLevelToleranceDb);
    EXPECT_NEAR(levelDb(rmsOf(individual.right) / reference), 0.0, kLevelToleranceDb);
}

// Econ's level trim was measured on one tank; it must hold for both detuned tanks (tolerance as built).
TEST(TwinAmpTest, TheDetuneKeepsEconsLevelAgainstHighOnBothSides)
{
    constexpr double kToleranceDb{0.3};
    const auto econAgainstHigh = [](const SideVoicing voicing, const bool left)
    {
        const Stereo high = reverbTails(voicing, kQualityHigh);
        const Stereo econ = reverbTails(voicing, kQualityEcon);
        return left ? levelDb(rmsOf(econ.left) / rmsOf(high.left)) : levelDb(rmsOf(econ.right) / rmsOf(high.right));
    };
    const double matched = econAgainstHigh(SideVoicing::Matched, true);
    EXPECT_NEAR(econAgainstHigh(SideVoicing::Individual, true), matched, kToleranceDb);
    EXPECT_NEAR(econAgainstHigh(SideVoicing::Individual, false), matched, kToleranceDb);
}

// reset() empties the chorus delay: silence in gives exact silence out.
TEST(TwinAmpTest, ResetClearsTheChorus)
{
    constexpr size_t kRestSamples{4000};
    TwinAmp amp{kFs};
    amp.setChorusDepth(kKnobMax);
    amp.reset();
    static_cast<void>(processStereo(amp, chord(samples(500), kPlayingPeak)));
    amp.reset();
    for (size_t i = 0; i < kRestSamples; ++i)
    {
        const auto [left, right] = amp.stepStereo(0.0f);
        EXPECT_EQ(left, 0.0f);
        EXPECT_EQ(right, 0.0f);
    }
}

// The amp is mono in: the plugin feeds it the mean of the two inputs and passes its two sides through.
// The two inputs are different tones, so that taking only one of them would fail.
TEST(JaysTwinImplTest, StereoInputIsMixedToMonoAndTheChannelsAreTheAmpsSides)
{
    constexpr size_t kBlocks{200};
    constexpr float kLeftHz{229.0f};
    constexpr float kRightHz{382.0f};
    JaysTwinImpl<kImplBlock> impl{kFs};
    TwinAmp reference{kFs};
    expectImplMatchesAmp(impl, reference, kBlocks, [](const size_t n)
                         { return std::pair{sineSample(n, kLeftHz, 0.2f), sineSample(n, kRightHz, 0.1f)}; });
}

// The plugin's tone knobs run -5 to +5 around noon; the amp's pots run 0 to 10.
TEST(JaysTwinImplTest, ToneKnobsAreBipolarAroundTheAmpsNoon)
{
    constexpr size_t kBlocks{100};
    constexpr float kToneHz{229.0f};
    constexpr float kEnd{JaysTwinImpl<kImplBlock>::kToneCentre};
    JaysTwinImpl<kImplBlock> impl{kFs};
    TwinAmp reference{kFs};
    impl.setBass(-kEnd);
    impl.setMid(0.0f);
    impl.setTreble(kEnd);
    reference.setBass(0.0f);
    reference.setMid(kKnobCentre);
    reference.setTreble(kKnobMax);
    expectImplMatchesAmp(impl, reference, kBlocks,
                         [](const size_t n)
                         {
                             const float x = sineSample(n, kToneHz, 0.2f);
                             return std::pair{x, x};
                         });
}

// Both delays behind the amp must be bit-exact bypasses at Mix 0, so that old patches keep their sound.
// The other knobs are set far from their defaults on purpose.
TEST(JaysTwinImplTest, BothDelaysAreInvisibleAtMixZeroWhateverTheirOtherKnobs)
{
    const auto plain = renderImpl([](auto&) {});
    const auto knobbed = renderImpl(
        [](auto& impl)
        {
            impl.setDelayLeft(5000.0f);
            impl.setDelayRight(7000.0f);
            impl.setDelayTone(kKnobMax);
            for (const auto setFeedback : kFeedbackSetters)
            {
                (impl.*setFeedback)(kKnobMax);
            }
            impl.setSlapTime(-200.0f);
            impl.setSlapSpread(3.0f);
        });
    EXPECT_EQ(largestDifference(plain, knobbed, 0, plain.left.size()), 0.0);
}

// Slap Mix is an equal-power crossfade: at 10 the right speaker carries only the echo of the mono sum, one slap
// time late, and the left one stays dry.
TEST(JaysTwinImplTest, ThePositiveSlapTimePutsTheEchoOnTheRightSpeakerOnly)
{
    constexpr float kDrySilent{1e-6f};
    constexpr float kEchoTolerance{1e-5f};
    const auto plain = renderImpl([](auto&) {});
    const auto slapped = renderImpl(
        [](auto& impl)
        {
            impl.setSlapTime(static_cast<float>(kEchoMs));
            impl.setSlapMix(kKnobMax);
            impl.setSlapSpread(kKnobMax);
        });
    for (size_t i = 0; i < plain.left.size(); ++i)
    {
        ASSERT_EQ(slapped.left[i], plain.left[i]) << i;
    }
    for (size_t i = 0; i < kEchoSamples; ++i)
    {
        ASSERT_NEAR(slapped.right[i], 0.0f, kDrySilent) << "the dry sound is gone at Mix 10, the echo has not arrived";
    }
    for (size_t i = kEchoSamples; i < plain.left.size(); ++i)
    {
        const float expected = 0.5f * (plain.left[i - kEchoSamples] + plain.right[i - kEchoSamples]);
        ASSERT_NEAR(slapped.right[i], expected, kEchoTolerance) << i;
    }
}

// The sign of the slap time chooses the speaker: negative is the mirror image on the left.
TEST(JaysTwinImplTest, TheNegativeSlapTimePutsTheEchoOnTheLeftSpeakerOnly)
{
    constexpr float kEchoTolerance{1e-5f};
    const auto plain = renderImpl([](auto&) {});
    const auto slapped = renderImpl(
        [](auto& impl)
        {
            impl.setSlapTime(-static_cast<float>(kEchoMs));
            impl.setSlapMix(kKnobMax);
            impl.setSlapSpread(kKnobMax);
        });
    for (size_t i = 0; i < plain.right.size(); ++i)
    {
        ASSERT_EQ(slapped.right[i], plain.right[i]) << i;
    }
    for (size_t i = kEchoSamples; i < plain.left.size(); ++i)
    {
        const float expected = 0.5f * (plain.left[i - kEchoSamples] + plain.right[i - kEchoSamples]);
        ASSERT_NEAR(slapped.left[i], expected, kEchoTolerance) << i;
    }
}

// Spread 0 puts the slap on both speakers alike: after the echo arrives the two sides carry the same signal.
TEST(JaysTwinImplTest, TheSlapSpreadKnobGivesTheOtherSpeakerAShare)
{
    constexpr float kSameTolerance{1e-5f};
    const auto slapped = renderImpl(
        [](auto& impl)
        {
            impl.setSlapTime(static_cast<float>(kEchoMs));
            impl.setSlapMix(kKnobMax);
            impl.setSlapSpread(0.0f);
        });
    for (size_t i = kEchoSamples; i < slapped.left.size(); ++i)
    {
        ASSERT_NEAR(slapped.left[i], slapped.right[i], kSameTolerance) << "spread 0 is a mono slap";
    }
}

// The dry sound is untouched until the first echo, which arrives after exactly the delay time.
TEST(JaysTwinImplTest, TheDelayEchoesAfterItsTimeAndNotBefore)
{
    const auto off = renderImpl([](auto&) {});
    const auto on = renderImpl([](auto& impl) { setDelayOn(impl); });
    EXPECT_EQ(largestDifference(off, on, 0, kEchoSamples), 0.0);
    EXPECT_GT(largestDifference(off, on, kEchoSamples, 2 * kEchoSamples), kAudibleEcho);
}

// The tone filter is in the delay's loop: it shapes the echoes and leaves the dry sound alone.
TEST(JaysTwinImplTest, TheDelayToneKnobChangesTheEchoNotTheDrySound)
{
    const auto dark = renderImpl(
        [](auto& impl)
        {
            setDelayOn(impl);
            impl.setDelayTone(0.0f);
        });
    const auto bright = renderImpl(
        [](auto& impl)
        {
            setDelayOn(impl);
            impl.setDelayTone(kKnobMax);
        });
    EXPECT_EQ(largestDifference(dark, bright, 0, kEchoSamples), 0.0);
    EXPECT_GT(largestDifference(dark, bright, kEchoSamples, 2 * kEchoSamples), kAudibleChange);
}

// Feedback can only be heard from the second echo on; each of the four paths must be connected.
TEST(JaysTwinImplTest, EachFeedbackKnobFeedsTheSecondEchoOnly)
{
    constexpr float kFeedback{8.0f};
    const auto none = renderImpl([](auto& impl) { setDelayOn(impl); });
    for (size_t path = 0; path < kFeedbackSetters.size(); ++path)
    {
        const auto fed = renderImpl(
            [path](auto& impl)
            {
                setDelayOn(impl);
                (impl.*kFeedbackSetters[path])(kFeedback);
            });
        EXPECT_EQ(largestDifference(none, fed, 0, 2 * kEchoSamples - kInterpolationReach), 0.0) << path;
        EXPECT_GT(largestDifference(none, fed, 2 * kEchoSamples, 3 * kEchoSamples), kAudibleChange) << path;
    }
}

// Changing the right time must move only the right echo: each side is untouched until its own echo.
TEST(JaysTwinImplTest, TheDelayTimesLeftAndRightAreIndependent)
{
    constexpr size_t kRightEchoSamples{samples(kRightEchoMs)};
    const auto off = renderImpl([](auto&) {});
    const auto on = renderImpl(
        [](auto& impl)
        {
            setDelayOn(impl);
            impl.setDelayRight(static_cast<float>(kRightEchoMs));
        });
    EXPECT_EQ(largestDifference(on.right, off.right, 0, kRightEchoSamples - kInterpolationReach), 0.0);
    EXPECT_EQ(largestDifference(on.left, off.left, 0, kEchoSamples - kInterpolationReach), 0.0);
    EXPECT_GT(largestDifference(on.left, off.left, kEchoSamples, kRightEchoSamples), kAudibleEcho);
    EXPECT_GT(largestDifference(on.right, off.right, kRightEchoSamples, kRightEchoSamples + kEchoSamples),
              kAudibleEcho);
}
