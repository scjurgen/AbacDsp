#include <array>
#include <cmath>
#include <complex>
#include <numbers>

#include "gtest/gtest.h"

#include "Filters/BilinearTransform.h"
#include "ToneMeasurement.h"

namespace AbacDsp::Test
{
using measure::toDb;

namespace
{
constexpr double kSampleRate{48000.0};
constexpr double kC{2.0 * kSampleRate};

/// The analog frequency that the bilinear transform with c = 2 fs maps to the digital frequency.
double warped(const double frequencyHz)
{
    return kSampleRate / std::numbers::pi * std::tan(std::numbers::pi * frequencyHz / kSampleRate);
}

constexpr std::array<double, 6> kProbes{50.0, 300.0, 1000.0, 4000.0, 9000.0, 16000.0};
}

TEST(BilinearTransformTest, FirstOrderSectionIsTheAnalogResponseAtTheWarpedFrequency)
{
    constexpr double tau{1.0 / (2.0 * std::numbers::pi * 700.0)};
    const AnalogSection lowpass{1.0, 0.0, 0.0, 1.0, tau, 0.0};
    const AnalogSection shelf{1.0, 3.0 * tau, 0.0, 1.0, tau, 0.0};
    for (const AnalogSection& h : {lowpass, shelf})
    {
        const BiquadSection section = bilinearSection(h, kC);
        EXPECT_EQ(section.b2, 0.0f);
        EXPECT_EQ(section.a2, 0.0f);
        for (const double f : kProbes)
        {
            const auto digital = biquadSectionResponse(section, f, kSampleRate);
            const auto analog = analogSectionResponse(h, warped(f));
            EXPECT_NEAR(toDb(std::abs(digital)), toDb(std::abs(analog)), 1e-4) << f;
            EXPECT_NEAR(std::arg(digital), std::arg(analog), 1e-4) << f;
        }
    }
}

TEST(BilinearTransformTest, SecondOrderSectionIsTheAnalogResponseAtTheWarpedFrequency)
{
    constexpr double w0{2.0 * std::numbers::pi * 1200.0};
    const AnalogSection resonance{1.0, 0.0, 0.0, 1.0, 1.0 / (0.7 * w0), 1.0 / (w0 * w0)};
    const AnalogSection bandpass{0.0, 1.0 / (2.0 * w0), 0.0, 1.0, 1.0 / (2.0 * w0), 1.0 / (w0 * w0)};
    for (const AnalogSection& h : {resonance, bandpass})
    {
        const BiquadSection section = bilinearSection(h, kC);
        for (const double f : kProbes)
        {
            const auto digital = biquadSectionResponse(section, f, kSampleRate);
            const auto analog = analogSectionResponse(h, warped(f));
            EXPECT_NEAR(toDb(std::abs(digital)), toDb(std::abs(analog)), 1e-3) << f;
        }
    }
}

TEST(BilinearTransformTest, DcGainIsExactAndNyquistIsTheAnalogInfinity)
{
    const AnalogSection second{0.5, 2e-4, 3e-8, 2.0, 3e-4, 4e-8};
    const BiquadSection section = bilinearSection(second, kC);
    EXPECT_NEAR(std::abs(biquadSectionResponse(section, 0.0, kSampleRate)), second.b0 / second.a0, 1e-5);
    EXPECT_NEAR(std::abs(biquadSectionResponse(section, 0.5 * kSampleRate, kSampleRate)), second.b2 / second.a2, 1e-5);

    const AnalogSection first{0.5, 2e-4, 0.0, 2.0, 3e-4, 0.0};
    const BiquadSection firstSection = bilinearSection(first, kC);
    EXPECT_NEAR(std::abs(biquadSectionResponse(firstSection, 0.0, kSampleRate)), first.b0 / first.a0, 1e-5);
    EXPECT_NEAR(std::abs(biquadSectionResponse(firstSection, 0.5 * kSampleRate, kSampleRate)), first.b1 / first.a1,
                1e-5);
}

TEST(BilinearTransformTest, UnitSectionIsAPassThrough)
{
    const BiquadSection section = bilinearSection(AnalogSection{}, kC);
    for (const double f : kProbes)
    {
        EXPECT_NEAR(std::abs(biquadSectionResponse(section, f, kSampleRate)), 1.0, 1e-6) << f;
        EXPECT_NEAR(std::arg(biquadSectionResponse(section, f, kSampleRate)), 0.0, 1e-6) << f;
    }
}

TEST(BilinearTransformTest, AnalogResponseHasTheCornerOfAFirstOrderLowpass)
{
    constexpr double corner{700.0};
    const AnalogSection lowpass{1.0, 0.0, 0.0, 1.0, 1.0 / (2.0 * std::numbers::pi * corner), 0.0};
    EXPECT_NEAR(std::abs(analogSectionResponse(lowpass, corner)), 1.0 / std::numbers::sqrt2, 1e-12);
    EXPECT_NEAR(std::abs(analogSectionResponse(lowpass, 0.0)), 1.0, 1e-12);
}
}
