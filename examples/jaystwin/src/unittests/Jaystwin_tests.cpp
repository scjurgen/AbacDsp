#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <gtest/gtest.h>
#include <numbers>
#include <random>
#include <utility>
#include <vector>

#include "impl/JaysTwinImpl.h"
#include "impl/TwinAmp.h"

namespace
{
constexpr float kFs{48000.0f};
constexpr size_t kSecond{48000};

struct Knobs
{
    float gain{3.0f};
    float reverb{0.0f};
    size_t quality{2};
};

[[nodiscard]] double toDb(const double gain)
{
    return 20.0 * std::log10(std::max(std::abs(gain), 1e-12));
}

/// The test chord (six open strings, eight harmonics each) at this peak.
[[nodiscard]] std::vector<float> chord(const size_t length, const double peak)
{
    const std::array<double, 6> notes{82.41, 110.0, 146.83, 196.0, 246.94, 329.63};
    std::vector<double> s(length);
    double top = 0.0;
    for (size_t i = 0; i < length; ++i)
    {
        for (const double f : notes)
        {
            for (int k = 1; k <= 8; ++k)
            {
                const double phase = 2.0 * std::numbers::pi * f * k * static_cast<double>(i) / kFs + k;
                s[i] += std::sin(phase) / (0.5 * k * k + 0.5);
            }
        }
        top = std::max(top, std::abs(s[i]));
    }
    std::vector<float> out(length);
    std::ranges::transform(s, out.begin(), [&](const double v) { return static_cast<float>(v * peak / top); });
    return out;
}

void apply(TwinAmp& amp, const Knobs& k)
{
    amp.setGain(k.gain);
    amp.setReverb(k.reverb);
    amp.setQuality(k.quality);
    amp.reset();
}

/// The left output side, for reading the state a test inspects.
[[nodiscard]] const TwinSide& left(const TwinAmp& amp)
{
    return amp.side(AbacDsp::TwinCabinetSide::Left);
}

/// The left channel of the amp for a mono block.
void processLeft(TwinAmp& amp, const std::span<const float> in, const std::span<float> out)
{
    for (size_t i = 0; i < in.size(); ++i)
    {
        out[i] = amp.stepStereo(in[i]).first;
    }
}

[[nodiscard]] std::vector<float> run(const std::vector<float>& in, const Knobs& k, const float dwell = 0.0f,
                                     const SideVoicing voicing = SideVoicing::Individual)
{
    TwinAmp amp{kFs, voicing};
    apply(amp, k);
    amp.setDwell(dwell);
    amp.reset();
    std::vector<float> out(in.size());
    processLeft(amp, in, out);
    return out;
}

/// Level of the wet path in dB against the dry amp, from sample `from` on.
[[nodiscard]] double wetDb(const std::vector<float>& in, Knobs k, const size_t from,
                           const SideVoicing voicing = SideVoicing::Matched)
{
    const float reverb = k.reverb;
    k.reverb = 0.0f;
    const auto dry = run(in, k, 0.0f, voicing);
    k.reverb = reverb;
    const auto wet = run(in, k, 0.0f, voicing);
    double d = 0.0;
    double w = 0.0;
    for (size_t i = from; i < in.size(); ++i)
    {
        d += static_cast<double>(dry[i]) * dry[i];
        w += static_cast<double>(wet[i] - dry[i]) * (wet[i] - dry[i]);
    }
    return 10.0 * std::log10(w / d);
}

/// The amp on silence at this reverb, the kick switch set to each value at its sample.
[[nodiscard]] std::vector<float> kicked(const size_t length, const std::vector<std::pair<size_t, bool>>& presses,
                                        const float reverb, const size_t quality = 2)
{
    TwinAmp amp{kFs};
    amp.setReverb(reverb);
    amp.setQuality(quality);
    amp.reset();
    std::vector<float> out(length);
    for (size_t i = 0; i < length; ++i)
    {
        for (const auto& [at, value] : presses)
        {
            if (at == i)
            {
                amp.setKick(value);
            }
        }
        out[i] = amp.stepStereo(0.0f).first;
    }
    return out;
}

[[nodiscard]] float peakBetween(const std::vector<float>& x, const size_t from, const size_t to)
{
    float peak = 0.0f;
    for (size_t i = from; i < to; ++i)
    {
        peak = std::max(peak, std::abs(x[i]));
    }
    return peak;
}

struct Tremolo
{
    float speed{5.0f};
    float intensity{0.0f};
    float organic{0.0f};
};

void setTremolo(TwinAmp& amp, const Tremolo& t)
{
    amp.setTremoloSpeed(t.speed);
    amp.setTremoloIntensity(t.intensity);
    amp.setTremoloOrganic(t.organic);
    amp.reset();
}

[[nodiscard]] std::vector<float> runTremolo(const std::vector<float>& in, const Tremolo& t)
{
    TwinAmp amp{kFs};
    amp.setGain(7.0f);
    setTremolo(amp, t);
    std::vector<float> out(in.size());
    processLeft(amp, in, out);
    return out;
}

/// RMS of each 10 ms block in dB, from sample `from` on.
[[nodiscard]] std::vector<double> blockRmsDb(const std::vector<float>& x, const size_t from)
{
    constexpr size_t kBlock{480};
    std::vector<double> levels;
    for (size_t start = from; start + kBlock <= x.size(); start += kBlock)
    {
        double sum = 0.0;
        for (size_t i = start; i < start + kBlock; ++i)
        {
            sum += static_cast<double>(x[i]) * x[i];
        }
        levels.push_back(10.0 * std::log10(std::max(sum / kBlock, 1e-20)));
    }
    return levels;
}

/// Falling crossings of the level halfway between the loudest and the quietest block.
[[nodiscard]] size_t dipCount(const std::vector<double>& levels)
{
    const auto [low, high] = std::ranges::minmax(levels);
    const double middle = 0.5 * (low + high);
    size_t count = 0;
    for (size_t i = 1; i < levels.size(); ++i)
    {
        count += (levels[i - 1] >= middle && levels[i] < middle) ? 1 : 0;
    }
    return count;
}
} // namespace

