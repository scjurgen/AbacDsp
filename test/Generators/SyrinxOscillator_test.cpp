#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <gtest/gtest.h>
#include <numbers>
#include <numeric>
#include <tuple>
#include <vector>

#include "Generators/SyrinxOscillator.h"

namespace AbacDsp::test
{

namespace
{
constexpr float kSampleRate{192000.f};
constexpr size_t kSettle{static_cast<size_t>(0.05f * kSampleRate)};

struct Render
{
    float f0{1000.f};
    float tonality{0.5f};
    float effort{1.f};
    float seconds{0.25f};
    SyrinxSource source{SyrinxSource::Position};
};

[[nodiscard]] std::vector<float> render(const Render& r)
{
    SyrinxOscillator osc{kSampleRate};
    osc.setSource(r.source);
    osc.setControl(0, {r.f0, r.effort, r.tonality});
    osc.start();
    std::vector<float> out(static_cast<size_t>(r.seconds * kSampleRate));
    osc.processBlock(out);
    return out;
}

[[nodiscard]] std::vector<float> steady(const std::vector<float>& signal)
{
    return {signal.begin() + static_cast<std::ptrdiff_t>(kSettle), signal.end()};
}

[[nodiscard]] double autocorrelation(const std::vector<float>& x, const size_t lag)
{
    double sum{0.0};
    for (size_t i = 0; i + lag < x.size(); ++i)
    {
        sum += static_cast<double>(x[i]) * x[i + lag];
    }
    return sum / static_cast<double>(x.size() - lag);
}

// Lag of the largest autocorrelation in [lo, hi], refined by a parabola through its neighbours.
[[nodiscard]] double peakLag(const std::vector<float>& x, const size_t lo, const size_t hi)
{
    size_t best{lo};
    double bestValue{autocorrelation(x, lo)};
    for (size_t lag = lo + 1; lag <= hi; ++lag)
    {
        const double value{autocorrelation(x, lag)};
        if (value > bestValue)
        {
            best = lag;
            bestValue = value;
        }
    }
    const double a{autocorrelation(x, best - 1)};
    const double c{autocorrelation(x, best + 1)};
    const double denominator{a - 2.0 * bestValue + c};
    return static_cast<double>(best) + (denominator != 0.0 ? 0.5 * (a - c) / denominator : 0.0);
}

// Period from the autocorrelation peak near one period, refined at about 40 periods to divide the lag error.
[[nodiscard]] double measuredF0(const std::vector<float>& x, const double f0Guess)
{
    const double fs{kSampleRate};
    const double coarse{peakLag(x, static_cast<size_t>(fs / (1.6 * f0Guess)), static_cast<size_t>(1.6 * fs / f0Guess))};
    const double periods{std::floor(std::min(40.0, static_cast<double>(x.size()) / 4.0 / coarse))};
    const auto around = static_cast<size_t>(periods * coarse);
    const auto margin = static_cast<size_t>(0.3 * coarse) + 1;
    return fs * periods / peakLag(x, around - margin, around + margin);
}

[[nodiscard]] double binPower(const std::vector<double>& xw, const size_t k)
{
    std::complex<double> sum{};
    const double w{-2.0 * std::numbers::pi * static_cast<double>(k) / static_cast<double>(xw.size())};
    for (size_t n = 0; n < xw.size(); ++n)
    {
        sum += xw[n] * std::polar(1.0, w * static_cast<double>(n));
    }
    return std::norm(sum);
}

// Energy above 1.5 f0 relative to the strongest fundamental bin, over the whole signal with a symmetric Hann
// window as in numpy; the energy above 1.5 f0 is the one-sided Parseval total minus the bins below it.
[[nodiscard]] double harmonicRatio(const std::vector<float>& x, const double f0)
{
    const size_t n{x.size()};
    std::vector<double> xw(n);
    double energy{0.0};
    for (size_t i = 0; i < n; ++i)
    {
        const double hann{0.5 -
                          0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(n - 1))};
        xw[i] = hann * x[i];
        energy += xw[i] * xw[i];
    }
    const double binHz{kSampleRate / static_cast<double>(n)};
    double fundamental{0.0};
    double upper{(static_cast<double>(n) * energy - binPower(xw, 0)) / 2.0 + binPower(xw, n / 2) / 2.0};
    for (size_t k = 1; static_cast<double>(k) * binHz <= 1.5 * f0; ++k)
    {
        const double power{binPower(xw, k)};
        upper -= power;
        const double hz{static_cast<double>(k) * binHz};
        if (hz > 0.8 * f0 && hz < 1.2 * f0)
        {
            fundamental = std::max(fundamental, power);
        }
    }
    return upper / fundamental;
}

[[nodiscard]] double rms(const std::vector<float>& x)
{
    const double sum{std::accumulate(x.begin(), x.end(), 0.0,
                                     [](const double acc, const float v) { return acc + static_cast<double>(v) * v; })};
    return std::sqrt(sum / static_cast<double>(x.size()));
}

[[nodiscard]] float peak(const std::vector<float>& x)
{
    return std::ranges::max(x, {}, [](const float v) { return std::abs(v); });
}
}

