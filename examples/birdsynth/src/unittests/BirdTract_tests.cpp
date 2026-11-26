#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <vector>

#include "Analysis/FftMisc.h"
#include "Numbers/Random.h"
#include "impl/BirdTract.h"

namespace
{
constexpr float kFs{192000.f};

struct Spectrum
{
    std::vector<double> magnitude;
    double binHz{0.0};

    [[nodiscard]] double at(const double hz) const
    {
        return magnitude[static_cast<size_t>(std::lround(hz / binHz))];
    }

    [[nodiscard]] double peakHz(const double lo, const double hi) const
    {
        size_t best{static_cast<size_t>(lo / binHz)};
        for (size_t k = best; k < magnitude.size() && static_cast<double>(k) * binHz < hi; ++k)
        {
            best = magnitude[k] > magnitude[best] ? k : best;
        }
        return static_cast<double>(best) * binHz;
    }
};

[[nodiscard]] Spectrum spectrumOf(const std::vector<float>& x)
{
    std::vector<double> in(x.begin(), x.end());
    Spectrum s{};
    AbacDsp::BasicFFT::realDataToMagnitude<double, AbacDsp::FftRectangularWindow>(in, s.magnitude);
    s.binHz = kFs / static_cast<double>(in.size());
    return s;
}

template <typename Process>
[[nodiscard]] std::vector<float> impulseResponse(const size_t n, Process&& process)
{
    std::vector<float> y(n);
    for (size_t i = 0; i < n; ++i)
    {
        y[i] = process(i == 0 ? 1.f : 0.f);
    }
    return y;
}

[[nodiscard]] std::vector<float> noise(const size_t n, const uint64_t seed)
{
    AbacDsp::Random random{seed};
    std::vector<float> x(n);
    std::ranges::generate(x, [&]() { return random.gaussian(); });
    return x;
}

[[nodiscard]] double db(const double v)
{
    return 20.0 * std::log10(std::max(v, 1e-12));
}
}

class TracheaResonanceTest : public ::testing::TestWithParam<float>
{
};

TEST_P(TracheaResonanceTest, ResonancesMatchTheQuarterWave)
{
    const float length{GetParam()};
    TracheaTube tube{kFs};
    tube.configure(length, 0.9f, 20000.f);
    tube.reset();
    const auto spectrum = spectrumOf(impulseResponse(1u << 18, [&](const float x) { return tube.step(x); }));
    for (int n = 1; n <= 3; ++n)
    {
        const double theory{TracheaTube::resonanceHz(length, n)};
        if (theory > 20000.0)
        {
            continue;
        }
        EXPECT_NEAR(spectrum.peakHz(0.8 * theory, 1.2 * theory), theory, 0.02 * theory) << "resonance " << n;
    }
}

INSTANTIATE_TEST_SUITE_P(Lengths, TracheaResonanceTest, ::testing::Values(0.036f, 0.3f, 1.8f));

// The IIR form of trachea.coefficients() in the Python reference, in double.
TEST(TracheaTubeTest, LoopMatchesTheIirReference)
{
    constexpr double length{0.1};
    constexpr double reflection{0.7};
    constexpr double lossHz{6000.0};
    const double p{std::exp(-2.0 * std::numbers::pi * lossHz / kFs)};
    const double delay{2.0 * length / kSpeedOfSound * kFs - p / (1.0 - p)};
    const auto d = static_cast<size_t>(delay);
    const double frac{delay - static_cast<double>(d)};
    std::vector<double> a(d + 2, 0.0);
    a[0] = 1.0;
    a[1] += -p;
    a[d] += reflection * (1.0 - p) * (1.0 - frac);
    a[d + 1] += reflection * (1.0 - p) * frac;

    const auto x = noise(20000, 0);
    std::vector<double> y(x.size(), 0.0);
    TracheaTube tube{kFs};
    tube.configure(static_cast<float>(length), static_cast<float>(reflection), static_cast<float>(lossHz));
    tube.reset();
    double worst{0.0};
    for (size_t n = 0; n < x.size(); ++n)
    {
        double acc{static_cast<double>(x[n]) - (n >= 1 ? p * static_cast<double>(x[n - 1]) : 0.0)};
        for (size_t k = 1; k < a.size() && k <= n; ++k)
        {
            acc -= a[k] * y[n - k];
        }
        y[n] = acc;
        worst = std::max(worst, std::abs((1.0 - 0.5 * reflection) * y[n] - static_cast<double>(tube.step(x[n]))));
    }
    EXPECT_LT(worst, 1e-3);
}