TEST(TwinAmpTest, TremoloKnobRunsGeometricallyBetweenTheMeasuredSpeeds)
{
    EXPECT_NEAR(TwinAmp::tremoloRateForKnob(0.0f), 3.748f, 1e-3f);
    EXPECT_NEAR(TwinAmp::tremoloRateForKnob(10.0f), 11.68f, 1e-3f);
    EXPECT_NEAR(TwinAmp::tremoloRateForKnob(5.0f), std::sqrt(3.748f * 11.68f), 1e-3f);
    EXPECT_LT(TwinAmp::tremoloRateForKnob(4.0f), TwinAmp::tremoloRateForKnob(6.0f));
}

TEST(TwinAmpTest, TremoloIntensityZeroLeavesTheAmpUntouched)
{
    const auto in = chord(2 * kSecond, 0.25);
    const auto plain = runTremolo(in, Tremolo{});
    EXPECT_EQ(runTremolo(in, Tremolo{9.0f, 0.0f, 10.0f}), plain);
    EXPECT_EQ(runTremolo(in, Tremolo{0.0f, 0.0f, 0.0f}), plain);
}

TEST(TwinAmpTest, TremoloDipsTheLevelAtTheSpeedRate)
{
    const auto in = chord(4 * kSecond, 0.25);
    for (const float speed : {0.0f, 10.0f})
    {
        const auto levels = blockRmsDb(runTremolo(in, Tremolo{speed, 10.0f, 0.0f}), kSecond);
        const auto [low, high] = std::ranges::minmax(levels);
        EXPECT_GT(high - low, 15.0) << speed;
        const double seconds = static_cast<double>(levels.size()) * 0.01;
        EXPECT_NEAR(static_cast<double>(dipCount(levels)) / seconds, TwinAmp::tremoloRateForKnob(speed), 0.5) << speed;
    }
    std::vector<float> tone(4 * kSecond);
    for (size_t i = 0; i < tone.size(); ++i)
    {
        tone[i] = 0.25f * std::sin(2.0f * std::numbers::pi_v<float> * 1000.0f * static_cast<float>(i) / kFs);
    }
    const auto plain = blockRmsDb(runTremolo(tone, Tremolo{0.0f, 0.0f, 0.0f}), kSecond);
    const auto [low, high] = std::ranges::minmax(plain);
    EXPECT_LT(high - low, 1.0);
}

TEST(TwinAmpTest, TremoloChopsTheReverbTail)
{
    auto in = chord(kSecond / 5, 0.25);
    in.resize(4 * kSecond, 0.0f);
    const auto tail = [&in](const float intensity)
    {
        TwinAmp amp{kFs};
        amp.setGain(7.0f);
        amp.setReverb(6.0f);
        setTremolo(amp, Tremolo{0.0f, intensity, 0.0f});
        std::vector<float> out(in.size());
        processLeft(amp, in, out);
        return blockRmsDb(out, kSecond * 3 / 5);
    };

    const auto off = tail(0.0f);
    const auto on = tail(10.0f);
    std::vector<double> gainDb(off.size());
    std::ranges::transform(on, off, gainDb.begin(), std::minus<double>{});
    const auto [low, high] = std::ranges::minmax(gainDb);
    EXPECT_GT(high - low, 15.0);
    const double seconds = static_cast<double>(gainDb.size()) * 0.01;
    EXPECT_NEAR(static_cast<double>(dipCount(gainDb)) / seconds, TwinAmp::tremoloRateForKnob(0.0f), 0.5);
}

TEST(TwinAmpTest, ResetRestartsTheTremolo)
{
    const auto in = chord(kSecond, 0.25);
    const Tremolo tremolo{6.0f, 10.0f, 10.0f};
    TwinAmp used{kFs};
    used.setGain(7.0f);
    setTremolo(used, tremolo);
    std::vector<float> scratch(in.size());
    processLeft(used, in, scratch);
    used.reset();
    std::vector<float> again(in.size());
    processLeft(used, in, again);

    EXPECT_EQ(again, runTremolo(in, tremolo));
}

