#include <array>
#include <cmath>
#include <complex>
#include <gtest/gtest.h>
#include <numbers>
#include <utility>
#include <vector>

#include "impl/BirdAirAbsorption.h"

namespace
{
constexpr double kFs{kAirAbsorptionSampleRate};

[[nodiscard]] std::vector<float> impulseResponse(const float distance)
{
    BirdAirAbsorption air;
    air.setDistance(distance, true);
    std::vector<float> h(4096);
    for (size_t i = 0; i < h.size(); ++i)
    {
        h[i] = air.step(i == 0 ? 1.f : 0.f);
    }
    return h;
}

[[nodiscard]] double responseDb(const std::vector<float>& h, const double hz)
{
    std::complex<double> sum{};
    for (size_t k = 0; k < h.size(); ++k)
    {
        sum += static_cast<double>(h[k]) * std::polar(1.0, -2.0 * std::numbers::pi * hz * static_cast<double>(k) / kFs);
    }
    return 20.0 * std::log10(std::abs(sum));
}

// Error against ISO 9613-1 from 500 Hz to 20 kHz; below -40 dB only a missing attenuation counts.
[[nodiscard]] double worstErrorDb(const float distance)
{
    const auto h = impulseResponse(distance);
    double worst{0.0};
    for (double hz = 500.0; hz <= 20000.0; hz *= 1.05)
    {
        const double target{-isoAbsorptionDbPerM(hz) * distance};
        const double response{responseDb(h, hz)};
        worst = std::max(worst, target < -40.0 ? std::max(response + 40.0, 0.0) : std::abs(response - target));
    }
    return worst;
}
}

// ISO 9613-2:1996 Table 2, 20 degrees C, 70 % relative humidity (dB/km).
TEST(IsoAbsorptionTest, MatchesTheTableOfIso9613)
{
    constexpr std::array<std::pair<double, double>, 4> table{
        {{1000.0, 4.98}, {2000.0, 9.02}, {4000.0, 22.9}, {8000.0, 76.6}}};
    for (const auto& [hz, dbPerKm] : table)
    {
        EXPECT_NEAR(isoAbsorptionDbPerM(hz) * 1000.0, dbPerKm, 0.03 * dbPerKm) << hz << " Hz";
    }
}

TEST(BirdAirAbsorptionTest, ApproximatesIsoFrom500HzTo20kHz)
{
    double nearWorst{0.0};
    double farWorst{0.0};
    for (float d = 0.f; d <= 200.f; d += 1.f)
    {
        (d <= 100.f ? nearWorst : farWorst) = std::max(d <= 100.f ? nearWorst : farWorst, worstErrorDb(d));
    }
    EXPECT_LT(nearWorst, 0.5);
    EXPECT_LT(farWorst, 3.5);
}

TEST(BirdAirAbsorptionTest, ZeroDistancePassesUnchanged)
{
    BirdAirAbsorption air;
    for (const float v : {0.5f, -0.25f, 1.f})
    {
        EXPECT_FLOAT_EQ(air.step(v), v);
    }
}

TEST(BirdAirAbsorptionTest, DistanceBeyondTheTableIsClamped)
{
    EXPECT_EQ(impulseResponse(500.f), impulseResponse(BirdAirAbsorption::kMaxDistanceM));
}

// A 1 kHz tone while the distance sweeps from 0 to 200 m and back: no step larger than the tone's own slope.
TEST(BirdAirAbsorptionTest, DistanceSweepIsClickFree)
{
    BirdAirAbsorption air;
    const auto fs = static_cast<float>(kFs);
    const float slope{2.f * std::numbers::pi_v<float> * 1000.f / fs};
    float previous{0.f};
    float worst{0.f};
    for (size_t i = 0; i < static_cast<size_t>(2.f * fs); ++i)
    {
        if (i % 480 == 0)
        {
            air.setDistance(i < static_cast<size_t>(fs) ? 200.f * static_cast<float>(i) / fs
                                                        : 200.f * (2.f - static_cast<float>(i) / fs));
        }
        const float y{air.step(std::sin(slope * static_cast<float>(i)))};
        worst = std::max(worst, std::abs(y - previous));
        previous = y;
    }
    EXPECT_LT(worst, 1.05f * slope);
}
