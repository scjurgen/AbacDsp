#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <vector>

#include "Synthesizer/StealFade.h"

namespace AbacDsp::Test
{

namespace
{
constexpr size_t kBlock{16};
constexpr size_t kFade{64};
using Fade = StealFade<kBlock, kFade>;

/// A voice that plays a constant on both sides.
void addConstant(Fade& fade, const float left, const float right)
{
    fade.add(
        [left, right](float* l, float* r)
        {
            std::fill_n(l, kBlock, left);
            std::fill_n(r, kBlock, right);
        });
}

struct Stereo
{
    std::vector<float> left;
    std::vector<float> right;
};

Stereo play(Fade& fade, const size_t blocks)
{
    Stereo out{std::vector<float>(blocks * kBlock), std::vector<float>(blocks * kBlock)};
    for (size_t block = 0; block < blocks; ++block)
    {
        fade.play(out.left.data() + block * kBlock, out.right.data() + block * kBlock);
    }
    return out;
}
}

TEST(StealFade, startsAtFullLevelAndFallsSmoothlyToZero)
{
    Fade fade;
    EXPECT_FALSE(fade.isActive());
    addConstant(fade, 1.f, -0.5f);
    EXPECT_TRUE(fade.isActive());
    const auto out = play(fade, 6);
    EXPECT_FALSE(fade.isActive());
    EXPECT_FLOAT_EQ(out.left[0], 1.f);
    EXPECT_FLOAT_EQ(out.right[0], -0.5f);
    EXPECT_NEAR(out.left[kFade / 2], 0.5f, 1e-6f);
    EXPECT_LT(out.left[kFade - 1], 1e-3f);
    for (size_t i = 1; i < kFade; ++i)
    {
        EXPECT_LE(out.left[i], out.left[i - 1]) << i;
        EXPECT_FLOAT_EQ(out.right[i], -0.5f * out.left[i]) << i;
    }
    EXPECT_TRUE(std::all_of(out.left.begin() + kFade, out.left.end(), [](const float v) { return v == 0.f; }));
}

TEST(StealFade, takesTheBlocksOfTheVoiceInOrder)
{
    Fade fade;
    float counter = 0.f;
    fade.add(
        [&counter](float* l, float* r)
        {
            for (size_t i = 0; i < kBlock; ++i)
            {
                l[i] = r[i] = ++counter;
            }
        });
    EXPECT_FLOAT_EQ(counter, static_cast<float>(kFade));
    Fade unity;
    addConstant(unity, 1.f, 1.f);
    const auto out = play(fade, 4);
    const auto gain = play(unity, 4);
    for (size_t i = 0; i < kFade; ++i)
    {
        EXPECT_NEAR(out.left[i], static_cast<float>(i + 1) * gain.left[i], 1e-5f) << i;
    }
}

TEST(StealFade, fadesThatOverlapAddUpAlsoAroundTheEndOfTheBuffer)
{
    Fade single;
    addConstant(single, 1.f, 1.f);
    const auto one = play(single, 4);
    for (const size_t offset : {0u, 1u, 3u})
    {
        Fade fade;
        addConstant(fade, 1.f, 1.f);
        std::vector<float> out = play(fade, offset).left;
        addConstant(fade, 0.25f, 0.25f);
        const auto rest = play(fade, 5).left;
        out.insert(out.end(), rest.begin(), rest.end());
        for (size_t i = 0; i < out.size(); ++i)
        {
            const size_t second = offset * kBlock;
            const float expected = (i < kFade ? one.left[i] : 0.f) +
                                   (i >= second && i < second + kFade ? 0.25f * one.left[i - second] : 0.f);
            EXPECT_NEAR(out[i], expected, 1e-6f) << "offset " << offset << ", sample " << i;
        }
        EXPECT_FALSE(fade.isActive());
    }
}

TEST(StealFade, addsToWhatIsThereAndResetForgetsTheFade)
{
    Fade fade;
    addConstant(fade, 1.f, 1.f);
    std::array<float, kBlock> left;
    std::array<float, kBlock> right;
    left.fill(2.f);
    right.fill(3.f);
    fade.play(left.data(), right.data());
    EXPECT_FLOAT_EQ(left[0], 3.f);
    EXPECT_FLOAT_EQ(right[0], 4.f);
    fade.reset();
    EXPECT_FALSE(fade.isActive());
    const auto out = play(fade, 5);
    EXPECT_TRUE(std::all_of(out.left.begin(), out.left.end(), [](const float v) { return v == 0.f; }));
}

}