TEST(TwinAmpTest, ResetGivesTheRestState)
{
    TwinAmp amp{kFs};
    amp.setGain(11.0f);
    for (size_t i = 0; i < 4800; ++i)
    {
        static_cast<void>(amp.stepStereo(i % 3 == 0 ? 0.9f : -0.4f));
    }
    amp.reset();
    EXPECT_EQ(left(amp).getStages().power.capacitorVoltageA(), 0.0);
    EXPECT_EQ(left(amp).getStages().v4b.capacitorVoltage(), 0.0);
    for (size_t i = 0; i < 4800; ++i)
    {
        EXPECT_EQ(amp.stepStereo(0.0f).first, 0.0f);
    }
}

TEST(TwinAmpTest, ReverbZeroIsExactlyTheDryAmp)
{
    const auto in = chord(24000, 0.25);
    const Knobs dry{7.0f, 0.0f, 2};
    TwinAmp other{kFs};
    other.setSpring(1);
    other.setDecay(4.0f);
    apply(other, dry);
    other.setDwell(12.0f);
    other.reset();
    std::vector<float> otherOut(in.size());
    processLeft(other, in, otherOut);
    EXPECT_EQ(run(in, dry), otherOut);
    EXPECT_NE(run(in, Knobs{7.0f, 2.0f, 2}), otherOut);
}

TEST(TwinAmpTest, WetAtReverbTenIsSixteenAndAHalfDbBelowTheDry)
{
    const double expected = 0.2 + 20.0 * std::log10(0.3 / 2.0);
    EXPECT_NEAR(wetDb(chord(6 * kSecond, 0.25), Knobs{3.0f, 10.0f, 2}, 3 * kSecond), expected, 0.5);
}

TEST(TwinAmpTest, ReverbKnobIsTheLinearPot)
{
    const auto in = chord(2 * kSecond, 0.0025);
    const double full = wetDb(in, Knobs{3.0f, 10.0f, 2}, kSecond);
    EXPECT_NEAR(wetDb(in, Knobs{3.0f, 5.0f, 2}, kSecond) - full, 20.0 * std::log10(0.5), 0.05);
    EXPECT_NEAR(wetDb(in, Knobs{3.0f, 1.0f, 2}, kSecond) - full, -20.0, 0.05);
}

TEST(TwinAmpTest, SettingsSetTheTank)
{
    TwinAmp amp{kFs};
    EXPECT_EQ(left(amp).getSpring().tank().springCount, 2u);
    amp.setSpring(1);
    EXPECT_EQ(left(amp).getSpring().tank().springCount, 3u);
    EXPECT_EQ(left(amp).getEconSpring().tank().springCount, 3u);
    amp.setSpring(2);
    EXPECT_EQ(left(amp).getSpring().tank().springCount, 1u);
    amp.setSpring(7);
    EXPECT_EQ(left(amp).getSpring().tank().springCount, 1u);
    amp.setDecay(0.5f);
    EXPECT_FLOAT_EQ(left(amp).getSpring().decay().seconds, TwinAmp::kMinDecay);
    amp.setDecay(9.0f);
    EXPECT_FLOAT_EQ(left(amp).getEconSpring().decay().seconds, TwinAmp::kMaxDecay);
    const auto three = TwinAmp::springType(1, TwinAmp::kHighSections);
    EXPECT_FLOAT_EQ(three.springs[1].roundTripSeconds, 0.056f * 1.07f);
    EXPECT_FLOAT_EQ(three.springs[2].transitionHz, 4300.0f * 1.05f);
    for (size_t i = 0; i < 3; ++i)
    {
        EXPECT_EQ(three.springs[i].highSections, 0u);
    }
}

TEST(TwinAmpTest, EconRunsHalfTheSectionsPerSpring)
{
    TwinAmp amp{kFs};
    EXPECT_EQ(left(amp).getQuality(), TwinAmp::ReverbQuality::High);
    amp.setQuality(1);
    EXPECT_EQ(left(amp).getQuality(), TwinAmp::ReverbQuality::Econ);
    amp.setQuality(9);
    EXPECT_EQ(left(amp).getQuality(), TwinAmp::ReverbQuality::High);
    EXPECT_EQ(left(amp).getSpring().tank().springs[0].lowSections, TwinAmp::kHighSections);
    EXPECT_EQ(left(amp).getEconSpring().tank().springs[0].lowSections, TwinAmp::kEconSections);
}

TEST(TwinAmpTest, EconWetLevelIsHighs)
{
    const auto in = chord(6 * kSecond, 0.25);
    const double high = wetDb(in, Knobs{3.0f, 10.0f, 2}, 3 * kSecond);
    EXPECT_NEAR(wetDb(in, Knobs{3.0f, 10.0f, 1}, 3 * kSecond), high, 0.2);
}

TEST(TwinAmpTest, QualityOffIsExactlyReverbZeroAndIgnoresTheKick)
{
    const auto in = chord(kSecond, 0.25);
    EXPECT_EQ(run(in, Knobs{7.0f, 10.0f, 0}, 12.0f), run(in, Knobs{7.0f, 0.0f, 2}));
    EXPECT_EQ(kicked(kSecond, {{0, true}, {100, false}}, 10.0f, 0), kicked(kSecond, {}, 0.0f));
}

