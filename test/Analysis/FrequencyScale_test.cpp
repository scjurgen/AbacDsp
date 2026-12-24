#include <gtest/gtest.h>

#include "Analysis/FrequencyScale.h"

namespace AbacDsp::Test
{

TEST(FrequencyScale, melFollowsTheFormulaAndInverts)
{
    EXPECT_FLOAT_EQ(0.f, hzToMel(0.f));
    EXPECT_NEAR(1000.f, hzToMel(1000.f), 0.1f);
    for (const float hz : {20.f, 440.f, 8000.f, 24000.f})
    {
        EXPECT_NEAR(hz, melToHz(hzToMel(hz)), hz * 1e-4f) << hz;
    }
}

TEST(FrequencyScale, endsOfTheAxisAreTheLimitsOfEveryType)
{
    for (const auto type : {FrequencyScaleType::Linear, FrequencyScaleType::Logarithmic, FrequencyScaleType::Mel})
    {
        const FrequencyScale scale{type, 20.f, 24000.f};
        EXPECT_NEAR(20.f, scale.hzAt(0.f), 0.01f);
        EXPECT_NEAR(24000.f, scale.hzAt(1.f), 5.f);
        EXPECT_NEAR(0.f, scale.positionOf(20.f), 1e-5f);
        EXPECT_NEAR(1.f, scale.positionOf(24000.f), 1e-5f);
    }
}

TEST(FrequencyScale, positionAndFrequencyAreInverse)
{
    for (const auto type : {FrequencyScaleType::Linear, FrequencyScaleType::Logarithmic, FrequencyScaleType::Mel})
    {
        const FrequencyScale scale{type, 20.f, 24000.f};
        for (const float position : {0.1f, 0.37f, 0.5f, 0.93f})
        {
            EXPECT_NEAR(position, scale.positionOf(scale.hzAt(position)), 1e-4f) << position;
        }
    }
}

TEST(FrequencyScale, linearHalfwayIsTheArithmeticMean)
{
    const FrequencyScale scale{FrequencyScaleType::Linear, 0.f, 24000.f};
    EXPECT_FLOAT_EQ(12000.f, scale.hzAt(0.5f));
}

TEST(FrequencyScale, logarithmicGivesEveryOctaveTheSameLength)
{
    const FrequencyScale scale{FrequencyScaleType::Logarithmic, 20.f, 20480.f};
    const float octave = scale.positionOf(40.f) - scale.positionOf(20.f);
    EXPECT_NEAR(0.1f, octave, 1e-5f);
    EXPECT_NEAR(octave, scale.positionOf(10240.f) - scale.positionOf(5120.f), 1e-5f);
}

TEST(FrequencyScale, melHalfwayIsHalfOfTheMelRange)
{
    const FrequencyScale scale{FrequencyScaleType::Mel, 0.f, 24000.f};
    EXPECT_NEAR(0.5f * hzToMel(24000.f), hzToMel(scale.hzAt(0.5f)), 0.1f);
    EXPECT_EQ(FrequencyScaleType::Mel, scale.type());
    EXPECT_FLOAT_EQ(0.f, scale.minHz());
    EXPECT_FLOAT_EQ(24000.f, scale.maxHz());
}

} // namespace AbacDsp::Test
