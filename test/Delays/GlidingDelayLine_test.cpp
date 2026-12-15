#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

#include "gtest/gtest.h"

#include "Delays/GlidingDelayLine.h"

namespace AbacDsp::Test
{
namespace
{
constexpr float kSampleRate{48000.0f};

std::vector<float> impulseResponse(GlidingDelayLine& line, const size_t length)
{
    std::vector<float> out(length);
    for (size_t i = 0; i < length; ++i)
    {
        out[i] = line.read();
        line.write(i == 0 ? 1.0f : 0.0f);
    }
    return out;
}
}

TEST(GlidingDelayLineTest, WholeSamplesDelayExactly)
{
    GlidingDelayLine line{kSampleRate, 0.1f};
    line.setDelaySamples(100.0f);
    line.reset();
    const auto out = impulseResponse(line, 300);
    for (size_t i = 0; i < out.size(); ++i)
    {
        EXPECT_NEAR(out[i], i == 100 ? 1.0f : 0.0f, 1e-6f) << i;
    }
}

TEST(GlidingDelayLineTest, FractionalDelayOfASineHasUnitGainAndTheRightPhase)
{
    GlidingDelayLine line{kSampleRate, 0.1f};
    constexpr float kDelay{123.37f};
    constexpr double kFrequency{440.0};
    line.setDelaySamples(kDelay);
    line.reset();
    double worst = 0.0;
    for (size_t i = 0; i < 4000; ++i)
    {
        const double phase = 2.0 * std::numbers::pi * kFrequency * static_cast<double>(i) / kSampleRate;
        const float out = line.read();
        line.write(static_cast<float>(std::sin(phase)));
        if (i > 400)
        {
            const double expected =
                std::sin(2.0 * std::numbers::pi * kFrequency * (static_cast<double>(i) - kDelay) / kSampleRate);
            worst = std::max(worst, std::abs(static_cast<double>(out) - expected));
        }
    }
    EXPECT_LT(worst, 5e-4);
}

TEST(GlidingDelayLineTest, TheDelayMovesAtMostTheSlewPerSampleAndEndsOnTheTarget)
{
    GlidingDelayLine line{kSampleRate, 1.0f};
    line.setDelaySamples(100.0f);
    line.reset();
    line.setDelaySamples(2000.0f);
    float previous = line.getDelaySamples();
    size_t steps = 0;
    while (line.getDelaySamples() < 2000.0f)
    {
        static_cast<void>(line.read());
        line.write(0.0f);
        EXPECT_LE(line.getDelaySamples() - previous, GlidingDelayLine::kMaxSlew + 1e-3f);
        previous = line.getDelaySamples();
        ASSERT_LT(++steps, 100000u);
    }
    EXPECT_EQ(line.getDelaySamples(), 2000.0f);
    EXPECT_NEAR(static_cast<double>(steps), 1900.0 / GlidingDelayLine::kMaxSlew, 5.0);
}

TEST(GlidingDelayLineTest, ShorteningAlsoGlidesWithoutAJump)
{
    GlidingDelayLine line{kSampleRate, 1.0f};
    line.setDelaySamples(2000.0f);
    line.reset();
    line.setDelaySamples(100.0f);
    float previous = line.getDelaySamples();
    for (size_t i = 0; i < 100; ++i)
    {
        static_cast<void>(line.read());
        line.write(0.0f);
        EXPECT_GE(line.getDelaySamples() - previous, -GlidingDelayLine::kMaxSlew - 1e-3f);
        previous = line.getDelaySamples();
    }
}

TEST(GlidingDelayLineTest, AStepBeyondTheSnapDistanceIsTakenAtOnce)
{
    GlidingDelayLine line{kSampleRate, 1.0f};
    line.setDelaySamples(100.0f);
    line.reset();
    constexpr float kSnapSamples{0.001f * GlidingDelayLine::kSnapMs * kSampleRate};
    line.setDelaySamples(100.0f + kSnapSamples + 1.0f);
    EXPECT_EQ(line.getDelaySamples(), 100.0f + kSnapSamples + 1.0f);
    line.setDelaySamples(100.0f);
    EXPECT_EQ(line.getDelaySamples(), 100.0f);
}

TEST(GlidingDelayLineTest, AStepWithinTheSnapDistanceStillGlides)
{
    GlidingDelayLine line{kSampleRate, 1.0f};
    line.setDelaySamples(100.0f);
    line.reset();
    constexpr float kSnapSamples{0.001f * GlidingDelayLine::kSnapMs * kSampleRate};
    line.setDelaySamples(100.0f + kSnapSamples - 1.0f);
    EXPECT_EQ(line.getDelaySamples(), 100.0f);
    static_cast<void>(line.read());
    EXPECT_NEAR(line.getDelaySamples(), 100.0f + GlidingDelayLine::kMaxSlew, 1e-4f);
}

TEST(GlidingDelayLineTest, ASnapKeepsTheContentOfTheLine)
{
    GlidingDelayLine line{kSampleRate, 1.0f};
    line.setDelaySamples(100.0f);
    line.reset();
    for (size_t i = 0; i < 6000; ++i)
    {
        static_cast<void>(line.read());
        line.write(i == 3000 ? 1.0f : 0.0f);
    }
    line.setDelaySamples(3000.0f);
    EXPECT_NEAR(line.read(), 1.0f, 1e-6f);
}

TEST(GlidingDelayLineTest, TheDelayIsClampedToTheRangeOfTheLine)
{
    GlidingDelayLine line{kSampleRate, 0.01f};
    line.setDelaySamples(0.0f);
    line.reset();
    EXPECT_EQ(line.getDelaySamples(), GlidingDelayLine::kMinDelaySamples);
    line.setDelaySamples(1e9f);
    line.reset();
    EXPECT_EQ(line.getDelaySamples(), line.getMaxDelaySamples());
    EXPECT_NEAR(line.getMaxDelaySamples(), 480.0f, 1e-3f);
}

TEST(GlidingDelayLineTest, TheShortestDelayStillReadsThePast)
{
    GlidingDelayLine line{kSampleRate, 0.01f};
    line.setDelaySamples(0.0f);
    line.reset();
    const auto out = impulseResponse(line, 20);
    EXPECT_NEAR(out[2], 1.0f, 1e-6f);
}

TEST(GlidingDelayLineTest, ResetClearsTheLine)
{
    GlidingDelayLine line{kSampleRate, 0.1f};
    line.setDelaySamples(50.0f);
    line.reset();
    for (size_t i = 0; i < 500; ++i)
    {
        static_cast<void>(line.read());
        line.write(1.0f);
    }
    line.reset();
    for (size_t i = 0; i < 49; ++i)
    {
        EXPECT_EQ(line.read(), 0.0f);
        line.write(0.0f);
    }
}
}
