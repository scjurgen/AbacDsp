#include <array>
#include <cmath>
#include <complex>
#include <gtest/gtest.h>
#include <numbers>
#include <vector>

#include "impl/BirdEqFilter.h"

namespace
{
constexpr float kFs{48000.f};
using Eq = BirdEqFilter<512>;

[[nodiscard]] double responseDb(const Eq::Taps& taps, const double hz)
{
    std::complex<double> sum{};
    for (size_t k = 0; k < taps.size(); ++k)
    {
        sum +=
            static_cast<double>(taps[k]) * std::polar(1.0, -2.0 * std::numbers::pi * hz * static_cast<double>(k) / kFs);
    }
    return 20.0 * std::log10(std::abs(sum));
}

// The crow-caw tract.eq points in Hz (relative points times its base frequency of 1103.78 Hz).
[[nodiscard]] std::vector<EqPoint> crowEq()
{
    constexpr std::array<std::array<float, 2>, 18> relative{{{2.537f, 0.0f},
                                                             {2.718f, -4.6f},
                                                             {2.944f, -12.5f},
                                                             {3.171f, -13.9f},
                                                             {3.397f, -12.4f},
                                                             {3.624f, -11.0f},
                                                             {3.85f, -10.7f},
                                                             {4.077f, -10.2f},
                                                             {4.303f, -8.7f},
                                                             {4.53f, -6.9f},
                                                             {4.983f, -3.1f},
                                                             {5.436f, -2.0f},
                                                             {5.889f, -3.7f},
                                                             {6.342f, -5.1f},
                                                             {6.795f, -7.8f},
                                                             {7.248f, -10.9f},
                                                             {8.154f, -13.1f},
                                                             {9.06f, -13.0f}}};
    std::vector<EqPoint> points;
    for (const auto& [f, dbValue] : relative)
    {
        points.push_back({f * 1103.78373f, dbValue});
    }
    return points;
}
}

TEST(EqCurveTest, InterpolatesInLogFrequencyAndHoldsTheEnds)
{
    const std::array<EqPoint, 2> points{{{1000.f, 0.f}, {4000.f, -12.f}}};
    EXPECT_NEAR(eqGainDb(points, 100.f), 0.f, 1e-6f);
    EXPECT_NEAR(eqGainDb(points, 1000.f), 0.f, 1e-6f);
    EXPECT_NEAR(eqGainDb(points, 2000.f), -6.f, 1e-4f);
    EXPECT_NEAR(eqGainDb(points, 4000.f), -12.f, 1e-5f);
    EXPECT_NEAR(eqGainDb(points, 9000.f), -12.f, 1e-6f);
    EXPECT_FLOAT_EQ(eqGainDb({}, 1234.f), 0.f);
}

TEST(BirdEqFilterTest, AttenuatesTonesAsSpecified)
{
    const std::array<EqPoint, 2> points{{{1000.f, 0.f}, {4000.f, -20.f}}};
    const auto taps = Eq::design(points, kFs);
    EXPECT_NEAR(responseDb(taps, 1000.0), 0.0, 0.2);
    EXPECT_NEAR(responseDb(taps, 4000.0), -20.0, 0.2);
}

TEST(BirdEqFilterTest, FollowsTheCrowCurveFrom200HzTo20kHz)
{
    const auto points = crowEq();
    const auto taps = Eq::design(points, kFs);
    double worst{0.0};
    for (double hz = 200.0; hz <= 20000.0; hz *= 1.01)
    {
        worst = std::max(worst, std::abs(responseDb(taps, hz) - eqGainDb(points, static_cast<float>(hz))));
    }
    EXPECT_LT(worst, 0.1);
}

TEST(BirdEqFilterTest, IsMinimumPhaseEnergyComesFirst)
{
    const auto taps = Eq::design(crowEq(), kFs);
    double early{0.0};
    double total{0.0};
    for (size_t k = 0; k < taps.size(); ++k)
    {
        const double e{static_cast<double>(taps[k]) * taps[k]};
        total += e;
        early += k < 32 ? e : 0.0;
    }
    EXPECT_GT(early / total, 0.9);
}

TEST(BirdEqFilterTest, ConvolutionMatchesTheTaps)
{
    Eq eq;
    const auto taps = Eq::design(crowEq(), kFs);
    eq.setTaps(taps);
    for (size_t round = 0; round < 3; ++round)
    {
        for (size_t k = 0; k < taps.size(); ++k)
        {
            EXPECT_FLOAT_EQ(eq.step(k == 0 ? 1.f : 0.f), taps[k]) << "round " << round << " tap " << k;
        }
    }
}

TEST(BirdEqFilterTest, NoPointsPassesUnchanged)
{
    Eq eq;
    eq.setTaps(Eq::design({}, kFs));
    for (const float v : {0.5f, -0.25f, 1.f})
    {
        EXPECT_FLOAT_EQ(eq.step(v), v);
    }
}