TEST(TwinAmpTest, AKickCrashesThroughTheWetPath)
{
    const size_t length = 3 * kSecond;
    const auto quiet = kicked(length, {}, 10.0f);
    EXPECT_TRUE(std::ranges::all_of(quiet, [](const float x) { return x == 0.0f; }));
    const auto crash = kicked(length, {{0, true}, {100, false}}, 10.0f);
    const double first = toDb(static_cast<double>(peakBetween(crash, 0, kSecond)));
    const double last = toDb(static_cast<double>(peakBetween(crash, 2 * kSecond, length)));
    EXPECT_GT(first, -40.0);
    EXPECT_LT(first, 6.0);
    EXPECT_LT(last, first - 20.0);
    EXPECT_EQ(kicked(length, {{0, true}, {100, false}}, 0.0f), kicked(length, {}, 0.0f));
}

TEST(TwinAmpTest, OnlyARisingEdgeKicks)
{
    const size_t length = 2 * kSecond;
    const auto once = kicked(length, {{0, true}}, 10.0f);
    EXPECT_EQ(kicked(length, {{0, true}, {kSecond, true}}, 10.0f), once);
    EXPECT_NE(kicked(length, {{0, true}, {24000, false}, {kSecond, true}}, 10.0f), once);
}

TEST(TwinAmpTest, EconKickCrashes)
{
    const size_t length = 3 * kSecond;
    const auto crash = kicked(length, {{0, true}, {100, false}}, 10.0f, 1);
    const float early = peakBetween(crash, 0, kSecond);
    EXPECT_GT(toDb(static_cast<double>(early)), -40.0);
    EXPECT_LT(toDb(static_cast<double>(early)), 6.0);
    EXPECT_LT(peakBetween(crash, 2 * kSecond, length), early);
}

TEST(TwinAmpTest, QualitySwitchStopsTheTailAndStaysFinite)
{
    for (const auto& [from, to] : {std::pair<size_t, size_t>{2, 1}, {1, 2}, {2, 0}, {0, 2}})
    {
        std::vector<float> in = chord(3 * kSecond, 0.25);
        std::fill(in.begin() + kSecond, in.end(), 0.0f);
        TwinAmp amp{kFs};
        amp.setReverb(10.0f);
        amp.setQuality(from);
        amp.reset();
        std::vector<float> out(in.size());
        const size_t at = 72000;
        processLeft(amp, std::span<const float>{in}.first(at), std::span<float>{out}.first(at));
        amp.setQuality(to);
        processLeft(amp, std::span<const float>{in}.subspan(at), std::span<float>{out}.subspan(at));
        for (size_t i = at + 4800; i < out.size(); ++i)
        {
            ASSERT_TRUE(std::isfinite(out[i]));
            EXPECT_LT(std::abs(out[i]), 1e-5f) << from << " " << to;
        }
    }
}

TEST(TwinAmpTest, CabinetSwitchStaysFiniteAndChangesTheSound)
{
    const auto in = chord(kSecond, 0.25);
    TwinAmp jensen{kFs};
    TwinAmp bludo{kFs};
    bludo.setCabinet(1);
    std::vector<float> a(in.size());
    std::vector<float> b(in.size());
    processLeft(jensen, in, a);
    processLeft(bludo, in, b);
    EXPECT_NE(a, b);
    EXPECT_TRUE(std::ranges::all_of(b, [](const float x) { return std::isfinite(x); }));
    EXPECT_EQ(left(bludo).getCabinetType(), AbacDsp::TwinCabinetType::Bludotone);
}

TEST(TwinAmpTest, VolumeIsThePotFromOneAndAHalfToTenAndBeyond)
{
    EXPECT_NEAR(TwinAmp::volumeForGain(10.0f), 1.0f, 1e-6f);
    EXPECT_NEAR(TwinAmp::volumeForGain(11.0f) / TwinAmp::volumeForGain(10.0f), TwinAmp::kElevenGain, 1e-5f);
    EXPECT_LT(TwinAmp::volumeForGain(0.0f), TwinAmp::volumeForGain(3.0f));
    EXPECT_FLOAT_EQ(TwinAmp::potForGain(10.0f), 1.0f);
}

namespace
{
double rmsOf(const std::vector<float>& x, const size_t from = 0)
{
    double sum = 0.0;
    for (size_t i = from; i < x.size(); ++i)
    {
        sum += static_cast<double>(x[i]) * static_cast<double>(x[i]);
    }
    return std::sqrt(sum / static_cast<double>(x.size() - from));
}

struct Compressor
{
    float threshold{0.0f};
    float ratio{1.0f};
    float attack{20.0f};
    float release{100.0f};
    float makeup{0.0f};
};

[[nodiscard]] std::vector<float> runCompressor(const std::vector<float>& in, const Compressor& c)
{
    TwinAmp amp{kFs};
    amp.setReverb(0.0f);
    amp.setCompressorThreshold(c.threshold);
    amp.setCompressorRatio(c.ratio);
    amp.setCompressorAttack(c.attack);
    amp.setCompressorRelease(c.release);
    amp.setCompressorMakeup(c.makeup);
    amp.reset();
    std::vector<float> out(in.size());
    processLeft(amp, in, out);
    return out;
}

struct StereoRun
{
    std::vector<float> left;
    std::vector<float> right;
};

[[nodiscard]] StereoRun runChorus(const std::vector<float>& in, const float speed, const float depth,
                                  const SideVoicing voicing = SideVoicing::Individual)
{
    TwinAmp amp{kFs, voicing};
    amp.setReverb(0.0f);
    amp.setChorusSpeed(speed);
    amp.setChorusDepth(depth);
    amp.reset();
    StereoRun out;
    for (const float x : in)
    {
        const auto [l, r] = amp.stepStereo(x);
        out.left.push_back(l);
        out.right.push_back(r);
    }
    return out;
}
}

