#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"

#include "Generators/TankKick.h"

namespace AbacDsp::Test
{

namespace
{
constexpr float kSampleRate{48000.0f};

std::vector<float> run(TankKick& kick, const size_t length)
{
    std::vector<float> out(length);
    for (float& x : out)
    {
        x = kick.next();
    }
    return out;
}

bool within(const float value, const TankKick::Range& range, const float slack)
{
    return value >= range.low - slack && value <= range.high + slack;
}

bool allZero(const std::vector<float>& x)
{
    return std::ranges::all_of(x, [](const float v) { return v == 0.0f; });
}
}

TEST(TankKickTest, SilentWithoutAKick)
{
    TankKick kick{kSampleRate};
    EXPECT_TRUE(allZero(run(kick, 48000)));
    EXPECT_FALSE(kick.active());
}

TEST(TankKickTest, EpisodesFollowTheirRanges)
{
    // The main bump at once, rattles after it, the rock back with the opposite sign; one sample of slack for the
    // rounding of times.
    const float sample = 1.0f / kSampleRate;
    std::array<size_t, TankKick::kMaxRattles + 1> rattleCounts{};
    for (uint64_t seed = 1; seed <= 500; ++seed)
    {
        TankKick kick{kSampleRate, seed};
        static_cast<void>(run(kick, 100));
        kick.kick();
        ASSERT_GE(kick.pulseCount(), 2u);
        ASSERT_LE(kick.pulseCount(), TankKick::kEpisodePulses);
        const TankKick::Pulse& main = kick.pulse(0);
        EXPECT_EQ(main.start, 100u);
        EXPECT_TRUE(within(std::abs(main.strength), TankKick::kMainStrength, 0.0f)) << seed;
        const TankKick::Pulse& back = kick.pulse(kick.pulseCount() - 1);
        const auto backDelay = static_cast<float>(back.start - main.start) / kSampleRate;
        EXPECT_TRUE(within(backDelay, TankKick::kRockBackDelay, sample)) << seed;
        EXPECT_LT(back.strength * main.strength, 0.0f) << seed;
        EXPECT_TRUE(within(std::abs(back.strength / main.strength), TankKick::kRockBackStrength, 1e-6f)) << seed;
        for (size_t i = 1; i + 1 < kick.pulseCount(); ++i)
        {
            const TankKick::Pulse& rattle = kick.pulse(i);
            const auto delay = static_cast<float>(rattle.start - main.start) / kSampleRate;
            EXPECT_TRUE(within(delay, TankKick::kRattleDelay, sample)) << seed;
            EXPECT_TRUE(within(std::abs(rattle.strength / main.strength), TankKick::kRattleStrength, 1e-6f)) << seed;
        }
        for (size_t i = 0; i < kick.pulseCount(); ++i)
        {
            const auto length = static_cast<float>(kick.pulse(i).length) / kSampleRate;
            EXPECT_TRUE(within(length, TankKick::kPulseSeconds, sample)) << seed;
        }
        ++rattleCounts[kick.pulseCount() - 2];
    }
    for (const size_t count : rattleCounts)
    {
        EXPECT_GT(count, 100u);
    }
}

TEST(TankKickTest, PulsesAreHalfSinesAndTheEpisodeEnds)
{
    TankKick kick{kSampleRate, 7};
    kick.kick();
    const TankKick::Pulse main = kick.pulse(0);
    const auto out = run(kick, static_cast<size_t>(0.7f * kSampleRate));
    EXPECT_EQ(out[0], 0.0f);
    const auto peak = std::max_element(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(main.length),
                                       [](const float a, const float b) { return std::abs(a) < std::abs(b); });
    EXPECT_NEAR(*peak, main.strength, 0.002f);
    EXPECT_NEAR(static_cast<double>(peak - out.begin()), 0.5 * static_cast<double>(main.length), 1.0);
    // The last sample of a pulse of n samples is sin(pi / n) of its strength (n >= 144 at 48 kHz).
    EXPECT_NEAR(out[main.length - 1], 0.0f, 0.025f);
    EXPECT_FALSE(kick.active());
    EXPECT_TRUE(allZero(run(kick, 48000)));
}

TEST(TankKickTest, AKickDuringAPulseLetsItEndAndDropsTheWaitingOnes)
{
    TankKick kick{kSampleRate, 3};
    kick.kick();
    const TankKick::Pulse first = kick.pulse(0);
    std::vector<float> out = run(kick, first.length / 2);
    kick.kick();
    ASSERT_GE(kick.pulseCount(), 3u);
    EXPECT_EQ(kick.pulse(0).start, first.start);
    EXPECT_EQ(kick.pulse(1).start, first.length / 2);
    for (size_t i = 2; i < kick.pulseCount(); ++i)
    {
        EXPECT_GT(kick.pulse(i).start, kick.pulse(1).start);
    }
    const auto rest = run(kick, 400);
    out.insert(out.end(), rest.begin(), rest.end());
    // Half-sines start and end at zero, so neighbouring samples differ by at most pi / n of a strength (n >= 144),
    // two overlapping pulses twice that; a jump would be 0.6 or more.
    float largestStep = 0.0f;
    for (size_t i = 1; i < out.size(); ++i)
    {
        largestStep = std::max(largestStep, std::abs(out[i] - out[i - 1]));
    }
    EXPECT_LT(largestStep, 0.05f);
}

TEST(TankKickTest, ManyKicksNeverOverflowThePulseStore)
{
    TankKick kick{kSampleRate, 5};
    for (int i = 0; i < 200; ++i)
    {
        kick.kick();
        static_cast<void>(run(kick, 7));
        EXPECT_LE(kick.pulseCount(), TankKick::kMaxPulses);
    }
}

TEST(TankKickTest, ResetRepeatsTheKicksAndSeedsDiffer)
{
    TankKick kick{kSampleRate, 11};
    kick.kick();
    const auto first = run(kick, 30000);
    kick.reset();
    EXPECT_EQ(kick.time(), 0u);
    kick.kick();
    EXPECT_EQ(run(kick, 30000), first);
    TankKick other{kSampleRate, 12};
    other.kick();
    EXPECT_NE(run(other, 30000), first);
}

TEST(TankKickTest, SampleRateScalesTheTimes)
{
    TankKick slow{24000.0f, 9};
    TankKick fast{48000.0f, 9};
    slow.kick();
    fast.kick();
    ASSERT_EQ(slow.pulseCount(), fast.pulseCount());
    for (size_t i = 0; i < slow.pulseCount(); ++i)
    {
        EXPECT_NEAR(2.0 * static_cast<double>(slow.pulse(i).length), static_cast<double>(fast.pulse(i).length), 1.0);
    }
    slow.setSampleRate(48000.0f);
    slow.reset();
    slow.kick();
    EXPECT_EQ(slow.pulse(0).length, fast.pulse(0).length);
}
}