class SyrinxThresholdTest : public ::testing::TestWithParam<double>
{
};

TEST_P(SyrinxThresholdTest, SilentBelowAndOscillatingAbove)
{
    const double tonality{GetParam()};
    const double beta{SyrinxNormalForm::betaOf(tonality)};
    const double alphaOn{SyrinxCalibration::alphaOn(tonality)};
    EXPECT_EQ(SyrinxNormalForm::measure(SyrinxNormalForm::alphaOf(0.1, alphaOn), beta).amplitude, 0.0);
    EXPECT_GT(SyrinxNormalForm::measure(SyrinxNormalForm::alphaOf(0.8, alphaOn), beta).amplitude, 0.2);
}

INSTANTIATE_TEST_SUITE_P(Tonalities, SyrinxThresholdTest, ::testing::Values(0.0, 0.3, 0.6, 1.0));

class SyrinxPitchTest : public ::testing::TestWithParam<std::tuple<float, float>>
{
};

TEST_P(SyrinxPitchTest, PitchFollowsRequestWithinOnePercent)
{
    const auto [f0, tonality] = GetParam();
    const auto y = steady(render({f0, tonality}));
    EXPECT_NEAR(measuredF0(y, f0), f0, 0.01 * f0);
}

INSTANTIATE_TEST_SUITE_P(Range, SyrinxPitchTest,
                         ::testing::Combine(::testing::Values(300.f, 1000.f, 4000.f, 9000.f, 15000.f),
                                            ::testing::Values(0.2f, 0.5f, 0.9f)));

TEST(SyrinxOscillatorTest, TonalityControlsHarmonicContent)
{
    std::vector<double> ratios;
    for (const float tonality : {0.f, 0.5f, 1.f})
    {
        ratios.push_back(harmonicRatio(steady(render({2000.f, tonality})), 2000.0));
    }
    EXPECT_GT(ratios[0], ratios[1]);
    EXPECT_GT(ratios[1], ratios[2]);
    EXPECT_LT(ratios[2], 0.02);
}

TEST(SyrinxOscillatorTest, EffortControlsLevel)
{
    std::vector<double> levels;
    for (const float effort : {0.1f, 0.5f, 1.f})
    {
        levels.push_back(rms(steady(render({2000.f, 0.5f, effort}))));
    }
    EXPECT_LT(levels[0], 1e-6);
    EXPECT_LT(levels[0], levels[1]);
    EXPECT_LT(levels[1], levels[2]);
}

TEST(SyrinxOscillatorTest, TwoUncoupledHalvesAreIndependent)
{
    const auto twoHalves = [](const float gain0, const float gain1)
    {
        SyrinxOscillator osc{kSampleRate};
        osc.setVoiceCount(2);
        osc.setControl(0, {1500.f, 1.f, 0.9f});
        osc.setControl(1, {2700.f, 1.f, 0.9f});
        osc.setVoiceGain(0, gain0);
        osc.setVoiceGain(1, gain1);
        osc.start();
        std::vector<float> out(static_cast<size_t>(0.2f * kSampleRate));
        osc.processBlock(out);
        return out;
    };
    const auto first = twoHalves(1.f, 0.f);
    const auto single = render({1500.f, 0.9f, 1.f, 0.2f});
    for (size_t i = 0; i < single.size(); ++i)
    {
        ASSERT_NEAR(first[i], single[i], 1e-4f) << "at sample " << i;
    }
    EXPECT_NEAR(measuredF0(steady(twoHalves(0.f, 1.f)), 2700.0), 2700.0, 27.0);
}