TEST(TwinAmpTest, CompressorAtRatioOneLeavesTheAmpUntouched)
{
    const auto in = chord(kSecond, 0.25);
    const auto plain = runCompressor(in, Compressor{});
    EXPECT_EQ(runCompressor(in, Compressor{-60.0f, 1.0f, 5.0f, 1000.0f, 0.0f}), plain);
    EXPECT_EQ(run(in, Knobs{}), plain);
}

TEST(TwinAmpTest, CompressorLowersTheLevelAboveItsThreshold)
{
    const auto in = chord(2 * kSecond, 0.25);
    const double plain = rmsOf(runCompressor(in, Compressor{}), kSecond);
    const double squeezed = rmsOf(runCompressor(in, Compressor{-40.0f, 10.0f, 20.0f, 100.0f, 0.0f}), kSecond);
    EXPECT_LT(toDb(squeezed / plain), -3.0);
}

TEST(TwinAmpTest, MakeupIsAGainInFrontOfThePreamp)
{
    const auto in = chord(kSecond, 0.1);
    const float gain = std::pow(10.0f, 12.0f / 20.0f);
    std::vector<float> louder(in.size());
    std::ranges::transform(in, louder.begin(), [gain](const float v) { return v * gain; });
    EXPECT_EQ(runCompressor(in, Compressor{0.0f, 1.0f, 20.0f, 100.0f, 12.0f}), runCompressor(louder, Compressor{}));
}

TEST(TwinAmpTest, ChorusDepthZeroFeedsBothSidesTheSameSignal)
{
    const auto in = chord(kSecond, 0.25);
    const auto plain = run(in, Knobs{});
    EXPECT_EQ(runChorus(in, 7.0f, 0.0f).left, plain);
    const StereoRun matched = runChorus(in, 7.0f, 0.0f, SideVoicing::Matched);
    EXPECT_EQ(matched.left, matched.right);
}

TEST(TwinAmpTest, MatchedSidesStayIdenticalWithReverbAndTremolo)
{
    TwinAmp amp{kFs, SideVoicing::Matched};
    amp.setGain(7.0f);
    amp.setReverb(6.0f);
    amp.setTremoloIntensity(8.0f);
    amp.setTremoloOrganic(4.0f);
    amp.reset();
    for (const float x : chord(kSecond, 0.25))
    {
        const auto [l, r] = amp.stepStereo(x);
        ASSERT_EQ(l, r);
    }
}

TEST(TwinAmpTest, IndividualSidesDifferOnlyByTheirCabinets)
{
    const auto in = chord(2 * kSecond, 0.25);
    TwinAmp amp{kFs};
    amp.setReverb(0.0f);
    amp.reset();
    double difference = 0.0;
    double level = 0.0;
    for (size_t i = 0; i < in.size(); ++i)
    {
        const auto [l, r] = amp.stepStereo(in[i]);
        if (i >= kSecond)
        {
            difference += static_cast<double>(l - r) * static_cast<double>(l - r);
            level += static_cast<double>(l) * static_cast<double>(l);
        }
    }
    EXPECT_GT(toDb(std::sqrt(difference / level)), -30.0);
    EXPECT_LT(toDb(std::sqrt(difference / level)), -10.0);
}

TEST(TwinAmpTest, ChorusWidensTheAmpAndKeepsItsLevel)
{
    const auto in = chord(3 * kSecond, 0.25);
    const auto plain = run(in, Knobs{});
    const StereoRun out = runChorus(in, 5.0f, 10.0f);
    const double dry = rmsOf(plain, kSecond);
    double difference = 0.0;
    for (size_t i = kSecond; i < in.size(); ++i)
    {
        const double d = static_cast<double>(out.left[i]) - static_cast<double>(out.right[i]);
        difference += d * d;
    }
    difference = std::sqrt(difference / static_cast<double>(in.size() - kSecond));
    EXPECT_GT(toDb(difference / dry), -12.0);
    for (const auto* channel : {&out.left, &out.right})
    {
        const double level = toDb(rmsOf(*channel, kSecond) / dry);
        EXPECT_GT(level, -2.0);
        EXPECT_LT(level, 4.0);
    }
}

