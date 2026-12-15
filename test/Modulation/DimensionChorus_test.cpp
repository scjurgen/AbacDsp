#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

#include "gtest/gtest.h"

#include "Modulation/DimensionChorus.h"
#include "Numbers/Random.h"

namespace AbacDsp::Test
{

namespace
{
constexpr float kSampleRate{48000.0f};

DimensionChorus make(const float speedHz, const float depthMs, const float sampleRate = kSampleRate)
{
    DimensionChorus chorus{sampleRate};
    chorus.setSpeedHz(speedHz);
    chorus.setDepthMs(depthMs);
    return chorus;
}

struct Stereo
{
    std::vector<float> left;
    std::vector<float> right;
};

Stereo run(DimensionChorus& chorus, const std::vector<float>& input)
{
    Stereo out;
    for (const float x : input)
    {
        const auto [l, r] = chorus.step(x);
        out.left.push_back(l);
        out.right.push_back(r);
    }
    return out;
}

std::vector<float> noise(const size_t length, const uint64_t seed)
{
    Random random{seed};
    std::vector<float> x(length);
    for (float& v : x)
    {
        v = 0.5f * (2.0f * random.uniform() - 1.0f);
    }
    return x;
}

double rms(const std::vector<float>& x, const size_t from = 0)
{
    double sum = 0.0;
    for (size_t i = from; i < x.size(); ++i)
    {
        sum += static_cast<double>(x[i]) * static_cast<double>(x[i]);
    }
    return std::sqrt(sum / static_cast<double>(x.size() - from));
}

double correlation(const std::vector<float>& a, const std::vector<float>& b, const size_t from)
{
    double ab = 0.0;
    double aa = 0.0;
    double bb = 0.0;
    for (size_t i = from; i < a.size(); ++i)
    {
        ab += static_cast<double>(a[i]) * static_cast<double>(b[i]);
        aa += static_cast<double>(a[i]) * static_cast<double>(a[i]);
        bb += static_cast<double>(b[i]) * static_cast<double>(b[i]);
    }
    return ab / std::sqrt(aa * bb);
}
}

TEST(DimensionChorusTest, DepthZeroIsOffBitForBit)
{
    DimensionChorus chorus = make(1.0f, 0.0f);
    for (const float x : noise(20000, 3))
    {
        const auto [l, r] = chorus.step(x);
        EXPECT_EQ(l, x);
        EXPECT_EQ(r, x);
    }
}

TEST(DimensionChorusTest, TapsSwingAroundTheirBaseDelaysAtTheirOwnRates)
{
    // 20 s at 1 Hz: tap A crosses its base 2 times a second, tap B 1.3 times as often.
    DimensionChorus chorus = make(1.0f, 3.0f);
    std::array<double, 2> low{1e9, 1e9};
    std::array<double, 2> high{-1e9, -1e9};
    std::array<double, 2> sum{};
    std::array<int, 2> crossings{};
    std::array<bool, 2> above{};
    const size_t samples = 20 * static_cast<size_t>(kSampleRate);
    for (size_t i = 0; i < samples; ++i)
    {
        static_cast<void>(chorus.step(0.0f));
        for (size_t tap = 0; tap < 2; ++tap)
        {
            const auto d = static_cast<double>(chorus.getTapDelayMs(tap));
            low[tap] = std::min(low[tap], d);
            high[tap] = std::max(high[tap], d);
            sum[tap] += d;
            const bool now = d > static_cast<double>(DimensionChorus::kBaseDelayMs[tap]);
            crossings[tap] += (i > 0 && now != above[tap]) ? 1 : 0;
            above[tap] = now;
        }
    }
    for (size_t tap = 0; tap < 2; ++tap)
    {
        const auto base = static_cast<double>(DimensionChorus::kBaseDelayMs[tap]);
        EXPECT_NEAR(high[tap], base + 3.0, 0.01) << tap;
        EXPECT_NEAR(low[tap], base - 3.0, 0.01) << tap;
        EXPECT_NEAR(sum[tap] / static_cast<double>(samples), base, 0.01) << tap;
    }
    EXPECT_NEAR(crossings[0], 40, 1);
    EXPECT_NEAR(crossings[1], 52, 1);
}

TEST(DimensionChorusTest, ImpulseArrivesAtTheTapDelaysWithOppositeSigns)
{
    // Depth 0.25 ms at speed 0: the taps sit at their base delay (tap B starts a quarter cycle in, plus the depth).
    DimensionChorus chorus = make(0.0f, 0.25f);
    std::vector<float> impulse(4800, 0.0f);
    impulse[0] = 1.0f;
    const Stereo out = run(chorus, impulse);
    const auto peakAt = [](const std::vector<float>& x)
    {
        size_t at = 1;
        for (size_t i = 1; i < x.size(); ++i)
        {
            at = std::abs(x[i]) > std::abs(x[at]) ? i : at;
        }
        return at;
    };
    const size_t left = peakAt(out.left);
    const size_t right = peakAt(out.right);
    EXPECT_NEAR(static_cast<double>(left) / kSampleRate * 1000.0, 9.0, 0.02);
    EXPECT_NEAR(static_cast<double>(right) / kSampleRate * 1000.0, 14.25, 0.02);
    EXPECT_GT(out.left[left], 0.0f);
    EXPECT_LT(out.right[right], 0.0f);
}

TEST(DimensionChorusTest, ChannelsAreDecorrelatedAndKeepTheirLevel)
{
    DimensionChorus chorus = make(0.6f, 3.0f);
    const std::vector<float> in = noise(10 * static_cast<size_t>(kSampleRate), 9);
    const Stereo out = run(chorus, in);
    const size_t from = static_cast<size_t>(kSampleRate);
    EXPECT_LT(correlation(out.left, out.right, from), 0.7);
    const double inputRms = rms(in, from);
    for (const auto* channel : {&out.left, &out.right})
    {
        const double gainDb = 20.0 * std::log10(rms(*channel, from) / inputRms);
        EXPECT_GT(gainDb, -1.0);
        EXPECT_LT(gainDb, 4.0);
    }
}

TEST(DimensionChorusTest, MonoSumKeepsTheInputRecognisable)
{
    // (L + R) / 2 is the dry signal plus half the difference of the two taps: about 0.87 for noise.
    DimensionChorus chorus = make(0.6f, 3.0f);
    const std::vector<float> in = noise(5 * static_cast<size_t>(kSampleRate), 12);
    const Stereo out = run(chorus, in);
    std::vector<float> mono(in.size());
    for (size_t i = 0; i < in.size(); ++i)
    {
        mono[i] = 0.5f * (out.left[i] + out.right[i]);
    }
    const size_t from = static_cast<size_t>(kSampleRate);
    EXPECT_GT(correlation(mono, in, from), 0.8);
}

TEST(DimensionChorusTest, WetLevelRisesOverTheFirstQuarterMillisecond)
{
    const std::vector<float> in = noise(20000, 21);
    const auto wetRms = [&in](const float depthMs)
    {
        DimensionChorus chorus = make(0.0f, depthMs);
        const Stereo out = run(chorus, in);
        std::vector<float> wet(in.size());
        for (size_t i = 0; i < in.size(); ++i)
        {
            wet[i] = out.left[i] - in[i];
        }
        return rms(wet, 2000);
    };
    EXPECT_EQ(wetRms(0.0f), 0.0);
    EXPECT_NEAR(wetRms(0.125f) / wetRms(0.25f), 0.5, 0.05);
    EXPECT_NEAR(wetRms(1.0f) / wetRms(0.25f), 1.0, 0.1);
}

TEST(DimensionChorusTest, ResetClearsTheDelayLines)
{
    DimensionChorus chorus = make(1.0f, 3.0f);
    static_cast<void>(run(chorus, noise(9600, 4)));
    chorus.reset();
    for (int i = 0; i < 2000; ++i)
    {
        const auto [l, r] = chorus.step(0.0f);
        EXPECT_EQ(l, 0.0f);
        EXPECT_EQ(r, 0.0f);
    }
}

TEST(DimensionChorusTest, DelaysInMillisecondsHoldAtOtherSampleRates)
{
    for (const float fs : {44100.0f, 96000.0f, 192000.0f})
    {
        DimensionChorus chorus = make(0.0f, 0.25f, fs);
        std::vector<float> impulse(static_cast<size_t>(0.02f * fs), 0.0f);
        impulse[0] = 1.0f;
        const Stereo out = run(chorus, impulse);
        size_t at = 1;
        for (size_t i = 1; i < out.left.size(); ++i)
        {
            at = std::abs(out.left[i]) > std::abs(out.left[at]) ? i : at;
        }
        EXPECT_NEAR(static_cast<double>(at) / static_cast<double>(fs) * 1000.0, 9.0, 0.05) << fs;
    }
}

TEST(DimensionChorusTest, ParametersAreClamped)
{
    DimensionChorus chorus = make(100.0f, 100.0f);
    static_cast<void>(chorus.step(1.0f));
    EXPECT_LE(chorus.getTapDelayMs(0), DimensionChorus::kBaseDelayMs[0] + DimensionChorus::kMaxDepthMs + 1e-4f);
    for (const float x : noise(5000, 2))
    {
        const auto [l, r] = chorus.step(x);
        EXPECT_TRUE(std::isfinite(l) && std::isfinite(r));
    }
}
}
