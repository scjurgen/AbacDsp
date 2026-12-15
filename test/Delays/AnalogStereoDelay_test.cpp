#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <random>
#include <tuple>
#include <vector>

#include "gtest/gtest.h"

#include "Delays/AnalogStereoDelay.h"

namespace AbacDsp::Test
{
namespace
{
constexpr float kSampleRate{48000.0f};
constexpr size_t kRepeat{4800};

struct Stereo
{
    std::vector<float> left;
    std::vector<float> right;
};

AnalogStereoDelay makeDelay(const float timeMs, const float tone, const float mix, const float parallel,
                            const float cross)
{
    AnalogStereoDelay delay{kSampleRate};
    delay.setTimesMs(timeMs, timeMs);
    delay.setTone(tone);
    delay.setMix(mix);
    delay.setFeedback(parallel, cross, cross, parallel);
    delay.reset();
    return delay;
}

/// Impulse of the given height into the left input; the dry impulse itself is subtracted from the output.
Stereo echoesOfALeftImpulse(AnalogStereoDelay& delay, const size_t length, const float height = 0.01f)
{
    Stereo out{std::vector<float>(length), std::vector<float>(length)};
    for (size_t i = 0; i < length; ++i)
    {
        const auto [l, r] = delay.step(i == 0 ? height : 0.0f, 0.0f);
        out.left[i] = l - (i == 0 ? height : 0.0f);
        out.right[i] = r;
    }
    return out;
}

size_t audibleCount(const std::vector<float>& x)
{
    return static_cast<size_t>(std::ranges::count_if(x, [](const float v) { return std::abs(v) > 1e-9f; }));
}

double windowSum(const std::vector<float>& x, const size_t repeat)
{
    double sum = 0.0;
    for (size_t i = repeat * kRepeat; i < (repeat + 1) * kRepeat; ++i)
    {
        sum += static_cast<double>(x[i]);
    }
    return sum;
}

double brightness(const std::vector<float>& x, const size_t repeat)
{
    double energy = 0.0;
    double difference = 0.0;
    for (size_t i = repeat * kRepeat + 1; i < (repeat + 1) * kRepeat; ++i)
    {
        const double d = static_cast<double>(x[i]) - static_cast<double>(x[i - 1]);
        energy += static_cast<double>(x[i]) * static_cast<double>(x[i]);
        difference += d * d;
    }
    return difference / energy;
}
}

TEST(AnalogStereoDelayTest, MixZeroPassesBothInputsThroughUnchanged)
{
    auto delay = makeDelay(120.0f, 0.5f, 0.0f, 0.6f, 0.3f);
    std::mt19937 random{3};
    std::uniform_real_distribution<float> noise{-1.0f, 1.0f};
    for (size_t i = 0; i < 20000; ++i)
    {
        const float l = noise(random);
        const float r = noise(random);
        const auto [outL, outR] = delay.step(l, r);
        ASSERT_EQ(outL, l);
        ASSERT_EQ(outR, r);
    }
}

TEST(AnalogStereoDelayTest, TheDryStaysAtFullLevelAndTheEchoIsAdded)
{
    auto delay = makeDelay(100.0f, 1.0f, 0.5f, 0.0f, 0.0f);
    const auto [l, r] = delay.step(0.01f, 0.0f);
    EXPECT_NEAR(l, 0.01f, 1e-6f);
    EXPECT_NEAR(r, 0.0f, 1e-6f);
    std::vector<float> out(kRepeat + 100);
    for (float& sample : out)
    {
        sample = delay.step(0.0f, 0.0f).first;
    }
    EXPECT_NEAR(std::accumulate(out.begin(), out.end(), 0.0f), 0.5f * 0.01f, 2e-5f);
}

TEST(AnalogStereoDelayTest, TheFirstEchoArrivesAfterTheTimeOnTheInputSideOnly)
{
    auto delay = makeDelay(100.0f, 1.0f, 1.0f, 0.0f, 0.0f);
    const auto out = echoesOfALeftImpulse(delay, 3 * kRepeat);
    const auto peak = std::ranges::max_element(out.left) - out.left.begin();
    EXPECT_EQ(peak, 4800);
    EXPECT_NEAR(windowSum(out.left, 1), 0.01, 1e-4);
    EXPECT_EQ(audibleCount(out.right), 0u);
    EXPECT_NEAR(windowSum(out.left, 2), 0.0, 1e-6);
}

TEST(AnalogStereoDelayTest, EachSideEchoesAtItsOwnTime)
{
    AnalogStereoDelay delay{kSampleRate};
    delay.setTimesMs(100.0f, 150.0f);
    delay.setTone(1.0f);
    delay.setMix(1.0f);
    delay.setFeedback(0.0f, 0.0f, 0.0f, 0.0f);
    delay.reset();
    const auto [leftIn, rightIn] = delay.step(0.01f, 0.01f);
    static_cast<void>(leftIn);
    static_cast<void>(rightIn);
    std::vector<float> left(2 * kRepeat);
    std::vector<float> right(2 * kRepeat);
    for (size_t i = 0; i < left.size(); ++i)
    {
        std::tie(left[i], right[i]) = delay.step(0.0f, 0.0f);
    }
    EXPECT_EQ(std::ranges::max_element(left) - left.begin(), 4799);
    EXPECT_EQ(std::ranges::max_element(right) - right.begin(), 7199);
}

TEST(AnalogStereoDelayTest, ParallelFeedbackRepeatsOnTheSameSideAtTheSetRatio)
{
    auto delay = makeDelay(100.0f, 1.0f, 1.0f, 0.5f, 0.0f);
    const auto out = echoesOfALeftImpulse(delay, 6 * kRepeat);
    for (size_t repeat = 1; repeat < 4; ++repeat)
    {
        EXPECT_NEAR(windowSum(out.left, repeat + 1) / windowSum(out.left, repeat), 0.5, 0.01) << repeat;
    }
    EXPECT_EQ(audibleCount(out.right), 0u);
}

TEST(AnalogStereoDelayTest, CrossFeedbackSendsTheSecondEchoToTheOtherSide)
{
    auto delay = makeDelay(100.0f, 1.0f, 1.0f, 0.0f, 0.5f);
    const auto out = echoesOfALeftImpulse(delay, 5 * kRepeat);
    EXPECT_NEAR(windowSum(out.left, 1), 0.01, 1e-4);
    EXPECT_NEAR(windowSum(out.right, 1), 0.0, 1e-6);
    EXPECT_NEAR(windowSum(out.right, 2), 0.005, 1e-4);
    EXPECT_NEAR(windowSum(out.left, 2), 0.0, 1e-6);
    EXPECT_NEAR(windowSum(out.left, 3), 0.0025, 1e-4);
}

TEST(AnalogStereoDelayTest, CrossFeedbackAddsTheTwoTimesAndParallelUsesTheSidesOwn)
{
    AnalogStereoDelay delay{kSampleRate};
    delay.setTimesMs(100.0f, 150.0f);
    delay.setTone(1.0f);
    delay.setMix(1.0f);
    delay.setFeedback(0.0f, 0.5f, 0.5f, 0.0f);
    delay.reset();
    Stereo out{std::vector<float>(5 * kRepeat), std::vector<float>(5 * kRepeat)};
    for (size_t i = 0; i < out.left.size(); ++i)
    {
        std::tie(out.left[i], out.right[i]) = delay.step(i == 0 ? 0.01f : 0.0f, 0.0f);
    }
    const auto peakAt = [](const std::vector<float>& x, const size_t from, const size_t to)
    {
        return std::ranges::max_element(x.begin() + static_cast<std::ptrdiff_t>(from),
                                        x.begin() + static_cast<std::ptrdiff_t>(to)) -
               x.begin();
    };
    EXPECT_EQ(peakAt(out.left, 1, 2 * kRepeat), 4800);
    EXPECT_EQ(peakAt(out.right, 0, 5 * kRepeat), 4800 + 7200);
}

TEST(AnalogStereoDelayTest, EachFeedbackPathCarriesOnlyItsOwnEcho)
{
    for (size_t path = 0; path < 4; ++path)
    {
        const bool fromLeft = path == 0 || path == 2;
        const bool toLeft = path == 0 || path == 1;
        for (const bool impulseLeft : {true, false})
        {
            std::array<float, 4> feedback{};
            feedback[path] = 0.5f;
            AnalogStereoDelay delay{kSampleRate};
            delay.setTimesMs(100.0f, 100.0f);
            delay.setTone(1.0f);
            delay.setMix(1.0f);
            delay.setFeedback(feedback[0], feedback[1], feedback[2], feedback[3]);
            delay.reset();
            Stereo out{std::vector<float>(4 * kRepeat), std::vector<float>(4 * kRepeat)};
            for (size_t i = 0; i < out.left.size(); ++i)
            {
                const float in = i == 0 ? 0.01f : 0.0f;
                std::tie(out.left[i], out.right[i]) = delay.step(impulseLeft ? in : 0.0f, impulseLeft ? 0.0f : in);
            }
            const double expected = impulseLeft == fromLeft ? 0.005 : 0.0;
            EXPECT_NEAR(windowSum(toLeft ? out.left : out.right, 2), expected, 1e-4) << path << impulseLeft;
            EXPECT_NEAR(windowSum(toLeft ? out.right : out.left, 2), 0.0, 1e-6) << path << impulseLeft;
        }
    }
}

TEST(AnalogStereoDelayTest, TheToneKnobDarkensTheRepeats)
{
    auto dark = makeDelay(100.0f, 0.0f, 1.0f, 0.9f, 0.0f);
    auto bright = makeDelay(100.0f, 1.0f, 1.0f, 0.9f, 0.0f);
    const auto darkOut = echoesOfALeftImpulse(dark, 6 * kRepeat);
    const auto brightOut = echoesOfALeftImpulse(bright, 6 * kRepeat);
    EXPECT_LT(brightness(darkOut.left, 4), 0.3 * brightness(brightOut.left, 4));
}

TEST(AnalogStereoDelayTest, TheTimeRunsFromTenMillisecondsToTenSeconds)
{
    auto delay = makeDelay(1.0f, 1.0f, 1.0f, 0.0f, 0.0f);
    EXPECT_NEAR(delay.line(0).getDelaySamples(), 480.0f, 1e-3f);
    delay.setTimesMs(99999.0f, 0.0f);
    delay.reset();
    EXPECT_NEAR(delay.line(0).getDelaySamples(), 480000.0f, 1e-2f);
    EXPECT_NEAR(delay.line(1).getDelaySamples(), 480.0f, 1e-3f);
}

TEST(AnalogStereoDelayTest, ASmallTimeChangeGlidesAtTapeSpeed)
{
    auto delay = makeDelay(100.0f, 1.0f, 1.0f, 0.0f, 0.0f);
    delay.setTimesMs(140.0f, 140.0f);
    for (size_t i = 0; i < 1000; ++i)
    {
        std::ignore = delay.step(0.0f, 0.0f);
    }
    const float after = delay.line(0).getDelaySamples();
    EXPECT_GT(after, 4800.0f);
    EXPECT_NEAR(after, 4800.0f + 1000.0f * GlidingDelayLine::kMaxSlew, 1.0f);
}

TEST(AnalogStereoDelayTest, ALargeTimeChangeIsTakenAtOnce)
{
    auto delay = makeDelay(100.0f, 1.0f, 1.0f, 0.0f, 0.0f);
    delay.setTimesMs(9600.0f, 600.0f);
    EXPECT_NEAR(delay.line(0).getDelaySamples(), 9600.0f * 48.0f, 0.1f);
    EXPECT_NEAR(delay.line(1).getDelaySamples(), 600.0f * 48.0f, 0.1f);
}

TEST(AnalogStereoDelayTest, FullFeedbackInAllFourPathsStaysBoundedForThirtySeconds)
{
    auto delay = makeDelay(100.0f, 0.7f, 1.0f, 1.0f, 1.0f);
    std::mt19937 random{11};
    std::uniform_real_distribution<float> noise{-1.0f, 1.0f};
    float peak = 0.0f;
    double lateEnergy = 0.0;
    constexpr size_t kTotal{30 * 48000};
    for (size_t i = 0; i < kTotal; ++i)
    {
        const bool burst = i < 4800;
        const auto [l, r] = delay.step(burst ? noise(random) : 0.0f, burst ? noise(random) : 0.0f);
        ASSERT_TRUE(std::isfinite(l) && std::isfinite(r)) << i;
        peak = std::max({peak, std::abs(l), std::abs(r)});
        if (i >= kTotal - 48000)
        {
            lateEnergy += static_cast<double>(l) * static_cast<double>(l);
        }
    }
    EXPECT_LT(peak, 1.5f);
    EXPECT_GT(std::sqrt(lateEnergy / 48000.0), 0.01);
}

TEST(AnalogStereoDelayTest, FeedbackBelowTheLimitDiesAway)
{
    auto delay = makeDelay(50.0f, 0.7f, 1.0f, 0.9f, 0.0f);
    std::ignore = delay.step(0.5f, 0.5f);
    float last = 1.0f;
    for (size_t i = 0; i < 30 * 48000; ++i)
    {
        last = delay.step(0.0f, 0.0f).first;
    }
    EXPECT_LT(std::abs(last), 1e-6f);
}
}