TEST(TwinAmpTest, TurningTheChorusDepthBackToZeroLetsBothSidesConverge)
{
    TwinAmp amp{kFs, SideVoicing::Matched};
    amp.setReverb(0.0f);
    amp.setChorusDepth(10.0f);
    amp.reset();
    const auto in = chord(5 * kSecond, 0.25);
    for (size_t i = 0; i < kSecond; ++i)
    {
        static_cast<void>(amp.stepStereo(in[i]));
    }
    amp.setChorusDepth(0.0f);
    double difference = 0.0;
    double level = 0.0;
    for (size_t i = kSecond; i < in.size(); ++i)
    {
        const auto [l, r] = amp.stepStereo(in[i]);
        if (i >= 4 * kSecond)
        {
            difference += static_cast<double>(l - r) * static_cast<double>(l - r);
            level += static_cast<double>(l) * static_cast<double>(l);
        }
    }
    EXPECT_LT(toDb(std::sqrt(difference / level)), -60.0);
}

namespace
{
struct Tails
{
    std::vector<float> left;
    std::vector<float> right;
};

/// The reverb tails of both sides after a noise burst at Reverb 10, from 0.4 s after the burst for 1.5 s.
[[nodiscard]] Tails reverbTails(const SideVoicing voicing, const size_t quality = 2)
{
    TwinAmp amp{kFs, voicing};
    amp.setReverb(10.0f);
    amp.setQuality(quality);
    amp.reset();
    std::mt19937 random{7};
    std::uniform_real_distribution<float> noise{-0.3f, 0.3f};
    const size_t burst = kSecond / 5;
    const size_t from = burst + 2 * burst;
    Tails tails;
    for (size_t i = 0; i < from + 3 * kSecond / 2; ++i)
    {
        const auto [l, r] = amp.stepStereo(i < burst ? noise(random) : 0.0f);
        if (i >= from)
        {
            tails.left.push_back(l);
            tails.right.push_back(r);
        }
    }
    return tails;
}

[[nodiscard]] double correlation(const std::vector<float>& a, const std::vector<float>& b)
{
    double ab = 0.0;
    double aa = 0.0;
    double bb = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
    {
        ab += static_cast<double>(a[i]) * static_cast<double>(b[i]);
        aa += static_cast<double>(a[i]) * static_cast<double>(a[i]);
        bb += static_cast<double>(b[i]) * static_cast<double>(b[i]);
    }
    return ab / std::sqrt(aa * bb);
}
}

TEST(TwinAmpTest, TheTwoTanksAreDetunedInOppositeDirections)
{
    TwinAmp amp{kFs};
    const auto leftSpring = amp.side(AbacDsp::TwinCabinetSide::Left).getSpring().tank().springs[0];
    const auto rightSpring = amp.side(AbacDsp::TwinCabinetSide::Right).getSpring().tank().springs[0];
    EXPECT_NEAR(leftSpring.roundTripSeconds, (1.0f - TwinAmp::kTankSpread) * 0.056f, 1e-6f);
    EXPECT_NEAR(rightSpring.roundTripSeconds, (1.0f + TwinAmp::kTankSpread) * 0.056f, 1e-6f);
    TwinAmp matched{kFs, SideVoicing::Matched};
    EXPECT_EQ(matched.side(AbacDsp::TwinCabinetSide::Left).getSpring().tank().springs[0].roundTripSeconds,
              matched.side(AbacDsp::TwinCabinetSide::Right).getSpring().tank().springs[0].roundTripSeconds);
}

TEST(TwinAmpTest, TheTwoTanksReturnDecorrelatedReverbWithinADbOfTheSingleTank)
{
    const Tails matched = reverbTails(SideVoicing::Matched);
    const Tails individual = reverbTails(SideVoicing::Individual);
    EXPECT_NEAR(correlation(matched.left, matched.right), 1.0, 1e-9);
    EXPECT_LT(std::abs(correlation(individual.left, individual.right)), 0.3);
    const double reference = rmsOf(matched.left);
    EXPECT_NEAR(toDb(rmsOf(individual.left) / reference), 0.0, 1.0);
    EXPECT_NEAR(toDb(rmsOf(individual.right) / reference), 0.0, 1.0);
}

TEST(TwinAmpTest, TheDetuneKeepsEconsLevelAgainstHighOnBothSides)
{
    const auto econAgainstHigh = [](const SideVoicing voicing, const bool left)
    {
        const Tails high = reverbTails(voicing, 2);
        const Tails econ = reverbTails(voicing, 1);
        return left ? toDb(rmsOf(econ.left) / rmsOf(high.left)) : toDb(rmsOf(econ.right) / rmsOf(high.right));
    };
    const double matched = econAgainstHigh(SideVoicing::Matched, true);
    EXPECT_NEAR(econAgainstHigh(SideVoicing::Individual, true), matched, 0.3);
    EXPECT_NEAR(econAgainstHigh(SideVoicing::Individual, false), matched, 0.3);
}

TEST(TwinAmpTest, ResetClearsTheChorus)
{
    TwinAmp amp{kFs};
    amp.setChorusDepth(10.0f);
    amp.reset();
    for (const float x : chord(kSecond / 2, 0.25))
    {
        static_cast<void>(amp.stepStereo(x));
    }
    amp.reset();
    for (int i = 0; i < 4000; ++i)
    {
        const auto [l, r] = amp.stepStereo(0.0f);
        EXPECT_EQ(l, 0.0f);
        EXPECT_EQ(r, 0.0f);
    }
}

