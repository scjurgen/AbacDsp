#include <algorithm>
#include <array>
#include <cmath>
#include <complex>

#include "gtest/gtest.h"

#include "Delays/SpectralRadiusStabiliser.h"

namespace AbacDsp::Test
{
namespace
{
struct Case
{
    std::array<float, 4> input;
    std::array<float, 4> expected;
};

/// Radius from the eigenvalues in complex arithmetic, the textbook form the closed form must agree with.
float referenceRadius(const std::array<float, 4>& m)
{
    const std::complex<float> trace{m[0] + m[1], 0.0f};
    const std::complex<float> determinant{m[0] * m[1] - m[2] * m[3], 0.0f};
    const auto root = std::sqrt(trace * trace - 4.0f * determinant);
    return std::max(std::abs((trace + root) / 2.0f), std::abs((trace - root) / 2.0f));
}
}

TEST(SpectralRadiusStabiliserTest, KnownMatrices)
{
    const std::array<Case, 8> cases{{
        {{0.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f}},
        {{0.5f, 0.5f, 0.5f, 0.5f}, {0.5f, 0.5f, 0.5f, 0.5f}},
        {{1.0f, 1.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 0.0f, 0.0f}},
        {{1.0f, 1.0f, 1.0f, 1.0f}, {0.5547847f, 0.5547847f, 0.5547847f, 0.5547847f}},
        {{0.8f, 0.8f, 0.2f, 0.2f}, {0.8f, 0.8f, 0.2f, 0.2f}},
        {{1.0f, 0.9f, 0.9f, 0.8f}, {0.60676199f, 0.54608577f, 0.54608577f, 0.48540962f}},
        {{1.0f, 1.0f, 1.0f, 0.5f}, {0.5857864f, 0.5857864f, 0.5857864f, 0.2928932f}},
        {{1.0f, 0.9f, 0.8f, 0.7f}, {0.58823526f, 0.52941173f, 0.47058824f, 0.41176468f}},
    }};
    for (const Case& c : cases)
    {
        const auto applied = SpectralRadiusStabiliser::stabilise(c.input);
        for (size_t i = 0; i < applied.size(); ++i)
        {
            EXPECT_NEAR(applied[i], c.expected[i], 1e-5f);
        }
    }
}

TEST(SpectralRadiusStabiliserTest, ClosedFormRadiusMatchesComplexEigenvalues)
{
    for (float a = -1.0f; a <= 1.0f; a += 0.25f)
    {
        for (float b = -1.0f; b <= 1.0f; b += 0.25f)
        {
            for (float c = -1.0f; c <= 1.0f; c += 0.25f)
            {
                for (float d = -1.0f; d <= 1.0f; d += 0.25f)
                {
                    const std::array<float, 4> m{a, b, c, d};
                    EXPECT_NEAR(SpectralRadiusStabiliser::spectralRadius(m), referenceRadius(m), 1e-5f)
                        << a << " " << b << " " << c << " " << d;
                }
            }
        }
    }
}

TEST(SpectralRadiusStabiliserTest, RotationHasRadiusOne)
{
    EXPECT_NEAR(SpectralRadiusStabiliser::spectralRadius({0.0f, 0.0f, 1.0f, -1.0f}), 1.0f, 1e-6f);
}

TEST(SpectralRadiusStabiliserTest, NeverRaisesAnEntryAndStaysNearOne)
{
    constexpr float kLimit{1.1096f};
    for (float a = 0.0f; a <= 1.0f; a += 0.1f)
    {
        for (float b = 0.0f; b <= 1.0f; b += 0.1f)
        {
            for (float c = 0.0f; c <= 1.0f; c += 0.1f)
            {
                for (float d = 0.0f; d <= 1.0f; d += 0.1f)
                {
                    const std::array<float, 4> m{a, b, c, d};
                    const auto applied = SpectralRadiusStabiliser::stabilise(m);
                    for (size_t i = 0; i < 4; ++i)
                    {
                        EXPECT_LE(applied[i], m[i] + 1e-6f);
                    }
                    EXPECT_LE(SpectralRadiusStabiliser::spectralRadius(applied), kLimit);
                }
            }
        }
    }
}

TEST(SpectralRadiusStabiliserTest, FullFeedbackInBothPartsBuildsUpAboutElevenPercent)
{
    const auto applied = SpectralRadiusStabiliser::stabilise({1.0f, 1.0f, 1.0f, 1.0f});
    EXPECT_NEAR(SpectralRadiusStabiliser::spectralRadius(applied), std::pow(2.0f, 0.15f), 1e-5f);
}

TEST(SpectralRadiusStabiliserTest, BelowTheDangerZoneTheRadiusEndsAtExactlyOne)
{
    const auto applied = SpectralRadiusStabiliser::stabilise({1.0f, 1.0f, 0.5f, 0.5f});
    EXPECT_NEAR(SpectralRadiusStabiliser::spectralRadius(applied), 1.0f, 1e-6f);
}
}
