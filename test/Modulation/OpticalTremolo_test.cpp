#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <optional>
#include <span>
#include <vector>

#include "gtest/gtest.h"

#include "Modulation/OpticalTremolo.h"

namespace AbacDsp::Test
{
namespace
{
constexpr float kSampleRate{48000.f};
constexpr float kWarmupSeconds{1.f};

std::vector<float> renderGain(OpticalTremolo& sut, const float seconds, const float sampleRate = kSampleRate)
{
    std::vector<float> gain(static_cast<size_t>(seconds * sampleRate));
    std::ranges::generate(gain, [&sut] { return sut.step(1.f); });
    return gain;
}

std::optional<double> crossing(const std::vector<float>& signal, const size_t from, const float level,
                               const bool rising)
{
    for (size_t i = std::max<size_t>(from, 1); i < signal.size(); ++i)
    {
        const double before = static_cast<double>(signal[i - 1] - level);
        const double after = static_cast<double>(signal[i] - level);
        if (rising ? (before < 0.0 && after >= 0.0) : (before >= 0.0 && after < 0.0))
        {
            return static_cast<double>(i - 1) + before / (before - after);
        }
    }
    return std::nullopt;
}

struct Flanks
{
    double riseMs;
    double fallMs;
    double aboveHalf;
    double floor;
};

Flanks measureFlanks(const std::vector<float>& gain, const float rateHz, const float sampleRate = kSampleRate)
{
    const auto cycle = static_cast<size_t>(sampleRate / rateHz);
    const auto edge =
        static_cast<size_t>(*crossing(gain, static_cast<size_t>(kWarmupSeconds * sampleRate), 0.5f, false));
    const auto first = gain.begin() + static_cast<std::ptrdiff_t>(edge);
    const auto last = first + static_cast<std::ptrdiff_t>(cycle);
    const auto lowest = static_cast<size_t>(std::min_element(first, last) - gain.begin());
    const double msPerSample = 1000.0 / static_cast<double>(sampleRate);
    const double rise = *crossing(gain, lowest, 0.9f, true) - *crossing(gain, lowest, 0.1f, true);
    const double fall = *crossing(gain, edge, 0.1f, false) - *crossing(gain, edge - cycle / 4, 0.9f, false);
    const auto above = static_cast<double>(std::count_if(first, last, [](const float g) { return g > 0.5f; }));
    return {rise * msPerSample, fall * msPerSample, above / static_cast<double>(cycle), gain[lowest]};
}

std::vector<double> fallingEdgePeriods(const std::vector<float>& gain)
{
    std::vector<double> periods;
    std::optional<double> previous;
    size_t from = static_cast<size_t>(kWarmupSeconds * kSampleRate);
    while (const auto edge = crossing(gain, from, 0.5f, false))
    {
        if (previous)
        {
            periods.push_back(*edge - *previous);
        }
        previous = edge;
        from = static_cast<size_t>(*edge) + 2;
    }
    return periods;
}

double standardDeviation(const std::vector<double>& values)
{
    const double mean = std::accumulate(values.begin(), values.end(), 0.0) / static_cast<double>(values.size());
    double sum = 0.0;
    for (const double value : values)
    {
        sum += (value - mean) * (value - mean);
    }
    return std::sqrt(sum / static_cast<double>(values.size())) / mean;
}
}

TEST(OpticalTremoloTest, SlowSpeedMatchesTheMeasuredFlanks)
{
    OpticalTremolo sut{kSampleRate};
    sut.setRate(OpticalTremolo::kMinRateHz);
    const auto flanks = measureFlanks(renderGain(sut, 3.f), OpticalTremolo::kMinRateHz);

    EXPECT_NEAR(flanks.riseMs, 40.8, 2.0);
    EXPECT_NEAR(flanks.fallMs, 9.8, 1.5);
    EXPECT_NEAR(flanks.aboveHalf, 0.65, 0.02);
    EXPECT_NEAR(flanks.floor, 0.045, 0.006);
}

TEST(OpticalTremoloTest, FastSpeedMatchesTheMeasuredFlanks)
{
    OpticalTremolo sut{kSampleRate};
    sut.setRate(OpticalTremolo::kMaxRateHz);
    const auto flanks = measureFlanks(renderGain(sut, 3.f), OpticalTremolo::kMaxRateHz);

    EXPECT_NEAR(flanks.riseMs, 37.2, 2.0);
    EXPECT_NEAR(flanks.fallMs, 9.8, 1.5);
    EXPECT_NEAR(flanks.aboveHalf, 0.34, 0.02);
    EXPECT_NEAR(flanks.floor, 0.048, 0.006);
}

TEST(OpticalTremoloTest, FlankTimesDoNotDependOnTheSampleRate)
{
    OpticalTremolo reference{kSampleRate};
    reference.setRate(OpticalTremolo::kMinRateHz);
    const auto expected = measureFlanks(renderGain(reference, 3.f), OpticalTremolo::kMinRateHz);

    for (const float sampleRate : {44100.f, 96000.f})
    {
        OpticalTremolo sut{sampleRate};
        sut.setRate(OpticalTremolo::kMinRateHz);
        const auto flanks = measureFlanks(renderGain(sut, 3.f, sampleRate), OpticalTremolo::kMinRateHz, sampleRate);
        EXPECT_NEAR(flanks.riseMs, expected.riseMs, 0.05 * expected.riseMs) << sampleRate;
        EXPECT_NEAR(flanks.fallMs, expected.fallMs, 0.1 * expected.fallMs) << sampleRate;
        EXPECT_NEAR(flanks.floor, expected.floor, 0.05 * expected.floor) << sampleRate;
    }
}

TEST(OpticalTremoloTest, ZeroIntensityPassesTheInputBitForBit)
{
    OpticalTremolo sut{kSampleRate};
    sut.setRate(7.f);
    sut.setIntensity(0.f);
    sut.setOrganic(1.f, 3);

    float input = 0.3f;
    for (size_t i = 0; i < 200000; ++i)
    {
        input = std::fmod(input * 1.7f + 0.11f, 2.f) - 1.f;
        ASSERT_EQ(sut.step(input), input) << i;
    }
}

TEST(OpticalTremoloTest, IntensityScalesTheFloorInDecibels)
{
    const auto floorDb = [](const float intensity)
    {
        OpticalTremolo sut{kSampleRate};
        sut.setRate(OpticalTremolo::kMinRateHz);
        sut.setIntensity(intensity);
        const auto gain = renderGain(sut, 3.f);
        return 20.0 * std::log10(static_cast<double>(*std::min_element(gain.begin(), gain.end())));
    };

    const double full = floorDb(1.f);
    EXPECT_LT(full, -25.0);
    EXPECT_NEAR(floorDb(0.5f), 0.5 * full, 1.0);
    EXPECT_GT(floorDb(0.25f), floorDb(0.5f));
    EXPECT_GT(floorDb(0.5f), floorDb(0.75f));
    EXPECT_GT(floorDb(0.75f), full);
}

TEST(OpticalTremoloTest, RateIsClampedToTheMeasuredRange)
{
    OpticalTremolo clamped{kSampleRate};
    OpticalTremolo limit{kSampleRate};
    clamped.setRate(1000.f);
    limit.setRate(OpticalTremolo::kMaxRateHz);
    EXPECT_EQ(renderGain(clamped, 1.f), renderGain(limit, 1.f));

    clamped.setRate(0.1f);
    limit.setRate(OpticalTremolo::kMinRateHz);
    EXPECT_EQ(renderGain(clamped, 1.f), renderGain(limit, 1.f));
}

TEST(OpticalTremoloTest, ZeroOrganicAmountDrawsNothingWhateverTheSeed)
{
    OpticalTremolo first{kSampleRate};
    OpticalTremolo second{kSampleRate};
    OpticalTremolo plain{kSampleRate};
    first.setOrganic(0.f, 1);
    second.setOrganic(0.f, 2);

    const auto expected = renderGain(plain, 2.f);
    EXPECT_EQ(renderGain(first, 2.f), expected);
    EXPECT_EQ(renderGain(second, 2.f), expected);
}

TEST(OpticalTremoloTest, OrganicVariationFollowsTheSeed)
{
    const auto render = [](const uint64_t seed)
    {
        OpticalTremolo sut{kSampleRate};
        sut.setOrganic(1.f, seed);
        return renderGain(sut, 3.f);
    };

    EXPECT_EQ(render(1), render(1));
    EXPECT_NE(render(1), render(2));
}

TEST(OpticalTremoloTest, OrganicVariationSpreadsTheCyclePeriodByAFewPercent)
{
    OpticalTremolo plain{kSampleRate};
    OpticalTremolo organic{kSampleRate};
    organic.setOrganic(1.f, 1);

    EXPECT_LT(standardDeviation(fallingEdgePeriods(renderGain(plain, 30.f))), 1e-3);
    const double spread = standardDeviation(fallingEdgePeriods(renderGain(organic, 30.f)));
    EXPECT_GT(spread, 0.005);
    EXPECT_LT(spread, 0.04);
}

TEST(OpticalTremoloTest, GainStaysFiniteAndWithinTheDepthRange)
{
    for (const float rate : {0.f, OpticalTremolo::kMinRateHz, 8.f, OpticalTremolo::kMaxRateHz, 1000.f})
    {
        OpticalTremolo sut{kSampleRate};
        sut.setRate(rate);
        sut.setOrganic(1.f, 7);
        const auto gain = renderGain(sut, 20.f);
        ASSERT_TRUE(std::ranges::all_of(gain, [](const float g) { return std::isfinite(g) && g > 0.01f && g <= 1.f; }))
            << rate;
    }
}

TEST(OpticalTremoloTest, ResetReturnsToTheStateOfANewInstance)
{
    const auto configure = [](OpticalTremolo& sut)
    {
        sut.setRate(6.f);
        sut.setOrganic(1.f, 5);
    };
    OpticalTremolo used{kSampleRate};
    configure(used);
    static_cast<void>(renderGain(used, 3.f));
    used.reset();
    OpticalTremolo fresh{kSampleRate};
    configure(fresh);

    EXPECT_EQ(renderGain(used, 2.f), renderGain(fresh, 2.f));
}

TEST(OpticalTremoloTest, RepeatingTheSameSeedContinuesTheSequence)
{
    OpticalTremolo whole{kSampleRate};
    whole.setOrganic(1.f, 3);
    const auto expected = renderGain(whole, 2.f);

    OpticalTremolo split{kSampleRate};
    split.setOrganic(1.f, 3);
    auto actual = renderGain(split, 1.f);
    split.setOrganic(1.f, 3);
    const auto second = renderGain(split, 1.f);
    actual.insert(actual.end(), second.begin(), second.end());

    EXPECT_EQ(actual, expected);
}

TEST(OpticalTremoloTest, ProcessMatchesStepSampleBySample)
{
    OpticalTremolo stepped{kSampleRate};
    OpticalTremolo processed{kSampleRate};
    std::vector<float> block(4800);
    std::ranges::generate(block, [n = 0]() mutable { return std::sin(0.01f * static_cast<float>(n++)); });
    std::vector<float> expected(block);
    std::ranges::transform(expected, expected.begin(), [&stepped](const float v) { return stepped.step(v); });

    processed.process(block);
    EXPECT_EQ(block, expected);
}

TEST(OpticalTremoloTest, NextGainIsTheGainOfStep)
{
    OpticalTremolo viaStep{kSampleRate};
    OpticalTremolo viaGain{kSampleRate};
    for (OpticalTremolo* tremolo : {&viaStep, &viaGain})
    {
        tremolo->setRate(6.f);
        tremolo->setIntensity(0.8f);
        tremolo->setOrganic(0.5f);
    }
    for (size_t i = 0; i < 2 * static_cast<size_t>(kSampleRate); ++i)
    {
        const float input = 0.7f - 0.3f * static_cast<float>(i % 5);
        ASSERT_EQ(viaStep.step(input), input * viaGain.nextGain()) << i;
    }
}
}