TEST(JaysTwinImplTest, StereoInputIsMixedToMonoAndTheChannelsAreTheAmpsSides)
{
    constexpr size_t kBlock{16};
    JaysTwinImpl<kBlock> impl{kFs};
    TwinAmp reference{kFs};
    AbacDsp::AudioBuffer<2, kBlock> in;
    AbacDsp::AudioBuffer<2, kBlock> out;
    for (size_t block = 0; block < 200; ++block)
    {
        std::array<float, kBlock> mono{};
        for (size_t i = 0; i < kBlock; ++i)
        {
            const auto n = static_cast<float>(block * kBlock + i);
            in(i, 0) = 0.2f * std::sin(0.03f * n);
            in(i, 1) = 0.1f * std::sin(0.05f * n);
            mono[i] = 0.5f * (in(i, 0) + in(i, 1));
        }
        impl.processBlock(in, out);
        for (size_t i = 0; i < kBlock; ++i)
        {
            const auto [expectedLeft, expectedRight] = reference.stepStereo(mono[i]);
            EXPECT_EQ(out(i, 0), expectedLeft);
            EXPECT_EQ(out(i, 1), expectedRight);
        }
    }
}

TEST(JaysTwinImplTest, ToneKnobsAreBipolarAroundTheAmpsNoon)
{
    constexpr size_t kBlock{16};
    JaysTwinImpl<kBlock> impl{kFs};
    TwinAmp reference{kFs};
    impl.setBass(-5.0f);
    impl.setMid(0.0f);
    impl.setTreble(5.0f);
    reference.setBass(0.0f);
    reference.setMid(5.0f);
    reference.setTreble(10.0f);
    AbacDsp::AudioBuffer<2, kBlock> in;
    AbacDsp::AudioBuffer<2, kBlock> out;
    for (size_t block = 0; block < 100; ++block)
    {
        for (size_t i = 0; i < kBlock; ++i)
        {
            in(i, 0) = 0.2f * std::sin(0.03f * static_cast<float>(block * kBlock + i));
            in(i, 1) = in(i, 0);
        }
        impl.processBlock(in, out);
        for (size_t i = 0; i < kBlock; ++i)
        {
            const auto [expectedLeft, expectedRight] = reference.stepStereo(in(i, 0));
            EXPECT_EQ(out(i, 0), expectedLeft);
            EXPECT_EQ(out(i, 1), expectedRight);
        }
    }
}