TEST(SyrinxOscillatorTest, CalibrationTableMatchesAFreshMeasurement)
{
    for (const double tonality : {0.25, 0.75})
    {
        const auto osc = SyrinxNormalForm::measure(SyrinxNormalForm::alphaOf(1.0, SyrinxCalibration::alphaOn(tonality)),
                                                   SyrinxNormalForm::betaOf(tonality));
        EXPECT_NEAR(osc.cyclesPerTau, SyrinxCalibration::freq(tonality, 1.0), 0.01 * osc.cyclesPerTau);
        EXPECT_NEAR(osc.amplitude, SyrinxCalibration::fullAmp(tonality), 0.02 * osc.amplitude);
        EXPECT_NEAR(osc.velocityAmplitude, SyrinxCalibration::fullVamp(tonality), 0.02 * osc.velocityAmplitude);
    }
}

class SyrinxVelocityTest : public ::testing::TestWithParam<float>
{
};

TEST_P(SyrinxVelocityTest, VelocityIsBrighterWithTheSamePitch)
{
    const float tonality{GetParam()};
    const auto position = steady(render({1000.f, tonality}));
    const auto velocity = steady(render({1000.f, tonality, 1.f, 0.25f, SyrinxSource::Velocity}));
    EXPECT_GT(harmonicRatio(velocity, 1000.0), 1.5 * harmonicRatio(position, 1000.0));
    EXPECT_NEAR(measuredF0(velocity, 1000.0), 1000.0, 10.0);
    EXPECT_GT(peak(velocity), 0.2f);
    EXPECT_LT(peak(velocity), 1.5f);
}

INSTANTIATE_TEST_SUITE_P(Tonalities, SyrinxVelocityTest, ::testing::Values(0.1f, 0.5f, 0.9f));

class UnitLowPassNoiseTest : public ::testing::TestWithParam<float>
{
};

TEST_P(UnitLowPassNoiseTest, HasUnitRms)
{
    UnitLowPassNoise noise;
    noise.setCutoff(kSampleRate, GetParam());
    Random random{7};
    std::vector<float> x(static_cast<size_t>(4.f * kSampleRate));
    std::ranges::generate(x, [&]() { return noise.step(random); });
    EXPECT_NEAR(rms(x), 1.0, 0.03);
}

INSTANTIATE_TEST_SUITE_P(Cutoffs, UnitLowPassNoiseTest, ::testing::Values(150.f, 1200.f, 12000.f, 86400.f));

// Rice: the zero-crossing rate of low-passed Gaussian noise is proportional to its bandwidth.
TEST(UnitLowPassNoiseTest, CrossingRateFollowsTheCutoff)
{
    const auto crossings = [](const float cutoff)
    {
        UnitLowPassNoise noise;
        noise.setCutoff(kSampleRate, cutoff);
        Random random{11};
        size_t count{0};
        float previous{0.f};
        for (size_t i = 0; i < static_cast<size_t>(4.f * kSampleRate); ++i)
        {
            const float value{noise.step(random)};
            count += (previous < 0.f) != (value < 0.f) ? 1 : 0;
            previous = value;
        }
        return static_cast<double>(count);
    };
    EXPECT_NEAR(crossings(1200.f) / crossings(400.f), 3.0, 0.3);
}

