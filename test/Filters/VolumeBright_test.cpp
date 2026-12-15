#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

#include "gtest/gtest.h"

#include "Filters/VolumeBright.h"
#include "ToneMeasurement.h"

namespace AbacDsp::Test
{
using measure::measureSineGain;
using measure::toDb;

namespace
{
constexpr float kSampleRate{48000.0f};

/// The divider of the volume pot with the bright cap, normalised to DC, straight from the circuit.
double circuitLiftDb(const BrightNetwork& n, const double fraction, const double frequencyHz)
{
    const std::complex<double> s{0.0, 2.0 * std::numbers::pi * frequencyHz};
    const double ru = (1.0 - fraction) * n.potOhms;
    const double rl = fraction * n.potOhms;
    const std::complex<double> upper = ru / (1.0 + s * ru * n.capFarad);
    const std::complex<double> h = rl / (n.sourceOhms + upper + rl);
    const double dc = rl / (n.sourceOhms + ru + rl);
    return toDb(std::abs(h) / dc);
}
}

TEST(VolumeBrightTest, LiftEqualsTheCircuit)
{
    VolumeBright bright;
    bright.setSampleRate(kSampleRate);
    bright.setAmount(1.0f);
    const BrightNetwork network{};
    double worst = 0.0;
    for (const double fraction : {0.01, 0.034, 0.1, 0.3, 0.7, 0.95})
    {
        bright.setVolumeFraction(fraction);
        for (const double f : {100.0, 500.0, 1000.0, 2000.0, 4000.0})
        {
            const double analog = toDb(std::abs(analogSectionResponse(bright.getAnalog(), f)));
            EXPECT_NEAR(analog, circuitLiftDb(network, fraction, f), 1e-9) << fraction << " " << f;
            worst = std::max(worst, std::abs(toDb(std::abs(bright.response(f))) - analog));
        }
        EXPECT_NEAR(toDb(bright.getHighFrequencyLift()), circuitLiftDb(network, fraction, 1e9), 1e-6) << fraction;
    }
    EXPECT_LT(worst, 0.2);
}

TEST(VolumeBrightTest, StrongAtLowVolumeAndGoneAtFull)
{
    VolumeBright bright;
    bright.setSampleRate(kSampleRate);
    bright.setAmount(1.0f);
    bright.setVolume(0.3);
    EXPECT_GT(toDb(std::abs(bright.response(3000.0))), 6.0);
    EXPECT_NEAR(toDb(std::abs(bright.response(50.0))), 0.0, 0.05);
    bright.setVolume(1.0);
    EXPECT_LT(toDb(std::abs(bright.response(3000.0))), 0.1);
}

TEST(VolumeBrightTest, LiftShrinksAsTheVolumeComesUp)
{
    VolumeBright bright;
    bright.setSampleRate(kSampleRate);
    bright.setAmount(1.0f);
    double previous = 1e9;
    for (const double knob : {0.0, 0.3, 0.5, 0.7, 1.0})
    {
        bright.setVolume(knob);
        const double lift = toDb(bright.getHighFrequencyLift());
        EXPECT_LT(lift, previous) << knob;
        previous = lift;
    }
}

TEST(VolumeBrightTest, AmountZeroIsExactPassThrough)
{
    VolumeBright bright;
    bright.setSampleRate(kSampleRate);
    bright.setVolume(0.2);
    bright.setAmount(0.0f);
    for (int i = 0; i < 2000; ++i)
    {
        const float x = std::sin(0.37f * static_cast<float>(i)) * 0.8f;
        EXPECT_EQ(bright.step(x), x);
    }
}

TEST(VolumeBrightTest, RunningFilterMatchesDesign)
{
    VolumeBright bright;
    bright.setSampleRate(kSampleRate);
    bright.setVolume(0.3);
    bright.setAmount(0.7f);
    for (const double f : {200.0, 2000.0, 8000.0})
    {
        bright.reset();
        const double measured =
            measureSineGain([&bright](const float x) { return bright.step(x); }, f, 48000.0, 0.1, 0.2, 0.5);
        EXPECT_NEAR(toDb(measured), toDb(std::abs(bright.response(f))), 0.01) << f;
    }
}
}