namespace
{
constexpr size_t kImplBlock{16};
constexpr size_t kWarmup{kSecond};
constexpr size_t kDelayedSamples{4800};
// The delay's read reaches its neighbours, so bit-exact comparisons stop this far before an echo.
constexpr size_t kInterpolationReach{4};

struct ImplRender
{
    std::vector<float> left;
    std::vector<float> right;
};

/// A silent warm-up (the knobs' glides settle), a chord burst of 0.1 s, then 1.5 s of silence; returns from the burst.
template <typename Setup>
[[nodiscard]] ImplRender renderImpl(Setup&& setup)
{
    JaysTwinImpl<kImplBlock> impl{kFs};
    setup(impl);
    const auto burst = chord(kSecond / 10, 0.25);
    const size_t total = kWarmup + kSecond / 10 + 3 * kSecond / 2;
    ImplRender out;
    AbacDsp::AudioBuffer<2, kImplBlock> in;
    AbacDsp::AudioBuffer<2, kImplBlock> block;
    for (size_t start = 0; start < total; start += kImplBlock)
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

[[nodiscard]] double largestDifference(const ImplRender& a, const ImplRender& b, const size_t from, const size_t to)
{
    double worst = 0.0;
    for (size_t i = from; i < to; ++i)
    {
        worst = std::max({worst, static_cast<double>(std::abs(a.left[i] - b.left[i])),
                          static_cast<double>(std::abs(a.right[i] - b.right[i]))});
    }
    return worst;
}

void setDelayOn(JaysTwinImpl<kImplBlock>& impl)
{
    impl.setDelayLeft(100.0f);
    impl.setDelayRight(100.0f);
    impl.setDelayMix(10.0f);
}

void setFeedbackPath(JaysTwinImpl<kImplBlock>& impl, const size_t path, const float value)
{
    switch (path)
    {
        case 0:
            impl.setFeedbackLeftToLeft(value);
            break;
        case 1:
            impl.setFeedbackRightToLeft(value);
            break;
        case 2:
            impl.setFeedbackLeftToRight(value);
            break;
        default:
            impl.setFeedbackRightToRight(value);
            break;
    }
}
}

TEST(JaysTwinImplTest, BothDelaysAreInvisibleAtMixZeroWhateverTheirOtherKnobs)
{
    const auto plain = renderImpl([](auto&) {});
    const auto knobbed = renderImpl(
        [](auto& impl)
        {
            impl.setDelayLeft(5000.0f);
            impl.setDelayRight(7000.0f);
            impl.setDelayTone(10.0f);
            for (size_t path = 0; path < 4; ++path)
            {
                setFeedbackPath(impl, path, 10.0f);
            }
            impl.setSlapTime(-200.0f);
            impl.setSlapSpread(3.0f);
        });
    EXPECT_EQ(largestDifference(plain, knobbed, 0, plain.left.size()), 0.0);
}

TEST(JaysTwinImplTest, ThePositiveSlapTimePutsTheEchoOnTheRightSpeakerOnly)
{
    const auto plain = renderImpl([](auto&) {});
    const auto slapped = renderImpl(
        [](auto& impl)
        {
            impl.setSlapTime(100.0f);
            impl.setSlapMix(10.0f);
            impl.setSlapSpread(10.0f);
        });
    for (size_t i = 0; i < plain.left.size(); ++i)
    {
        ASSERT_EQ(slapped.left[i], plain.left[i]) << i;
    }
    for (size_t i = 0; i < kDelayedSamples; ++i)
    {
        ASSERT_NEAR(slapped.right[i], 0.0f, 1e-6f) << "the dry sound is gone at Mix 10, the echo has not arrived";
    }
    for (size_t i = kDelayedSamples; i < plain.left.size(); ++i)
    {
        const float expected = 0.5f * (plain.left[i - kDelayedSamples] + plain.right[i - kDelayedSamples]);
        ASSERT_NEAR(slapped.right[i], expected, 1e-5f) << i;
    }
}

TEST(JaysTwinImplTest, TheNegativeSlapTimePutsTheEchoOnTheLeftSpeakerOnly)
{
    const auto plain = renderImpl([](auto&) {});
    const auto slapped = renderImpl(
        [](auto& impl)
        {
            impl.setSlapTime(-100.0f);
            impl.setSlapMix(10.0f);
            impl.setSlapSpread(10.0f);
        });
    for (size_t i = 0; i < plain.right.size(); ++i)
    {
        ASSERT_EQ(slapped.right[i], plain.right[i]) << i;
    }
    for (size_t i = kDelayedSamples; i < plain.left.size(); ++i)
    {
        const float expected = 0.5f * (plain.left[i - kDelayedSamples] + plain.right[i - kDelayedSamples]);
        ASSERT_NEAR(slapped.left[i], expected, 1e-5f) << i;
    }
}

TEST(JaysTwinImplTest, TheSlapSpreadKnobGivesTheOtherSpeakerAShare)
{
    const auto slapped = renderImpl(
        [](auto& impl)
        {
            impl.setSlapTime(100.0f);
            impl.setSlapMix(10.0f);
            impl.setSlapSpread(0.0f);
        });
    for (size_t i = kDelayedSamples; i < slapped.left.size(); ++i)
    {
        ASSERT_NEAR(slapped.left[i], slapped.right[i], 1e-5f) << "spread 0 is a mono slap";
    }
}

TEST(JaysTwinImplTest, TheDelayEchoesAfterItsTimeAndNotBefore)
{
    const auto off = renderImpl([](auto&) {});
    const auto on = renderImpl([](auto& impl) { setDelayOn(impl); });
    EXPECT_EQ(largestDifference(off, on, 0, kDelayedSamples), 0.0);
    EXPECT_GT(largestDifference(off, on, kDelayedSamples, 2 * kDelayedSamples), 0.01);
}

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
            impl.setDelayTone(10.0f);
        });
    EXPECT_EQ(largestDifference(dark, bright, 0, kDelayedSamples), 0.0);
    EXPECT_GT(largestDifference(dark, bright, kDelayedSamples, 2 * kDelayedSamples), 0.001);
}

TEST(JaysTwinImplTest, EachFeedbackKnobFeedsTheSecondEchoOnly)
{
    const auto none = renderImpl([](auto& impl) { setDelayOn(impl); });
    for (size_t path = 0; path < 4; ++path)
    {
        const auto fed = renderImpl(
            [path](auto& impl)
            {
                setDelayOn(impl);
                setFeedbackPath(impl, path, 8.0f);
            });
        EXPECT_EQ(largestDifference(none, fed, 0, 2 * kDelayedSamples - kInterpolationReach), 0.0) << path;
        EXPECT_GT(largestDifference(none, fed, 2 * kDelayedSamples, 3 * kDelayedSamples), 0.001) << path;
    }
}

TEST(JaysTwinImplTest, TheDelayTimesLeftAndRightAreIndependent)
{
    const auto off = renderImpl([](auto&) {});
    const auto on = renderImpl(
        [](auto& impl)
        {
            setDelayOn(impl);
            impl.setDelayRight(150.0f);
        });
    constexpr size_t kRightEcho{7200};
    for (size_t i = 0; i < kRightEcho - kInterpolationReach; ++i)
    {
        ASSERT_EQ(on.right[i], off.right[i]) << i;
    }
    for (size_t i = 0; i < kDelayedSamples - kInterpolationReach; ++i)
    {
        ASSERT_EQ(on.left[i], off.left[i]) << i;
    }
    double leftEcho = 0.0;
    double rightEcho = 0.0;
    for (size_t i = kDelayedSamples; i < kRightEcho; ++i)
    {
        leftEcho = std::max(leftEcho, static_cast<double>(std::abs(on.left[i] - off.left[i])));
    }
    for (size_t i = kRightEcho; i < kRightEcho + kDelayedSamples; ++i)
    {
        rightEcho = std::max(rightEcho, static_cast<double>(std::abs(on.right[i] - off.right[i])));
    }
    EXPECT_GT(leftEcho, 0.01);
    EXPECT_GT(rightEcho, 0.01);
}