TEST(SyrinxOscillatorTest, RoughnessMakesThePitchWanderAndStaysFinite)
{
    const auto f0Spread = [](const float roughness)
    {
        SyrinxOscillator osc{kSampleRate, 3};
        osc.setControl(0, {400.f, 1.f, 0.3f});
        osc.setRoughness(0, roughness, 3.f * 400.f);
        osc.start();
        std::vector<float> out(static_cast<size_t>(0.5f * kSampleRate));
        osc.processBlock(out);
        EXPECT_TRUE(std::ranges::all_of(out, [](const float v) { return std::isfinite(v); }));
        const auto y = steady(out);
        const size_t period{static_cast<size_t>(kSampleRate / 400.f)};
        std::vector<double> periods;
        for (size_t start = 0; start + 6 * period < y.size(); start += 4 * period)
        {
            const std::vector<float> chunk(y.begin() + static_cast<std::ptrdiff_t>(start),
                                           y.begin() + static_cast<std::ptrdiff_t>(start + 6 * period));
            periods.push_back(peakLag(chunk, period * 2 / 3, period * 3 / 2));
        }
        const double mean{std::accumulate(periods.begin(), periods.end(), 0.0) / static_cast<double>(periods.size())};
        double variance{0.0};
        for (const double p : periods)
        {
            variance += (p - mean) * (p - mean);
        }
        return std::sqrt(variance / static_cast<double>(periods.size()));
    };
    EXPECT_GT(f0Spread(0.3f), 2.0 * f0Spread(0.f) + 0.05);
}

TEST(SyrinxOscillatorTest, SameSeedSameOutputOtherSeedOtherOutput)
{
    const auto run = [](const uint64_t seed)
    {
        SyrinxOscillator osc{kSampleRate, seed};
        osc.setControl(0, {600.f, 1.f, 0.2f});
        osc.setRoughness(0, 0.2f, 1800.f);
        osc.start();
        std::vector<float> out(4096);
        osc.processBlock(out);
        return out;
    };
    EXPECT_EQ(run(5), run(5));
    EXPECT_NE(run(5), run(6));
}

TEST(SyrinxOscillatorTest, FiniteAndBoundedUnderParameterJumpsAndStrongCoupling)
{
    SyrinxOscillator osc{kSampleRate, 9};
    osc.setVoiceCount(2);
    osc.setCoupling(2.f);
    osc.setSource(SyrinxSource::Velocity);
    Random random{17};
    float worst{0.f};
    for (size_t block = 0; block < 2000; ++block)
    {
        for (size_t k = 0; k < SyrinxOscillator::kMaxVoices; ++k)
        {
            osc.setControl(k, {50.f + 16000.f * random.uniform(), 1.5f * random.uniform(), random.uniform()});
            osc.setRoughness(k, random.uniform(), 20.f + 20000.f * random.uniform());
        }
        std::array<float, 64> out{};
        osc.processBlock(out);
        for (const float v : out)
        {
            ASSERT_TRUE(std::isfinite(v));
            worst = std::max(worst, std::abs(v));
        }
    }
    EXPECT_LT(worst, 20.f);
}

TEST(SyrinxNormalFormTest, DivergingIntegrationReportsNoOscillation)
{
    const auto osc = SyrinxNormalForm::measure(0.0, 0.0, 3.0);
    EXPECT_TRUE(std::isnan(osc.cyclesPerTau));
    EXPECT_EQ(osc.amplitude, 0.0);
    EXPECT_EQ(osc.mean, 0.0);
}

// Just above the saddle-node the period diverges: the limit cycle is there, but too slow to count three periods.
TEST(SyrinxNormalFormTest, PeriodTooLongForTheWindowHasAmplitudeButNoFrequency)
{
    const auto osc = SyrinxNormalForm::measure(SyrinxCalibration::alphaOn(0.0) + 0.0002, SyrinxNormalForm::betaOf(0.0));
    EXPECT_TRUE(std::isnan(osc.cyclesPerTau));
    EXPECT_GT(osc.amplitude, 1.0);
}

TEST(SyrinxOscillatorTest, ExtremeCouplingIsCaughtByTheGuard)
{
    SyrinxOscillator osc{kSampleRate};
    osc.setVoiceCount(2);
    osc.setCoupling(1.0e6f);
    osc.setControl(0, {8000.f, 1.f, 0.1f});
    osc.setControl(1, {300.f, 1.f, 0.9f});
    osc.start();
    std::vector<float> out(20000);
    osc.processBlock(out);
    EXPECT_TRUE(std::ranges::all_of(out, [](const float v) { return std::isfinite(v) && std::abs(v) <= 1.f; }));
}

}
