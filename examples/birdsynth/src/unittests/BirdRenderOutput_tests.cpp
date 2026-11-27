#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <vector>

#include "BirdRenderOutput.h"

namespace
{
[[nodiscard]] float dbfs(const float x)
{
    return 20.f * std::log10(x);
}

/// A bird panned to the centre at constant power: both channels carry x / sqrt(2), with a larger negative swing.
struct CentredRender
{
    std::vector<float> left;
    std::vector<float> right;
};

[[nodiscard]] CentredRender centredRender()
{
    const std::vector<float> bird{0.2f, -0.5f, 0.4f, -0.9f, 0.6f, 0.f};
    CentredRender r{};
    for (const float x : bird)
    {
        r.left.push_back(x / std::numbers::sqrt2_v<float>);
        r.right.push_back(x / std::numbers::sqrt2_v<float>);
    }
    return r;
}
} // namespace

TEST(BirdRenderOutputTest, MonoEqualsTheBirdBeforeACentredPan)
{
    const auto r = centredRender();
    const auto out = RenderOutput::of(r.left, r.right, false);
    ASSERT_EQ(out.channels.size(), 1u);
    EXPECT_NEAR(out.channels[0][3], -0.9f, 1e-6f);
    EXPECT_NEAR(out.peak(), 0.9f, 1e-6f);
}

TEST(BirdRenderOutputTest, NormalizedMonoPeaksAtTheTargetNotThreeDbAbove)
{
    const auto r = centredRender();
    auto out = RenderOutput::of(r.left, r.right, false);
    out.normalizeTo(-1.f);
    EXPECT_NEAR(dbfs(out.peak()), -1.f, 1e-4f);
    for (const float x : out.channels[0])
    {
        EXPECT_LT(std::abs(x), 1.f);
    }
}

TEST(BirdRenderOutputTest, NormalizedStereoPeaksAtTheTarget)
{
    auto r = centredRender();
    r.right[1] = -0.8f;
    auto out = RenderOutput::of(r.left, r.right, true);
    ASSERT_EQ(out.channels.size(), 2u);
    out.normalizeTo(-6.f);
    EXPECT_NEAR(dbfs(out.peak()), -6.f, 1e-4f);
    EXPECT_NEAR(out.channels[1][1] / out.channels[0][3], -0.8f / (-0.9f / std::numbers::sqrt2_v<float>), 1e-5f);
}

TEST(BirdRenderOutputTest, SilenceStaysSilent)
{
    const std::vector<float> zeros(8, 0.f);
    auto out = RenderOutput::of(zeros, zeros, false);
    out.normalizeTo(-1.f);
    EXPECT_EQ(out.peak(), 0.f);
}
