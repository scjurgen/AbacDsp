#include <algorithm>
#include <cmath>
#include <numbers>
#include <tuple>
#include <utility>
#include <vector>

#include "gtest/gtest.h"

#include "Dynamics/RmsCompressor.h"
#include "Numbers/Random.h"

namespace AbacDsp::Test
{

namespace
{
constexpr float kSampleRate{48000.0f};

struct CurveCase
{
    const char* name;
    float threshold;
    float knee;
    float ratio;
    std::vector<std::pair<float, float>> points;
};

struct SteadyState
{
    double gainDb;
    double rippleDb;
};

/// Gain change in dB (mean) and ripple (largest minus smallest) over one second after a settle time of two seconds.
SteadyState steadyState(RmsCompressor& compressor, const double frequency, const double peakDb)
{
    compressor.reset();
    const double amplitude = std::pow(10.0, peakDb / 20.0);
    double low = 1e9;
    double high = -1e9;
    double sum = 0.0;
    const size_t settle = 96000;
    const size_t measure = 48000;
    for (size_t i = 0; i < settle + measure; ++i)
    {
        const auto x = static_cast<float>(
            amplitude * std::sin(2.0 * std::numbers::pi * frequency * static_cast<double>(i) / 48000.0));
        static_cast<void>(compressor.step(x));
        if (i >= settle)
        {
            const auto g = static_cast<double>(compressor.getGainDb());
            low = std::min(low, g);
            high = std::max(high, g);
            sum += g;
        }
    }
    return {sum / static_cast<double>(measure), high - low};
}

RmsCompressor make(const float thresholdDb, const float ratio, const float sampleRate = kSampleRate)
{
    RmsCompressor compressor{sampleRate};
    compressor.setThresholdDb(thresholdDb);
    compressor.setRatio(ratio);
    return compressor;
}
}

TEST(RmsCompressorCurveTest, MatchesTheExpectedGainChanges)
{
    const std::vector<CurveCase> cases{
        {"hard knee",
         -20.0f,
         0.0f,
         4.0f,
         {{0.0f, -15.0f}, {-10.0f, -7.5f}, {-11.0f, -6.75f}, {-19.0f, -0.75f}, {-20.0f, 0.0f}, {-60.0f, 0.0f}}},
        {"soft knee 6 dB",
         -20.0f,
         6.0f,
         4.0f,
         {{0.0f, -15.0f},
          {-17.0f, -2.25f},
          {-18.0f, -1.5625f},
          {-19.0f, -1.0f},
          {-20.0f, -0.5625f},
          {-21.0f, -0.25f},
          {-22.0f, -0.0625f},
          {-23.0f, 0.0f},
          {-60.0f, 0.0f}}},
        {"threshold -40",
         -40.0f,
         6.0f,
         4.0f,
         {{0.0f, -30.0f}, {-35.0f, -3.75f}, {-38.0f, -1.5625f}, {-40.0f, -0.5625f}, {-43.0f, 0.0f}}},
        {"ratio 200", -20.0f, 2.0f, 200.0f, {{-10.0f, -9.95f}, {-19.0f, -0.995f}, {-20.0f, -0.24875f}, {-21.0f, 0.0f}}},
        {"ratio 8", -20.0f, 0.0f, 8.0f, {{-15.0f, -4.375f}, {-17.0f, -2.625f}, {-20.0f, 0.0f}, {-21.0f, 0.0f}}},
        {"ratio 1", -20.0f, 0.0f, 1.0f, {{-15.0f, 0.0f}, {0.0f, 0.0f}, {-24.0f, 0.0f}}}};
    for (const auto& c : cases)
    {
        for (const auto& [level, expected] : c.points)
        {
            EXPECT_NEAR(softKneeGainDb(level, c.threshold, c.ratio, c.knee), expected, 1e-4f)
                << c.name << " at " << level << " dB";
        }
    }
}

TEST(RmsCompressorCurveTest, KneeJoinsWithTheSameValueAndSlope)
{
    const float knee = 6.0f;
    const float threshold = -20.0f;
    for (const float edge : {threshold - 0.5f * knee, threshold + 0.5f * knee})
    {
        const float below = softKneeGainDb(edge - 1e-3f, threshold, 4.0f, knee);
        const float above = softKneeGainDb(edge + 1e-3f, threshold, 4.0f, knee);
        EXPECT_NEAR(below, above, 2e-3f);
        EXPECT_NEAR((above - below) / 2e-3f, edge < threshold ? 0.0f : -0.75f, 0.01f);
    }
}

TEST(RmsCompressorCurveTest, RatioBelowOneIsClampedToNoChange)
{
    EXPECT_EQ(softKneeGainDb(0.0f, -20.0f, 0.5f, 6.0f), 0.0f);
    EXPECT_EQ(softKneeGainDb(0.0f, -20.0f, -3.0f, 6.0f), 0.0f);
}

TEST(RmsCompressorTest, RatioOneIsTransparentBitForBit)
{
    RmsCompressor compressor = make(-60.0f, 1.0f);
    Random random{5};
    for (size_t i = 0; i < 48000; ++i)
    {
        const float x = random.uniform() * 2.0f - 1.0f;
        EXPECT_EQ(compressor.step(x), x);
    }
}

TEST(RmsCompressorTest, SteadyGainFollowsTheStaticCurveOfTheRmsLevel)
{
    // The detector reads the RMS, so a sine of peak P dBFS is at P - 3.01 dB.
    for (const double frequency : {98.0, 1000.0})
    {
        for (const auto [thresholdDb, ratio, peakDb] : {std::tuple<float, float, double>{-30.0f, 4.0f, -12.0},
                                                        {-30.0f, 20.0f, -6.0},
                                                        {-20.0f, 2.0f, -3.0},
                                                        {-20.0f, 4.0f, -40.0}})
        {
            RmsCompressor compressor = make(thresholdDb, ratio);
            const auto result = steadyState(compressor, frequency, peakDb);
            const double rmsDb = peakDb - 10.0 * std::log10(2.0);
            const auto expected = static_cast<double>(
                softKneeGainDb(static_cast<float>(rmsDb), thresholdDb, ratio, RmsCompressor::kKneeDb));
            EXPECT_NEAR(result.gainDb, expected, 0.15) << frequency << " Hz, " << peakDb << " dBFS";
        }
    }
}

TEST(RmsCompressorTest, LowNotesRippleLittle)
{
    // A peak follower ripples 0.32 dB on a 40 Hz note at -12 dBFS; the RMS stage 0.03 dB.
    RmsCompressor compressor = make(-30.0f, 4.0f);
    compressor.setAttackMs(20.0f);
    compressor.setReleaseMs(100.0f);
    for (const double frequency : {40.0, 98.0})
    {
        EXPECT_LT(steadyState(compressor, frequency, -12.0).rippleDb, 0.1) << frequency;
    }
}

TEST(RmsCompressorTest, AttackSetsTheSpeed)
{
    // Samples until 90 % of the final gain reduction after a step from silence to -12 dBFS.
    const auto attackSamples = [](const float attackMs, const float sampleRate)
    {
        RmsCompressor compressor = make(-30.0f, 4.0f, sampleRate);
        compressor.setAttackMs(attackMs);
        compressor.setReleaseMs(100.0f);
        for (size_t i = 0; i < 480000; ++i)
        {
            static_cast<void>(compressor.step(0.25f * std::sin(0.3f * static_cast<float>(i))));
            if (compressor.getGainDb() < -0.9f * 11.2f)
            {
                return i;
            }
        }
        return size_t{0};
    };
    const size_t fast = attackSamples(5.0f, kSampleRate);
    const size_t medium = attackSamples(20.0f, kSampleRate);
    const size_t slow = attackSamples(100.0f, kSampleRate);
    EXPECT_GT(fast, 0u);
    EXPECT_LT(fast, medium);
    EXPECT_LT(medium, slow);
    EXPECT_GT(static_cast<double>(slow), 0.05 * 48000.0);
}

TEST(RmsCompressorTest, ReleaseSetsTheSpeed)
{
    const auto releaseSamples = [](const float releaseMs)
    {
        RmsCompressor compressor = make(-30.0f, 4.0f);
        compressor.setAttackMs(5.0f);
        compressor.setReleaseMs(releaseMs);
        for (size_t i = 0; i < 48000; ++i)
        {
            static_cast<void>(compressor.step(0.25f * std::sin(0.3f * static_cast<float>(i))));
        }
        for (size_t i = 0; i < 480000; ++i)
        {
            static_cast<void>(compressor.step(0.0f));
            if (compressor.getGainDb() > -0.5f)
            {
                return i;
            }
        }
        return size_t{0};
    };
    const size_t shortRelease = releaseSamples(50.0f);
    const size_t longRelease = releaseSamples(500.0f);
    EXPECT_GT(shortRelease, 0u);
    EXPECT_LT(shortRelease, longRelease);
}

TEST(RmsCompressorTest, SilenceAndResetAreClean)
{
    RmsCompressor compressor = make(-30.0f, 10.0f);
    for (size_t i = 0; i < 4800; ++i)
    {
        EXPECT_EQ(compressor.step(0.0f), 0.0f);
        EXPECT_EQ(compressor.getGainDb(), 0.0f);
    }
    for (size_t i = 0; i < 4800; ++i)
    {
        static_cast<void>(compressor.step(0.8f));
    }
    EXPECT_LT(compressor.getGainDb(), -1.0f);
    compressor.reset();
    EXPECT_EQ(compressor.getGainDb(), 0.0f);
    EXPECT_EQ(compressor.step(0.0f), 0.0f);
}

TEST(RmsCompressorTest, TimesFollowTheSampleRate)
{
    // The same step takes twice the samples at twice the rate.
    const auto samplesTo90 = [](const float sampleRate)
    {
        RmsCompressor compressor = make(-30.0f, 4.0f, sampleRate);
        compressor.setAttackMs(50.0f);
        for (size_t i = 0; i < 1000000; ++i)
        {
            static_cast<void>(compressor.step(0.25f * std::sin(14400.0f / sampleRate * static_cast<float>(i))));
            if (compressor.getGainDb() < -0.9f * 11.2f)
            {
                return static_cast<double>(i) / static_cast<double>(sampleRate);
            }
        }
        return 0.0;
    };
    const double at48 = samplesTo90(48000.0f);
    EXPECT_GT(at48, 0.0);
    EXPECT_NEAR(samplesTo90(96000.0f), at48, 0.01 * at48);
    EXPECT_NEAR(samplesTo90(44100.0f), at48, 0.01 * at48);
}
}
