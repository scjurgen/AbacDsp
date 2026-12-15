#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <random>
#include <tuple>
#include <vector>

#include "gtest/gtest.h"

#include "Delays/SlapDelay.h"

namespace AbacDsp::Test
{
namespace
{
constexpr float kSampleRate{48000.0f};

struct Stereo
{
    std::vector<float> left;
    std::vector<float> right;
};

SlapDelay makeSlap(const float timeMs, const float mix, const float spread)
{
    SlapDelay slap{kSampleRate};
    slap.setTimeMs(timeMs);
    slap.setMix(mix);
    slap.setSpread(spread);
    slap.reset();
    return slap;
}

Stereo impulseResponse(SlapDelay& slap, const size_t length)
{
    Stereo out{std::vector<float>(length), std::vector<float>(length)};
    for (size_t i = 0; i < length; ++i)
    {
        const float in = i == 0 ? 1.0f : 0.0f;
        std::tie(out.left[i], out.right[i]) = slap.step(in, in);
    }
    return out;
}

double rms(const std::vector<float>& x, const size_t from)
{
    double sum = 0.0;
    for (size_t i = from; i < x.size(); ++i)
    {
        sum += static_cast<double>(x[i]) * static_cast<double>(x[i]);
    }
    return std::sqrt(sum / static_cast<double>(x.size() - from));
}
}

TEST(SlapDelayTest, MixZeroPassesBothInputsThroughUnchanged)
{
    auto slap = makeSlap(120.0f, 0.0f, 1.0f);
    std::mt19937 random{3};
    std::uniform_real_distribution<float> noise{-1.0f, 1.0f};
    for (size_t i = 0; i < 20000; ++i)
    {
        const float l = noise(random);
        const float r = noise(random);
        const auto [outL, outR] = slap.step(l, r);
        ASSERT_EQ(outL, l);
        ASSERT_EQ(outR, r);
    }
}

TEST(SlapDelayTest, PositiveTimePutsTheEchoOnTheRightSpeakerOnly)
{
    auto slap = makeSlap(100.0f, 1.0f, 1.0f);
    const auto out = impulseResponse(slap, 6000);
    EXPECT_NEAR(out.left[0], 1.0f, 1e-6f);
    EXPECT_NEAR(out.right[0], 0.0f, 1e-6f);
    EXPECT_NEAR(out.right[4800], 1.0f, 1e-5f);
    for (size_t i = 1; i < out.left.size(); ++i)
    {
        ASSERT_NEAR(out.left[i], 0.0f, 1e-6f) << i;
        if (i != 4800)
        {
            ASSERT_NEAR(out.right[i], 0.0f, 1e-3f) << i;
        }
    }
}

TEST(SlapDelayTest, NegativeTimePutsTheEchoOnTheLeftSpeakerOnly)
{
    auto slap = makeSlap(-100.0f, 1.0f, 1.0f);
    const auto out = impulseResponse(slap, 6000);
    EXPECT_NEAR(out.left[4800], 1.0f, 1e-5f);
    EXPECT_NEAR(out.right[0], 1.0f, 1e-6f);
    EXPECT_NEAR(out.left[0], 0.0f, 1e-6f);
    for (size_t i = 1; i < out.right.size(); ++i)
    {
        ASSERT_NEAR(out.right[i], 0.0f, 1e-6f) << i;
    }
}

TEST(SlapDelayTest, SpreadZeroIsAMonoSlapWhateverTheSign)
{
    for (const float time : {80.0f, -80.0f})
    {
        auto slap = makeSlap(time, 0.6f, 0.0f);
        const auto out = impulseResponse(slap, 5000);
        for (size_t i = 0; i < out.left.size(); ++i)
        {
            ASSERT_NEAR(out.left[i], out.right[i], 1e-6f) << i;
        }
        EXPECT_NEAR(out.left[3840], std::sin(0.5f * std::numbers::pi_v<float> * 0.6f), 1e-5f);
    }
}

TEST(SlapDelayTest, HalfSpreadGivesTheOtherSideHalfTheMix)
{
    auto slap = makeSlap(100.0f, 0.8f, 0.5f);
    const auto out = impulseResponse(slap, 6000);
    constexpr float kHalfPi{0.5f * std::numbers::pi_v<float>};
    EXPECT_NEAR(out.right[4800], std::sin(kHalfPi * 0.8f), 1e-5f);
    EXPECT_NEAR(out.left[4800], std::sin(kHalfPi * 0.4f), 1e-5f);
    EXPECT_NEAR(out.left[0], std::cos(kHalfPi * 0.4f), 1e-5f);
}

TEST(SlapDelayTest, TheMixCrossfadesWithEqualPower)
{
    std::mt19937 random{5};
    std::uniform_real_distribution<float> noise{-1.0f, 1.0f};
    std::vector<float> in(96000);
    for (float& x : in)
    {
        x = noise(random);
    }
    for (const float mix : {0.2f, 0.5f, 0.8f, 1.0f})
    {
        auto slap = makeSlap(150.0f, mix, 0.0f);
        std::vector<float> out(in.size());
        for (size_t i = 0; i < in.size(); ++i)
        {
            out[i] = slap.step(in[i], in[i]).first;
        }
        EXPECT_NEAR(rms(out, 24000) / rms(in, 24000), 1.0, 0.03) << mix;
    }
}

TEST(SlapDelayTest, TheTimeIsClampedToTheMaximum)
{
    auto slap = makeSlap(900.0f, 1.0f, 1.0f);
    const auto out = impulseResponse(slap, 13000);
    EXPECT_NEAR(out.right[12000], 1.0f, 1e-5f);
}

TEST(SlapDelayTest, ATimeChangeBendsTheEchoWithoutAJump)
{
    auto slap = makeSlap(50.0f, 1.0f, 1.0f);
    float previous = 0.0f;
    float worst = 0.0f;
    for (size_t i = 0; i < 48000; ++i)
    {
        if (i == 24000)
        {
            slap.setTimeMs(200.0f);
        }
        const float in = std::sin(2.0f * std::numbers::pi_v<float> * 200.0f * static_cast<float>(i) / kSampleRate);
        const float out = slap.step(in, in).second;
        if (i > 4000)
        {
            worst = std::max(worst, std::abs(out - previous));
        }
        previous = out;
    }
    EXPECT_LT(worst, 0.05f);
}

TEST(SlapDelayTest, FlippingTheSignMovesTheEchoWithoutAJump)
{
    auto slap = makeSlap(60.0f, 0.7f, 1.0f);
    float previousLeft = 0.0f;
    float previousRight = 0.0f;
    float worst = 0.0f;
    for (size_t i = 0; i < 24000; ++i)
    {
        if (i == 12000)
        {
            slap.setTimeMs(-60.0f);
        }
        const auto [left, right] = slap.step(1.0f, 1.0f);
        if (i > 4000)
        {
            worst = std::max({worst, std::abs(left - previousLeft), std::abs(right - previousRight)});
        }
        previousLeft = left;
        previousRight = right;
    }
    EXPECT_LT(worst, 0.01f);
    EXPECT_GT(previousLeft, 0.0f);
}
}