TEST(TracheaTubeTest, NoReflectionPassesUnchanged)
{
    TracheaTube tube{kFs};
    tube.configure(0.1f, 0.f, 6000.f);
    for (const float v : {0.3f, -1.f, 0.7f})
    {
        EXPECT_FLOAT_EQ(tube.step(v), v);
    }
}

TEST(TracheaTubeTest, LengthChangeGlidesWithoutBlowingUp)
{
    TracheaTube tube{kFs};
    tube.configure(0.1f, 0.9f, 8000.f);
    tube.reset();
    const auto x = noise(static_cast<size_t>(kFs), 1);
    float worst{0.f};
    for (size_t i = 0; i < x.size(); ++i)
    {
        if (i % 9600 == 0)
        {
            tube.configure(i % 19200 == 0 ? 1.5f : 0.05f, 0.9f, 8000.f);
        }
        const float y{tube.step(x[i])};
        ASSERT_TRUE(std::isfinite(y));
        worst = std::max(worst, std::abs(y));
    }
    EXPECT_LT(worst, 30.f);
}

TEST(OecResonatorTest, PeakAtTheCenterWithUnityGain)
{
    OecResonator oec{kFs};
    oec.configure(4.f, 1.f);
    const auto spectrum = spectrumOf(impulseResponse(1u << 16, [&](const float x) { return oec.step(x, 3000.f); }));
    EXPECT_NEAR(spectrum.peakHz(100.0, 90000.0), 3000.0, 60.0);
    EXPECT_NEAR(spectrum.at(3000.0), 1.0, 0.02);
}

TEST(BeakRadiatorTest, CutoffRisesWithTheGape)
{
    float previous{0.f};
    for (const float gape : {0.f, 0.3f, 0.6f, 1.f})
    {
        const float cutoff{BeakRadiator::cutoffHz(gape, 7000.f)};
        EXPECT_GT(cutoff, previous);
        previous = cutoff;
    }
    const auto x = noise(1u << 16, 1);
    std::vector<double> share;
    for (const float gape : {0.05f, 0.9f})
    {
        BeakRadiator beak{kFs};
        beak.configure(7000.f, 0.f, 0.002f);
        std::vector<float> y(x.size());
        std::ranges::transform(x, y.begin(), [&](const float v) { return beak.step(v, gape); });
        const auto spectrum = spectrumOf(y);
        double high{0.0};
        double total{0.0};
        for (size_t k = 0; k < spectrum.magnitude.size(); ++k)
        {
            const double power{spectrum.magnitude[k] * spectrum.magnitude[k]};
            total += power;
            high += static_cast<double>(k) * spectrum.binHz > 8000.0 ? power : 0.0;
        }
        share.push_back(high / total);
    }
    EXPECT_GT(share[1], 3.0 * share[0]);
}

TEST(BirdTractTest, StableUnderSweptControls)
{
    BirdParams bird{};
    bird.formants.push({1500.f, 7.f, 0.f});
    BirdTract tract{kFs};
    tract.configure(bird);
    tract.reset();
    const auto x = noise(50000, 2);
    for (size_t i = 0; i < x.size(); ++i)
    {
        const float t{static_cast<float>(i) / static_cast<float>(x.size())};
        const float y{tract.step(x[i], 100.f * std::pow(800.f, t), t)};
        ASSERT_TRUE(std::isfinite(y));
        ASSERT_LT(std::abs(y), 20.f);
    }
}

TEST(FormantBankTest, PeaksAndValley)
{
    const std::array<Formant, 2> formants{{{1500.f, 7.f, 0.f}, {6000.f, 3.f, -10.f}}};
    FormantBank bank;
    bank.configure(formants, kFs);
    const auto spectrum = spectrumOf(impulseResponse(1u << 16, [&](const float x) { return bank.step(x); }));
    EXPECT_NEAR(spectrum.peakHz(100.0, 3000.0), 1500.0, 30.0);
    EXPECT_NEAR(db(spectrum.at(1500.0)), 0.0, 0.5);
    EXPECT_NEAR(db(spectrum.at(6000.0)), -10.0, 1.0);
    EXPECT_LT(db(spectrum.at(3500.0)), db(spectrum.at(6000.0)) - 3.0);
}

TEST(FormantBankTest, EmptyOrAboveNyquistLimitPassesUnchanged)
{
    FormantBank bank;
    bank.configure({}, kFs);
    EXPECT_FLOAT_EQ(bank.step(0.25f), 0.25f);
    const std::array<Formant, 1> tooHigh{{{0.47f * kFs, 5.f, 0.f}}};
    bank.configure(tooHigh, kFs);
    EXPECT_FLOAT_EQ(bank.step(-0.5f), -0.5f);
}
