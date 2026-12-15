#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

#include "gtest/gtest.h"

#include "Filters/HalfbandFir.h"
#include "ToneMeasurement.h"

namespace AbacDsp::Test
{
using measure::toDb;
using measure::toneAmplitude;

namespace
{
constexpr size_t kTaps{23};
constexpr double kAttenuationDb{90.0};
constexpr double kRate{48000.0};
using Kernel = HalfbandKernel<kTaps>;

std::vector<float> sine(const double hz, const double rate, const size_t samples, const double amplitude = 0.5)
{
    std::vector<float> x(samples);
    for (size_t i = 0; i < samples; ++i)
    {
        x[i] = static_cast<float>(amplitude * std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / rate));
    }
    return x;
}

std::vector<float> decimate(const Kernel& kernel, const std::vector<float>& x)
{
    HalfbandDecimator<kTaps> decimator{kernel};
    std::vector<float> y;
    for (size_t i = 0; i + 1 < x.size(); i += 2)
    {
        y.push_back(decimator.step(x[i], x[i + 1]));
    }
    return y;
}

std::vector<float> interpolate(const Kernel& kernel, const std::vector<float>& x)
{
    HalfbandInterpolator<kTaps> interpolator{kernel};
    std::vector<float> y;
    for (const float v : x)
    {
        float first = 0.0f;
        float second = 0.0f;
        interpolator.step(v, first, second);
        y.push_back(first);
        y.push_back(second);
    }
    return y;
}

std::vector<float> tail(const std::vector<float>& x, const size_t skip)
{
    return {x.begin() + static_cast<std::ptrdiff_t>(skip), x.end()};
}
}

TEST(HalfbandFirTest, KernelIsHalfBandWithUnitDcAndZeroNyquist)
{
    const auto kernel = designHalfband<kTaps>(kAttenuationDb);
    EXPECT_EQ(Kernel::kCentre, 11u);
    EXPECT_EQ(Kernel::kPairs, 6u);
    EXPECT_NEAR(halfbandAmplitude(kernel, 0.0, kRate), 1.0, 1e-15);
    EXPECT_NEAR(halfbandAmplitude(kernel, 24000.0, kRate), 0.0, 1e-15);
    for (const double f : {100.0, 3000.0, 7000.0, 11000.0, 12000.0})
    {
        EXPECT_NEAR(halfbandAmplitude(kernel, f, kRate) + halfbandAmplitude(kernel, 24000.0 - f, kRate), 1.0, 1e-14)
            << f;
    }
    for (size_t k = 0; k < Kernel::kPairs; ++k)
    {
        EXPECT_EQ(kernel.odd[k] > 0.0, k % 2 == 0) << k;
    }
}

TEST(HalfbandFirTest, PassBandToFiveKilohertzAndStopBandFromNineteen)
{
    const auto kernel = designHalfband<kTaps>(kAttenuationDb);
    double pass = 0.0;
    for (double f = 0.0; f <= 5000.0; f += 10.0)
    {
        pass = std::max(pass, std::abs(toDb(halfbandAmplitude(kernel, f, kRate))));
    }
    double stop = -300.0;
    for (double f = 19000.0; f <= 24000.0; f += 10.0)
    {
        stop = std::max(stop, toDb(halfbandAmplitude(kernel, f, kRate)));
    }
    EXPECT_LT(pass, 0.001);
    EXPECT_LT(stop, -88.0);
}

TEST(HalfbandFirTest, KaiserBetaFollowsTheThreeRanges)
{
    EXPECT_EQ(kaiserBeta(10.0), 0.0);
    EXPECT_NEAR(kaiserBeta(21.0), 0.0, 1e-12);
    EXPECT_NEAR(kaiserBeta(30.0), 0.5842 * std::pow(9.0, 0.4) + 0.07886 * 9.0, 1e-12);
    EXPECT_NEAR(kaiserBeta(90.0), 0.1102 * 81.3, 1e-12);
}

TEST(HalfbandFirTest, DecimatorFollowsTheTheoryAndRejectsWhatWouldFold)
{
    const auto kernel = designHalfband<kTaps>(kAttenuationDb);
    const size_t n = 96000;
    for (const double f : {200.0, 1000.0, 4000.0, 8000.0})
    {
        const auto y = tail(decimate(kernel, sine(f, kRate, n)), 100);
        const double gain = std::abs(toneAmplitude(y, f, kRate / 2.0)) / 0.5;
        EXPECT_NEAR(toDb(gain), toDb(halfbandAmplitude(kernel, f, kRate)), 0.001) << f;
    }
    const auto y = tail(decimate(kernel, sine(20000.0, kRate, n)), 100);
    const double folded = std::abs(toneAmplitude(y, 4000.0, kRate / 2.0)) / 0.5;
    EXPECT_LT(toDb(folded), -88.0);
}

TEST(HalfbandFirTest, InterpolatorFollowsTheTheoryAndRejectsTheImage)
{
    const auto kernel = designHalfband<kTaps>(kAttenuationDb);
    const size_t n = 48000;
    for (const double f : {200.0, 3000.0, 5000.0})
    {
        const auto y = tail(interpolate(kernel, sine(f, kRate / 2.0, n)), 100);
        const double gain = std::abs(toneAmplitude(y, f, kRate)) / 0.5;
        const double image = std::abs(toneAmplitude(y, 24000.0 - f, kRate)) / 0.5;
        EXPECT_NEAR(toDb(gain), toDb(halfbandAmplitude(kernel, f, kRate)), 0.001) << f;
        EXPECT_LT(toDb(image), -88.0) << f;
    }
}

TEST(HalfbandFirTest, DownAndUpIsTheInputDelayedInThePassBand)
{
    const auto kernel = designHalfband<kTaps>(kAttenuationDb);
    const auto x = sine(1234.5, kRate, 9600);
    const auto y = interpolate(kernel, decimate(kernel, x));
    // One sample less than the two filter delays: the decimator's output stands for the second of its two inputs.
    const size_t delay = 2 * Kernel::kCentre - 1;
    double worst = 0.0;
    for (size_t i = 200; i < y.size(); ++i)
    {
        worst = std::max(worst, static_cast<double>(std::abs(y[i] - x[i - delay])));
    }
    EXPECT_LT(worst, 1e-4);
}

TEST(HalfbandFirTest, ResetClearsTheState)
{
    const auto kernel = designHalfband<kTaps>(kAttenuationDb);
    HalfbandDecimator<kTaps> decimator{kernel};
    HalfbandInterpolator<kTaps> interpolator{kernel};
    for (int i = 0; i < 50; ++i)
    {
        float a = 0.0f;
        float b = 0.0f;
        static_cast<void>(decimator.step(1.0f, -1.0f));
        interpolator.step(1.0f, a, b);
    }
    decimator.reset();
    interpolator.reset();
    float a = 1.0f;
    float b = 1.0f;
    EXPECT_EQ(decimator.step(0.0f, 0.0f), 0.0f);
    interpolator.step(0.0f, a, b);
    EXPECT_EQ(a, 0.0f);
    EXPECT_EQ(b, 0.0f);
}
}
